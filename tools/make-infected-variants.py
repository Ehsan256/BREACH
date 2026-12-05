"""Build distinct Harpy and Teleporter meshes on the credited Thin Zombie clips.

Requires numpy. The generated Teleporter PNG is used unchanged: projection UVs
map it onto a modeled skull, sockets, nose, jaw and ears, never a face billboard.
"""
from pathlib import Path
import hashlib, json, struct
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
DEST=ROOT/'assets/extraction/creatures'
data=(DEST/'thin.bwm').read_bytes()
nv,ni,nc=struct.unpack_from('<III',data,8)
uv=np.frombuffer(data,'<f4',nv*2,20).reshape(nv,2).copy()
indices=np.frombuffer(data,'<u4',ni,20+nv*8).copy()
packed=np.dtype([('p','<u2',3),('n','<i2',3)])
offset=20+nv*8+ni*4;clips=[]
for _ in range(nc):
    name,seconds,frames,loop=struct.unpack_from('<16sfII',data,offset)
    low=np.array(struct.unpack_from('<3f',data,offset+28));span=np.array(struct.unpack_from('<3f',data,offset+40))
    a=np.frombuffer(data,packed,nv*frames,offset+52).reshape(frames,nv)
    clips.append((name,seconds,frames,loop,low+a['p']/65535*span,a['n']/32767.))
    offset+=52+nv*frames*12
rest=clips[0][4][0]
groups={'head':np.flatnonzero((rest[:,1]>1.8)&(abs(rest[:,0])<.13)),
        'chest':np.flatnonzero((rest[:,1]>1.25)&(rest[:,1]<1.52)&(abs(rest[:,0])<.20))}
groups['neck']=np.argsort(np.linalg.norm(rest-np.array([0,1.65,-.22]),axis=1))[:28]
for side in (-1,1):
    groups[str(side)]=np.argsort(np.linalg.norm(rest-np.array([side*.45,1.08,-.12]),axis=1))[:28]

def normal(n):
    size=np.linalg.norm(n,axis=-1,keepdims=True)
    return np.divide(n,size,out=np.tile([0.,1.,0.],(len(n),1)),where=size>1e-9)

def fit(ids,posed):
    a=rest[ids];b=posed[ids];ac=a.mean(0);bc=b.mean(0)
    u,_,vh=np.linalg.svd((a-ac).T@(b-bc));r=u@vh
    if np.linalg.det(r)<0:u[:,-1]*=-1;r=u@vh
    return r,ac,bc

def bake(kind):
    extra=[];extra_uv=[];attach=[];tri=[];norm_tri=[]
    def vertex(p,tex=(.33,.44),bone='head',weight=1):
        extra.append(p);extra_uv.append(tex);attach.append((bone,weight));return nv+len(extra)-1
    def quad(a,b,c,d,double=False):
        tri.extend((a,b,c,a,c,d));norm_tri.extend((a,b,c,a,c,d))
        if double:tri.extend((c,b,a,d,c,a))
    def horn(a,b,radius,bone='head',blend=False):
        a=np.array(a);b=np.array(b);axis=(b-a)/np.linalg.norm(b-a)
        side=np.cross(axis,[0,0,1]);side/=max(.001,np.linalg.norm(side));up=np.cross(axis,side)
        start=nv+len(extra)
        for row in range(7):
            t=row/6;center=a+(b-a)*t+np.array([0,.018*np.sin(t*np.pi),0])
            for col in range(8):
                angle=col*np.pi/4
                vertex(center+(side*np.cos(angle)+up*np.sin(angle))*radius*(1-.98*t),(.34+col*.001,.43+row*.002),bone,t if blend else 1)
            if row:
                for col in range(8):
                    p=start+(row-1)*8+col;q=start+(row-1)*8+(col+1)%8;quad(p,q,q+8,p+8)
    old_head=(rest[:,1]>1.65)&(abs(rest[:,0])<.20)
    faces=indices.reshape(-1,3);source_indices=faces[~old_head[faces].any(axis=1)].ravel()
    if kind=='harpy':
        # No Screamer hair or gown: swept cranial quills and ribbed arm membranes.
        for x in (-.065,0,.065):horn([x,1.90,-.22],[x*1.5,2.02,-.02],.018)
        for side in (-1,1):
            start=nv+len(extra)
            for row in range(15):
                t=row/14
                for col in range(17):
                    u=col/16
                    inner=np.array([side*.21,1.46-.65*t,.105])
                    outer=np.array([side*(.30+.55*np.sin(np.pi*t*.85)),1.48-.74*t,.16+.18*np.sin(t*np.pi)])
                    p=inner*(1-u)+outer*u;p[2]+=.035*np.sin(u*4*np.pi)*np.sin(t*np.pi)
                    vertex(p,(.30+u*.055,.40+t*.055),str(side),u)
                    if row and col:
                        k=start+(row-1)*17+col-1;quad(k,k+1,k+18,k+17,True)
            for t in (.25,.5,.75):
                horn([side*.23,1.46-.65*t,.12],[side*(.30+.55*np.sin(np.pi*t*.85)),1.48-.74*t,.18+.18*np.sin(t*np.pi)],.012,str(side),True)
            horn([side*.22,1.48,.10],[side*.43,1.70,.27],.027,'chest')
    else:
        # Short hooked spinal growths differentiate the silhouette from Runner.
        for side in (-1,1):
            for j in range(3):horn([side*(.14+j*.05),1.47-j*.035,.14],[side*(.20+j*.08),1.77-j*.04,.31],.020,'chest')
    # Blender-authored replacement, including genuine facial anatomy/teeth.
    head=json.loads((ROOT/'tools/infected_heads'/(kind+'.head.json')).read_text())
    start=nv+len(extra)
    for p,tex in zip(head['positions'],head['uv']):vertex(p,tex)
    head_indices=np.array(head['indices'])+start
    tri.extend(head_indices);norm_tri.extend(head_indices)
    points=np.array(extra);tex=np.concatenate((uv,np.array(extra_uv))).astype('<f4')
    faces=np.concatenate((source_indices,np.array(tri,dtype='<u4')));norm_faces=np.array(norm_tri).reshape(-1,3)
    out=bytearray(b'BWMESH01'+struct.pack('<III',len(tex),len(faces),nc));out.extend(tex.tobytes());out.extend(faces.astype('<u4').tobytes())
    for name,seconds,frames,loop,poses,normals in clips:
        all_p=[];all_n=[]
        for frame,(body,body_n) in enumerate(zip(poses,normals)):
            transforms={k:fit(ids,body) for k,ids in groups.items()}
            pextra=points.copy()
            for bone in groups:
                ids=[i for i,(b,w) in enumerate(attach) if b==bone]
                if not ids:continue
                r,ac,bc=transforms[bone];moved=(points[ids]-ac)@r+bc
                if bone=='head':
                    r,ac,bc=transforms['neck'];base=(points[ids]-ac)@r+bc
                    r,ac,bc=transforms['chest'];chest=(points[ids]-ac)@r+bc
                    neck_weight=np.clip((points[ids,1]-1.53)/.12,0,1)[:,None];neck_weight=neck_weight*neck_weight*(3-2*neck_weight)
                    base=chest*(1-neck_weight)+base*neck_weight
                    weight=np.clip((points[ids,1]-1.67)/.065,0,1)[:,None];weight=weight*weight*(3-2*weight)
                    moved=base*(1-weight)+moved*weight
                if bone in ('-1','1'):
                    r,ac,bc=transforms['chest'];base=(points[ids]-ac)@r+bc;weight=np.array([attach[i][1] for i in ids])[:,None]
                    moved=base*(1-weight)+moved*weight
                    moved[:,2]+=.018*np.sin(frame/max(1,frames-1)*4*np.pi+points[ids,1]*8)*weight[:,0]
                pextra[ids]=moved
            p=np.concatenate((body,pextra));p[:,1]=np.maximum(.005,p[:,1])
            n=np.concatenate((body_n,np.zeros_like(pextra)))
            face=np.cross(p[norm_faces[:,1]]-p[norm_faces[:,0]],p[norm_faces[:,2]]-p[norm_faces[:,0]])
            for side in range(3):np.add.at(n,norm_faces[:,side],face)
            all_p.append(p);all_n.append(normal(n))
        p=np.array(all_p);n=np.array(all_n);low=p.min(axis=(0,1))-.001;span=p.max(axis=(0,1))-low+.001
        q=np.zeros((frames,len(tex)),dtype=packed);q['p']=np.rint(np.clip((p-low)/span,0,1)*65535).astype('<u2');q['n']=np.rint(n*32767).astype('<i2')
        out.extend(struct.pack('<16sfII6f',name,seconds,frames,loop,*low,*span));out.extend(q.tobytes())
    (DEST/(kind+'.bwm')).write_bytes(out)
    report={'source':'thin.bwm','source_author':'Rosswet Mobile; MakeHuman CC0 anatomy','license':'CC-BY-3.0 body; CC0 head anatomy','source_sha256':hashlib.sha256(data).hexdigest(),'file':kind+'.bwm','sha256':hashlib.sha256(out).hexdigest(),'vertices':len(tex),'triangles':len(faces)//3,'clips':nc,'bytes':len(out),'changes':'Blender-authored anatomical head, fangs, ribbed arm membranes and cranial quills; original head removed.' if kind=='harpy' else 'Blender-authored proportional anatomical head with original facial texture; original oversized head replaced; hooked shoulder growths.'}
    (DEST/(kind+'.json')).write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');print(json.dumps(report))

if __name__=='__main__':
    bake('harpy');bake('teleporter')
