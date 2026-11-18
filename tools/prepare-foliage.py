"""Prepare attributed Poly Haven CC0 foliage atlases and cache original glTF models.

Source downloads remain in assets_src/. Runtime leaf alpha uses coverage-preserving
BC3 mips; normal and ORM use the same UV layout. Requires Pillow and NumPy.
"""
from __future__ import annotations
import argparse
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('prepare_pbr',ROOT/'tools/prepare-pbr.py')
pipeline=importlib.util.module_from_spec(spec)
spec.loader.exec_module(pipeline)

def leaf_mips(image):
    image=image.convert('RGBA')
    coverage=np.mean(np.asarray(image)[...,3]>=128)
    while True:
        yield image
        if image.size==(1,1):break
        values=np.asarray(image).astype('float32')/255
        alpha=values[...,3:4]
        rgb=values[...,:3]
        rgb=np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)
        size=(max(1,image.width//2),max(1,image.height//2))
        # Alpha-weighted color avoids dark fringes from empty atlas pixels.
        premultiplied=pipeline.resize_float(rgb*alpha,size)
        alpha=pipeline.resize_float(alpha,size)
        rgb=premultiplied/np.maximum(alpha,1e-6)
        rgb=np.where(rgb<=.0031308,rgb*12.92,1.055*np.maximum(rgb,0)**(1/2.4)-.055)
        low,high=.1,8.
        best=alpha;best_error=float('inf')
        for _ in range(15):
            scale=(low+high)/2
            candidate=np.clip(alpha*scale,0,1)
            fraction=np.mean(candidate>=.5)
            error=abs(fraction-coverage)
            if error<best_error:best,best_error=candidate,error
            if fraction<coverage:low=scale
            else:high=scale
        image=Image.fromarray(np.clip(np.concatenate((rgb,best),axis=2)*255+.5,0,255).astype('uint8'))

def leaf_dds(image,path):
    # glTF's UV origin is the first image row. Preserve that bundle convention.
    levels=list(leaf_mips(image))
    payload=bytearray()
    for level in levels:
        encoded=io.BytesIO();level.save(encoded,format='DDS',pixel_format='DXT5')
        payload.extend(encoded.getvalue()[128:])
    size=((image.width+3)//4)*((image.height+3)//4)*16
    header=[124,0xA1007,image.height,image.width,size,0,len(levels)]+[0]*11
    header += [32,4,int.from_bytes(b'DXT5','little'),0,0,0,0,0]+[0x401008,0,0,0,0]
    expected=sum(((m.width+3)//4)*((m.height+3)//4)*16 for m in levels)
    if len(payload)!=expected:raise ValueError('Invalid encoded BC3 payload')
    path.write_bytes(b'DDS '+struct.pack('<31I',*header)+payload)

def prepare(slug,metadata):
    files=pipeline.api('files/'+slug)
    cache=pipeline.CACHE/slug
    target=ROOT/'assets/foliage'/slug;target.mkdir(parents=True,exist_ok=True)
    sources={}
    def channel(name,mode='RGB'):
        choices=files[name]['1k'];kind='png' if 'png' in choices else 'jpg'
        item=choices[kind]
        data=pipeline.download(item['url'],cache/(name+'.'+kind),item.get('md5'))
        sources[name]={'url':item['url'],'sha256':hashlib.sha256(data).hexdigest()}
        return Image.open(io.BytesIO(data)).convert(mode).resize((1024,1024),Image.Resampling.LANCZOS)
    diffuse=channel('Diffuse');alpha=channel('Alpha','L')
    color=diffuse.convert('RGBA');color.putalpha(alpha)
    normal=channel('nor_gl');orm=channel('arm')
    color.save(target/'color.png',optimize=True)
    normal.save(target/'normal.jpg',quality=96,subsampling=0);orm.save(target/'orm.png',optimize=True)
    leaf_dds(color,target/'color.dds')
    # The general material writer flips rows; cancel that for imported glTF atlases.
    pipeline.write_dds(normal.transpose(Image.Transpose.FLIP_TOP_BOTTOM),target/'normal.dds','normal')
    pipeline.write_dds(orm.transpose(Image.Transpose.FLIP_TOP_BOTTOM),target/'orm.dds','orm')
    gltf=files['gltf']['1k']['gltf']
    original=cache/'model';original.mkdir(parents=True,exist_ok=True)
    pipeline.download(gltf['url'],original/(slug+'.gltf'),gltf.get('md5'))
    sources['gltf']={'url':gltf['url'],'md5':gltf.get('md5')}
    for name,item in gltf.get('include',{}).items():
        relative=Path(name)
        if relative.is_absolute() or '..' in relative.parts:raise ValueError('Unsafe glTF include')
        pipeline.download(item['url'],original/relative,item.get('md5'))
    record={'asset':slug,'provider':'Poly Haven','url':'https://polyhaven.com/a/'+slug,
            'license':'CC0-1.0','license_url':'https://polyhaven.com/license','verified_date':'2026-11-16',
            'authors':metadata[slug].get('authors',{}),'source_files':sources,
            'conversion':'1024 RGBA leaf atlas; +Y normal; ORM; BC3/BC5/BC1 full mip chains; glTF UVs with original top-first image rows in DDS and image fallbacks; alpha-weighted linear color and coverage-preserving alpha mips',
            'runtime_sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in target.iterdir() if p.suffix in ('.dds','.png','.jpg')}}
    (target/'sources.json').write_text(json.dumps(record,indent=2)+'\n')
    (target/'LICENSES.txt').write_text(f'{slug} by {", ".join(record["authors"])} / Poly Haven\n{record["url"]}\nCC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\nLicence: https://polyhaven.com/license (verified 2026-11-16).\nPowered by Poly Haven. See sources.json for conversions and hashes.\n')
    print('Prepared foliage '+slug,flush=True)
    return record

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--only',nargs='+',default=['shrub_01','shrub_03','wild_rooibos_bush','grass_medium_01','grass_bermuda_01','fern_02'])
    args=parser.parse_args()
    metadata=json.loads((pipeline.CACHE/'polyhaven-models.json').read_text())
    for slug in args.only:prepare(slug,metadata)
    records=[json.loads(path.read_text()) for path in sorted((ROOT/'assets/foliage').glob('*/sources.json'))]
    (ROOT/'assets/foliage/sources.json').write_text(json.dumps({'atlases':records},indent=2)+'\n')
