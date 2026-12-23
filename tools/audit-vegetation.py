"""Join Desert's declared instances and terrain layers to attributed payloads."""
import csv
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[1]


def main():
    models={m['name']:m for m in json.loads((ROOT/'assets/models/manifest.json').read_text(encoding='utf-8'))['models']}
    atlases={m['asset']:m for m in json.loads((ROOT/'assets/foliage/sources.json').read_text(encoding='utf-8'))['atlases']}
    materials={m['folder']:m for m in json.loads((ROOT/'assets/pbr/sources.json').read_text(encoding='utf-8'))['materials']}
    definitions=re.findall(r'\{"([\w-]+)","([\w:-]+)",(VEG_\w+)\}',(ROOT/'src/vegetation.cpp').read_text(encoding='utf-8'))
    rows=[]
    for name,atlas,kind in definitions:
        model=models[name]
        rigid=kind in ('VEG_ROCK','VEG_CLIFF')
        bindings=[atlas,'pbr:palm_bark'] if kind=='VEG_PALM' else [atlas,'pbr:bark'] if kind=='VEG_TREE' else [atlas]
        if rigid:bindings+=['pbr:desert_sand']
        for binding in bindings:
            physical=binding.startswith('pbr:');material=binding.removeprefix('pbr:')
            bark=material in ('palm_bark','bark');dust=rigid and material=='desert_sand'
            record=materials[material] if physical else atlases[material]
            folder=('pbr/' if physical else 'foliage/')+material
            for file in ['color.dds','normal.dds','orm.dds']:
                if not (ROOT/'assets'/folder/file).is_file():raise ValueError('Missing declared vegetation map: '+folder+'/'+file)
            rows.append(dict(map='tree-review stage; not placed on ordinary maps' if kind=='VEG_TREE' else 'desert',model=name,kind=kind,material=material,
                geometry_license=model['license'],geometry_source=model['source_url'],
                material_license=record['license'],material_source=record['url'],
                albedo='assets/'+folder+'/color.dds',normal='assets/'+folder+'/normal.dds',orm='assets/'+folder+'/orm.dds',
                color_space='sRGB albedo; linear normal/ORM',cutout=not physical and kind!='VEG_CACTUS',two_sided=not physical and kind!='VEG_CACTUS',
                role='up-facing dust; MEDIUM color/roughness; HIGH+ normal/ORM' if dust else 'base surface',
                base_color_factor='1.9/2.36/1.9; legacy palm diffuse calibration' if kind=='VEG_PALM' and not bark else '1/1/1',
                uv='signed world triplanar; coherent normal/ORM' if rigid else 'ribbed stem/arm UV; spines sample an areole; V downward; top-first rows and matching normal-Y conversion' if kind=='VEG_CACTUS' else 'authored 0.9 m repeat' if kind=='VEG_TREE' and bark else 'original curved needle cards; isolated source alpha island; top-first rows' if kind=='VEG_TREE' else 'authored 1.3 m repeat' if bark else 'source mesh atlas UV; top-first texture rows',
                lod_triangles='/'.join(map(str,model['lod_triangles'])),
                collision='independent visual scatter; review stage only' if kind=='VEG_TREE' else 'independent visual scatter' if kind in ('VEG_GRASS','VEG_TALL_GRASS') else 'retained original collider policy and native ballistic triangles'))
    path=ROOT/'tools/data/instance-material-audit.csv'
    with path.open('w',newline='',encoding='utf-8') as output:
        writer=csv.DictWriter(output,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    print(f'Audited {len(definitions)} declared instance variants / {len(rows)} material bindings. Selection remains deterministic and map dependent.')
    terrain=[]
    enums={name.lower():name for name in re.findall(r'\bMAT_([A-Z_]+)\b',(ROOT/'src/material_ids.h').read_text(encoding='utf-8'))}
    source=(ROOT/'src/terrain_render.cpp').read_text(encoding='utf-8')
    layer_names=re.search(r'const std::vector<int> layers=\{([^}]+)\}',source).group(1)
    for layer,enum in enumerate(layer_names.split(',')):
        name=enum.strip().removeprefix('MAT_').lower()
        if name not in enums:raise ValueError('Unknown terrain layer '+name)
        record=materials[name]
        terrain.append(dict(map='desert',layer=layer,material=name,license=record['license'],source=record['url'],
            albedo=f'assets/pbr/{name}/color.dds',normal=f'assets/pbr/{name}/normal.dds',orm=f'assets/pbr/{name}/orm.dds',
            color_space='sRGB albedo; linear normal/ORM',
            storage='three compressed 2D arrays; image fallback; tier mip budget',
            uv='signed world triplanar; flat-patch specialization; LOW dominant-axis',
            blend='normalized slope/path/oasis weights; AO-height proxy; MEDIUM/HIGH strongest two; ULTRA additional contributors',
            collision='shared triangulated heightfield; flat 72 m compound; navigation samples floor heights'))
    with (ROOT/'tools/data/terrain-material-audit.csv').open('w',newline='',encoding='utf-8') as output:
        writer=csv.DictWriter(output,fieldnames=terrain[0].keys());writer.writeheader();writer.writerows(terrain)
    print(f'Audited {len(terrain)} terrain material-array layers.')
    water_source=(ROOT/'src/water_surface.cpp').read_text(encoding='utf-8')
    water_material=re.search(r'loadScannedMaterial\(MAT_([A-Z_]+),quality,bed\)',water_source).group(1).lower()
    record=materials[water_material]
    water=[dict(map='desert',surface='oasis pond',bed_material=water_material,license=record['license'],source=record['url'],
        albedo=f'assets/pbr/{water_material}/color.dds',color_space='sRGB bed albedo; linear optics/lighting',
        normals='analytic travelling ripple derivatives; no new bitmap',
        reflection='sky GGX cubemap; LOW/disabled probe ambient fallback; no scene reflections yet',
        composition='opaque bed/Beer absorption/Fresnel composition; no scene-colour copy or full-screen pass',
        depth='analytic visual basin up to 1.1 m; does not change simulation depth',
        collision='original cylinder collider, surface height and native ballistic proxy retained')]
    with (ROOT/'tools/data/water-material-audit.csv').open('w',newline='',encoding='utf-8') as output:
        writer=csv.DictWriter(output,fieldnames=water[0].keys());writer.writeheader();writer.writerows(water)
    print(f'Audited {len(water)} water bed/reflection binding.')


if __name__=='__main__':main()
