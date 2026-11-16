"""Rank all authored model pairs for manual silhouette review at one metre scale."""
import argparse
import hashlib
import importlib.util
import itertools
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('native',type=Path)
    parser.add_argument('out',type=Path)
    args=parser.parse_args()
    renderer_path=Path(__file__).with_name('review-arsenal-models.py')
    spec=importlib.util.spec_from_file_location('arsenal_review',renderer_path)
    renderer=importlib.util.module_from_spec(spec);spec.loader.exec_module(renderer)
    catalog=json.loads((Path(__file__).resolve().parents[1]/'docs/weapons/arsenal-catalog.json').read_text(encoding='utf-8'))
    models=[];masks={};sources=[]
    for entry in catalog['weapons']:
        path=args.native/(entry['code'].lower().replace('-','_')+'_lod0.obj')
        if not path.is_file():raise ValueError('Missing authored geometry: '+str(path))
        vertices,faces=renderer.read_obj(path)
        number=entry['spec_number'];models.append(number)
        sources.append(dict(spec_number=number,name=entry['display_name'],native_sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        for view in ['side','threequarter']:
            masks[number,view]=np.asarray(renderer.silhouette(vertices,faces,view),dtype=bool)
    pairs=[]
    for a,b in itertools.combinations(models,2):
        row=dict(first=a,second=b)
        for view in ['side','threequarter']:
            x,y=masks[a,view],masks[b,view]
            row[view+'_iou']=float(np.logical_and(x,y).sum()/np.logical_or(x,y).sum())
        pairs.append(row)
    pairs.sort(key=lambda row:row['side_iou'],reverse=True)
    args.out.mkdir(parents=True,exist_ok=True)
    result=dict(note='Similarity ranking for manual inspection; IoU alone does not establish art acceptance.',
                pixels_per_metre=320,renderer_sha256=hashlib.sha256(renderer_path.read_bytes()).hexdigest(),
                models=sources,comparisons=pairs)
    (args.out/'all-pairs.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    names={row['spec_number']:row['name'] for row in sources}
    closest=pairs[:12];sheet=Image.new('RGB',(1520,330*len(closest)),'white');draw=ImageDraw.Draw(sheet)
    for row,pair in enumerate(closest):
        for column,key in enumerate(['first','second']):
            number=pair[key];mask=Image.fromarray(masks[number,'side'])
            tile=Image.new('RGB',mask.size,'white');tile.paste('black',mask=mask)
            sheet.paste(tile,(column*760,row*330+25))
            draw.text((column*760+15,row*330+6),f"{names[number]} | pair side IoU {pair['side_iou']:.3f}",fill='black')
    sheet.save(args.out/'closest-pairs.png')
    print(f'Compared {len(models)} authored models / {len(pairs)} pairs in two views.')
    for row in closest[:6]:print(f"{names[row['first']]} / {names[row['second']]}: side {row['side_iou']:.3f}, three-quarter {row['threequarter_iou']:.3f}")


if __name__=='__main__':main()
