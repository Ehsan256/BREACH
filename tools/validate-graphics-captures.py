"""Check PNG/log/manifest coverage and record screenshot hashes for review."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
from PIL import Image


def validate(root, engine=None, assets=None):
    root=root.resolve();records=[];errors=[];seen=set()
    for manifest in sorted(root.rglob('captures.json')):
        traces={};sequences={}
        rows=json.loads(manifest.read_text(encoding='utf-8-sig'))
        if isinstance(rows,dict):rows=[rows]
        if not isinstance(rows,list):raise ValueError('Invalid capture manifest: '+str(manifest))
        for row in rows:
            if not isinstance(row,dict) or not isinstance(row.get('Screenshot'),str):
                errors.append('Malformed capture entry: '+str(manifest));continue
            shot=(manifest.parent/row['Screenshot']).resolve()
            if not shot.is_relative_to(root):raise ValueError('Screenshot escapes capture root: '+str(shot))
            if shot in seen:errors.append('Duplicate screenshot record: '+str(shot))
            seen.add(shot)
            log=manifest.parent/row.get('Log',shot.stem+'.log')
            if not log.is_file():errors.append('Missing log: '+str(log))
            if row.get('SequenceCount',1)>1:
                try:
                    trace=(manifest.parent/row['SequenceCSV']).resolve()
                    if not trace.is_relative_to(root):raise ValueError('Camera trace escapes capture root')
                    if trace not in traces:
                        with trace.open(encoding='utf-8',newline='') as source:traces[trace]=list(csv.DictReader(source))
                    samples=traces[trace];count=int(row['SequenceCount']);index=int(row['SequenceIndex'])
                    if len(samples)!=count or [int(s['index']) for s in samples]!=list(range(count)):raise ValueError('Camera trace count/index mismatch')
                    if not 0<=index<count or int(samples[index]['frame'])!=row['CaptureFrame']:raise ValueError('Capture frame differs from native camera trace')
                    if not all(math.isfinite(float(s[key])) for s in samples for key in ('x','y','z','yaw','pitch')):raise ValueError('Non-finite camera trace')
                    sequences.setdefault(trace,[]).append(index)
                except (OSError,KeyError,ValueError,TypeError) as error:errors.append(str(shot)+': '+str(error))
            if engine and row.get('EngineSHA256','').lower()!=engine.lower():errors.append('Engine hash mismatch: '+str(shot))
            if assets:
                for name,expected in row.get('Assets',{}).items():
                    path=assets/name
                    actual=hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else 'absent/embedded'
                    if actual.lower()!=expected.lower():errors.append('Asset hash mismatch: '+name+' in '+str(manifest))
            try:
                with Image.open(shot) as image:
                    size=image.size;image.verify()
                with Image.open(shot) as image:
                    extrema=image.convert('RGB').getextrema()
                    if all(low==high for low,high in extrema):errors.append('Blank single-colour capture: '+str(shot))
                resolution=row.get('Resolution') or re.search(r'MW4_RES=(\d+x\d+)',row.get('Environment','')).group(1)
                if size!=tuple(map(int,resolution.split('x'))):errors.append('Resolution mismatch: '+str(shot))
                records.append({'file':shot.relative_to(root).as_posix(),'resolution':list(size),
                                'sha256':hashlib.sha256(shot.read_bytes()).hexdigest(),'engine_sha256':row.get('EngineSHA256')})
            except (OSError,ValueError,AttributeError) as error:errors.append(str(shot)+': '+str(error))
        for trace,indices in sequences.items():
            if sorted(indices)!=list(range(len(traces[trace]))):errors.append('Sequence manifest is incomplete: '+str(trace))
    for shot in root.rglob('*.png'):
        if shot.resolve() not in seen:errors.append('PNG has no capture metadata: '+str(shot))
    if not records:errors.append('No screenshots validated')
    return {'screenshots':len(records),'records':records,'errors':errors}


if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('folder',type=Path)
    parser.add_argument('--engine',type=Path);parser.add_argument('--assets',type=Path);parser.add_argument('--out',type=Path)
    args=parser.parse_args();engine=hashlib.sha256(args.engine.read_bytes()).hexdigest() if args.engine else None
    result=validate(args.folder,engine,args.assets)
    output=args.out or args.folder/'capture-validation.json'
    output.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print(f'Validated {result["screenshots"]} screenshot/log/manifest records; {len(result["errors"])} errors')
    for error in result['errors']:print(error)
    raise SystemExit(bool(result['errors']))
