"""Package native arsenal exports in the brief's metre/+X forward/+Z up convention."""
import argparse
import hashlib
import json
import re
from pathlib import Path


def author_vector(v):
    return [-v[2], -v[0], v[1]]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def package(raw, output):
    output.mkdir(parents=True, exist_ok=True)
    receipts = []
    for source in sorted(raw.glob('*.json')):
        if not re.fullmatch(r'[a-z]+_\d{2}',source.stem):continue
        native = json.loads(source.read_text(encoding='utf-8-sig'))
        if native.get('schema_version') != 1 or native.get('units') != 'metres':
            raise ValueError('Unsupported native model metadata: '+str(source))
        if 'authoring_axes' in native:raise ValueError('Input must be native exports, not already-converted authoring models')
        grip = native['anchors']['primary_grip']
        parts = native['parts']
        entry = dict(native)
        entry['authoring_axes'] = dict(muzzle='+X', up='+Z', character_facing_side='+Y')
        entry['authoring_origin'] = 'primary grip centre'
        entry['authoring_to_engine'] = dict(rotation_rows=[[0,-1,0],[0,0,1],[-1,0,0]], translation=grip)
        entry['anchors'] = {k: author_vector([v[i]-grip[i] for i in range(3)]) for k,v in native['anchors'].items()}
        entry['parts'] = [dict(p, pivot=author_vector([p['pivot'][i]-grip[i] for i in range(3)])) for p in parts]
        entry['native_metadata_sha256'] = digest(source)
        entry['lods'] = []
        materials = {p['name']: p['material'] for p in parts}
        for lod in range(3):
            obj = raw/f"{native['code'].lower().replace('-','_')}_lod{lod}.obj"
            target = output/obj.name
            lines = ['# Original BREACH arsenal geometry; metres; +X forward, +Z up; primary grip origin', 'mtllib arsenal.mtl']
            vertices = triangles = 0
            for line in obj.read_text(encoding='utf-8').splitlines():
                fields = line.split()
                if not fields or line.startswith('#'): continue
                if fields[0] == 'v':
                    xyz = [float(x) for x in fields[1:4]]
                    xyz = author_vector([xyz[i]-grip[i] for i in range(3)])
                    lines.append('v '+' '.join(format(x,'.9g') for x in xyz)+(' '+' '.join(fields[4:]) if len(fields)>4 else ''))
                    vertices += 1
                elif fields[0] == 'vn':
                    lines.append('vn '+' '.join(format(x,'.9g') for x in author_vector(list(map(float,fields[1:4])))))
                elif fields[0] == 'o':
                    if fields[1] not in materials: raise ValueError('Unknown native part: '+line)
                    lines += [line, 'usemtl '+materials[fields[1]]]
                else:
                    if fields[0] == 'f':
                        if len(fields) != 4: raise ValueError('Only native triangulated exports are supported')
                        triangles += 1
                    lines.append(line)
            if not vertices or not triangles: raise ValueError('Empty native export: '+str(obj))
            target.write_text('\n'.join(lines)+'\n', encoding='utf-8')
            entry['lods'].append(dict(file=target.name, vertices=vertices, triangles=triangles,
                                     sha256=digest(target), native_sha256=digest(obj)))
        metadata = output/source.name
        metadata.write_text(json.dumps(entry,indent=2)+'\n',encoding='utf-8')
        receipts.append(dict(file=metadata.name,sha256=digest(metadata)))
    if not receipts: raise ValueError('No native model metadata; export with MW4_ARSENAL_EXPORT first')
    finishes = {'M_Metal_Black':'metal_black','M_Metal_Blued':'metal_blued',
                'M_Polymer_Black':'polymer_black','M_Rubber':'rubber','M_Wood':'wood','M_Glass':'glass'}
    mtl = ['# Shared original CC0 arsenal finishes; ORM: R=AO, G=roughness, B=metallic']
    for name,finish in finishes.items():
        mtl += [f'newmtl {name}', 'Kd 1 1 1', f'map_Kd ../materials/{finish}/color.jpg',
                f'norm ../materials/{finish}/normal.jpg', '']
        if name=='M_Glass':mtl+=['d 0.10','# Runtime uses thin Fresnel transparency; this is an authoring preview approximation.','']
    (output/'arsenal.mtl').write_text('\n'.join(mtl),encoding='utf-8')
    (output/'LICENSES.txt').write_text('Original BREACH fictional weapon geometry and metadata. Dedicated to CC0 1.0.\nCanonical source: src/models_arsenal_rifles.cpp, src/models_arsenal_smg.cpp and src/arsenal_art.h.\nNo third-party firearm models or marks. See ../materials/*/LICENSES.txt for original finishes.\n',encoding='utf-8')
    (output/'sources.json').write_text(json.dumps(dict(schema_version=1,license='CC0-1.0',
        status='authored; gameplay, visual and performance acceptance is tracked separately',
        tool='tools/package-arsenal-models.py',models=receipts),indent=2)+'\n',encoding='utf-8')
    print(f'Packaged {len(receipts)} original weapons / {3*len(receipts)} LODs with reversible axis/pivot conversion.')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('raw',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args();package(args.raw,args.output)
