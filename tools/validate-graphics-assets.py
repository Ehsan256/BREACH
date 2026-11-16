"""Verify every recorded runtime material/foliage/model payload against provenance."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def validate():
    checks=[];errors=[]
    for category,key in [('pbr','materials'),('foliage','atlases')]:
        manifest=ROOT/'assets'/category/'sources.json'
        for record in json.loads(manifest.read_text())[key]:
            folder=record.get('folder',record.get('asset'))
            base=ROOT/'assets'/category/folder
            if record['license']!='CC0-1.0':errors.append('Unexpected license: '+folder)
            for required in ('sources.json','LICENSES.txt','color.dds','normal.dds','orm.dds'):
                if not (base/required).is_file():errors.append('Missing '+str(base/required))
            for name,expected in record['runtime_sha256'].items():
                path=(base/name).resolve()
                if path.parent!=base.resolve():raise ValueError('Manifest payload escapes its asset folder')
                actual=digest(path) if path.is_file() else 'missing'
                checks.append({'file':path.relative_to(ROOT).as_posix(),'sha256':actual})
                if actual!=expected:errors.append('Payload hash differs from provenance: '+str(path))
    models=ROOT/'assets/models/manifest.json'
    for model in json.loads(models.read_text())['models']:
        path=(ROOT/'assets'/model['file']).resolve()
        if not path.is_relative_to(ROOT/'assets/models'):raise ValueError('Model escapes its asset folder')
        actual=digest(path) if path.is_file() else 'missing'
        checks.append({'file':path.relative_to(ROOT).as_posix(),'sha256':actual})
        if actual!=model['sha256']:errors.append('Model hash differs from manifest: '+str(path))
    spec=importlib.util.spec_from_file_location('embed',ROOT/'tools/embed-scene-shader.py')
    embed=importlib.util.module_from_spec(spec);spec.loader.exec_module(embed)
    expanded=embed.expand(ROOT/'assets/shaders/scene.frag.glsl')
    header=(ROOT/'src/scene_fragment_embedded.h').read_text(encoding='utf-8')
    if 'R"BREACHPBR('+expanded+')BREACHPBR"' not in header:errors.append('Embedded scene shader is stale; run tools/embed-scene-shader.py')
    for file,header,delimiter in [('sky.frag.glsl','sky_fragment_embedded.h','BREACHSKY'),
                                  ('weather_dust.vert.glsl','weather_dust_vertex_embedded.h','BREACHDUSTVS'),
                                  ('weather_dust.frag.glsl','weather_dust_fragment_embedded.h','BREACHDUSTFS'),
                                  ('terrain.vert.glsl','terrain_vertex_embedded.h','BREACHTERRAINVS'),
                                  ('terrain.frag.glsl','terrain_fragment_embedded.h','BREACHTERRAINFS')]:
        shader=ROOT/'assets/shaders'/file
        if shader.exists():
            embedded=(ROOT/'src'/header).read_text(encoding='utf-8')
            if 'R"'+delimiter+'('+embed.expand(shader)+')'+delimiter+'"' not in embedded:
                errors.append('Embedded '+file+' is stale; run tools/embed-scene-shader.py')
    return {'payloads':checks,'errors':errors}

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--out',type=Path,default=ROOT/'build/graphics-review/asset-validation.json')
    args=parser.parse_args();result=validate();args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(result,indent=2)+'\n')
    print(f'Validated {len(result["payloads"])} attributed runtime payloads; {len(result["errors"])} errors')
    for error in result['errors']:print(error)
    raise SystemExit(bool(result['errors']))
