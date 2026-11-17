#!/usr/bin/env python3
"""Author original connected tactical glove meshes from anatomical cross sections.

This is an offline sculpt/export tool, not an image-to-3D converter. The supplied
operator reference sheets guide proportions, pads and cuffs; generated material
images are handled separately. Normal game builds use the committed meshes and
do not require Python or numpy.
"""
from pathlib import Path
import argparse
import json
import math
import struct
import sys
# Isolated optional authoring environment; never used by a normal game build.
_local=Path(__file__).resolve().parents[1]/".tools"/"mesh-python"
if _local.is_dir():sys.path.insert(0,str(_local))
from skimage.measure import marching_cubes
import numpy as np

VARIANTS = ('ghost', 'price', 'soap', 'farah', 'default')
BASES = ((.031,.097,0),(.011,.100,0),(-.010,.097,0),(-.029,.090,0))
LENGTHS = ((.042,.024,.020),(.046,.027,.021),(.042,.025,.020),(.033,.019,.017))
RADII = (.0088,.0092,.0086,.0078)
SPLAY = (-.07,-.01,.05,.13)

def rz(a):
    c,s=math.cos(a),math.sin(a)
    return np.array(((c,-s,0),(s,c,0),(0,0,1)))

def ry(a):
    c,s=math.cos(a),math.sin(a)
    return np.array(((c,0,s),(0,1,0),(-s,0,c)))

def smoothmin(a,b,k):
    h=np.maximum(k-np.abs(a-b),0)/k
    return np.minimum(a,b)-h*h*k*.25

def smoothstep(a,b,x):
    t=np.clip((x-a)/(b-a),0,1)
    return t*t*(3-2*t)

def ellipsoid(p,c,r):
    q=(p-np.asarray(c))/np.asarray(r)
    return (np.sqrt(np.sum(q*q,axis=1))-1)*min(r)

class Sculpt:
    def __init__(self,name):
        self.name=name
        self.narrow=.91 if name=='farah' else 1
        self.pad={'ghost':1.05,'price':.75,'soap':1.3,'farah':.25,'default':0}[name]
        self.cuff={'ghost':.052,'price':.043,'soap':.056,'farah':.049,'default':.046}[name]
        self.digits=[]
        for i,(base,lens,radius,splay) in enumerate(zip(BASES,LENGTHS,RADII,SPLAY)):
            self.digits.append((np.array(base),rz(splay*1.32),np.array(lens),radius*self.narrow,4+3*i))
        self.digits.append((np.array((.036,.014,.004)),rz(-.62)@ry(-.95),np.array((.040,.034,.028)),.011*self.narrow,1))

    def digit(self,p,d):
        base,rotation,lens,radius,bone=d;q=(p-base)@rotation
        length=sum(lens);t=np.clip(q[:,1]/length,0,1)
        # Gently tapered phalanges, rounded fingertip, flexion creases and
        # broad distal pads. These are one continuous swept skin surface.
        r=radius*(1-.29*t+.055*np.sin(t*math.pi))
        for joint in np.cumsum(lens)[:-1]:
            r*=1-.035*np.exp(-((q[:,1]-joint)/.0035)**2)
        end_radius=radius*.71
        axial=np.maximum(np.maximum(-q[:,1]-.012,q[:,1]-(length-end_radius)),0)
        # A rounded distal pad ends exactly at the anatomical tip, unlike a
        # planar cylinder cap. The ellipsoidal pad reads correctly in profile.
        result=np.sqrt(q[:,0]**2+(q[:,2]/.86)**2+axial*axial)-r
        return result,q

    def field(self,p,parts=False):
        x,y,z=p.T
        width=np.interp(y,(-self.cuff,-.018,0,.025,.060,.083,.100),(.028,.028,.025,.030,.036,.037,.033))*self.narrow
        depth=np.interp(y,(-self.cuff,-.018,0,.025,.060,.083,.100),(.021,.020,.016,.019,.019,.017,.014))
        # Curved thenar/palmar arch, slightly cupped heel, flat dorsal tendons.
        centre=.002+ .003*np.exp(-((y-.035)/.026)**2)*np.exp(-((x-.022)/.025)**2)
        cross=(np.abs((x-.001)/width)**2.65+np.abs((z-centre)/depth)**2.65)**(1/2.65)-1
        field=np.maximum(cross*np.minimum(width,depth),np.maximum(-self.cuff-y,y-.100))
        cuff=.0015*np.exp(-((y+self.cuff-.004)/.003)**2)+.0013*np.exp(-((y+.021)/.004)**2)
        field-=cuff
        field=smoothmin(field,ellipsoid(p,(.022,.032,.011),(.021*self.narrow,.033,.012)),.006)
        # An actual thumb-index web joins the thenar into the first metacarpal;
        # it is part of this single manifold surface, not an attached object.
        field=smoothmin(field,ellipsoid(p,(.037,.059,.001),(.018*self.narrow,.027,.010)),.008)
        distances=[]
        for d in self.digits:
            distance,q=self.digit(p,d);distances.append(distance)
            field=smoothmin(field,distance,.0045)
        for i,base in enumerate(BASES):
            if self.pad<=0:continue
            bump=ellipsoid(p,(base[0],base[1]-.010,-.015),(.0085*self.narrow,.013,.0035*self.pad))
            field=smoothmin(field,bump,.003)
        if parts:return field,np.stack(distances,axis=1)
        return field

    def normals(self,p):
        eps=.00012;axes=np.eye(3)*eps
        n=np.stack([self.field(p+axis)-self.field(p-axis) for axis in axes],axis=1)
        return n/np.maximum(np.linalg.norm(n,axis=1)[:,None],1e-12)

    def weights(self,p):
        _,dist=self.field(p,True);which=np.argmin(dist,axis=1)
        b0=np.zeros(len(p),np.uint8);b1=b0.copy();weight=np.zeros(len(p))
        for i,d in enumerate(self.digits):
            _,q=self.digit(p,d);lens=d[2];base=d[4]
            mask=(which==i)&(q[:,1]>-.014)&(dist[:,i]<.008)
            t=q[:,1];first=sum(lens[:1]);second=sum(lens[:2]);zone=.007
            b0[mask]=base
            root=mask&(t<.014);b0[root]=0;b1[root]=base;weight[root]=smoothstep(-.014,.014,t[root])
            for joint,a,b in ((first,base,base+1),(second,base+1,base+2)):
                downstream=mask&(t>=joint+zone);b0[downstream]=b;b1[downstream]=0;weight[downstream]=0
                blend=mask&(t>=joint-zone)&(t<joint+zone);b0[blend]=a;b1[blend]=b;weight[blend]=smoothstep(joint-zone,joint+zone,t[blend])
        return b0,b1,weight

def polygonize(sculpt,step):
    lo=np.array((-.061,-.070,-.040));hi=np.array((.112,.215,.044))
    shape=np.ceil((hi-lo)/step).astype(int)+1
    coords=np.indices(shape).reshape(3,-1).T*step+lo
    field=sculpt.field(coords).reshape(shape)
    # Lewiner extraction resolves ambiguous cells while preserving a closed
    # manifold, with roughly one third the vertices of tetrahedral extraction.
    vertices,triangles,_,_=marching_cubes(field,level=0,spacing=(step,)*3,allow_degenerate=False)
    vertices=vertices+lo
    normals=sculpt.normals(vertices)
    geometric=np.cross(vertices[triangles[:,1]]-vertices[triangles[:,0]],vertices[triangles[:,2]]-vertices[triangles[:,0]])
    backwards=np.einsum('ij,ij->i',geometric,normals[triangles].sum(axis=1))<0
    triangles[backwards]=triangles[backwards][:,(0,2,1)]
    return vertices,normals,triangles

def export(name,out,step):
    sculpt=Sculpt(name);p,n,tri=polygonize(sculpt,step);b0,b1,w=sculpt.weights(p)
    centroid=p[tri].mean(axis=1);normal=n[tri].mean(axis=1)
    # Separate UV islands at material boundaries without separating geometry.
    tile=np.where(normal[:,2]>.12,1,0)
    dorsal=(normal[:,2]<-.25)&(centroid[:,2]<-.009)
    # Material boundaries follow actual construction, rather than coloring a
    # broad stripe across the entire knuckle row. These are UV islands on the
    # same continuous skin, with the same positions and bone weights.
    if name in ('ghost','price'):
        for base in BASES:
            x=np.abs((centroid[:,0]-base[0])/(.0076*sculpt.narrow))
            y=np.abs((centroid[:,1]-(base[1]-.010))/.012)
            panel=(np.maximum(x,y)<1)&(x+y<1.62) if name=='ghost' else x*x+y*y<1
            tile[dorsal&panel]=3
    elif name=='soap':
        band=(np.abs(centroid[:,0])<.032)&(centroid[:,1]>.071)&(centroid[:,1]<.094)
        ribs=np.cos((centroid[:,1]-.072)*2*math.pi/.0065)>.05
        tile[dorsal&band&ribs]=3
    elif name=='farah':
        strap=np.abs(centroid[:,1]-(.058+centroid[:,0]*.32))<.005
        tile[dorsal&strap]=3
    for digit in sculpt.digits:
        base,rotation,lens,radius,bone=digit;q=(centroid-base)@rotation;local_normal=normal@rotation
        back=(local_normal[:,2]<-.35)&(q[:,1]>.008)&(q[:,1]<sum(lens)-.004)&(np.abs(q[:,0])<radius*.86)&(q[:,2]<-radius*.25)&(q[:,2]>-radius*1.3)
        for segment in range(3):
            start=sum(lens[:segment]);end=start+lens[segment];mid=(start+end)*.5
            if name=='ghost':
                nx=np.abs(q[:,0]/(radius*.72));ny=np.abs((q[:,1]-mid)/max(.003,(end-start)*.32))
                panel=(np.maximum(nx,ny)<1)&(nx+ny<1.62)
            elif name=='price':
                panel=(q[:,0]/(radius*.80))**2+((q[:,1]-mid)/max(.003,(end-start)*.34))**2<1
            elif name=='soap':
                panel=(np.abs(q[:,1]-(end-.003))<.008)&(np.cos((q[:,1]-end)*2*math.pi/.0055)>.0)
            elif name=='farah':
                panel=(np.abs(q[:,1]-(end-.003))<.003)&(segment<2)
            else:
                # Traditional soft leather has narrow stitched reinforcement
                # strips, not a rigid modern knuckle shell.
                panel=(np.abs(np.abs(q[:,0])-radius*.65)<.0014)&(np.abs(q[:,1]-mid)<(end-start)*.29)
            tile[back&panel]=3
    if name!='default':
        cuff=(centroid[:,1]<-.019)&(centroid[:,1]>-(sculpt.cuff-.007))
        tile[cuff]=3
    ids=np.stack((tri.reshape(-1),np.repeat(tile,3)),axis=1)
    unique,index=np.unique(ids,axis=0,return_inverse=True);source,material=unique.T
    uv=np.stack((np.clip((p[source,0]+.055)/.16,0,1),np.clip((p[source,1]+.065)/.28,0,1)),axis=1)
    uv=(np.stack((material%2,material//2),axis=1)*512+8.5+uv*495)/1024
    data=bytearray(b'TACGLV01')+struct.pack('<II',len(source),len(index))
    for k,i in enumerate(source):data.extend(struct.pack('<8fBBHf',*p[i],*n[i],*uv[k],int(b0[i]),int(b1[i]),0,float(w[i])))
    data.extend(np.asarray(index,dtype='<u4').tobytes())
    directory=out/name;directory.mkdir(parents=True,exist_ok=True);(directory/'hand.bin').write_bytes(data)
    # OBJ enables review in any standard modeling package, including material
    # islands and source topology. It is deliberately not required at runtime.
    obj=['# Original anatomical tactical glove: '+name]
    obj.extend('v %.7f %.7f %.7f'%tuple(v) for v in p)
    obj.extend('f %d %d %d'%tuple(v+1) for v in tri)
    (directory/'hand.obj').write_text('\n'.join(obj)+'\n')
    # Verify the welded sculpt is a single closed two-manifold component.
    edge=np.sort(np.concatenate((tri[:,(0,1)],tri[:,(1,2)],tri[:,(2,0)])),axis=1)
    _,count=np.unique(edge,axis=0,return_counts=True)
    assert np.all(count==2),'non-manifold sculpt boundary'
    adjacency=[[] for _ in p]
    for a,b in edge:adjacency[a].append(b);adjacency[b].append(a)
    seen={0};stack=[0]
    while stack:
        for v in adjacency[stack.pop()]:
            if v not in seen:seen.add(v);stack.append(v)
    assert len(seen)==len(p),'disconnected anatomical surface'
    assert np.isfinite(p).all() and np.isfinite(n).all() and np.all((w>=0)&(w<=1))
    info=dict(variant=name,method='original anatomical implicit sculpt, topology-preserving marching cubes',source_vertices=len(p),runtime_vertices=len(source),triangles=len(tri),connected_components=1,closed_manifold=True,bones=16,max_influences=2,grid_spacing_m=step)
    (directory/'mesh.json').write_text(json.dumps(info,indent=2)+'\n');print(info)
    if name=='default':
        words=struct.unpack('<%dI'%(len(data)//4),data)
        text='// Generated neutral anatomical fallback. Regenerate with tools/build_tactical_hands.py.\nstatic const uint32_t tacticalFallbackWords[]={\n'
        text+='\n'.join(','.join('0x%08xu'%v for v in words[i:i+10])+',' for i in range(0,len(words),10))+'\n};\n'
        (Path(__file__).resolve().parents[1]/'src'/'tactical_hand_fallback.inl').write_text(text)

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--out',type=Path,default=Path('assets/operators/hands'));parser.add_argument('--variant',choices=VARIANTS);parser.add_argument('--spacing',type=float,default=.0028);args=parser.parse_args()
    if not .0015<=args.spacing<=.004:parser.error('spacing outside authored detail budget')
    for variant in (args.variant,) if args.variant else VARIANTS:export(variant,args.out,args.spacing)
