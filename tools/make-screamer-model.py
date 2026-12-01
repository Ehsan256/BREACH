"""Bake an Infection-only Siren variant from the credited Thin Zombie mesh.

Requires numpy and Pillow. Retains the original UV atlas and all eleven clips;
adds head-attached volumetric locks, a scalp cap and a ragged cloth silhouette.
No Blender installation or external authoring inputs are required.
"""
from pathlib import Path
import hashlib
import json
import struct
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / 'assets/extraction/creatures'
data = (DEST / 'thin.bwm').read_bytes()
nv, ni, nc = struct.unpack_from('<III', data, 8)
uv = np.frombuffer(data, '<f4', nv*2, 20).reshape(nv, 2).copy()
indices = np.frombuffer(data, '<u4', ni, 20+nv*8).copy()
offset = 20+nv*8+ni*4
clips = []
packed = np.dtype([('p', '<u2', 3), ('n', '<i2', 3)])
for _ in range(nc):
    name, seconds, frames, loop = struct.unpack_from('<16sfII', data, offset)
    low = np.array(struct.unpack_from('<3f', data, offset+28))
    span = np.array(struct.unpack_from('<3f', data, offset+40))
    a = np.frombuffer(data, packed, nv*frames, offset+52).reshape(frames, nv)
    clips.append((name, seconds, frames, loop, low+a['p']/65535*span, a['n']/32767.))
    offset += 52+nv*frames*12
rest = clips[0][4][0]
head = np.flatnonzero((rest[:, 1] > 1.8) & (abs(rest[:, 0]) < .13))
hips = np.flatnonzero((rest[:, 1] > .72) & (rest[:, 1] < 1.02) & (abs(rest[:, 0]) < .19))

# Map the new geometry to dark cloth regions in the existing, credited atlas.
# Sampling the original artwork avoids a separate texture/material draw call.
atlas = np.asarray(Image.open(DEST/'textures/thin_albedo.png').convert('RGB'))/255.
patches = []
for y in range(16, 1008, 16):
    for x in range(16, 1008, 16):
        patch = atlas[y-8:y+16, x-8:x+12]
        mean = patch.mean(axis=(0, 1))
        # Keep the entire UV strip inside dark source artwork, away from the
        # transparent atlas border and pale neighbouring skin islands.
        if .02 < mean.mean() < .18 and patch.min() > .008 and patch.max() < .40:
            patches.append((mean.mean()+np.std(mean)*2, x, y))
_, tx, ty = min(patches)
hair_uv = np.array([tx/1024, ty/1024])
extra, extra_uv, triangles = [], [], []

def vertex(p, uv_at=None):
    extra.append(p); extra_uv.append(hair_uv if uv_at is None else uv_at)
    return nv+len(extra)-1

def quad(a, b, c, d):
    triangles.extend((a, b, c, a, c, d))

# Closed-volume locks taper into irregular tips. They have genuine side views,
# shadows and normals, unlike billboards, spheres or a detached facial image.
for strand in range(36):
    angle = strand*2*np.pi/36
    front = np.cos(angle) > .7
    length = (.26+.08*np.sin(strand*7)) if front else (.75+.12*np.sin(strand*3.1))
    start = len(extra)
    for row in range(9):
        t = row/8
        center = np.array([np.sin(angle)*(.118+.10*np.sin(t*np.pi*.6)),
                           1.97-length*t,
                           -.29-np.cos(angle)*(.13+.075*np.sin(t*np.pi))+.15*t*t])
        center[0] += .014*np.sin(t*8+strand)*t
        radius = (.022+.004*np.sin(strand*2))*(1-.93*t*t)
        for side in range(6):
            a = side*np.pi/3
            vertex(center+np.array([np.cos(a)*radius, .15*np.sin(a)*radius, np.sin(a)*radius]),
                   hair_uv+np.array([side*.0007, row*.001]))
        if row:
            for side in range(6):
                a=nv+start+(row-1)*6+side; b=nv+start+(row-1)*6+(side+1)%6
                quad(a,b,b+6,a+6)
    base=nv+start
    for k in range(1,5):triangles.extend((base,base+k+1,base+k))
hair_count = len(extra)
# Crown closes the roots without obscuring the face.
start = len(extra)
for row in range(7):
    phi = .04+(np.pi*.46)*row/6
    for col in range(36):
        a=col*2*np.pi/36
        vertex([.137*np.sin(phi)*np.sin(a),1.82+.18*np.cos(phi),-.29-.17*np.sin(phi)*np.cos(a)])
        if row:
            base=nv+start+(row-1)*36
            quad(base+col,base+(col+1)%36,base+36+(col+1)%36,base+36+col)
head_count = len(extra)
# Torn knee-length gown, attached to the pelvis; retained source clothing UVs.
cloth_vertex = int(np.argmin(np.linalg.norm(rest-np.array([.08,.95,-.06]),axis=1)))
cloth_uv=uv[cloth_vertex]
start=len(extra)
for row in range(7):
    t=row/6
    for col in range(40):
        a=col*2*np.pi/40
        vertex([(.18+.12*t)*np.sin(a),1.03-.63*t+.055*t*t*np.sin(col*2.7),
                .02+(.14+.045*t)*np.cos(a)],cloth_uv+np.array([.035*np.sin(a),.035*t]))
        if row:
            base=nv+start+(row-1)*40
            quad(base+col,base+40+col,base+40+(col+1)%40,base+(col+1)%40)
extra=np.array(extra);extra_uv=np.array(extra_uv);triangles=np.array(triangles,dtype='<u4')
all_indices=np.concatenate((indices,triangles));all_uv=np.concatenate((uv,extra_uv)).astype('<f4')
new_n=len(all_uv)

def fit(ids, posed):
    a=rest[ids];b=posed[ids];ac=a.mean(0);bc=b.mean(0)
    u,_,vh=np.linalg.svd((a-ac).T@(b-bc));r=u@vh
    if np.linalg.det(r)<0:u[:,-1]*=-1;r=u@vh
    return r, ac, bc

def normalize(n):
    sizes=np.linalg.norm(n,axis=-1,keepdims=True)
    return np.divide(n,sizes,out=np.tile([0.,1.,0.],(len(n),1)),where=sizes>1e-9)

out=bytearray(b'BWMESH01'+struct.pack('<III',new_n,len(all_indices),nc))
out.extend(all_uv.tobytes());out.extend(all_indices.tobytes())
for name, seconds, frames, loop, poses, normals in clips:
    rendered=[];render_norm=[]
    for f,(body,body_n) in enumerate(zip(poses,normals)):
        r,ac,bc=fit(head,body);extra_pose=extra.copy()
        extra_pose[:head_count]=(extra[:head_count]-ac)@r+bc
        # A subtle periodic lag at the hanging ends; zero motion at the roots.
        weights=np.clip((1.8-extra[:hair_count,1])/.8,0,1)
        extra_pose[:hair_count,0]+=.018*weights*np.sin(f/(frames-1)*2*np.pi+np.arange(hair_count)*.04)
        r,ac,bc=fit(hips,body)
        extra_pose[head_count:]=(extra[head_count:]-ac)@r+bc
        body=body.copy();body_n=body_n.copy()
        # Keep collision height and limb reach; soften only torso proportions.
        y=rest[:,1];torso=np.clip((y-.85)/.28,0,1)*np.clip((1.68-y)/.25,0,1)
        scale=1-.10*torso;body[:,0]*=scale;body_n[:,0]/=scale
        p=np.concatenate((body,extra_pose));p[:,1]=np.maximum(.005,p[:,1])
        n=np.concatenate((normalize(body_n),np.zeros_like(extra_pose)))
        tri=triangles.reshape(-1,3)
        face=np.cross(p[tri[:,1]]-p[tri[:,0]],p[tri[:,2]]-p[tri[:,0]])
        for side in range(3):np.add.at(n,tri[:,side],face)
        rendered.append(p);render_norm.append(normalize(n))
    p=np.array(rendered);n=np.array(render_norm)
    low=p.min(axis=(0,1))-.001;span=p.max(axis=(0,1))-low+.001
    quant=np.zeros((frames,new_n),dtype=packed)
    quant['p']=np.rint(np.clip((p-low)/span,0,1)*65535).astype('<u2')
    quant['n']=np.rint(n*32767).astype('<i2')
    out.extend(struct.pack('<16sfII6f',name,seconds,frames,loop,*low,*span));out.extend(quant.tobytes())
(DEST/'screamer.bwm').write_bytes(out)
report={'source':'thin.bwm','source_sha256':hashlib.sha256(data).hexdigest(),
        'source_author':'Rosswet Mobile','license':'CC-BY-3.0','file':'screamer.bwm',
        'sha256':hashlib.sha256(out).hexdigest(),'vertices':new_n,'triangles':len(all_indices)//3,
        'clips':nc,'bytes':len(out),'hair_locks':36,'texture':'textures/thin_albedo.png',
        'changes':'Head-attached volumetric long hair and crown, torn pelvis-attached gown, narrower torso. All original rig-baked locomotion, scream, attack and death clips retained.'}
(DEST/'screamer.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report))
