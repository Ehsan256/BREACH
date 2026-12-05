"""Bake Knightmare from the credited Thin Zombie mesh (numpy + Pillow).
Adds a fitted black hood, a double-sided animated cape and geometric red eyes/grin.
All source locomotion, attack, hit and death clips are retained.
"""
from pathlib import Path
import hashlib,json,struct
import numpy as np
from PIL import Image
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
        vertex([.19*radius*np.sin(a),2.095-.39*t,-.285-.195*radius*np.cos(a)],0,col/32,t)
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
# Raised almond eyes and a thin curved grin, genuine attached 3D geometry.
def tube(points,radius):
    start=nv+len(extra)
    for j,p in enumerate(points):
        for side in range(6):
            a=side*np.pi/3
            vertex(np.array(p)+[0,np.sin(a)*radius,np.cos(a)*radius],2,j/max(1,len(points)-1),side/5)
            if j:
                k=start+(j-1)*6+side;n=start+(j-1)*6+(side+1)%6
                quad(k,n,n+6,k+6)
for side in (-1,1):
    points=[]
    for j in range(13):
        t=j/12;x=side*(.025+.073*t)
        points.append([x,1.862+.012*t,-.476+.018*t*t])
    tube(points,.010)
points=[]
for j in range(29):
    t=j/28;s=t*2-1
    points.append([s*.108,1.762+.043*s*s+.004*np.sin(s*13),-.487+.025*s*s])
tube(points,.0075)
# Tiny uneven teeth make the grin jagged without a large bright mouth patch.
for j in range(11):
    x=(j-5)*.014;s=x/.108;y=1.762+.043*s*s;z=-.491+.025*s*s
    a=vertex([x-.004,y,z],2);b=vertex([x+.004,y,z],2);c=vertex([x,y+.017+(j%3)*.004,z-.002],2)
    tri.extend((a,b,c,c,b,a));normal_tri.extend((a,b,c))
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
        pextra[mask]=(extra[mask]-ac)@r+bc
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
source=np.asarray(Image.open(DEST/'textures/thin_albedo.png').convert('RGB'),dtype=float)
atlas=np.zeros((1536,1024,3),dtype=np.uint8);atlas[:1024]=np.clip(source*np.array([.42,.43,.46]),0,255).astype(np.uint8)
y,x=np.mgrid[:512,:1024];weave=10+2*np.sin(x*1.6)+2*np.sin(y*1.7)+np.random.default_rng(512).normal(0,.8,x.shape)
atlas[1024:]=np.clip(np.stack((weave*.88,weave*.92,weave),axis=-1),0,255).astype(np.uint8)
atlas[1380:,768:]=[180,3,2]
Image.fromarray(atlas).save(DEST/'textures/knightmare_albedo.png')
report={'source':'thin.bwm','source_sha256':hashlib.sha256(data).hexdigest(),'source_author':'Rosswet Mobile','license':'CC-BY-3.0','file':'knightmare.bwm','sha256':hashlib.sha256(out).hexdigest(),'vertices':new_n,'triangles':len(all_indices)//3,'clips':nc,'bytes':len(out),'texture':'textures/knightmare_albedo.png','changes':'Fitted black hood, animated pleated cape, head-attached geometric red eyes and jagged grin; retained source animations. Original cloth atlas extension.'}
(DEST/'knightmare.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report))
