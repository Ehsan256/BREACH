"""Convert a local glTF 2.0 plant bundle to validated BMESH001 runtime variants.

Coordinates remain glTF Y-up/metres. Each variant is recentered at its ground base;
original UVs and their top-first atlas convention are preserved. Foliage LODs thin
whole connected sprigs/fronds, retaining stems and silhouette extrema. They never
delete isolated triangles from a leaf. Requires NumPy; no runtime dependency.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
COMPONENTS={5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}
WIDTH={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}

class Gltf:
    def __init__(self,path):
        self.path=path;self.data=json.loads(path.read_text());self.buffers=[]
        if self.data.get('asset',{}).get('version')!='2.0':raise ValueError('Expected glTF 2.0')
        for buffer in self.data.get('buffers',[]):
            uri=Path(buffer['uri'])
            if uri.is_absolute() or '..' in uri.parts or ':' in str(uri):raise ValueError('External buffers must be bundle siblings')
            data=(path.parent/uri).read_bytes()
            if len(data)!=buffer['byteLength']:raise ValueError('glTF buffer size mismatch')
            self.buffers.append(data)
    def accessor(self,index):
        a=self.data['accessors'][index]
        if 'sparse' in a:raise ValueError('Bake sparse glTF accessors before conversion')
        view=self.data['bufferViews'][a['bufferView']];buffer=self.buffers[view['buffer']]
        dtype=np.dtype(COMPONENTS[a['componentType']]);width=WIDTH[a['type']]
        offset=view.get('byteOffset',0)+a.get('byteOffset',0);stride=view.get('byteStride',width*dtype.itemsize)
        end=offset+(a['count']-1)*stride+width*dtype.itemsize
        if a['count']<1 or stride<width*dtype.itemsize or end>view.get('byteOffset',0)+view['byteLength'] or end>len(buffer):raise ValueError('Accessor exceeds its buffer view')
        result=np.ndarray((a['count'],width),dtype=dtype,buffer=buffer,offset=offset,strides=(stride,dtype.itemsize)).copy()
        if a.get('normalized'):
            info=np.iinfo(dtype);result=np.maximum(result.astype('float32')/info.max,-1)
        return result

def normalized(values):return values/np.maximum(np.linalg.norm(values,axis=1,keepdims=True),1e-10)

def node_matrix(node):
    if 'matrix' in node:return np.asarray(node['matrix'],dtype='float64').reshape(4,4).T
    x,y,z,w=node.get('rotation',[0,0,0,1]);norm=np.linalg.norm([x,y,z,w])
    if norm<1e-10:raise ValueError('Invalid node quaternion')
    x,y,z,w=np.asarray([x,y,z,w])/norm
    rotation=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                       [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                       [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
    result=np.eye(4);result[:3,:3]=rotation@np.diag(node.get('scale',[1,1,1]));result[:3,3]=node.get('translation',[0,0,0])
    return result

def tangents(positions,normals,uv,triangles):
    a,b,c=(positions[triangles[:,i]] for i in range(3));ta,tb,tc=(uv[triangles[:,i]] for i in range(3))
    e1=b-a;e2=c-a;d1=tb-ta;d2=tc-ta;det=d1[:,0]*d2[:,1]-d1[:,1]*d2[:,0]
    valid=np.abs(det)>1e-10;inverse=np.zeros_like(det);inverse[valid]=1/det[valid]
    t=(e1*d2[:,1:2]-e2*d1[:,1:2])*inverse[:,None]
    bt=(e2*d1[:,0:1]-e1*d2[:,0:1])*inverse[:,None]
    accum=np.zeros_like(positions);baccum=np.zeros_like(positions)
    for corner in range(3):np.add.at(accum,triangles[:,corner],t);np.add.at(baccum,triangles[:,corner],bt)
    tangent=normalized(accum-normals*np.sum(normals*accum,axis=1,keepdims=True))
    sign=np.where(np.sum(np.cross(normals,tangent)*baccum,axis=1)<0,-1.,1.)
    sign[np.linalg.norm(tangent,axis=1)<.1]=0
    return np.column_stack((tangent,sign))

def thin_sprigs(vertices,triangles,fraction):
    if fraction>=1 or len(triangles)<24:return vertices,triangles
    parent=list(range(len(vertices)))
    def find(index):
        while parent[index]!=index:parent[index]=parent[parent[index]];index=parent[index]
        return index
    for a,b,c in triangles:
        root=find(int(a));parent[find(int(b))]=root;parent[find(int(c))]=root
    roots=np.array([find(int(t[0])) for t in triangles]);groups={}
    for root in np.unique(roots):groups[int(root)]=np.flatnonzero(roots==root)
    if len(groups)<3:return vertices,triangles
    points={root:vertices[np.unique(triangles[index]),:3] for root,index in groups.items()}
    retained={max(groups,key=lambda root:len(groups[root]))}
    directions=[(np.cos(a),.2,np.sin(a)) for a in np.arange(8)*np.pi/4]+[(0,1,0),(0,-1,0)]
    for direction in directions:retained.add(max(points,key=lambda root:np.max(points[root]@direction)))
    for root in groups:
        # Stable component density, independent of Python's salted hash.
        value=(root^0x9e3779b9)&0xffffffff
        value=((value^(value>>16))*0x7feb352d)&0xffffffff
        value=((value^(value>>15))*0x846ca68b)&0xffffffff
        value^=value>>16
        if value/4294967296<fraction:retained.add(root)
    selected=np.sort(np.concatenate([groups[root] for root in retained]))
    tris=triangles[selected];used,inverse=np.unique(tris,return_inverse=True)
    return vertices[used],inverse.reshape(-1,3).astype('uint32')

def part(gltf,primitive,matrix):
    if primitive.get('mode',4)!=4:raise ValueError('Only triangle lists are supported')
    attributes=primitive['attributes'];pos=gltf.accessor(attributes['POSITION']).astype('float64')
    if 'TEXCOORD_0' not in attributes or 'NORMAL' not in attributes:raise ValueError('Normals and UVs are required')
    normals=gltf.accessor(attributes['NORMAL']).astype('float64');uv=gltf.accessor(attributes['TEXCOORD_0']).astype('float64')
    triangles=gltf.accessor(primitive['indices']).reshape(-1,3).astype('uint32')
    if triangles.max()>=len(pos) or len(normals)!=len(pos) or len(uv)!=len(pos):raise ValueError('Invalid primitive indices')
    pos=(np.column_stack((pos,np.ones(len(pos))))@matrix.T)[:,:3]
    normals=normalized(normals@np.linalg.inv(matrix[:3,:3]))
    if np.linalg.det(matrix[:3,:3])<0:triangles=triangles[:,[0,2,1]]
    tangent=tangents(pos,normals,uv,triangles)
    vertices=np.column_stack((pos,normals,uv,tangent,np.zeros((len(pos),2)))).astype('float32')
    if not np.isfinite(vertices).all():raise ValueError('Non-finite imported vertex')
    material=gltf.data.get('materials',[])[primitive.get('material',0)]
    flags=int(material.get('alphaMode','OPAQUE')!='OPAQUE') | (int(material.get('doubleSided',False))<<1)
    return {'name':material.get('name','surface'),'flags':flags,'vertices':vertices,'triangles':triangles}

def write_model(path,parts,origin_override=None,lod_parts=None):
    if lod_parts is not None and (len(lod_parts)!=3 or lod_parts[0] is not parts):
        raise ValueError('Explicit LODs must contain three independent part lists, starting with parts')
    positions=np.concatenate([p['vertices'][:,:3] for p in parts]);low=positions.min(axis=0);high=positions.max(axis=0)
    origin=np.array([(low[0]+high[0])/2,low[1],(low[2]+high[2])/2]) if origin_override is None else np.asarray(origin_override,dtype='float64')
    height=max(float(high[1]-low[1]),.001)
    all_parts=parts if lod_parts is None else [part for level in lod_parts for part in level]
    # Reduced tube facets can extend slightly beyond the near mesh's extrema.
    # Preserve its metric anchor and wind scale, but enclose every authored LOD
    # in the declared bounds used by validation and frustum culling.
    if lod_parts is not None:
        all_positions=np.concatenate([p['vertices'][:,:3] for p in all_parts])
        low=all_positions.min(axis=0);high=all_positions.max(axis=0)
    for p in all_parts:
        p['vertices'][:,:3]-=origin
        weight=np.clip(p['vertices'][:,1]/height,0,1)
        p['vertices'][:,12]=weight**1.5
        p['vertices'][:,13]=weight*.75 if p['flags']&1 else 0
    low-=origin;high-=origin
    payload=bytearray(b'BMESH001'+struct.pack('<II6f',1,3,*low,*high));counts=[]
    for level,(distance,fraction) in enumerate([(0,1.),(18,.60),(40,.25)]):
        selected=parts if lod_parts is None else lod_parts[level]
        payload.extend(struct.pack('<fI',distance,len(selected)));tri_count=0
        for p in selected:
            vertices,triangles=thin_sprigs(p['vertices'],p['triangles'],fraction if lod_parts is None and p['flags']&1 else 1.)
            label=p['name'].encode('utf8')
            if len(label)>63:raise ValueError('Part name exceeds runtime budget')
            payload.extend(label.ljust(64,b'\0'))
            payload.extend(struct.pack('<III',p['flags'],len(vertices),triangles.size))
            payload.extend(vertices.astype('<f4').tobytes());payload.extend(triangles.astype('<u4').tobytes())
            tri_count+=len(triangles)
        counts.append(tri_count)
    path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(payload)
    return {'bounds':[low.tolist(),high.tolist()],'source_origin_m':origin.tolist(),'lod_triangles':counts,
            'lod_distances_m':[0,18,40],'lod_method':'explicit authored branch/card LODs; shared metric frame' if lod_parts is not None else 'whole connected alpha sprig thinning; opaque skeleton, largest components and ten silhouette extrema retained; tiny assets keep topology',
            'vertex_layout':'56-byte position3/normal3/UV2/tangent4/wind2 floats; glTF top-first atlas UV convention',
            'sha256':hashlib.sha256(payload).hexdigest()}

def convert(path,slug,maximum):
    gltf=Gltf(path);source=json.loads((ROOT/'assets/foliage'/slug/'sources.json').read_text());records=[]
    def visit(index,parent,ancestors=()):
        if index in ancestors:raise ValueError('Cyclic node hierarchy')
        node=gltf.data['nodes'][index];matrix=parent@node_matrix(node)
        if 'mesh' in node:
            mesh=gltf.data['meshes'][node['mesh']];parts=[part(gltf,p,matrix) for p in mesh['primitives']]
            # Poly Haven's glTF bundle references RGB JPEGs and can omit alphaMode.
            # Our matching foliage atlas restores the separately supplied Alpha
            # image. Its leaf/sprig meshes must therefore opt into cutout/two-sided
            # rendering even when the source JPEG material was tagged OPAQUE.
            for surface in parts:surface['flags']|=3
            count=sum(len(p['triangles']) for p in parts)
            name=node.get('name',slug+'_'+str(index))
            if count>maximum:print(f'Skipped {name}: {count} triangles exceeds {maximum}',flush=True)
            else:
                if any(c not in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-' for c in name):raise ValueError('Unsafe node name')
                out=ROOT/'assets/models/plants'/(name+'.bmesh');record=write_model(out,parts)
                record.update(name=name,file=out.relative_to(ROOT/'assets').as_posix(),source_url=source['url'],license=source['license'],authors=source['authors'],atlas='foliage/'+slug,source_gltf_sha256=hashlib.sha256(path.read_bytes()).hexdigest())
                out.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n');records.append(record)
                print(f'Converted {name}: {record["lod_triangles"]}',flush=True)
        for child in node.get('children',[]):visit(child,matrix,(*ancestors,index))
    scene=gltf.data['scenes'][gltf.data.get('scene',0)]
    for node in scene['nodes']:visit(node,np.eye(4))
    return records

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--assets',nargs='+',default=['shrub_03','wild_rooibos_bush','grass_medium_01','grass_bermuda_01','fern_02']);parser.add_argument('--max-triangles',type=int,default=15000)
    args=parser.parse_args();records=[]
    for slug in args.assets:records.extend(convert(ROOT/'assets_src/graphics'/slug/'model'/(slug+'.gltf'),slug,args.max_triangles))
    folder=ROOT/'assets/models';folder.mkdir(exist_ok=True)
    manifest=folder/'manifest.json'
    prior=json.loads(manifest.read_text()).get('models',[]) if manifest.exists() else []
    by_name={item['name']:item for item in prior if item['atlas'].split('/')[-1] not in args.assets}
    by_name.update({item['name']:item for item in records})
    manifest.write_text(json.dumps({'format':'BMESH001','version':1,'models':list(by_name.values())},indent=2)+'\n')
    licenses=folder/'LICENSES.txt'
    text=licenses.read_text(encoding='utf-8') if licenses.exists() else ''
    if 'Poly Haven' not in text:
        text+='Imported plant models: Poly Haven / CC0 1.0 Universal.\nhttps://polyhaven.com/license\nPowered by Poly Haven. Artist credits and source URLs: manifest.json.\nAtlas provenance: assets/foliage/*/sources.json and LICENSES.txt.\nConverted/centered with tools/convert-static-model.py. LODs thin whole connected sprigs and preserve silhouette extrema; vertex wind weights are derived from height.\n'
        licenses.write_text(text,encoding='utf-8')
