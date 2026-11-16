"""Prepare Katsukagi's CC0 skin and three original ribbed cactus meshes.

The authored material is not described as a scan. Source files stay in the
ignored cache; runtime atlases and geometry carry pinned hashes and provenance.
"""
from pathlib import Path
import hashlib
import importlib.util
import json
import struct
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
CACHE=ROOT/'assets_src/graphics/cactus_001'
URL='https://3dtextures.me/2024/06/26/cactus-001/'
LICENSE='https://3dtextures.me/about/'
FILES={
 'ambientOcclusion':('1o4Z4fqvOh_K8mtWmAvWH5jRu70tGEFr-','aa3ac28cdadf50ed8493d5a1cab59ee7206a55c9d7ed874e29c2faacdcab6851'),
 'basecolor':('1U6cnEMRkvckcGuIBGH0F8INOGItaeDWL','73a594e2cf2fc60819284e970f42bb02072de50cf77ec8448fbcd6240409f5ab'),
 'height':('1OS63E6lFl4GeSfvd-o6WkkgyPCeRLZlV','4c5f11b6dcf21d13a290a0c9779179851df405c7a1a575ab0b82090a46ef69d9'),
 'normal':('16UPEFyCpSQQVzHOtr1Dl4c_bMtPz-LNY','f7a5b584b19d0895aa7b6b2239ab670a15bf186dc169c4731675c8d7c41cd8b1'),
 'roughness':('1JcZlgP9vW0CLmtK9Ie6UjxWTXx-seQa9','a5397bb66c89d317ab5f2112c91a455643b5d9414ce98f149b7505ad128b6a72'),
}

def module(name,file):
    spec=importlib.util.spec_from_file_location(name,ROOT/'tools'/file)
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result);return result

pbr=module('pbr','prepare-pbr.py')
models=module('models','convert-static-model.py')

def atlas():
    out=ROOT/'assets/foliage/cactus_001';out.mkdir(parents=True,exist_ok=True)
    sources={};images={}
    for role,(ident,expected) in FILES.items():
        url='https://drive.usercontent.google.com/download?id='+ident+'&export=download'
        path=CACHE/('Cactus_001_'+role+'.png');data=pbr.download(url,path)
        if hashlib.sha256(data).hexdigest()!=expected:raise ValueError('Cactus source hash mismatch: '+role)
        sources[role]={'url':url,'sha256':expected};images[role]=Image.open(path).copy()
    color=images['basecolor'].convert('RGB')
    normal=np.asarray(images['normal'].convert('RGB')).copy()
    # Original +Y maps correlate with +image-row height gradients. This atlas
    # preserves top-first rows and authors V downward, so tangent Y must follow.
    normal[...,1]=255-normal[...,1];normal=Image.fromarray(normal)
    orm=Image.merge('RGB',(images['ambientOcclusion'].convert('L'),images['roughness'].convert('L'),Image.new('L',color.size,0)))
    color.save(out/'color.png',optimize=True);normal.save(out/'normal.jpg',quality=96,subsampling=0);orm.save(out/'orm.png',optimize=True)
    images['height'].save(out/'height.png',optimize=True)
    for role,image in [('color',color),('normal',normal),('orm',orm)]:
        pbr.write_dds(image.transpose(Image.Transpose.FLIP_TOP_BOTTOM),out/(role+'.dds'),role)
    record={'asset':'cactus_001','provider':'3DTextures.me','url':URL,'license':'CC0-1.0',
      'license_url':LICENSE,'verified_date':'2026-11-16','authors':{'Katsukagi':'authored seamless cactus PBR material'},
      'source_files':sources,'conversion':'1024 opaque skin; ORM=AO/roughness/zero metal; BC1/BC5/BC1 full mips; top-first rows, V downward; green normal channel flipped for that UV basis; linear-light colour mips; height retained for provenance, not displacement',
      'runtime_sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.suffix in ('.png','.jpg','.dds')}}
    (out/'sources.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8')
    (out/'LICENSES.txt').write_text(f'Cactus 001 by Katsukagi / 3DTextures.me\n{URL}\nCC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\nProvider licence: {LICENSE} (verified 2026-11-16).\nAuthored material, not a photographic scan. See sources.json for conversions and hashes.\n',encoding='utf-8')
    manifest=ROOT/'assets/foliage/sources.json';data=json.loads(manifest.read_text(encoding='utf-8'))
    data['atlases']=[r for r in data['atlases'] if r['asset']!='cactus_001']+[record]
    manifest.write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')

def vertices(points,uv,triangles):
    p=np.asarray(points,dtype=float);t=np.asarray(triangles,dtype='uint32');uv=np.asarray(uv,dtype=float)
    face=np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]])
    normal=np.zeros_like(p)
    for c in range(3):np.add.at(normal,t[:,c],face)
    normal=models.normalized(normal);tangent=models.tangents(p,normal,uv,t)
    return np.column_stack((p,normal,uv,tangent,np.zeros((len(p),2)))).astype('<f4'),t.astype('<u4')

def tube(points,radii,sides,segments,phase):
    points=np.asarray(points,dtype=float);radii=np.asarray(radii,dtype=float)
    arc=np.r_[0,np.cumsum(np.linalg.norm(np.diff(points,axis=0),axis=1))]
    samples=np.unique(np.r_[np.linspace(0,arc[-1],segments+1),arc]);segments=len(samples)-1
    # Chord-length Hermite tangents round the arm elbows instead of joining
    # straight tubes at visibly angular bends. Include profile knots at caps.
    tangent=np.empty_like(points);tangent[0]=(points[1]-points[0])/(arc[1]-arc[0]);tangent[-1]=(points[-1]-points[-2])/(arc[-1]-arc[-2])
    for i in range(1,len(points)-1):tangent[i]=(points[i+1]-points[i-1])/(arc[i+1]-arc[i-1])
    centres=[]
    for distance in samples:
        i=min(np.searchsorted(arc,distance,side='right')-1,len(arc)-2);length=arc[i+1]-arc[i];t=(distance-arc[i])/length
        centres.append((2*t**3-3*t**2+1)*points[i]+(t**3-2*t**2+t)*length*tangent[i]+(-2*t**3+3*t**2)*points[i+1]+(t**3-t**2)*length*tangent[i+1])
    centres=np.asarray(centres);radius=np.interp(samples,arc,radii);p=[];uv=[];tri=[]
    for ring,(c,r) in enumerate(zip(centres[:-1],radius[:-1])):
        axis=centres[min(ring+1,segments)]-centres[max(ring-1,0)];axis/=np.linalg.norm(axis)
        u=np.cross(axis,[0,0,1]);u/=np.linalg.norm(u);v=np.cross(axis,u)
        for side in range(sides+1):
            a=side/sides*2*np.pi;rib=1+.12*np.cos(a*10)+.018*np.sin(a*3+phase)
            p.append(c+r*rib*(np.cos(a)*u+np.sin(a)*v));uv.append((side/sides,.04+.86*(1-samples[ring]/arc[-1])))
    row=sides+1
    for ring in range(segments-1):
        for side in range(sides):
            a=ring*row+side;b=a+1;c=b+row;d=a+row;tri.extend([(a,b,c),(a,c,d)])
    bottom=len(p);p.append(centres[0]);uv.append((.5,.9))
    top=len(p);p.append(centres[-1]);uv.append((.5,.04))
    for side in range(sides):
        tri.extend([(bottom,side+1,side),(top,(segments-1)*row+side,(segments-1)*row+side+1)])
    return vertices(p,uv,tri)

def merge(parts):
    p=[];t=[];offset=0
    for v,i in parts:p.append(v);t.append(i+offset);offset+=len(v)
    return np.concatenate(p),np.concatenate(t)

def spines(variant):
    p=[];uv=[];tri=[]
    for row,y in enumerate(np.linspace(.18,2.13,18)):
        for rib in range(10):
            a=rib/10*2*np.pi;direction=np.array([np.cos(a),0,-np.sin(a)])
            profile_y=[0,1,2.12,2.27,2.4]
            centre_x=np.interp(y,profile_y,[0,.02*np.sin(variant+1),.025*np.sin(variant+2),0,0])
            radius=np.interp(y,profile_y,[.185,.195,.18,.13,0])*(1+.12+.018*np.sin(a*3+variant))-.007
            origin=direction*radius + [centre_x,y,0]
            for offset in ([0.] if row%2 else [-.32,.32]):
                n=direction+np.array([0,offset,0]);n/=np.linalg.norm(n)
                u=np.cross(n,[0,1,0]);u/=np.linalg.norm(u);v=np.cross(n,u)
                base=len(p)
                for corner in range(3):
                    angle=corner*2*np.pi/3;p.append(origin+.0028*(np.cos(angle)*u+np.sin(angle)*v));uv.append((8.5/1024,24.5/1024))
                p.append(origin+n*(.025+.008*np.sin(row+rib)));uv.append((8.5/1024,24.5/1024))
                for corner in range(3):tri.append((base+corner,base+(corner+1)%3,base+3))
    return vertices(p,uv,tri)

def geometry(variant,lod):
    sides,segments=[(40,22),(20,13),(10,8)][lod]
    body=tube([[0,0,0],[.02*np.sin(variant+1),1,0],[.025*np.sin(variant+2),2.12,0],[0,2.23,0],[0,2.32,0],[0,2.38,0],[0,2.4,0]],
              [.185,.195,.18,.165,.12,.06,0],sides,segments,variant)
    parts=[body]
    for arm,sign in enumerate([-1,1]):
        start=.88+arm*.38+variant*.04;top=min(2.1,start+.78+.10*np.sin(variant+arm))
        points=[[sign*.12,start,0],[sign*.33,start+.01,0],[sign*.58,start+.18,.025*variant],
                [sign*(.65+.03*variant),top-.11,.025*variant],[sign*(.65+.03*variant),top-.04,.025*variant],
                [sign*(.65+.03*variant),top,.025*variant]]
        parts.append(tube(points,[.105,.11,.10,.10,.065,0],sides,max(5,segments-6),variant+arm))
    result=[('cactus_skin',merge(parts))]
    if lod==0:result.append(('cactus_spines',spines(variant)))
    return result

def meshes():
    folder=ROOT/'assets/models/plants';records=[]
    for variant in range(3):
        lods=[geometry(variant,lod) for lod in range(3)]
        points=np.concatenate([v[:,:3] for parts in lods for _,(v,_) in parts]);low=points.min(axis=0);high=points.max(axis=0)
        payload=bytearray(b'BMESH001'+struct.pack('<II6f',1,3,*low,*high));counts=[]
        for distance,parts in zip([0.,18.,40.],lods):
            payload.extend(struct.pack('<fI',distance,len(parts)));count=0
            for name,(v,i) in parts:
                assert np.isfinite(v).all() and np.all(np.linalg.norm(v[:,3:6],axis=1)>.9)
                payload.extend(name.encode().ljust(64,b'\0'));payload.extend(struct.pack('<III',0,len(v),i.size));payload.extend(v.tobytes());payload.extend(i.tobytes());count+=len(i)
            counts.append(count)
        name=f'column_cactus_{variant+1:02d}';path=folder/(name+'.bmesh');path.write_bytes(payload)
        record={'name':name,'file':path.relative_to(ROOT/'assets').as_posix(),'source_url':'project:tools/prepare-cacti.py',
          'license':'Project original geometry','authors':{'BREACH':'Ribbed stems, curved arms, taper caps, near-range spines and three LODs'},
          'atlas':'foliage/cactus_001','bounds':[low.tolist(),high.tolist()],'source_origin_m':[0,0,0],
          'lod_triangles':counts,'lod_distances_m':[0,18,40],'lod_method':'shared analytic stem/arm profiles, thinner ring/perimeter sampling; spines only LOD0',
          'vertex_layout':'BMESH001 56-byte floats; zero wind; opaque one-sided skin and spines; UV V downward',
          'sha256':hashlib.sha256(payload).hexdigest()}
        path.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8');records.append(record)
        print(name,counts,flush=True)
    manifest=ROOT/'assets/models/manifest.json';data=json.loads(manifest.read_text(encoding='utf-8'))
    names={r['name'] for r in records};data['models']=[r for r in data['models'] if r['name'] not in names]+records
    manifest.write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')
    (folder/'CACTUS-LICENSES.txt').write_text('Three original BREACH cactus meshes by tools/prepare-cacti.py.\nNo imported mesh data. Material: Cactus 001 by Katsukagi / 3DTextures.me (CC0).\nhttps://3dtextures.me/2024/06/26/cactus-001/\nhttps://3dtextures.me/about/\nRuntime material provenance: assets/foliage/cactus_001/sources.json.\n',encoding='utf-8')

if __name__=='__main__':atlas();meshes()
