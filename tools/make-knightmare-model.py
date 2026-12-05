"""Bake Knightmare from the credited Thin Zombie mesh (numpy).
Adds a fitted black hood/cape and a Blender-authored anatomical shadow face.
All source locomotion, attack, hit and death clips are retained.
"""
from pathlib import Path
import hashlib,json,struct
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
DEST=ROOT/'assets/extraction/creatures'
data=(DEST/'thin.bwm').read_bytes()
nv,ni,nc=struct.unpack_from('<III',data,8)
uv=np.frombuffer(data,'<f4',nv*2,20).reshape(nv,2).copy();uv[:,1]*=2/3
indices=np.frombuffer(data,'<u4',ni,20+nv*8).copy()
offset=20+nv*8+ni*4
packed=np.dtype([('p','<u2',3),('n','<i2',3)])
clips=[]
for _ in range(nc):
    name,seconds,frames,loop=struct.unpack_from('<16sfII',data,offset)
    low=np.array(struct.unpack_from('<3f',data,offset+28));span=np.array(struct.unpack_from('<3f',data,offset+40))
    a=np.frombuffer(data,packed,nv*frames,offset+52).reshape(frames,nv)
    clips.append((name,seconds,frames,loop,low+a['p']/65535*span,a['n']/32767.))
    offset+=52+nv*frames*12
rest=clips[0][4][0]
head=np.flatnonzero((rest[:,1]>1.8)&(abs(rest[:,0])<.13))
chest=np.flatnonzero((rest[:,1]>1.3)&(rest[:,1]<1.53)&(abs(rest[:,0])<.21))
neck=np.argsort(np.linalg.norm(rest-np.array([0,1.65,-.22]),axis=1))[:28]
extra=[];extra_uv=[];tri=[];normal_tri=[];groups=[]
def vertex(p,kind=0,u=0,v=0):
    extra.append(p);groups.append(kind)
    extra_uv.append([.82+.08*u,.93+.03*v] if kind==2 else [.03+.43*u,.69+.29*v])
    return nv+len(extra)-1
def quad(a,b,c,d,double=False):
    tri.extend((a,b,c,a,c,d));normal_tri.extend((a,b,c,a,c,d))
    if double:tri.extend((c,b,a,d,c,a))
# Hood: the frontal opening frames the actual face; closed rear and pointed crown.
for row in range(13):
    t=row/12;radius=np.sin(.08+t*1.48)
    for col in range(33):
        a=.78+(2*np.pi-1.56)*col/32
        vertex([.152*radius*np.sin(a),2.005-.32*t,-.225-.156*radius*np.cos(a)],0,col/32,t)
        if row and col:
            k=nv+(row-1)*33+col-1;quad(k,k+1,k+34,k+33,True)
hood_count=len(extra)
# Broad shoulder cape with pleated cloth, tapering to a torn calf-length hem.
for row in range(18):
    t=row/17
    for col in range(33):
        u=col/32;s=u*2-1
        width=.30+.31*np.sin(t*np.pi*.5)
        y=1.58-1.43*t+.07*t**5*(.5+.5*np.cos(u*12*np.pi))
        z=.12+.11*t+.075*np.cos(s*np.pi/2)+.035*np.sin(u*12*np.pi)*t
        vertex([s*width,y,z],1,u,t)
        if row and col:
            k=nv+hood_count+(row-1)*33+col-1;quad(k,k+33,k+34,k+1,True)
# Replace the original head and old floating eye/grin treatment completely.
old_head=(rest[:,1]>1.65)&(abs(rest[:,0])<.20)
faces=indices.reshape(-1,3);indices=faces[~old_head[faces].any(axis=1)].ravel()
head_mesh=json.loads((ROOT/'tools/infected_heads/knightmare.head.json').read_text())
start=nv+len(extra)
for p,tex in zip(head_mesh['positions'],head_mesh['uv']):
    extra.append(p);extra_uv.append(tex);groups.append(2 if tex[0]<1.5 else 0)
new_faces=np.array(head_mesh['indices'])+start
tri.extend(new_faces);normal_tri.extend(new_faces)
extra=np.array(extra);groups=np.array(groups);tri=np.array(tri,dtype='<u4')
all_uv=np.concatenate((uv,np.array(extra_uv))).astype('<f4');all_indices=np.concatenate((indices,tri));new_n=len(all_uv)
def fit(ids,posed):
    a=rest[ids];b=posed[ids];ac=a.mean(0);bc=b.mean(0)
    u,_,vh=np.linalg.svd((a-ac).T@(b-bc));r=u@vh
    if np.linalg.det(r)<0:u[:,-1]*=-1;r=u@vh
    return r,ac,bc
def norm(n):
    size=np.linalg.norm(n,axis=-1,keepdims=True)
    return np.divide(n,size,out=np.tile([0.,1.,0.],(len(n),1)),where=size>1e-9)
out=bytearray(b'BWMESH01'+struct.pack('<III',new_n,len(all_indices),nc));out.extend(all_uv.tobytes());out.extend(all_indices.tobytes())
for name,seconds,frames,loop,poses,normals in clips:
    rendered=[];render_norm=[]
    for f,(body,body_n) in enumerate(zip(poses,normals)):
        pextra=extra.copy();r,ac,bc=fit(head,body);mask=groups!=1
        moved=(extra[mask]-ac)@r+bc
        cr,cac,cbc=fit(neck,body);base=(extra[mask]-cac)@cr+cbc
        cr,cac,cbc=fit(chest,body);chest_base=(extra[mask]-cac)@cr+cbc
        nw=np.clip((extra[mask,1]-1.53)/.12,0,1)[:,None];nw=nw*nw*(3-2*nw)
        base=chest_base*(1-nw)+base*nw
        weight=np.clip((extra[mask,1]-1.67)/.065,0,1)[:,None];weight=weight*weight*(3-2*weight)
        pextra[mask]=base*(1-weight)+moved*weight
        r,ac,bc=fit(chest,body);mask=groups==1
        cape=extra[mask].copy();t=np.clip((1.58-cape[:,1])/1.43,0,1);phase=f/(frames-1)*2*np.pi
        motion=.08 if name.startswith((b'run',b'lunge',b'charge')) else .027
        cape[:,2]+=motion*t*t*np.sin(phase*2+cape[:,0]*7)
        cape[:,0]+=.025*t*t*np.sin(phase+cape[:,1]*3)
        pextra[mask]=(cape-ac)@r+bc
        p=np.concatenate((body,pextra));p[:,1]=np.maximum(.005,p[:,1])
        # Calculate normals from one side; double-sided triangles use shared smooth normals.
        n=np.concatenate((body_n,np.zeros_like(pextra)))
        triangles=np.array(normal_tri).reshape(-1,3);face=np.cross(p[triangles[:,1]]-p[triangles[:,0]],p[triangles[:,2]]-p[triangles[:,0]])
        # Only the authored outward faces contribute to smooth cloth normals.
        for side in range(3):np.add.at(n,triangles[:,side],face)
        flat=np.linalg.norm(n,axis=1)<1e-9;n[flat]=[0,0,1]
        rendered.append(p);render_norm.append(norm(n))
    p=np.array(rendered);n=np.array(render_norm);low=p.min(axis=(0,1))-.001;span=p.max(axis=(0,1))-low+.001
    q=np.zeros((frames,new_n),dtype=packed);q['p']=np.rint(np.clip((p-low)/span,0,1)*65535).astype('<u2');q['n']=np.rint(n*32767).astype('<i2')
    out.extend(struct.pack('<16sfII6f',name,seconds,frames,loop,*low,*span));out.extend(q.tobytes())
(DEST/'knightmare.bwm').write_bytes(out)
report={'source':'thin.bwm','source_sha256':hashlib.sha256(data).hexdigest(),'source_author':'Rosswet Mobile; MakeHuman CC0 anatomy','license':'CC-BY-3.0 body; CC0 head anatomy','file':'knightmare.bwm','sha256':hashlib.sha256(out).hexdigest(),'vertices':new_n,'triangles':len(all_indices)//3,'clips':nc,'bytes':len(out),'texture':'textures/knightmare_albedo.png','changes':'Proportional Blender-authored shadow face, crimson irises, wide curled grin and individually modeled teeth; fitted black hood/cape; original head removed.'}
(DEST/'knightmare.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report))
