"""Build two palm variants from original bark geometry and licensed CC0 fronds.

Reuses the repository OBJ parser. Yughues/Nobiax's fronds keep their atlas UVs;
the tapered/root-flared trunk uses the separately attributed palm bark scan.
"""
from pathlib import Path, PurePosixPath
import hashlib
import importlib.util
import json
import subprocess
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]

def module(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result);return result

pbr=module('pbr',ROOT/'tools/prepare-pbr.py')
foliage=module('foliage',ROOT/'tools/prepare-foliage.py')
models=module('models',ROOT/'tools/convert-static-model.py')
operators=module('operators',ROOT/'tools/operator_assets/export_heads.py')
URL='https://opengameart.org/content/free-palm-treez-v3'
ARCHIVE='https://opengameart.org/sites/default/files/PACK%20V3_0.7z'
EXPECTED='3d50fc508d289fbe56254235955cf5c38c35ddba7064a3c7931a9852b3f8e98f'

def atlas(source,archive):
    out=ROOT/'assets/foliage/palm_v3';out.mkdir(parents=True,exist_ok=True)
    color=Image.open(source/'diffuse.tga').convert('RGBA').resize((1024,1024),Image.Resampling.LANCZOS)
    normal=np.asarray(Image.open(source/'normal.tga').convert('RGB').resize((1024,1024),Image.Resampling.LANCZOS)).copy()
    # OBJ V is flipped into the glTF atlas convention; its tangent Y must follow.
    normal[...,1]=255-normal[...,1];normal=Image.fromarray(normal)
    specular=np.asarray(Image.open(source/'specular.tga').convert('L').resize((1024,1024),Image.Resampling.LANCZOS)).astype('float32')/255
    rough=np.clip(1-specular*.45,.55,.98)
    orm=Image.fromarray(np.stack((np.full_like(rough,255),rough*255,np.zeros_like(rough)),axis=2).astype('uint8'))
    color.save(out/'color.png',optimize=True);normal.save(out/'normal.jpg',quality=96,subsampling=0);orm.save(out/'orm.png',optimize=True)
    foliage.leaf_dds(color,out/'color.dds')
    pbr.write_dds(normal.transpose(Image.Transpose.FLIP_TOP_BOTTOM),out/'normal.dds','normal')
    pbr.write_dds(orm.transpose(Image.Transpose.FLIP_TOP_BOTTOM),out/'orm.dds','orm')
    record={'asset':'palm_v3','provider':'OpenGameArt','url':URL,'license':'CC0-1.0',
            'license_url':'https://creativecommons.org/publicdomain/zero/1.0/','verified_date':'2026-11-16',
            'authors':{'Yughues / Nobiax':'Original palm frond meshes and atlas'},
            'source_files':{'archive':{'url':ARCHIVE,'sha256':hashlib.sha256(archive.read_bytes()).hexdigest()},
                            **{p.name:{'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in source.glob('*.tga')}},
            'conversion':'1K RGBA BC3 atlas with coverage-preserving mips; BC5 normals, green flipped with OBJ V conversion; BC1 ORM; AO absent uses 1, metallic 0; roughness conservatively derived from legacy specular (not a measured roughness scan); top-first rows match imported UVs',
            'runtime_sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.suffix in ('.dds','.png','.jpg')}}
    (out/'sources.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8')
    (out/'LICENSES.txt').write_text('Palm treeZ v3 by Yughues / Nobiax\n'+URL+'\nCC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\nVerified from the author page and bundled readme.txt.\nOriginal licence: SOURCE_LICENSE.txt. Conversion details and hashes: sources.json.\n',encoding='utf-8')
    (out/'SOURCE_LICENSE.txt').write_bytes((source/'readme.txt').read_bytes())
    manifest=ROOT/'assets/foliage/sources.json'
    records={item['asset']:item for item in json.loads(manifest.read_text())['atlases']};records['palm_v3']=record
    manifest.write_text(json.dumps({'atlases':list(records.values())},indent=2)+'\n',encoding='utf-8')

def fronds(path):
    obj=operators.load_obj(path,with_attributes=True);vertices=[];triangles=[];index={}
    for group,corners in obj['faces']:
        ids=[]
        for corner in corners:
            if corner not in index:
                p,t,n=corner;position=np.asarray(obj['positions'][p])*.01;normal=np.asarray(obj['normals'][n]);uv=obj['uv'][t]
                index[corner]=len(vertices);vertices.append([*position,*normal,uv[0],1-uv[1]])
            ids.append(index[corner])
        for i in range(1,len(ids)-1):triangles.append([ids[0],ids[i],ids[i+1]])
    vertices=np.asarray(vertices,dtype='float64');triangles=np.asarray(triangles,dtype='uint32')
    positions=vertices[:,:3];height=positions[:,1].max()
    # Source trunk is one tall connected component; leaf sprigs live near the crown.
    parent=list(range(len(vertices)))
    def find(i):
        while parent[i]!=i:parent[i]=parent[parent[i]];i=parent[i]
        return i
    for a,b,c in triangles:
        root=find(int(a));parent[find(int(b))]=root;parent[find(int(c))]=root
    roots=np.array([find(int(t[0])) for t in triangles]);keep=[];stem_top=0
    for root in np.unique(roots):
        selected=np.flatnonzero(roots==root);used=np.unique(triangles[selected]);y=positions[used,1]
        if y.min()<height*.1 and y.max()>height*.6:stem_top=max(stem_top,float(y.max()));continue
        if y.mean()>height*.55:keep.extend(selected)
    if not keep or stem_top<=0:raise ValueError('Could not separate source palm fronds from the trunk')
    tri=triangles[np.sort(keep)];used,inverse=np.unique(tri,return_inverse=True);vertices=vertices[used];tri=inverse.reshape(-1,3).astype('uint32')
    vertices[:,:3]*=8/stem_top
    vertices[:,3:6]=models.normalized(vertices[:,3:6])
    tangent=models.tangents(vertices[:,:3],vertices[:,3:6],vertices[:,6:8],tri)
    return np.column_stack((vertices,tangent,np.zeros((len(vertices),2)))).astype('float32'),tri

def trunk():
    vertices=[];triangles=[];rings,sides=24,16
    for ring in range(rings+1):
        t=ring/rings;y=t*8;radius=(.24*(1-t)+.12*t)*(1+.32*np.exp(-t*35))
        for side in range(sides+1):
            a=side/sides*2*np.pi;normal=np.array([np.cos(a),.015,np.sin(a)]);normal/=np.linalg.norm(normal)
            vertices.append([radius*np.cos(a),y,radius*np.sin(a),*normal,side/sides*(2*np.pi*.24/1.3),y/1.3])
    for ring in range(rings):
        for side in range(sides):
            a=ring*(sides+1)+side;b=a+1;c=a+sides+2;d=a+sides+1
            triangles.extend([[a,c,b],[a,d,c]])
    vertices=np.asarray(vertices,dtype='float32');triangles=np.asarray(triangles,dtype='uint32')
    tangent=models.tangents(vertices[:,:3],vertices[:,3:6],vertices[:,6:8],triangles)
    return np.column_stack((vertices,tangent,np.zeros((len(vertices),2)))).astype('float32'),triangles

def main():
    root=ROOT/'assets_src/graphics/palms';root.mkdir(parents=True,exist_ok=True)
    archive=root/'palm-v3.7z';pbr.download(ARCHIVE,archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest()!=EXPECTED:raise ValueError('Palm archive differs from the verified source')
    source=root/'source-v3';source.mkdir(exist_ok=True)
    names=subprocess.check_output(['tar','-tf',str(archive)],text=True).splitlines()
    for name in names:
        path=PurePosixPath(name.replace('\\','/'))
        if path.is_absolute() or '..' in path.parts or ':' in name:raise ValueError('Archive path escapes source folder')
    if any(not row.startswith('-') for row in subprocess.check_output(['tar','-tvf',str(archive)],text=True).splitlines()):raise ValueError('Only regular archive files are supported')
    subprocess.run(['tar','-xf',str(archive),'-C',str(source)],check=True)
    atlas(source,archive)
    leaves,indices=fronds(source/'palm_straight.obj');bark,bark_indices=trunk();records=[]
    for variant in range(2):
        crown=leaves.copy()
        if variant:
            # A lower, wider crown makes the second silhouette distinct.
            crown[:,0]*=1.12;crown[:,2]*=1.12;crown[:,1]=8+(crown[:,1]-8)*.78
            crown[:,3:6]=models.normalized(crown[:,3:6]/np.array([1.12,.78,1.12]))
            crown[:,8:12]=models.tangents(crown[:,:3],crown[:,3:6],crown[:,6:8],indices)
        name='desert_palm_'+str(variant+1);target=ROOT/'assets/models/plants'/(name+'.bmesh')
        parts=[{'name':'palm_bark','flags':0,'vertices':bark.copy(),'triangles':bark_indices},
               {'name':'palm_fronds','flags':3,'vertices':crown,'triangles':indices}]
        record=models.write_model(target,parts,origin_override=[0,0,0])
        record.update(name=name,file=target.relative_to(ROOT/'assets').as_posix(),source_url=URL,license='Project original geometry with CC0-1.0 fronds',source_license='CC0-1.0',authors={'Yughues / Nobiax':'Frond meshes/atlas','BREACH':'Original tapered trunk, crown variant, LODs and wind weights'},atlas='foliage/palm_v3',bark='pbr/palm_bark',nominal_trunk_height_m=8,conversion='Source fronds separated from legacy trunk; centimetres to metres; original tapered bark trunk; roots remain at origin; runtime lean deforms the centreline to the existing palm placement')
        target.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8');records.append(record)
        print('Prepared '+name+': '+str(record['lod_triangles']),flush=True)
    manifest=ROOT/'assets/models/manifest.json';data=json.loads(manifest.read_text());by_name={item['name']:item for item in data['models']};by_name.update({item['name']:item for item in records});data['models']=list(by_name.values());manifest.write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')
    (ROOT/'assets/models/plants/LICENSES.txt').write_text('Plant models and derived variants: see ../manifest.json and ../LICENSES.txt.\nPalm fronds: Yughues / Nobiax, CC0 1.0 Universal, '+URL+'\nPalm bark: Poly Haven palm_tree_bark, CC0; assets/pbr/palm_bark/sources.json.\nOriginal bark trunk and crown adjustments: BREACH project code (tools/gen_tree.py).\n',encoding='utf-8')
    license_path=ROOT/'assets/models/LICENSES.txt';text=license_path.read_text(encoding='utf-8')
    if 'Yughues / Nobiax' not in text:license_path.write_text(text+'\nPalm fronds: Yughues / Nobiax, CC0 1.0 Universal, '+URL+'\nOriginal tapered trunk/crown adjustments: BREACH project geometry; see tools/gen_tree.py and plants/LICENSES.txt.\n',encoding='utf-8')

if __name__=='__main__':main()
