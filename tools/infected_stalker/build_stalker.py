"""Author and bake the Ceiling Stalker. Blender 4.5; no runtime dependency.

Continuous CC0 MakeHuman anatomy, original generated reference projection,
original sculpt and fixed-length two-bone limb animation. The original bitmap
is never edited. Output is the engine's real animated BWM mesh, not a billboard.
"""
from pathlib import Path
import sys, math, json, struct, hashlib, wave
import bpy
import numpy as np
from mathutils import Matrix

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/infected_bodies'))
import build_bodies as b
OUT=ROOT/'assets/extraction/creatures'
HERE=Path(__file__).resolve().parent
v=b.v

def rest():
    r=b.rest_bones('stalker')
    for side,s in [('L',1),('R',-1)]:
        shoulder=v(s*.19,1.53,0);elbow=v(s*.38,1.10,0);wrist=v(s*.57,.68,-.02)
        r['arm'+side]=(shoulder,elbow);r['forearm'+side]=(elbow,wrist)
        r['hand'+side]=(wrist,wrist+v(s*.035,-.22,-.04))
    return r
REST=rest()

def ik(a,target,l1,l2,pole):
    delta=target-a;d=np.linalg.norm(delta);axis=delta/max(d,1e-7)
    d=np.clip(d,abs(l1-l2)+.002,l1+l2-.002);end=a+axis*d
    side=pole-axis*np.dot(pole,axis);side/=max(np.linalg.norm(side),1e-7)
    along=(l1*l1-l2*l2+d*d)/(2*d);bend=math.sqrt(max(0,l1*l1-along*along))
    return a+axis*along+side*bend,end

def pose(clip,u):
    r={};phase=u*math.tau;moving=clip in ('walk','run','ceiling')
    stride=.13 if clip!='run' else .19
    breath=.006*math.sin(phase);hip=v(0,.61+breath,.25)
    r['hips']=(hip,hip+v(0,.08,-.115))
    r['spine']=(r['hips'][1],v(0,.68+breath,-.12))
    r['chest']=(r['spine'][1],v(0,.71+breath,-.30))
    r['neck']=(r['chest'][1],v(0,.79+breath,-.40))
    r['head']=(r['neck'][1],v(0,.96+breath,-.45))
    for side,s in [('L',1),('R',-1)]:
        a=phase+(0 if s==1 else math.pi);swing=math.sin(a) if moving else 0
        shoulder=v(s*.17,.68+breath,-.23)
        hand=v(s*.31,.105+max(0,swing)*.10,-.40+(stride*math.cos(a) if moving else 0))
        if clip in ('attack','pounce'):
            wind=b.smooth(0,.3,u)*(1-b.smooth(.3,.6,u));strike=b.smooth(.28,.58,u)*(1-b.smooth(.66,1,u))
            hand=lerp(hand,shoulder+v(s*.12,-.12,-.64),strike)
            hand+=v(0,.16*wind,.17*wind)
        if clip=='inhale':hand+=v(0,.035*math.sin(u*math.pi),.04*math.sin(u*math.pi))
        if clip=='recover':hand+=v(0,0,.10*(1-u))
        l1=np.linalg.norm(REST['arm'+side][1]-REST['arm'+side][0]);l2=np.linalg.norm(REST['forearm'+side][1]-REST['forearm'+side][0])
        elbow,hand=ik(shoulder,hand,l1,l2,v(s*.35,.18,.8))
        r['arm'+side]=(shoulder,elbow);r['forearm'+side]=(elbow,hand)
        tipdir=v(s*.02,-.13,-.17);tipdir/=np.linalg.norm(tipdir)
        r['hand'+side]=(hand,hand+tipdir*np.linalg.norm(REST['hand'+side][1]-REST['hand'+side][0]))
        a+=math.pi;swing=math.sin(a) if moving else 0
        thigh=hip+v(s*.10,0,0);foot=v(s*.22,.105+max(0,swing)*.11,.48+(stride*math.cos(a) if moving else 0))
        if clip=='pounce':foot+=v(0,.12,-.05)
        l1=np.linalg.norm(REST['thigh'+side][1]-REST['thigh'+side][0]);l2=np.linalg.norm(REST['shin'+side][1]-REST['shin'+side][0])
        knee,foot=ik(thigh,foot,l1,l2,v(s*.7,.1,-.5))
        r['thigh'+side]=(thigh,knee);r['shin'+side]=(knee,foot)
        r['foot'+side]=(foot,foot+v(0,-.06,-.18))
    if clip=='death':
        angle=b.smooth(.05,.85,u)*1.5;matrix=np.array(Matrix.Rotation(angle,3,'Z'));pivot=v(0,.12,0)
        for k,(a,z) in list(r.items()):r[k]=(matrix@(a-pivot)+pivot,matrix@(z-pivot)+pivot)
    return r
def lerp(a,z,t):return a+(z-a)*t

def uv(p,w,back):
    # Joint-aware projection onto the unchanged two-view sheet. Separate front
    # and rear UV islands preserve a real face, shoulder blades and tendons.
    cx=(380,1150)[back]
    joints={'hip':(0,440),'spine':(0,370),'chest':(0,240),'neck':(0,170),'head':(0,115),'top':(0,10),
            'shoulder':(90,200),'elbow':(163,370),'wrist':(217,535),'hand':(247,650),
            'thigh':(53,450),'knee':(75,670),'ankle':(94,900),'foot':(109,990)}
    pairs={'hips':('hip','spine'),'spine':('spine','chest'),'chest':('chest','neck'),'neck':('neck','head'),'head':('head','top')}
    for side,s in [('L',1),('R',-1)]:
        for key,a,z in [('arm','shoulder','elbow'),('forearm','elbow','wrist'),('hand','wrist','hand'),('thigh','thigh','knee'),('shin','knee','ankle'),('foot','ankle','foot')]:pairs[key+side]=(a,z)
    result=np.zeros(2)
    for name,i in b.INDEX.items():
        if w[i]<1e-7:continue
        a,z=REST[name];axis=z-a;length=np.linalg.norm(axis);unit=axis/length
        t=np.dot(p-a,unit)/length;side=np.array([unit[1],-unit[0],0]);side/=max(1e-5,np.linalg.norm(side))
        sidecoord=np.dot(p-a,side);q0=np.array(joints[pairs[name][0]],float);q1=np.array(joints[pairs[name][1]],float)
        sign=-1 if name.endswith('R') else 1;q0[0]*=sign;q1[0]*=sign
        q=q0+(q1-q0)*t
        # Keep the head's eyes/mouth geometry mapped without exaggerated ears.
        q[0]+=sidecoord*(360 if name=='head' else 310)
        q[0]=cx+q[0]*(-1 if back else 1);result+=q*w[i]
    return b.surface_uv('stalker',result,back)

def body():
    polys=[tuple(reversed(f)) for group,f in b.faces if group=='body']
    used=sorted({i for f in polys for i in f});remap={old:i for i,old in enumerate(used)}
    p=np.array([b.coord(b.source[i]) for i in used]);w=b.SW[used]
    p=b.skin(p,w,b.source_bones,REST)
    for i,x in enumerate(p):
        torso=math.exp(-((x[1]-1.31)/.23)**2)*math.exp(-(x[0]/.22)**6)
        x[0]*=1-.18*torso;x[2]*=1-.12*torso
        if x[2]<0:x[2]-=.005*torso*math.sin((x[1]-1.1)*100)
        # Gaunt coherent skull and slack lower jaw, connected to its own neck.
        if w[i,b.INDEX['head']]>.5:
            x[0]*=.86
            if x[2]<-.025 and 1.72<x[1]<1.82:
                amount=math.sin((x[1]-1.72)/.10*math.pi);x[1]-=.045*amount;x[2]-=.018*amount
    obj=b.obj_mesh('stalker_continuous_anatomy',p,[tuple(remap[i] for i in f) for f in polys],w,'stalker',uv=[(0,0)]*len(p))
    for poly in obj.data.polygons:
        for loop in poly.loop_indices:
            i=obj.data.loops[loop].vertex_index;obj.data.uv_layers.active.data[loop].uv=uv(p[i],w[i],poly.normal.z>0)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    dec=obj.modifiers.new('Game anatomical topology','DECIMATE');dec.ratio=.48;bpy.ops.object.modifier_apply(modifier=dec.name);obj.select_set(False)
    return obj

def sounds():
    # Original non-clipping mono Foley. No external recording or license burden.
    rng=np.random.default_rng(81283);sr=44100;folder=ROOT/'assets/sfx';folder.mkdir(exist_ok=True)
    for name,seconds in [('stalker_inhale',.48),('stalker_scratch',.46),('stalker_heart',.48)]:
        t=np.arange(int(sr*seconds))/sr;noise=rng.normal(size=len(t))
        if name=='stalker_inhale':
            noise=np.convolve(noise,np.ones(9)/9,mode='same');signal=(noise*.72+.18*np.sin(2*math.pi*(120*t+160*t*t)))*np.sin(math.pi*t/seconds)**.8
        elif name=='stalker_scratch':
            high=noise-np.convolve(noise,np.ones(15)/15,mode='same');env=(np.sin(2*math.pi*7*t)**8)*np.sin(math.pi*t/seconds)**2;signal=high*env*.55
        else:
            signal=np.zeros(len(t))
            for at,gain in [(0,.7),(.18,.45)]:
                d=np.maximum(0,t-at);signal+=gain*np.sin(2*math.pi*(62*d-12*d*d))*np.exp(-35*d)*(t>=at)
        signal*=np.minimum(1,t/.012)*np.minimum(1,(seconds-t)/.025)
        signal/=max(1,np.max(np.abs(signal))/.70)
        with wave.open(str(folder/(name+'_0.wav')),'wb') as f:f.setparams((1,2,sr,len(t),'NONE','not compressed'));f.writeframes(np.rint(signal*32767).astype('<i2').tobytes())

def main():
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
    objects=[body()];skeleton=b.armature('stalker',REST,objects)
    p,tex,w,indices,n=b.collect(objects);nv=len(p)
    clips=[('idle',3,True,25),('walk',.88,True,29),('run',.58,True,29),('ceiling',.78,True,29),('attack',.55,False,25),('inhale',.24,False,15),('pounce',.8,False,25),('recover',.7,False,21),('death',1.2,False,33)]
    assert nv<16384 and len(indices)<98304
    out=bytearray(b'BWMESH01'+struct.pack('<III',nv,len(indices),len(clips)))+tex.astype('<f4').tobytes()+indices.astype('<u4').tobytes()
    dtype=np.dtype([('p','<u2',3),('n','<i2',3)]);bounds={}
    for clip,seconds,loop,frames in clips:
        positions=[];normals=[];skeleton.animation_data_create();action=bpy.data.actions.new('stalker_'+clip);skeleton.animation_data.action=action
        for f in range(frames):
            posed=pose(clip,f/(frames-1));q=b.skin(p,w,REST,posed);nn=np.zeros_like(n)
            for key,i in b.INDEX.items():
                m,t=b.transform(*REST[key],*posed[key]);nn+=(n@np.linalg.inv(m))*w[:,i,None]
                pb=skeleton.pose.bones[key];mat=Matrix.Identity(4)
                for row in range(3):
                    for col in range(3):mat[row][col]=m[row,col]
                    mat[row][3]=t[row]
                pb.matrix=mat@skeleton.data.bones[key].matrix_local
                pb.keyframe_insert('location',frame=f+1);pb.keyframe_insert('rotation_quaternion',frame=f+1);pb.keyframe_insert('scale',frame=f+1)
            q[:,1]-=min(0,q[:,1].min()-.012)
            nn/=np.maximum(1e-8,np.linalg.norm(nn,axis=1))[:,None]
            positions.append(q);normals.append(nn)
        track=skeleton.animation_data.nla_tracks.new();track.name=clip;track.strips.new(clip,1,action);track.mute=True
        q=np.array(positions);nn=np.array(normals);low=q.min((0,1))-.001;span=q.max((0,1))-low+.001;bounds[clip]=[low.tolist(),(low+span).tolist()]
        packed=np.zeros((frames,nv),dtype=dtype);packed['p']=np.rint((q-low)/span*65535).astype('<u2');packed['n']=np.rint(nn*32767).astype('<i2')
        out.extend(struct.pack('<16sfII6f',clip.encode(),seconds,frames,int(loop),*low,*span));out.extend(packed.tobytes())
    (OUT/'stalker.bwm').write_bytes(out)
    report={'vertices':nv,'triangles':len(indices)//3,'clips':[c[0] for c in clips],'bytes':len(out),'sha256':hashlib.sha256(out).hexdigest(),'bounds':bounds,'source':'CC0 MakeHuman anatomical mesh and skin weights; original sculpt, image reference and fixed-length limb animations','texture':'textures/stalker_body.png','authoring':'tools/infected_stalker/stalker.blend'}
    (OUT/'stalker.json').write_text(json.dumps(report,indent=2)+'\n')
    skeleton.animation_data.action=bpy.data.actions['stalker_idle'];bpy.context.scene.frame_set(1)
    bpy.context.scene['coordinates']='metres; Y up; face -Z; runtime surface alignment keeps camera upright'
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'stalker.blend'),compress=True)
    sounds();print(json.dumps(report),flush=True)
if __name__=='__main__':main()
