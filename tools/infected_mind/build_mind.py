"""Blender 4.5: continuous anatomy, reference UVs, crown and skinned animation.

The generated sheet is an unchanged material/reference, not a reconstructed
model. Original geometry and animation are authored here over the project's
CC0 MakeHuman foundation. Metres, Y up, facing -Z. Ordinary builds use the BWM.
"""
from pathlib import Path
import sys, math, json, struct, hashlib
import bpy
import numpy as np
from mathutils import Matrix

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/infected_bodies'))
import build_bodies as b
HERE=Path(__file__).resolve().parent
OUT=ROOT/'assets/extraction/creatures'
KIND='mind_controller'
v=b.v
REST=b.rest_bones(KIND)

def weight(bone):
    w=np.zeros(len(b.NAMES));w[b.INDEX[bone]]=1;return w

def project(p,back=False):
    # Full 1536 x 1024 sheet: front centre 312, rear centre 1286.
    return ((1286-p[0]*430 if back else 312+p[0]*430)/1536,
            np.interp(p[1],[0,.105,.54,.98,1.4,1.61,1.79,1.96,2.32],
                      [990,947,735,512,290,217,173,108,8])/1024)

def uv_body(p,w,back):
    joints={'hip':(0,512),'spine':(0,425),'chest':(0,291),'neck':(0,215),'head':(0,172),'top':(0,108),
            'shoulder':(98,232),'elbow':(153,367),'wrist':(199,473),'hand':(227,563),
            'thigh':(40,512),'knee':(54,735),'ankle':(49,948),'foot':(54,986)}
    pairs={'hips':('hip','spine'),'spine':('spine','chest'),'chest':('chest','neck'),'neck':('neck','head'),'head':('head','top')}
    for side in ['L','R']:
        for key,a,z in [('arm','shoulder','elbow'),('forearm','elbow','wrist'),('hand','wrist','hand'),('thigh','thigh','knee'),('shin','knee','ankle'),('foot','ankle','foot')]:pairs[key+side]=(a,z)
    result=np.zeros(2)
    for name,i in b.INDEX.items():
        if w[i]<1e-7:continue
        a,z=REST[name];axis=z-a;length=np.linalg.norm(axis);unit=axis/length;t=np.dot(p-a,unit)/length
        side=v(unit[1],-unit[0],0);side/=max(1e-5,np.linalg.norm(side));across=np.dot(p-a,side)
        q0=np.array(joints[pairs[name][0]],float);q1=np.array(joints[pairs[name][1]],float)
        sign=-1 if name.endswith('R') else 1;q0[0]*=sign;q1[0]*=sign
        q=q0+(q1-q0)*t;q[0]+=across*(445 if name=='head' else 400)
        q[0]=(1286-q[0]) if back else (312+q[0]);result+=q*w[i]
    return (result[0]/1536,result[1]/1024)

def body():
    faces=[tuple(reversed(f)) for group,f in b.faces if group=='body']
    used=sorted({i for f in faces for i in f});remap={old:i for i,old in enumerate(used)}
    p=np.array([b.coord(b.source[i]) for i in used]);w=b.SW[used]
    p=b.skin(p,w,b.source_bones,REST)
    for i,x in enumerate(p):
        torso=math.exp(-((x[1]-1.29)/.28)**2)*math.exp(-(x[0]/.25)**6)
        x[0]*=1-.22*torso;x[2]*=1-.22*torso
        if x[2]<0:x[2]-=.004*torso*math.sin(x[1]*106)
        if w[i,b.INDEX['head']]>.45:
            x[0]*=.80
            # Sealed eye sockets, receded mouth and a narrow real central face.
            if x[2]<-.045:x[2]*=.76
            x[2]+=.012*math.exp(-((x[1]-1.86)/.04)**2)
    obj=b.obj_mesh('mind_continuous_anatomy',p,[tuple(remap[i] for i in f) for f in faces],w,KIND,uv=[(0,0)]*len(p))
    for face in obj.data.polygons:
        for loop in face.loop_indices:
            i=obj.data.loops[loop].vertex_index;obj.data.uv_layers.active.data[loop].uv=uv_body(p[i],w[i],face.normal.z>0)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    dec=obj.modifiers.new('Anatomical game topology','DECIMATE');dec.ratio=.5;bpy.ops.object.modifier_apply(modifier=dec.name);obj.select_set(False)
    return obj

def tendril(name,points,radii,bone,glow=False,sides=8):
    p=[];faces=[]
    for i,point in enumerate(points):
        tangent=points[min(i+1,len(points)-1)]-points[max(0,i-1)];tangent/=np.linalg.norm(tangent)
        axis=np.cross(tangent,v(0,0,1));axis/=max(1e-7,np.linalg.norm(axis));other=np.cross(tangent,axis)
        for j in range(sides):
            a=j*math.tau/sides;p.append(point+radii[i]*(math.cos(a)*axis+math.sin(a)*other*(.65 if not glow else 1)))
    for i in range(len(points)-1):
        for j in range(sides):a=i*sides+j;c=i*sides+(j+1)%sides;faces.append((a,c,c+sides,a+sides))
    faces.extend([tuple(reversed(range(sides))),tuple((len(points)-1)*sides+j for j in range(sides))])
    p=np.array(p);obj=b.obj_mesh(name,p,faces,np.tile(weight(bone),(len(p),1)),KIND,uv=[project(x) for x in p],tag='glow' if glow else 'body')
    return obj

def crown():
    objects=[]
    for s in [-1,1]:
        points=[v(s*x,y,z) for x,y,z in [(.07,1.87,.01),(.15,1.98,0),(.23,2.10,.015),(.22,2.22,.045),(.15,2.32,.065)]]
        objects.append(tendril('crown_bone_'+str(s),points,[.07,.075,.058,.032,.002],'head'))
        for i in range(3):
            y=1.98+i*.065;x=.15+i*.032
            objects.append(tendril('crown_barb', [v(s*x,y,0),v(s*(x+.07),y+.025,.01),v(s*(x+.08),y+.09,.015)],[.032,.024,.001],'head'))
    for i in range(4):
        y=2.06+i*.057;radius=.22 if i<3 else .18
        points=[v(x,y-.06*(1-(x/radius)**2),-.022) for x in np.linspace(-radius,radius,12)]
        objects.append(tendril('neural_crown',points,[.0035]*12,'head',True,5))
    objects.append(tendril('psychic_fissure',[v(0,y,z) for y,z in [(1.80,-.087),(1.86,-.092),(1.93,-.080),(2.04,-.012)]],[.005,.009,.008,.002],'head',True,6))
    for s in [-1,1]:
        objects.append(tendril('sternum_nerve',[v(0,1.40,-.106),v(s*.035,1.49,-.116),v(s*.13,1.52,-.088)],[.003,.005,.001],'chest',True,5))
        side='L' if s==1 else 'R';a,z=REST['hand'+side]
        objects.append(tendril('palm_nerve',[a+v(0,0,-.03),(a+z)*.5+v(0,0,-.032),z+v(0,.02,-.025)],[.002,.005,.001],'hand'+side,True,5))
    return objects

def shroud():
    objects=[]
    # Long tapered organic layers, weighted to ribs and pelvis. A thin closed
    # volume gives both sides correct lighting, with no doubled zero normals.
    for i in range(11):
        angle=(-.15+i/10*math.pi*1.3);x=math.cos(angle)*.24;z=.035+math.sin(angle)*.14
        if z<-.025:continue
        end=.30+(i%3)*.12;p=[];faces=[];weights=[]
        for k in range(9):
            t=k/8;y=1.57*(1-t)+end*t;spread=1+.7*math.sin(t*math.pi);cx=x*spread;cz=z+.14*t
            width=(.066*(1-t)+.002)*(1+.12*math.sin(t*22+i))
            for dx,dz in [(-width,-.006),(width,-.006),(width,.006),(-width,.006)]:
                p.append(v(cx+dx,y,cz+dz));w=weight('chest')*(1-t)+weight('hips')*t;weights.append(w)
        for k in range(8):
            for j in range(4):a=k*4+j;c=k*4+(j+1)%4;faces.append((a,c,c+4,a+4))
        faces.extend([(3,2,1,0),(32,33,34,35)])
        objects.append(b.obj_mesh('organic_shroud_'+str(i),p,faces,np.array(weights),KIND,uv=[project(q,True) for q in p]))
    for s in [-1,1]:
        for i in range(3):
            objects.append(tendril('shoulder_ridge',[v(s*.10,1.57,.04+i*.025),v(s*.25,1.61-i*.014,.02+i*.025),v(s*(.37+.025*i),1.49-i*.035,.04+i*.04)],[.03,.04,.001],'chest'))
    return objects

def ik(a,target,l1,l2,pole):
    delta=target-a;d=np.linalg.norm(delta);axis=delta/max(d,1e-7);d=np.clip(d,abs(l1-l2)+.002,l1+l2-.002);end=a+axis*d
    side=pole-axis*np.dot(pole,axis);side/=max(np.linalg.norm(side),1e-7)
    along=(l1*l1-l2*l2+d*d)/(2*d);return a+axis*along+side*math.sqrt(max(0,l1*l1-along*along)),end

def pose(clip,u):
    phase=math.tau*u;moving=clip in ['walk','run'];run=clip=='run'
    r={};shift=v(.009*math.sin(phase) if moving else 0,.005*math.sin(phase),0)
    end=REST['hips'][0]+shift
    for name in ['hips','spine','chest','neck','head']:
        a,z=REST[name];length=np.linalg.norm(z-a);axis=v(0,1,-.06 if name in ['chest','neck'] else .02);axis/=np.linalg.norm(axis)
        r[name]=(end,end+axis*length);end=r[name][1]
    for side,s in [('L',1),('R',-1)]:
        a=phase+(0 if s==1 else math.pi);swing=math.sin(a) if moving else 0
        shoulder=r['chest'][1]+v(s*.22,-.08,0)
        hand=v(s*.31,.93,.01+.07*swing)+shift
        if clip in ['cast','channel']:
            blend=b.smooth(0,.7,u) if clip=='cast' else 1
            desired=shoulder+v(s*.07,.20,-.36) if s==1 else shoulder+v(s*.04,-.02,-.50)
            hand=hand*(1-blend)+desired*blend
        if clip=='attack':
            wind=b.smooth(0,.28,u)*(1-b.smooth(.3,.57,u));strike=b.smooth(.28,.60,u)*(1-b.smooth(.65,1,u))
            if s==1:hand=shoulder+v(.09-.29*strike,-.40+.34*wind,.15*wind-.55*strike)
        l1=np.linalg.norm(REST['arm'+side][1]-REST['arm'+side][0]);l2=np.linalg.norm(REST['forearm'+side][1]-REST['forearm'+side][0])
        elbow,hand=ik(shoulder,hand,l1,l2,v(s*.6,.08,.45));r['arm'+side]=(shoulder,elbow);r['forearm'+side]=(elbow,hand)
        tip=v(s*.015,-.13,-.07);tip/=np.linalg.norm(tip);r['hand'+side]=(hand,hand+tip*np.linalg.norm(REST['hand'+side][1]-REST['hand'+side][0]))
        hip=r['hips'][0]+v(s*.115,0,0);stride=.29 if run else .19
        foot=v(s*.155,.105+max(0,swing)*(.12 if run else .055),stride*math.cos(a) if moving else 0)
        l1=np.linalg.norm(REST['thigh'+side][1]-REST['thigh'+side][0]);l2=np.linalg.norm(REST['shin'+side][1]-REST['shin'+side][0])
        knee,foot=ik(hip,foot,l1,l2,v(s*.02,.05,-1));r['thigh'+side]=(hip,knee);r['shin'+side]=(knee,foot)
        direction=REST['foot'+side][1]-REST['foot'+side][0];r['foot'+side]=(foot,foot+direction)
    if clip=='death':
        matrix=np.array(Matrix.Rotation(b.smooth(.05,.85,u)*1.55,3,'X'));pivot=v(0,.12,0)
        for key,(a,z) in list(r.items()):r[key]=(matrix@(a-pivot)+pivot,matrix@(z-pivot)+pivot)
    return r

def main():
    bpy.context.preferences.filepaths.save_version=0;bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
    objects=[body()]+crown()+shroud();skeleton=b.armature(KIND,REST,objects)
    p,tex,w,indices,n=b.collect(objects);nv=len(p)
    clips=[('idle',3,True,25),('walk',1.15,True,29),('run',.72,True,29),('attack',.64,False,25),('cast',.38,False,17),('channel',2,True,29),('death',1.5,False,37)]
    assert nv<16384 and len(indices)<98304,(nv,len(indices))
    out=bytearray(b'BWMESH01'+struct.pack('<III',nv,len(indices),len(clips)))+tex.astype('<f4').tobytes()+indices.astype('<u4').tobytes()
    dtype=np.dtype([('p','<u2',3),('n','<i2',3)]);bounds={};length_error=0
    for clip,seconds,loop,frames in clips:
        positions=[];normals=[];skeleton.animation_data_create();action=bpy.data.actions.new(KIND+'_'+clip);skeleton.animation_data.action=action
        for f in range(frames):
            posed=pose(clip,f/(frames-1));q=b.skin(p,w,REST,posed);nn=np.zeros_like(n)
            for key,i in b.INDEX.items():
                a,z=REST[key];aa,zz=posed[key];length_error=max(length_error,abs(np.linalg.norm(z-a)-np.linalg.norm(zz-aa)))
                m,t=b.transform(a,z,aa,zz);nn+=(n@np.linalg.inv(m))*w[:,i,None]
                pb=skeleton.pose.bones[key];mat=Matrix.Identity(4)
                for row in range(3):
                    for col in range(3):mat[row][col]=m[row,col]
                    mat[row][3]=t[row]
                pb.matrix=mat@skeleton.data.bones[key].matrix_local;pb.keyframe_insert('location',frame=f+1);pb.keyframe_insert('rotation_quaternion',frame=f+1);pb.keyframe_insert('scale',frame=f+1)
            q[:,1]-=min(0,q[:,1].min()-.012);nn/=np.maximum(1e-8,np.linalg.norm(nn,axis=1))[:,None]
            positions.append(q);normals.append(nn)
        track=skeleton.animation_data.nla_tracks.new();track.name=clip;track.strips.new(clip,1,action);track.mute=True
        q=np.array(positions);nn=np.array(normals);low=q.min((0,1))-.001;span=q.max((0,1))-low+.001;bounds[clip]=[low.tolist(),(low+span).tolist()]
        packed=np.zeros((frames,nv),dtype=dtype);packed['p']=np.rint((q-low)/span*65535).astype('<u2');packed['n']=np.rint(nn*32767).astype('<i2')
        out.extend(struct.pack('<16sfII6f',clip.encode(),seconds,frames,int(loop),*low,*span));out.extend(packed.tobytes())
    assert length_error<1e-6,length_error
    (OUT/(KIND+'.bwm')).write_bytes(out)
    report={'vertices':nv,'triangles':len(indices)//3,'clips':[c[0] for c in clips],'bytes':len(out),'sha256':hashlib.sha256(out).hexdigest(),'bounds':bounds,'max_bone_length_error':length_error,'texture':'textures/mind_controller_body.png','authoring':'tools/infected_mind/mind_controller.blend','source':'CC0 MakeHuman continuous anatomy; original sculpt, reference UV mapping, crown, neural strands, shroud and fixed-length animations'}
    (OUT/(KIND+'.json')).write_text(json.dumps(report,indent=2)+'\n')
    skeleton.animation_data.action=bpy.data.actions[KIND+'_idle'];bpy.context.scene.frame_set(1)
    bpy.context.scene['coordinates']='metres; Y up; face -Z'
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE/(KIND+'.blend')),compress=True)
    print(json.dumps(report),flush=True)
if __name__=='__main__':main()
