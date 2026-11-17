"""Author original broadleaf trees; source UVs only clip licensed leaf-map padding."""
from pathlib import Path
import argparse
import hashlib
import importlib.util
import json
import math
import numpy as np
from PIL import Image, ImageChops, ImageDraw

ROOT=Path(__file__).resolve().parents[1]
CACHE=ROOT/'assets_src/graphics/temperate/tree_small_02'


def module(name,file):
    spec=importlib.util.spec_from_file_location(name,ROOT/'tools'/file)
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result)
    return result


trees=module('broadleaf_tree_helpers','gen-temperate-trees.py')
models,pbr,foliage=trees.models,trees.pbr,trees.foliage
unit=trees.unit


def prepare_atlas():
    target=ROOT/'assets/foliage/broadleaf_leaves';target.mkdir(parents=True,exist_ok=True)
    cached=CACHE/'sources.json'
    if cached.exists():
        source=json.loads(cached.read_text())
    else:
        shipped=json.loads((target/'sources.json').read_text())
        source=dict(source_url=shipped['url'],license=shipped['license'],license_url=shipped['license_url'],
                    verified_date=shipped['verified_date'],authors=shipped['authors'],files=list(shipped['source_files'].values()))
    entries={entry['channel']:entry for entry in source['files']}
    if 'leaf_uv_gltf' not in entries:
        metadata=json.loads((CACHE/'files.json').read_text())
        gltf=metadata['gltf']['1k']['gltf']
        for channel,entry in [('leaf_uv_gltf',gltf),('leaf_uv_buffer',gltf['include']['tree_small_02.bin'])]:
            entries[channel]=dict(channel=channel,file=Path(entry['url']).name,url=entry['url'],md5=entry['md5'])
    for entry in entries.values():
        data=pbr.download(entry['url'],CACHE/entry['file'],entry['md5'])
        actual=hashlib.sha256(data).hexdigest()
        if entry.get('sha256') and entry['sha256']!=actual:raise ValueError('Pinned leaf source differs: '+entry['file'])
        entry['sha256']=actual
    source['files']=list(entries.values());cached.write_text(json.dumps(source,indent=2)+'\n')

    # Reuse only two-dimensional UV coverage, never source positions or normals.
    gltf=models.Gltf(CACHE/entries['leaf_uv_gltf']['file'])
    leaves=[i for i,material in enumerate(gltf.data['materials']) if material['name']=='tree_small_02_leaves']
    mask=Image.new('L',(1024,1024));draw=ImageDraw.Draw(mask)
    for mesh in gltf.data['meshes']:
        for part in mesh['primitives']:
            if part.get('material') not in leaves:continue
            uv=gltf.accessor(part['attributes']['TEXCOORD_0'])
            indices=gltf.accessor(part['indices']).reshape(-1,3)
            triangles=np.unique(np.rint(uv[indices]*1024).astype('int32').reshape(-1,6),axis=0).reshape(-1,3,2)
            for triangle in triangles:draw.polygon([tuple(point) for point in triangle],fill=255)
    alpha=Image.open(CACHE/entries['leaves_diff']['file']).convert('RGBA').getchannel('A')
    coverage=np.asarray(ImageChops.multiply(alpha,mask))
    selected=np.zeros(coverage.shape,dtype=bool);stack=[(718,620)]
    while stack:
        x,y=stack.pop()
        if x<540 or x>=885 or y<20 or y>=650 or selected[y,x] or coverage[y,x]<128:continue
        selected[y,x]=True;stack.extend(((x-1,y),(x+1,y),(x,y-1),(x,y+1)))
    ys,xs=np.where(selected)
    if not 15000<len(xs)<120000:raise ValueError('Unexpected connected broadleaf sprig')
    crop=(int(xs.min())-4,int(ys.min())-4,int(xs.max())+5,int(ys.max())+5)
    # Keep the real stem base at the geometry attachment point.
    base_x=float(np.median(xs[ys>ys.max()-3]));anchor=(base_x-crop[0])/(crop[2]-crop[0])
    color=Image.open(CACHE/entries['leaves_diff']['file']).convert('RGBA')
    color.putalpha(Image.fromarray(np.where(selected,coverage,0).astype('uint8')))
    color=color.crop(crop).resize((256,512),Image.Resampling.LANCZOS)
    normal=Image.open(CACHE/entries['leaves_nor_gl']['file']).convert('RGB').crop(crop).resize((256,512),Image.Resampling.LANCZOS)
    orm=Image.open(CACHE/entries['leaves_arm']['file']).convert('RGB').crop(crop).resize((256,512),Image.Resampling.LANCZOS)
    color.save(target/'color.png',optimize=True);normal.save(target/'normal.jpg',quality=96,subsampling=0);orm.save(target/'orm.png',optimize=True)
    foliage.leaf_dds(color,target/'color.dds')
    pbr.write_dds(normal.transpose(Image.Transpose.FLIP_TOP_BOTTOM),target/'normal.dds','normal')
    pbr.write_dds(orm.transpose(Image.Transpose.FLIP_TOP_BOTTOM),target/'orm.dds','orm')
    record=dict(asset='broadleaf_leaves',provider='Poly Haven',url=source['source_url'],license=source['license'],license_url=source['license_url'],
                verified_date=source['verified_date'],authors=source['authors'],source_files=entries,stem_anchor_u=anchor,
                conversion=f'Original source UV coverage clips unused atlas padding; connected right leaf sprig crop {crop}; 256x512 top-first UVs, coverage-preserving BC3, +Y BC5 normal, BC1 ORM. Source 3D positions/normals are not imported.',
                runtime_sha256={file.name:hashlib.sha256(file.read_bytes()).hexdigest() for file in sorted(target.iterdir()) if file.suffix in ('.dds','.png','.jpg')})
    (target/'sources.json').write_text(json.dumps(record,indent=2)+'\n')
    (target/'LICENSES.txt').write_text('Tree Small 02 leaf maps and source UV coverage: Rico Cilliers / Poly Haven\nhttps://polyhaven.com/a/tree_small_02\nCC0 1.0 Universal: https://polyhaven.com/license\nPinned source hashes and conversion: sources.json\nAll runtime trunk, branch and leaf-card geometry is original BREACH. No source 3D positions or normals imported.\n')
    path=ROOT/'assets/foliage/sources.json';data=json.loads(path.read_text());records={r['asset']:r for r in data['atlases']};records[record['asset']]=record
    path.write_text(json.dumps(dict(atlases=list(records.values())),indent=2)+'\n')
    print('Prepared broadleaf sprig:',len(xs),'opaque source pixels; stem anchor',round(anchor,4))
    return anchor


class Leaves(trees.Geometry):
    def __init__(self,lod,anchor):
        super().__init__(lod);self.anchor=anchor

    def sprig(self,base,direction,length,roll,crown):
        direction=unit(direction);side=unit(np.cross(direction,[0,1,0]))
        if np.linalg.norm(side)<.1:side=np.array([1.,0.,0.])
        face=unit(np.cross(side,direction));side=side*math.cos(roll)+face*math.sin(roll)
        start=len(self.vertices);width=length*.5;segments=2 if self.lod==0 else 1
        for row in range(segments+1):
            t=row/segments;center=base+direction*length*t+[0,.07*math.sin(t*math.pi)*length,0]
            for u in [0,1]:
                point=center+side*width*(u-self.anchor)
                normal=unit(unit(np.cross(side,direction))*.35+unit(point-crown)*.5+[0,.3,0])
                self.vertices.append([*point,*normal,u,1-t])
        for row in range(segments):
            a=start+row*2;self.triangles.extend([[a,a+2,a+1],[a+1,a+2,a+3]])


def broadleaf(variant,lod,anchor):
    rng=np.random.default_rng(81371+variant*2909)
    height=6.6 if variant==0 else 8.2
    bark,leaves=trees.Geometry(lod),Leaves(lod,anchor)
    def center(t):return np.array([.22*math.sin(t*3.1)*t,height*t,.15*t*t])
    ts=np.linspace(0,.78,[16,11,8][lod])
    bark.tube([center(t) for t in ts],[.22*(1-t)**.8+.015+.13*math.exp(-t*35) for t in ts],[10,8,6][lod])
    crown=center(.67);count=11 if variant==0 else 14
    for branch in range(count):
        upper=branch%4==0
        t=rng.uniform(.43,.57) if upper else rng.uniform(.24,.46)
        yaw=branch*2.39996+rng.uniform(-.45,.45);direction=np.array([math.cos(yaw),0.,math.sin(yaw)])
        start=center(t)
        reach=rng.uniform(1.9,2.8) if upper else rng.uniform(2.5,3.6)
        if variant:reach*=.86
        end_height=height*(rng.uniform(.72,.83) if upper else rng.uniform(.56,.73))
        rise=end_height-start[1]
        bend=rng.uniform(-.22,.22);sideways=np.array([-direction[2],0.,direction[0]])
        def point(u):return start+direction*reach*u+sideways*bend*u*u+[0,rise*math.sin(u*math.pi*.5)+.12*math.sin(u*math.pi),0]
        us=np.linspace(0,1,[7,5,4][lod]);radius=.105*(1-t)+.018
        bark.tube([point(u) for u in us],[radius*(1-u)**1.1+.006 for u in us],[7,5,4][lod])
        for node in range(5):
            along=.20+node*.16
            for sign in [-1,1]:
                side=np.array([-direction[2],0.,direction[0]])*sign
                fork=unit(direction*.3+side*.75+[0,.42,0]);root=point(along);length=rng.uniform(.55,.90)
                end=root+fork*length
                if lod<2 or node%2==0:bark.tube([root,(root+end)*.5+[0,.06,0],end],[.025,.014,.003],[5,4,3][lod])
                for fan in range(4):
                    roll=rng.uniform(-1.1,1.1);size=rng.uniform(.75,1.05)
                    fan_dir=unit(fork+direction*(fan-1.5)*.32+[0,.12*abs(fan-1.5),0])
                    base=root+fork*length*(.25+fan*.22)
                    leaves.sprig(base,fan_dir,size,roll,crown)
                    if lod<2 or fan in (0,3):leaves.sprig(base,fan_dir,size,roll+math.pi*.5,crown)
    for i in range(8):
        yaw=i*math.tau/8;direction=unit([math.cos(yaw)*.45,1.,math.sin(yaw)*.45])
        leaves.sprig(center(.73),direction,1.05,yaw,crown)
    for i in range(6):
        yaw=i*math.tau/6;direction=np.array([math.cos(yaw),0.,math.sin(yaw)])
        bark.tube([direction*.01+[0,.22,0],direction*.4+[0,.07,0],direction*.67+[0,.003,0]],[.14,.07,.005],[6,5,4][lod])
    return [bark.part('bark',0),leaves.part('broadleaf_leaves',3)]


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--geometry-only',action='store_true');args=parser.parse_args()
    atlas=ROOT/'assets/foliage/broadleaf_leaves/sources.json'
    anchor=json.loads(atlas.read_text())['stem_anchor_u'] if args.geometry_only else prepare_atlas()
    manifest=ROOT/'assets/models/manifest.json';data=json.loads(manifest.read_text());entries={r['name']:r for r in data['models']}
    for variant in range(2):
        name='broadleaf_tree_'+str(variant+1);path=ROOT/'assets/models/plants'/(name+'.bmesh');levels=[broadleaf(variant,lod,anchor) for lod in range(3)]
        record=models.write_model(path,levels[0],origin_override=[0,0,0],lod_parts=levels)
        record.update(name=name,file=path.relative_to(ROOT/'assets').as_posix(),source_url='Project original geometry: tools/gen-broadleaf-trees.py',license='Project original geometry; CC0-1.0 scanned maps',source_license='CC0-1.0',
                      authors={'BREACH':'Original trunks, roots, connected branches and curved leaf cards; authored metric LODs'},atlas='foliage/broadleaf_leaves',bark='pbr/bark',
                      conversion='Original metric Y-up broadleaf tree; photographed leaf sprig and its UV coverage only; no source 3D positions/normals imported; no collider changes')
        path.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n');entries[name]=record;print(name,record['lod_triangles'])
    data['models']=list(entries.values());manifest.write_text(json.dumps(data,indent=2)+'\n')
    path=ROOT/'assets/models/LICENSES.txt';text=path.read_text();note='\nBroadleaf tree variants: original BREACH geometry (tools/gen-broadleaf-trees.py); Rico Cilliers / Poly Haven CC0 leaf maps and UV coverage in foliage/broadleaf_leaves; separately attributed CC0 bark in pbr/bark. No source 3D positions or normals imported.\n'
    if note.strip() not in text:path.write_text(text+note)


if __name__=='__main__':main()
