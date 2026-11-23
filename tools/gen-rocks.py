"""Bake eight original fractured rocks and a walkable eroded plateau with LODs.

Only geometry is generated here. Surface scans live in assets/pbr/rock and
sandstone; their independent CC0 provenance is retained. No source game assets.
"""
from __future__ import annotations
import hashlib
import json
from pathlib import Path
import struct
import numpy as np

ROOT=Path(__file__).resolve().parents[1]


def icosphere(subdivisions):
    golden=(1+np.sqrt(5))/2
    points=np.array([(-1,golden,0),(1,golden,0),(-1,-golden,0),(1,-golden,0),
        (0,-1,golden),(0,1,golden),(0,-1,-golden),(0,1,-golden),
        (golden,0,-1),(golden,0,1),(-golden,0,-1),(-golden,0,1)],dtype='float64')
    points/=np.linalg.norm(points,axis=1,keepdims=True)
    triangles=np.array([(0,11,5),(0,5,1),(0,1,7),(0,7,10),(0,10,11),
        (1,5,9),(5,11,4),(11,10,2),(10,7,6),(7,1,8),
        (3,9,4),(3,4,2),(3,2,6),(3,6,8),(3,8,9),
        (4,9,5),(2,4,11),(6,2,10),(8,6,7),(9,8,1)],dtype='uint32')
    for _ in range(subdivisions):
        result=points.tolist();edges={};faces=[]
        def midpoint(a,b):
            key=tuple(sorted((int(a),int(b))))
            if key not in edges:
                p=(points[a]+points[b])/2;p/=np.linalg.norm(p)
                edges[key]=len(result);result.append(p.tolist())
            return edges[key]
        for a,b,c in triangles:
            ab,bc,ca=midpoint(a,b),midpoint(b,c),midpoint(c,a)
            faces.extend([(a,ab,ca),(b,bc,ab),(c,ca,bc),(ab,bc,ca)])
        points=np.asarray(result);triangles=np.asarray(faces,dtype='uint32')
    return points,triangles


def shape(points,variant):
    rng=np.random.default_rng(0xB0C000+variant)
    planes=rng.normal(size=(11,3));planes/=np.linalg.norm(planes,axis=1,keepdims=True)
    distances=rng.uniform(.60,.97,size=len(planes))
    projected=points@planes.T
    radius=np.minimum(1.,np.min(np.where(projected>1e-6,distances/np.maximum(projected,1e-6),1e5),axis=1))
    p=points*radius[:,None]
    phase=variant*.73
    erosion=.045*np.sin(p[:,0]*7.1+phase)*np.sin(p[:,2]*5.8-phase)
    erosion+=.025*np.sin(p[:,1]*17+p[:,0]*2.7+phase)
    p*=1+erosion[:,None]
    p[:,0]+=.14*p[:,1]*np.sin(phase+.9)
    p[:,2]+=.11*p[:,1]*np.cos(phase)
    return p


def geometry(subdivision,variant,transform):
    points,triangles=icosphere(subdivision);positions=shape(points,variant)
    positions=(positions-transform[0])*transform[1]
    # Area-weighted mesh normals follow the baked fractures and erosion.
    face=np.cross(positions[triangles[:,1]]-positions[triangles[:,0]],positions[triangles[:,2]]-positions[triangles[:,0]])
    normals=np.zeros_like(positions)
    for corner in range(3):np.add.at(normals,triangles[:,corner],face)
    normals/=np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),1e-10)
    # Triplanar materials use world coordinates; these finite mesh UVs are a fallback.
    uv=positions[:,[0,2]]*.5+.5
    tangent=np.cross(np.tile([0.,0.,1.],(len(points),1)),normals)
    degenerate=np.linalg.norm(tangent,axis=1)<.01
    tangent[degenerate]=np.cross([0.,1.,0.],normals[degenerate])
    tangent/=np.maximum(np.linalg.norm(tangent,axis=1,keepdims=True),1e-10)
    vertices=np.column_stack((positions,normals,uv,tangent,np.ones(len(points)),np.zeros((len(points),2))))
    return vertices.astype('<f4'),triangles.astype('<u4')


def main():
    folder=ROOT/'assets/models/rocks';folder.mkdir(parents=True,exist_ok=True)
    records=[]
    for variant in range(8):
        points,_=icosphere(3);high_res=shape(points,variant)
        low,high=high_res.min(axis=0),high_res.max(axis=0)
        transform=((low+high)/2,np.array([2.,2.,2.])/(high-low))
        lods=[geometry(level,variant,transform) for level in (3,2,1)]
        # Root at the geometric centre; runtime buries its lower portion.
        positions=np.concatenate([v[:,:3] for v,_ in lods]);low=positions.min(axis=0);high=positions.max(axis=0)
        data=bytearray(b'BMESH001'+struct.pack('<II6f',1,3,*low,*high))
        for distance,(vertices,indices) in zip((0.,18.,40.),lods):
            data.extend(struct.pack('<fI',distance,1));data.extend(b'rock_surface'.ljust(64,b'\0'))
            data.extend(struct.pack('<III',0,len(vertices),indices.size));data.extend(vertices.tobytes());data.extend(indices.tobytes())
        name=f'fractured_rock_{variant+1:02d}';path=folder/(name+'.bmesh');path.write_bytes(data)
        record={'name':name,'file':path.relative_to(ROOT/'assets').as_posix(),'source_url':'project:tools/gen-rocks.py',
            'license':'Project original geometry','authors':{'BREACH':'Fractured icosphere geometry, erosion, normals and LODs'},
            'atlas':'pbr/rock','bounds':[low.tolist(),high.tolist()],'source_origin_m':[0,0,0],
            'lod_triangles':[len(i) for _,i in lods],'lod_distances_m':[0,18,40],
            'lod_method':'independently sampled shared analytic fracture/erosion shape at three icosphere subdivisions',
            'vertex_layout':'BMESH001 56-byte floats; wind weights zero; world triplanar UV intended',
            'sha256':hashlib.sha256(data).hexdigest()}
        path.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8');records.append(record)
        print(name+': '+str(record['lod_triangles']),flush=True)
    records.append(write_plateau(folder))
    manifest=ROOT/'assets/models/manifest.json';data=json.loads(manifest.read_text(encoding='utf-8'))
    by_name={item['name']:item for item in data['models']};by_name.update({item['name']:item for item in records})
    data['models']=list(by_name.values());manifest.write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')
    (folder/'LICENSES.txt').write_text('Original BREACH project geometry generated by tools/gen-rocks.py.\nEight fractured/eroded icospheres and one flat-topped eroded plateau with geometry LODs.\nNo imported mesh or texture data.\nSurface scans are independently attributed in assets/pbr/rock and sandstone.\n',encoding='utf-8')


def plateau_geometry(perimeter,rings):
    """Flat walkable cap and eroded side rings, normalized to a 2x1x2 box."""
    theta=np.arange(perimeter)*2*np.pi/perimeter
    outline=np.column_stack((np.sign(np.cos(theta))*np.abs(np.cos(theta))**.42,
                             np.sign(np.sin(theta))*np.abs(np.sin(theta))**.42))
    # Break the rim into broad weathered shoulders. Keep cardinal extrema so the
    # existing east-side ramp still meets the walkable cap and bounds stay fixed.
    rim_cut=np.sin(theta*2)**2*(.035+.035*(.5+.5*np.sin(theta*5+.7)))
    outline*=1-rim_cut[:,None]
    positions=[];faces=[]
    for y in np.linspace(0,1,rings):
        # Shared analytic bands survive the three independently sampled LODs.
        # Recesses between strata and angular gullies replace smooth box sides.
        strata=.035*(.5+.5*np.sin(y*22+np.sin(theta*3)*.6))
        gullies=.075*(.5+.5*np.sin(theta*7+y*2))**3
        erosion=(1-y)**.55*(.045+strata+gullies)+np.sin(np.pi*y)**2*.025*np.sin(theta*11-y*4)**2
        for point,cut in zip(outline,erosion):positions.append([point[0]*(1-cut),y,point[1]*(1-cut)])
    for ring in range(rings-1):
        for side in range(perimeter):
            nxt=(side+1)%perimeter;a=ring*perimeter+side;b=ring*perimeter+nxt;c=b+perimeter;d=a+perimeter
            faces.extend([(a,c,b),(a,d,c)])
    # Separate cap vertices keep a hard cliff rim and an exactly horizontal top.
    cap_start=len(positions);positions.extend([[p[0],1,p[1]] for p in outline]);center=len(positions);positions.append([0,1,0])
    for side in range(perimeter):faces.append((center,cap_start+(side+1)%perimeter,cap_start+side))
    bottom_start=len(positions);positions.extend(positions[:perimeter]);bottom=len(positions);positions.append([0,0,0])
    for side in range(perimeter):faces.append((bottom,bottom_start+side,bottom_start+(side+1)%perimeter))
    p=np.asarray(positions,dtype='float64');indices=np.asarray(faces,dtype='uint32')
    face_normals=np.cross(p[indices[:,1]]-p[indices[:,0]],p[indices[:,2]]-p[indices[:,0]])
    normals=np.zeros_like(p)
    for corner in range(3):np.add.at(normals,indices[:,corner],face_normals)
    normals/=np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),1e-10)
    tangent=np.cross(np.tile([0.,0.,1.],(len(p),1)),normals)
    small=np.linalg.norm(tangent,axis=1)<.01;tangent[small]=np.cross([0.,1.,0.],normals[small])
    tangent/=np.maximum(np.linalg.norm(tangent,axis=1,keepdims=True),1e-10)
    vertices=np.column_stack((p,normals,p[:,[0,2]]*.5+.5,tangent,np.ones(len(p)),np.zeros((len(p),2))))
    return vertices.astype('<f4'),indices.astype('<u4')


def write_plateau(folder):
    lods=[plateau_geometry(sides,rings) for sides,rings in [(64,10),(32,6),(16,4)]]
    low=np.array([-1.,0.,-1.]);high=np.array([1.,1.,1.])
    data=bytearray(b'BMESH001'+struct.pack('<II6f',1,3,*low,*high))
    for distance,(vertices,indices) in zip((0.,18.,40.),lods):
        assert np.isfinite(vertices).all() and np.all(vertices[:,:3]>=low-1e-5) and np.all(vertices[:,:3]<=high+1e-5)
        data.extend(struct.pack('<fI',distance,1));data.extend(b'sandstone_surface'.ljust(64,b'\0'))
        data.extend(struct.pack('<III',0,len(vertices),indices.size));data.extend(vertices.tobytes());data.extend(indices.tobytes())
    path=folder/'plateau_cliff_01.bmesh';path.write_bytes(data)
    record={'name':'plateau_cliff_01','file':path.relative_to(ROOT/'assets').as_posix(),'source_url':'project:tools/gen-rocks.py',
            'license':'Project original geometry','authors':{'BREACH':'Flat-topped eroded side-ring plateau and three geometry LODs'},
            'atlas':'pbr/sandstone','bounds':[low.tolist(),high.tolist()],'source_origin_m':[0,0,0],
            'lod_triangles':[len(i) for _,i in lods],'lod_distances_m':[0,18,40],
            'lod_method':'shared superellipse cap outline, progressively thinned side rings and perimeter',
            'vertex_layout':'BMESH001 56-byte floats; wind weights zero; root at ground; flat top at y=1',
            'sha256':hashlib.sha256(data).hexdigest()}
    path.with_suffix('.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8')
    print('plateau_cliff_01: '+str(record['lod_triangles']),flush=True)
    return record


if __name__=='__main__':main()
