"""Validate benchmark provenance and emit reproducible CSV/Markdown phase reports."""
from __future__ import annotations
import argparse
import csv
import json
from pathlib import Path
import re

PATTERNS = {
    'avg_ms': r'avg ([\d.]+) ms', 'fps': r'\((\d+) fps\)',
    'p95_ms': r'p95 ([\d.]+)', 'p99_ms': r'p99 ([\d.]+)', 'worst_ms': r'worst ([\d.]+)',
    'draws': r'draws (\d+)', 'tris_k': r'tris (\d+)K', 'gpu_ms': r'gpu ([\d.]+) ms',
    **{name+'_ms': rf'{name} ([\d.]+)' for name in ('shadow','world','enemy','sky','fx','vm','post')},
    'cpu_update_ms': r'cpu update ([\d.]+)', 'cpu_submit_ms': r'submit ([\d.]+)',
}

def collect(folder: Path, maps=(0,1,2,3,4)) -> list[dict]:
    rows, hashes = [], set()
    for metadata_path in sorted(folder.glob('bench-*.json')):
        meta = json.loads(metadata_path.read_text(encoding='utf-8-sig'))
        if meta['ConcurrentBreachPids'] or meta.get('ConcurrentBreachPidsAtEnd'):
            raise ValueError('Benchmark overlaps another game: '+metadata_path.name)
        hashes.add(meta['EngineSHA256'])
        log = metadata_path.with_suffix('.log').read_text(errors='replace')
        if 'bench: done' not in log:
            raise ValueError('Incomplete benchmark: '+metadata_path.name)
        loads = {m[0]:m[1:] for m in re.findall(r'\[load\] map=(\d+) .*?buildLevel ([\d.]+) ms.*?meshUpload (\d+) KiB, textureUploadTotal (\d+) MiB, shaderCompile ([\d.]+) ms',log)}
        texture = re.search(r'\[load\] materialTextures ([\d.]+) ms \| textureUpload ([\d.]+) MiB',log)
        current=[]
        for line in meta['Results']:
            if not isinstance(line,str) or line not in log:
                raise ValueError('JSON result does not match its raw log: '+metadata_path.name)
            header = re.match(r'bench: map=(\d+) (.*?)\s+q=(\d+) scale=([\d.]+) (\d+)x(\d+)',line)
            if not header or header.group(5,6)!=('1920','1080'):
                raise ValueError('Unexpected benchmark dimensions or header')
            row = dict(tier=meta['Tier'],run=meta['Run'],map=header[1],map_name=header[2],quality=header[3],scale=header[4])
            for name,pattern in PATTERNS.items():
                match=re.search(pattern,line)
                if not match: raise ValueError('Missing '+name)
                row[name]=float(match[1])
            for name in ('depth','ao'):
                match=re.search(rf'{name} ([\d.]+)',line)
                row[name+'_ms']=float(match[1]) if match else 0.0
            row['world_total_ms']=row['world_ms']+row['depth_ms']
            if not (row['avg_ms']>row['gpu_ms']>0 and row['cpu_update_ms']>0 and row['cpu_submit_ms']>0):
                raise ValueError('Invalid synchronized frame timings')
            row.update(dict(zip(('build_ms','mesh_upload_kib','cumulative_texture_upload_mib','shader_compile_ms'),loads[row['map']])))
            row.update(material_load_ms=texture[1] if texture else '',legacy_world_texture_upload_mib=texture[2] if texture else '',resident_vram='unavailable',engine_sha256=meta['EngineSHA256'],source_json=metadata_path.name)
            current.append(row)
        if {row['map'] for row in current}!={str(m) for m in maps} or len(current)!=len(maps):
            raise ValueError('Expected exactly maps '+','.join(str(m) for m in maps)+': '+metadata_path.name)
        rows.extend(current)
    if not rows or len(hashes)!=1:
        raise ValueError('Benchmark set is empty or mixes engine binaries')
    return sorted(rows,key=lambda row:(int(row['quality']),row['run'],int(row['map'])))

def table(rows,columns):
    def value(row,key):
        item=row[key]
        return f'{item:.3f}'.rstrip('0').rstrip('.') if isinstance(item,float) else str(item)
    return '\n'.join(['| '+' | '.join(title for title,key in columns)+' |',
                      '|'+'|'.join('---' for _ in columns)+'|',
                      *['| '+' | '.join(value(row,key) for title,key in columns)+' |' for row in rows]])

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('--baseline',type=Path)
    parser.add_argument('--label',default='Graphics benchmark')
    parser.add_argument('--maps',type=int,nargs='+',default=[0,1,2,3,4])
    args=parser.parse_args()
    rows=collect(args.folder,args.maps)
    if args.baseline:
        before={(row['quality'],row['map'],row['run']):row for row in collect(args.baseline,args.maps)}
        for row in rows:
            reference=before[(row['quality'],row['map'],row['run'])]
            if row['scale']!=reference['scale']:raise ValueError('Comparison changes render scale')
            row.update(gpu_delta_ms=round(row['gpu_ms']-reference['gpu_ms'],3),world_delta_ms=round(row['world_total_ms']-reference['world_total_ms'],3))
    with (args.folder/'benchmarks.csv').open('w',newline='') as output:
        writer=csv.DictWriter(output,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    columns=[('Tier','tier'),('Map','map'),('Avg ms','avg_ms'),('FPS','fps'),('p95','p95_ms'),('p99','p99_ms'),('GPU ms','gpu_ms'),('Draws','draws'),('Tris K','tris_k'),('CPU update','cpu_update_ms'),('CPU submit','cpu_submit_ms')]
    if args.baseline:columns.extend([('GPU delta','gpu_delta_ms'),('World delta','world_delta_ms')])
    passes=[('Tier','tier'),('Map','map')]+[(name.title(),name+'_ms') for name in ('shadow','world','depth','ao','enemy','sky','fx','vm','post')]+[('World + depth','world_total_ms')]
    loads=[('Tier','tier'),('Map','map'),('Build ms','build_ms'),('Mesh upload KiB','mesh_upload_kib'),('Cumulative texture upload MiB','cumulative_texture_upload_mib')]
    content=f'# {args.label}\n\nEngine SHA256: `{rows[0]["engine_sha256"]}`.\n\n'
    content+='1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.\n\n'
    content+=table(rows,columns)+'\n\nGPU pass milliseconds:\n\n'+table(rows,passes)+'\n\nLoad and upload accounting:\n\n'+table(rows,loads)+'\n\n'
    content+='Older logs include depth in world and have no separate AO field. Their separate depth/AO columns read zero; world deltas compare world + depth across both layouts.\n\n'
    content+='Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.\n'
    (args.folder/'report.md').write_text(content)
    print(f'Validated {len(rows)} benchmark rows; wrote benchmarks.csv and report.md')

if __name__=='__main__':main()
