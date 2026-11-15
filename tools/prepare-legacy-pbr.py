"""Pack the existing attributed CC0 planks/canvas scans for the physical slice."""
from pathlib import Path
import hashlib
import importlib.util
import json
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('pbr',ROOT/'tools/prepare-pbr.py')
pipeline=importlib.util.module_from_spec(spec);spec.loader.exec_module(pipeline)

def prepare(folder,original,asset):
    source=ROOT/'assets/pbr'/original;out=ROOT/'assets/pbr'/folder;out.mkdir(exist_ok=True)
    color=Image.open(source/'color.jpg').convert('RGB')
    normal=Image.open(source/'normal.jpg').convert('RGB')
    rough=Image.open(source/'rough.jpg').convert('L')
    ao=Image.open(source/'ao.jpg').convert('L') if (source/'ao.jpg').exists() else Image.new('L',color.size,255)
    orm=Image.merge('RGB',(ao,rough,Image.new('L',color.size,0)))
    for name,image in [('color',color),('normal',normal),('orm',orm)]:
        image=image.resize((1024,1024),Image.Resampling.LANCZOS)
        image.save(out/(name+('.png' if name=='orm' else '.jpg')),**({'optimize':True} if name=='orm' else {'quality':96,'subsampling':0}))
        pipeline.write_dds(image,out/(name+'.dds'),name)
    ao.save(out/'ao.jpg',quality=94);rough.save(out/'rough.jpg',quality=94)
    record={'folder':folder,'provider':'ambientCG','asset':asset,'url':'https://ambientcg.com/a/'+asset,
            'license':'CC0-1.0','license_url':'https://docs.ambientcg.com/license/','verified_date':'2026-11-16',
            'authors':{'ambientCG':'Original scanned textures'},'physical_size_m':None,
            'scale_note':'Physical scan dimensions unavailable in the existing import; explicit authored 2m repeat, not a claimed source dimension.',
            'source_files':{p.name:{'path':p.relative_to(ROOT).as_posix(),'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in source.glob('*.jpg')},
            'runtime_resolution':[1024,1024],
            'conversion':'Existing CC0 scan; unexposed sRGB albedo, +Y normal, ORM with metallic=0; full BC1/BC5 mip chains; no legacy luminance gain/desaturation.',
            'runtime_sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.suffix in ('.dds','.png','.jpg')}}
    (out/'sources.json').write_text(json.dumps(record,indent=2)+'\n')
    (out/'LICENSES.txt').write_text(f'{asset} / ambientCG\n{record["url"]}\nCC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\nOriginal shipped source: assets/pbr/{original}; original provenance: assets/pbr/LICENSES.txt.\nConverted with tools/prepare-legacy-pbr.py; see sources.json for input/output hashes.\n')
    print('Prepared '+folder,flush=True)
    return record

if __name__=='__main__':
    records=[prepare('canvas','sand','Fabric066'),prepare('wood_planks','wood','Planks023A')]
    manifest=ROOT/'assets/pbr/sources.json';data=json.loads(manifest.read_text())
    by_name={row['folder']:row for row in data['materials']};by_name.update({row['folder']:row for row in records})
    manifest.write_text(json.dumps({'materials':list(by_name.values())},indent=2)+'\n')
