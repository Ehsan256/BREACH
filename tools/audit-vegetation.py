"""Join Desert's declared plant variants to attributed model/atlas payloads."""
import csv
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[1]


def main():
    models={m['name']:m for m in json.loads((ROOT/'assets/models/manifest.json').read_text(encoding='utf-8'))['models']}
    atlases={m['asset']:m for m in json.loads((ROOT/'assets/foliage/sources.json').read_text(encoding='utf-8'))['atlases']}
    materials={m['folder']:m for m in json.loads((ROOT/'assets/pbr/sources.json').read_text(encoding='utf-8'))['materials']}
    definitions=re.findall(r'\{"([\w-]+)","([\w-]+)",(VEG_\w+)\}',(ROOT/'src/vegetation.cpp').read_text(encoding='utf-8'))
    rows=[]
    for name,atlas,kind in definitions:
        model=models[name]
        for material in ([atlas,'palm_bark'] if kind=='VEG_PALM' else [atlas]):
            bark=material=='palm_bark';record=materials[material] if bark else atlases[material]
            folder=('pbr/' if bark else 'foliage/')+material
            for file in ['color.dds','normal.dds','orm.dds']:
                if not (ROOT/'assets'/folder/file).is_file():raise ValueError('Missing declared vegetation map: '+folder+'/'+file)
            rows.append(dict(map='desert',model=name,kind=kind,material=material,
                geometry_license=model['license'],geometry_source=model['source_url'],
                material_license=record['license'],material_source=record['url'],
                albedo='assets/'+folder+'/color.dds',normal='assets/'+folder+'/normal.dds',orm='assets/'+folder+'/orm.dds',
                color_space='sRGB albedo; linear normal/ORM',cutout=not bark,two_sided=not bark,
                uv='authored 1.3 m repeat' if bark else 'source mesh atlas UV; top-first texture rows',
                lod_triangles='/'.join(map(str,model['lod_triangles'])),
                collision='independent visual scatter' if kind in ('VEG_GRASS','VEG_TALL_GRASS') else 'retained original collider and native ballistic triangles'))
    path=ROOT/'docs/maps/instance-material-audit.csv'
    with path.open('w',newline='',encoding='utf-8') as output:
        writer=csv.DictWriter(output,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    print(f'Audited {len(definitions)} declared plant variants / {len(rows)} material bindings. Selection remains deterministic and map dependent.')


if __name__=='__main__':main()
