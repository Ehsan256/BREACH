"""Compare fixed native screen-AO views and verify their GPU readback evidence."""
import argparse
import json
from pathlib import Path
import re
import numpy as np
from PIL import Image,ImageDraw


def captures(folder):
    data=json.loads((folder/'captures.json').read_text(encoding='utf-8-sig'))
    if isinstance(data,dict):data=[data]
    return {(entry['Pose'],entry['Tier']):entry for entry in data}


def compare(first,second):
    a=np.asarray(Image.open(first).convert('RGB'),dtype=np.int16)
    b=np.asarray(Image.open(second).convert('RGB'),dtype=np.int16)
    if a.shape!=b.shape:raise ValueError('Comparison dimensions differ')
    difference=np.abs(a-b)
    return dict(changed_pixels=int(np.any(difference,axis=2).sum()),
                mean_absolute_channel_difference=float(difference.mean()),
                maximum_channel_difference=int(difference.max())),difference


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    args=parser.parse_args();root=args.root
    enabled,disabled=captures(root/'on-layout'),captures(root/'off-layout')
    if enabled.keys()!=disabled.keys():raise ValueError('AO on/off view coverage differs')
    rows=[];readbacks=[];errors=[]
    hashes={entry['EngineSHA256'] for entry in [*enabled.values(),*disabled.values()]}
    if len(hashes)!=1:raise ValueError('AO on/off uses different binaries')
    for key,on in enabled.items():
        off=disabled[key]
        if on['Assets']!=off['Assets']:raise ValueError('AO on/off uses different assets')
        pair,difference=compare(root/'off-layout'/off['Screenshot'],root/'on-layout'/on['Screenshot'])
        pair.update(pose=key[0],tier=key[1]);rows.append(pair)
        log=(root/'on-layout'/on['Log']).read_text(errors='replace')
        if '[ssao] disabled;' in log:errors.append('Enabled AO failed: '+str(key))
        matches=re.findall(r'\[ssao-readback\] pixels=(\d+) dark=(\d+) min=([\d.]+) max=([\d.]+) mean=([\d.]+) finite=(\d+)',log)
        if on['Quality']==0:
            if pair['changed_pixels'] or '[ssao] allocated' in log:errors.append('LOW did not retain its disabled path: '+str(key))
        elif not matches or not pair['changed_pixels']:errors.append('Missing enabled AO output: '+str(key))
        for pixels,dark,minimum,maximum,mean,finite in matches:
            record=dict(pose=key[0],tier=key[1],pixels=int(pixels),dark=int(dark),minimum=float(minimum),maximum=float(maximum),mean=float(mean),finite=int(finite))
            readbacks.append(record)
            if not record['finite'] or record['minimum']<.249 or record['maximum']>1.001 or record['dark']<=0:
                errors.append('Invalid or empty GPU AO readback: '+str(key))
    fallback=[]
    if (root/'failure-layout/captures.json').is_file():
        for key,entry in captures(root/'failure-layout').items():
            off=disabled[key]
            pair,_=compare(root/'off-layout'/off['Screenshot'],root/'failure-layout'/entry['Screenshot'])
            pair.update(pose=key[0],tier=key[1]);fallback.append(pair)
            if pair['changed_pixels']:errors.append('Initialization fallback differs from disabled AO: '+str(key))
    baseline=[]
    if (root/'pre-ao/captures.json').is_file():
        for key,entry in captures(root/'pre-ao').items():
            off=disabled[key]
            pair,_=compare(root/'pre-ao'/entry['Screenshot'],root/'off-layout'/off['Screenshot'])
            pair.update(pose=key[0],tier=key[1]);baseline.append(pair)
    confirmation=[]
    if (root/'pre-ao-repeat/captures.json').is_file() and (root/'disabled-repeat/captures.json').is_file():
        repeated=captures(root/'pre-ao-repeat')
        for key,entry in captures(root/'disabled-repeat').items():
            original=captures(root/'pre-ao')[key]
            for folder,reference in [('pre-ao',original),('pre-ao-repeat',repeated[key])]:
                pair,_=compare(root/folder/reference['Screenshot'],root/'disabled-repeat'/entry['Screenshot'])
                pair.update(pose=key[0],tier=key[1],reference=folder);confirmation.append(pair)
                if pair['changed_pixels']:errors.append('Post-fix disabled control differs from pre-AO: '+str(key))
    odd=[]
    if (root/'odd-on/captures.json').is_file() and (root/'odd-off/captures.json').is_file():
        oddOff=captures(root/'odd-off')
        for key,entry in captures(root/'odd-on').items():
            pair,_=compare(root/'odd-off'/oddOff[key]['Screenshot'],root/'odd-on'/entry['Screenshot'])
            pair.update(pose=key[0],tier=key[1]);odd.append(pair)
            log=(root/'odd-on'/entry['Log']).read_text(errors='replace')
            if not pair['changed_pixels'] or 'finite=1' not in log or '[ssao] disabled;' in log:
                errors.append('Odd-sized AO viewport failed: '+str(key))
    smoke=[]
    if (root/'reconnect-smoke/captures.json').is_file():
        for key,entry in captures(root/'reconnect-smoke').items():
            reference=enabled[key]
            if entry['Assets']!=reference['Assets']:raise ValueError('Post-fix smoke assets differ')
            pair,_=compare(root/'on-layout'/reference['Screenshot'],root/'reconnect-smoke'/entry['Screenshot'])
            pair.update(pose=key[0],tier=key[1],engine_sha256=entry['EngineSHA256']);smoke.append(pair)
            if pair['changed_pixels']:errors.append('Transport correction changed native rendering: '+str(key))
    selected=[key for key in enabled if key[1] in ('Medium','Ultra')]
    sheet=Image.new('RGB',(1920,len(selected)*385),'#141719');draw=ImageDraw.Draw(sheet)
    for row,key in enumerate(selected):
        on,off=enabled[key],disabled[key]
        first,second=root/'off-layout'/off['Screenshot'],root/'on-layout'/on['Screenshot']
        _,difference=compare(first,second)
        images=[Image.open(first).convert('RGB'),Image.open(second).convert('RGB'),Image.fromarray(np.clip(difference*6,0,255).astype('uint8'))]
        for col,image in enumerate(images):
            image.thumbnail((640,360));sheet.paste(image,(col*640,row*385+25))
            draw.text((col*640+8,row*385+7),f'{key[0]} / {key[1]} / '+['AO off','AO on','absolute difference x6'][col],fill='white')
    sheet.save(root/'ao-comparison.png')
    result=dict(engine_sha256=next(iter(hashes)),pairs=rows,gpu_readbacks=readbacks,
                failure_fallback=fallback,pre_ao_disabled_comparison=baseline,disabled_confirmation=confirmation,
                odd_size_pairs=odd,reconnect_smoke=smoke,errors=errors,
                note='Pixel comparisons and opt-in readback validate functional visual output. These are not GPU performance benchmarks.')
    (root/'ao-review.json').write_text(json.dumps(result,indent=2)+'\n')
    print(f'Compared {len(rows)} AO pairs, {len(readbacks)} GPU readbacks, {len(fallback)} failure controls and {len(baseline)} pre-AO references; {len(errors)} errors.')
    for row in baseline:
        if row['changed_pixels']:print('Retained original disabled/reference difference: '+str(row))
    for error in errors:print(error)
    raise SystemExit(bool(errors))


if __name__=='__main__':main()
