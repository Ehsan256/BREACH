"""Blender authoring and BWM baking for three complete Infected characters.

Uses CC0 MakeHuman anatomy/skin weights and original generated body references.
Retains the previously authored faces. No Thin Zombie body or animation is used.
Run with Blender --background --factory-startup --python this_file.py.
"""
from pathlib import Path
import sys, json, math, struct, hashlib
import bpy
import numpy as np
from mathutils import Vector, Matrix

ROOT=Path(__file__).resolve().parents[2]
OUT=Path(__file__).resolve().parent
ASSETS=ROOT/'assets/extraction/creatures'
sys.path.insert(0,str(ROOT/'tools/operator_assets'))
from export_heads import load_obj, target

TAU=math.tau
def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)
def v(x,y,z):return np.array([x,y,z],dtype=float)
def segment(a,b):return (np.array(a,dtype=float),np.array(b,dtype=float))
def transform(a,b,c,d):
    axis=b-a;length=np.linalg.norm(axis);axis/=length
    end=d-c;ratio=np.linalg.norm(end)/length
    r=np.array(Vector(axis).rotation_difference(Vector(end).normalized()).to_matrix())
    m=r@(np.eye(3)+(ratio-1)*np.outer(axis,axis))
    return m,c-m@a

source,faces=load_obj(OUT/'source/base.obj');source=np.array(source)
for i,delta in target(OUT/'source/caucasian-male-young.target').items():source[i]+=delta
rig=json.loads((OUT/'source/default.mhskel').read_text())
weights=json.loads((OUT/'source/default_weights.mhw').read_text())['weights']
def coord(p):return np.array([p[0]*.108,(p[1]+8.181)*.108,-p[2]*.108])
def joint(bone,end):return coord(source[rig['joints'][rig['bones'][bone][end]]].mean(0))
source_bones={
    'hips':segment(joint('spine05','head'),joint('spine04','head')),
    'spine':segment(joint('spine04','head'),joint('spine01','head')),
    'chest':segment(joint('spine01','head'),joint('neck01','head')),
    'neck':segment(joint('neck01','head'),joint('head','head')),
    'head':segment(joint('head','head'),joint('head','tail'))}
for side in ('L','R'):
    for name,a,b in [('arm','upperarm01','lowerarm01'),('forearm','lowerarm01','wrist'),('thigh','upperleg01','lowerleg01'),('shin','lowerleg01','foot')]:
        source_bones[name+side]=segment(joint(a+'.'+side,'head'),joint(b+'.'+side,'head'))
    source_bones['hand'+side]=segment(joint('wrist.'+side,'head'),joint('finger3-3.'+side,'tail'))
    source_bones['foot'+side]=segment(joint('foot.'+side,'head'),joint('toe3-3.'+side,'tail') if 'toe3-3.'+side in rig['bones'] else joint('foot.'+side,'tail')+v(0,0,-.12))
NAMES=list(source_bones);INDEX={k:i for i,k in enumerate(NAMES)}
def major(b):
    side=b[-1] if b.endswith(('.L','.R')) else ''
    for prefix,to in [('upperarm','arm'),('lowerarm','forearm'),('wrist','hand'),('finger','hand'),('metacarpal','hand'),('upperleg','thigh'),('lowerleg','shin'),('foot','foot'),('toe','foot')]:
        if b.startswith(prefix):return to+side
    if b.startswith(('neck','levator')):return 'neck'
    if b.startswith(('shoulder','clavicle','breast')) or b=='spine01':return 'chest'
    if b in ('spine02','spine03','spine04'):return 'spine'
    if b.startswith(('root','pelvis')) or b=='spine05':return 'hips'
    return 'head'
SW=np.zeros((len(source),len(NAMES)))
for bone,entries in weights.items():
    for i,w in entries:SW[i,INDEX[major(bone)]]+=w
SW/=np.maximum(1e-8,SW.sum(1,keepdims=True))

def rest_bones(kind):
    result={'hips':segment((0,.98,0),(0,1.12,0)),
            'spine':segment((0,1.12,0),(0,1.40,0)),
            'chest':segment((0,1.40,0),(0,1.61,0)),
            'neck':segment((0,1.61,0),(0,1.79,0)),
            'head':segment((0,1.79,0),(0,1.96,0))}
    for side,s in [('L',1),('R',-1)]:
        shoulder=v(s*.22,1.53,0);elbow=v(s*.36,1.21,-.015);wrist=v(s*.48,.93,-.025)
        result['arm'+side]=(shoulder,elbow);result['forearm'+side]=(elbow,wrist)
        result['hand'+side]=(wrist,v(s*.52,.77,-.045))
        hip=v(s*.115,.98,0);knee=v(s*.145,.54,-.025);ankle=v(s*.175,.105,.015)
        result['thigh'+side]=(hip,knee);result['shin'+side]=(knee,ankle)
        result['foot'+side]=(ankle,v(s*.175,.045,-.19))
    return result

def skin(p,w,rest,posed):
    out=np.zeros_like(p)
    for k,i in INDEX.items():
        m,t=transform(*rest[k],*posed[k]);out+=(p@m.T+t)*w[:,i,None]
    return out

def pose(kind,clip,u):
    b=rest_bones(kind);phase=TAU*u
    moving=clip in ('walk','run');run=clip=='run'
    gait=phase if moving else 0
    breathe=math.sin(phase)*.006 if clip=='idle' else 0
    shift=v(0,breathe,0)
    if kind=='harpy':
        hip=v(0,.68,.25);chest=v(0,.85,-.12);neck=v(0,.94,-.28);head=v(0,1.04,-.34)
        if moving:shift+=v(.018*math.sin(gait),.018*math.cos(gait*2),0)
        b['hips']=(hip,hip+v(0,.10,-.05));b['spine']=(b['hips'][1],chest)
        b['chest']=(chest,neck);b['neck']=(neck,head);b['head']=(head,head+v(0,.17,-.015))
        for side,s in [('L',1),('R',-1)]:
            a=gait+(0 if s==1 else math.pi);swing=math.sin(a) if moving else 0
            # Diagonal supports alternate; stance stays planted while the
            # opposite hand/rear foot clear the floor in a controlled arc.
            stride=.22 if run else .16;lift=max(0,swing)*(.11 if run else .075)
            hand=v(s*.29,.115+lift,-.48+stride*math.cos(a) if moving else -.48)
            shoulder=chest+v(s*.20,0,0);elbow=(shoulder+hand)*.5+v(s*.06,.03,.08)
            b['arm'+side]=(shoulder,elbow);b['forearm'+side]=(elbow,hand);b['hand'+side]=(hand,hand+v(s*.018,-.07,-.15))
            a+=math.pi;swing=math.sin(a) if moving else 0
            foot=v(s*.19,.105+max(0,swing)*.11,.40+stride*math.cos(a) if moving else .40)
            thigh=hip+v(s*.13,0,0);knee=(thigh+foot)*.5+v(s*.10,.02,-.12)
            b['thigh'+side]=(thigh,knee);b['shin'+side]=(knee,foot);b['foot'+side]=(foot,foot+v(0,-.06,-.17))
    else:
        is_knight=kind=='knightmare'
        pulse=(.5+.5*math.sin(gait*2))**6 if moving else .12*math.sin(phase)
        lean=-.025 if is_knight else -.09
        shift+=v(.025*math.sin(gait) if moving else 0,(-.025*pulse if is_knight else .024*math.cos(gait*2)) if moving else 0,0)
        b['chest']=(v(.025 if is_knight else 0,1.39,lean),v(-.025 if is_knight else 0,1.60,lean-.025))
        b['spine']=(b['spine'][0],b['chest'][0]);b['neck']=(b['chest'][1],v(.022 if is_knight else 0,1.78,lean-.025))
        b['head']=(b['neck'][1],b['neck'][1]+v(-.035 if is_knight else 0,.17,0))
        for side,s in [('L',1),('R',-1)]:
            a=gait+(0 if s==1 else math.pi);swing=math.sin(a) if moving else 0
            stride=(.18 if is_knight else .25)*(1.3 if run else 1)
            foot=v(s*.15,.105+max(0,swing)*(.045 if is_knight else .19),stride*math.cos(a) if moving else 0)
            hip=v(s*.115,.98,0);knee=(hip+foot)*.5+v(0,.015,-.09-abs(swing)*(.04 if is_knight else .08))
            b['thigh'+side]=(hip,knee);b['shin'+side]=(knee,foot);b['foot'+side]=(foot,foot+v(0,-.06,-.19))
            shoulder=b['chest'][1]+v(s*.20,(-.055 if s==1 else .025) if is_knight else -.07,.015)
            if is_knight:
                elbow=v(s*(.27+.025*pulse),1.13+(s*.07),.01-.035*swing)
                hand=v(s*.25,.79+s*.06,-.10+.06*swing)
                tip=hand+v(s*.025,-.17,-.04)
            else:
                elbow=v(s*.30,1.21,0+.045*swing);hand=v(s*.23,1.18,-.29+.05*swing);tip=hand+v(0,-.13,-.13)
            b['arm'+side]=(shoulder,elbow);b['forearm'+side]=(elbow,hand);b['hand'+side]=(hand,tip)
    # All attacks connect at phase .60, the engine's authoritative release.
    if clip in ('attack','heavy','slam','charge','spit','scream'):
        wind=smooth(0,.32,u)*(1-smooth(.32,.58,u));strike=smooth(.30,.60,u)*(1-smooth(.62,1,u))
        side='L';shoulder=b['armL'][0]
        hand=shoulder+v(.16-.45*strike,.18*wind-.18*strike,.22*wind-.85*strike)
        elbow=(shoulder+hand)*.5+v(.14,.04,.03)
        b['armL']=(shoulder,elbow);b['forearmL']=(elbow,hand);b['handL']=(hand,hand+v(-.03,-.10,-.13))
        shift+=v(-.025*strike,0,-.10*strike)
    if clip=='lunge':
        if kind=='harpy':
            # Compact airborne torso with four limbs tucked out of the floor.
            for k,(a,z) in list(b.items()):b[k]=(a+v(0,.30,0),z+v(0,.30,0))
            for side,s in [('L',1),('R',-1)]:
                a=b['arm'+side][0];elbow=a+v(s*.22,-.05,.04);hand=elbow+v(s*.13,-.22,-.08)
                b['arm'+side]=(a,elbow);b['forearm'+side]=(elbow,hand);b['hand'+side]=(hand,hand+v(s*.03,-.12,-.03))
        else:
            a=b['armL'][0];elbow=a+v(.15,.19,-.14);hand=elbow+v(0,.26,-.06)
            b['armL']=(a,elbow);b['forearmL']=(elbow,hand);b['handL']=(hand,hand+v(0,.12,-.04))
    if clip=='vault' and kind=='knightmare':
        # Fold the legs and hinge the spine forward. Bone transforms keep the
        # weighted head, wrists, elbows and mantle attached during window entry.
        axis=v(0,math.cos(1.12),-math.sin(1.12))
        hip=v(0,.46,.18);end=hip+axis*.14;b['hips']=(hip,end)
        for name,length in [('spine',.27),('chest',.21),('neck',.18),('head',.17)]:
            start=end;end=start+axis*length;b[name]=(start,end)
        for side,sign in [('L',1),('R',-1)]:
            thigh=hip+v(sign*.115,0,0);knee=thigh+v(sign*.025,-.09,-.43)
            ankle=knee+v(sign*.015,-.29,.30)
            b['thigh'+side]=(thigh,knee);b['shin'+side]=(knee,ankle)
            b['foot'+side]=(ankle,ankle+v(0,-.04,-.18))
            shoulder=b['chest'][1]+v(sign*.20,-.025,.01)
            elbow=shoulder+v(sign*.08,-.24,-.12);hand=elbow+v(-sign*.06,.13,-.20)
            b['arm'+side]=(shoulder,elbow);b['forearm'+side]=(elbow,hand);b['hand'+side]=(hand,hand+v(0,-.04,-.16))
        shift=v(0,0,.008*math.sin(phase))
    for k,(a,z) in list(b.items()):b[k]=(a+shift,z+shift)
    if clip=='death':
        fall=smooth(.08,.83,u);angle=fall*1.51
        r=np.array(Matrix.Rotation(angle,3,'Z' if kind=='harpy' else 'X'));pivot=v(0,.08,0)
        for k,(a,z) in list(b.items()):b[k]=(r@(a-pivot)+pivot,r@(z-pivot)+pivot)
    return b

SURFACE_ROWS={}
def surface_uv(kind,q,back):
    # Keep the original bitmap unchanged. Constrain texture coordinates to its
    # actual coloured silhouette, rather than wrapping neutral sheet background
    # onto narrow ankles/fingers. Insets also protect lower mip levels.
    if kind not in SURFACE_ROWS:
        image=bpy.data.images.load(str(ASSETS/'textures'/(kind+'_body.png')),check_existing=True)
        width,height=image.size;pixels=np.empty(width*height*4,dtype=np.float32);image.pixels.foreach_get(pixels)
        color=pixels.reshape(height,width,4)[::-1,:,:3]
        mask=np.ptp(color,axis=2)>.012;rows=[]
        for row in mask:
            halves=[]
            for start,end in ((0,width//2),(width//2,width)):
                columns=np.flatnonzero(row[start:end])+start
                groups=np.split(columns,np.flatnonzero(np.diff(columns)>5)+1)
                spans=[]
                for group in groups:
                    if len(group)<8:continue
                    lo,hi=int(group[0]),int(group[-1]);inset=min(5,(hi-lo)*.22)
                    spans.append((lo+inset,hi-inset))
                halves.append(spans)
            rows.append(halves)
        SURFACE_ROWS[kind]=rows
    rows=SURFACE_ROWS[kind];y=int(np.clip(round(q[1]),0,len(rows)-1));spans=rows[y][back]
    if spans:
        lo,hi=min(spans,key=lambda ab:max(ab[0]-q[0],q[0]-ab[1],0))
        q[0]=np.clip(q[0],lo,hi)
    return tuple(q/np.array([1536,1024]))

def uv_body(kind,p,back,weights=None):
    if weights is not None:
        # Joint-to-joint projection matches the actual A-pose in each sheet.
        # A single whole-body scale samples background between the legs and
        # beside bent forearms. Narrow each local cross section slightly to
        # keep side surfaces inside real skin/cloth, including mip filtering.
        cx={'harpy':(384,1155),'knightmare':(410,1119),'teleporter':(429,1108)}[kind][back]
        joints={
          'harpy': {'hip':(0,470),'spine':(0,410),'chest':(0,270),'neck':(0,185),'head':(0,123),'top':(0,16),
                    'shoulder':(86,238),'elbow':(165,368),'wrist':(236,511),'hand':(259,588),
                    'thigh':(57,480),'knee':(83,674),'ankle':(112,885),'foot':(121,978)},
          'teleporter': {'hip':(0,465),'spine':(0,390),'chest':(0,266),'neck':(0,176),'head':(0,122),'top':(0,16),
                    'shoulder':(104,225),'elbow':(158,352),'wrist':(215,485),'hand':(232,555),
                    'thigh':(57,480),'knee':(73,650),'ankle':(105,840),'foot':(110,975)},
          'knightmare': {'hip':(0,468),'spine':(0,399),'chest':(0,265),'neck':(0,176),'head':(0,115),'top':(0,16),
                    'shoulder':(105,225),'elbow':(145,345),'wrist':(200,481),'hand':(219,560),
                    'thigh':(48,495),'knee':(58,700),'ankle':(82,940),'foot':(89,995)}
        }[kind]
        refs={};pairs={'hips':('hip','spine'),'spine':('spine','chest'),'chest':('chest','neck'),'neck':('neck','head'),'head':('head','top')}
        for side,s in [('L',1),('R',-1)]:
            for key,a,b in [('arm','shoulder','elbow'),('forearm','elbow','wrist'),('hand','wrist','hand'),('thigh','thigh','knee'),('shin','knee','ankle'),('foot','ankle','foot')]:
                pairs[key+side]=(a,b)
        rest=rest_bones(kind);result=np.zeros(2)
        for bone,i in INDEX.items():
            if weights[i]<1e-6:continue
            a,b=rest[bone];axis=b-a;length=np.linalg.norm(axis);axis/=length
            side=np.array([-axis[1],axis[0],0]);side/=max(.001,np.linalg.norm(side))
            s=1 if bone.endswith('L') else -1 if bone.endswith('R') else 0
            aj,bj=pairs[bone];ra=np.array(joints[aj],dtype=float);rb=np.array(joints[bj],dtype=float)
            ra[0]*=s;rb[0]*=s;delta=rb-ra;pixels=np.linalg.norm(delta)
            tangent=np.array([delta[1],-delta[0]])/max(.001,pixels)
            q=ra+np.dot(p-a,axis)/length*delta+np.dot(p-a,side)*(pixels/length)*.70*tangent
            q[0]=cx+q[0]*(-1 if back else 1)
            result+=q*weights[i]
        return tuple(result/np.array([1536,1024])) if kind=='knightmare' else surface_uv(kind,result,back)
    anchors=[(0,.982),(.12,.91),(.55,.66),(.98,.445),(1.20,.34),(1.53,.205),(1.70,.15),(1.96,.016)]
    y=float(np.interp(p[1],[a for a,b in anchors],[b for a,b in anchors]))
    centre={'harpy':(.25,.75),'knightmare':(.266,.728),'teleporter':(.279,.721)}[kind][back]
    width=.28 if kind=='harpy' else .265
    return (centre+(-1 if back else 1)*p[0]*width,y)

def material(kind,face=False,glow=False):
    name=kind+('_glow' if glow else '_face' if face else '_body')
    if name in bpy.data.materials:return bpy.data.materials[name]
    mat=bpy.data.materials.new(name);mat.use_nodes=True
    shader=mat.node_tree.nodes.get('Principled BSDF');shader.inputs['Roughness'].default_value=.96
    if glow:
        shader.inputs['Base Color'].default_value=(.3,.001,.001,1);shader.inputs['Emission Color'].default_value=(1,.001,.001,1);shader.inputs['Emission Strength'].default_value=2
    else:
        tex=mat.node_tree.nodes.new('ShaderNodeTexImage');tex.image=bpy.data.images.load(str(ASSETS/'textures'/(name+'.png')),check_existing=True);tex.image.pack()
        coords=mat.node_tree.nodes.new('ShaderNodeTexCoord');flip=mat.node_tree.nodes.new('ShaderNodeVectorMath');flip.operation='MULTIPLY_ADD';flip.inputs[1].default_value=(1,-1,1);flip.inputs[2].default_value=(0,1,0)
        mat.node_tree.links.new(coords.outputs['UV'],flip.inputs[0]);mat.node_tree.links.new(flip.outputs[0],tex.inputs[0]);mat.node_tree.links.new(tex.outputs['Color'],shader.inputs['Base Color'])
    return mat

def obj_mesh(name,positions,polys,W,kind,uv=None,tag='body'):
    if 'mantle' in name or 'hood' in name:
        # Separate the two sides of fabric before calculating smooth normals.
        # Opposite faces sharing vertices cancel into zero/patchy lighting.
        count=len(positions);front=polys[::2]
        positions=np.concatenate([positions,positions]);W=np.concatenate([W,W])
        polys=front+[tuple(i+count for i in reversed(face)) for face in front]
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(positions,[],polys);mesh.update()
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj);obj['surface']=tag
    obj.data.materials.append(material(kind,face=tag=='head',glow=tag=='glow'))
    for i,k in enumerate(NAMES):
        vg=obj.vertex_groups.new(name=k)
        for vtx,weight in enumerate(W[:,i]):
            if weight>.00001:vg.add([vtx],float(weight),'REPLACE')
    for poly in mesh.polygons:poly.use_smooth=True
    layer=mesh.uv_layers.new(name='ReferenceProjection')
    for poly in mesh.polygons:
        back=poly.normal.z>0
        for loop in poly.loop_indices:
            idx=mesh.loops[loop].vertex_index
            projected=None if 'mantle' in name or 'hood' in name else W[idx]
            layer.data[loop].uv=uv[idx] if uv is not None else uv_body(kind,positions[idx],back,projected)
    return obj

def body(kind,rest):
    # Continuous anatomical topology carries real shoulders, elbows, hands,
    # hips and knees; the character is not assembled from primitive segments.
    polys=[tuple(reversed(f)) for group,f in faces if group=='body' and all(source[i,1]<7.65 for i in f)]
    used=sorted({i for f in polys for i in f});remap={old:i for i,old in enumerate(used)}
    p=np.array([coord(source[i]) for i in used]);w=SW[used]
    p=skin(p,w,source_bones,rest)
    # Anatomical lean silhouette with shallow rib/tendon relief.
    for i,x in enumerate(p):
        torso=math.exp(-((x[1]-1.33)/.21)**2)*math.exp(-(x[0]/.21)**6)
        x[0]*=1-(.12 if kind=='knightmare' else .07)*torso
        if x[2]<0:x[2]-=.004*torso*math.sin((x[1]-1.1)*100)
    obj=obj_mesh(kind+'_anatomy',p,[tuple(remap[i] for i in f) for f in polys],w,kind)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    dec=obj.modifiers.new('Anatomical game topology','DECIMATE');dec.ratio=.42;bpy.ops.object.modifier_apply(modifier=dec.name);obj.select_set(False)
    return obj

def rigid_weights(n,bone):
    a=np.zeros((n,len(NAMES)));a[:,INDEX[bone]]=1;return a

def heads(kind):
    data=json.loads((ROOT/'tools/infected_heads'/(kind+'.head.json')).read_text())
    p=np.array(data['positions']);p[:,2]+=.225
    tex=np.array(data['uv']);tri=np.array(data['indices']).reshape(-1,3);result=[]
    for glow in (False,True):
        subset=tri[(tex[tri[:,0],0]<1.5)==glow]
        # The old head carried a long bridge fitted to a different hunched
        # torso. The new anatomical body supplies its own connected neck.
        # Keep the actual jaw/skull, overlap it with that neck at the jaw base.
        if not glow:subset=subset[np.all(p[subset,1]>=1.735,axis=1)]
        if not len(subset):continue
        used=sorted(set(subset.ravel()));remap={old:i for i,old in enumerate(used)};uv=tex[used].copy()
        if not glow:uv[:,0]-=2
        w=rigid_weights(len(used),'head')
        for i,idx in enumerate(used):
            t=smooth(1.65,1.76,p[idx,1]);w[i,INDEX['head']]=t;w[i,INDEX['neck']]=1-t
        result.append(obj_mesh(kind+('_emission' if glow else '_face'),p[used],[tuple(remap[i] for i in f) for f in subset],w,kind,uv,'glow' if glow else 'head'))
    return result

def details(kind,rest):
    result=[]
    def tube(name,points,radii,bone,tex=None):
        verts=[];polys=[]
        for row,(p,radius) in enumerate(zip(points,radii)):
            a=np.array(points[min(row+1,len(points)-1)])-points[max(0,row-1)];a/=max(1e-6,np.linalg.norm(a))
            side=np.cross(a,[0,1,0]);side/=max(.001,np.linalg.norm(side));up=np.cross(a,side)
            for col in range(8):verts.append(p+radius*(side*math.cos(col*TAU/8)+up*math.sin(col*TAU/8)))
            if row:
                for col in range(8):
                    a=(row-1)*8+col;b=(row-1)*8+(col+1)%8;polys.append((a,b,b+8,a+8))
        result.append(obj_mesh(name,verts,polys,rigid_weights(len(verts),bone),kind,tex))
    for side,s in [('L',1),('R',-1)]:
        # Individually fitted finger claws extend the actual weighted digits.
        m,t=transform(*source_bones['hand'+side],*rest['hand'+side])
        for f in range(1,6):
            name='finger%d-3.%s'%(f,side)
            if name not in rig['bones']:continue
            start=joint(name,'tail')@m.T+t;end=start+v(s*.006,-.052,-.027)
            pts=[start,start+v(0,-.022,-.003),end];tube(kind+'_claw_'+side+str(f),pts,[.010,.007,.0009],'hand'+side)
        if kind=='harpy':
            elbow,wrist=rest['forearm'+side]
            for j in range(5):
                p=elbow+(wrist-elbow)*(j/6+.12);tip=p+v(s*(.09-j*.012),.035,.02)
                tube('harpy_forearm_quill_'+side+str(j),[p,(p+tip)*.5,tip],[.016,.012,.001],'forearm'+side)
        if kind=='teleporter':
            for j in range(5):
                p=v(s*(.13+j*.023),1.57-j*.028,.055);tip=p+v(s*.07,.025,.09)
                tube('teleporter_shoulder_quill_'+side+str(j),[p,(p+tip)*.5,tip],[.018,.012,.001],'chest')
    if kind=='knightmare':
        verts=[];polys=[]
        for row in range(13):
            t=row/12;r=math.sin(.08+t*1.48)
            for col in range(33):
                a=.80+(TAU-1.60)*col/32
                verts.append([.15*r*math.sin(a),2.005-.35*t,-.156*r*math.cos(a)])
                if row and col:
                    i=(row-1)*33+col-1;polys.extend(((i,i+1,i+34,i+33),(i+33,i+34,i+1,i)))
        result.append(obj_mesh('knightmare_hood',verts,polys,rigid_weights(len(verts),'head'),kind))
        for s in (-1,1):
            verts=[];polys=[];w=[]
            for row in range(25):
                t=row/24
                for col in range(14):
                    u=col/13;x=s*(.035+.26*u+.11*t*u)
                    y=1.61-1.48*t+.08*(t**7)*(.5+.5*math.cos(u*9*math.pi))
                    z=.10+.045*math.cos(u*TAU*3)+.06*t
                    verts.append([x,y,z]);weights=rigid_weights(1,'chest')[0];weights[INDEX['chest']]=1-.55*t;weights[INDEX['hips']]=.55*t;w.append(weights)
                    if row and col:
                        i=(row-1)*14+col-1
                        if not (row>20 and (col+row)%7==0):polys.extend(((i,i+14,i+15,i+1),(i+1,i+15,i+14,i)))
            result.append(obj_mesh('knightmare_split_mantle_'+str(s),verts,polys,np.array(w),kind))
    return result

def collect(objects):
    p=[];uv=[];w=[];indices=[];normal=[]
    for obj in objects:
        mesh=obj.data;mesh.calc_loop_triangles();layer=mesh.uv_layers.active.data;table={}
        for tri in mesh.loop_triangles:
            for loop in tri.loops:
                i=mesh.loops[loop].vertex_index;t=tuple(layer[loop].uv);key=(i,tuple(round(x,6) for x in t))
                if key not in table:
                    table[key]=len(p);p.append(tuple(mesh.vertices[i].co));normal.append(tuple(mesh.vertices[i].normal))
                    tag=obj['surface'];uv.append([t[0]+(4 if tag=='glow' else 2 if tag=='head' else 0),t[1]])
                    weights=np.zeros(len(NAMES))
                    for g in mesh.vertices[i].groups:weights[INDEX[obj.vertex_groups[g.group].name]]=g.weight
                    if weights.sum()<1e-8:weights[INDEX['hips']]=1
                    w.append(weights/weights.sum())
                indices.append(table[key])
    return np.array(p),np.array(uv),np.array(w),np.array(indices),np.array(normal)

CLIPS=[('idle',3,True,25),('walk',1.1,True,33),('run',.7,True,33),('attack',1,False,33),('heavy',1.4,False,25),('charge',1,False,25),('spit',1.2,False,25),('scream',1.6,False,25),('slam',1.4,False,25),('lunge',1,False,25),('death',1.5,False,37)]

def armature(kind,rest,objects):
    data=bpy.data.armatures.new(kind+'_skeleton');obj=bpy.data.objects.new(kind+'_rig',data);bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True);bpy.ops.object.mode_set(mode='EDIT')
    for k,(a,b) in rest.items():bone=data.edit_bones.new(k);bone.head=a;bone.tail=b
    bpy.ops.object.mode_set(mode='OBJECT');obj.select_set(False)
    for mesh in objects:
        mod=mesh.modifiers.new('Character skinning','ARMATURE');mod.object=obj
    return obj

def bake(kind):
    rest=rest_bones(kind);objects=[body(kind,rest)]+heads(kind)+details(kind,rest)
    skeleton=armature(kind,rest,objects)
    p,uv,w,indices,n=collect(objects);nv=len(p)
    assert nv<=16384 and len(indices)<=98304,(kind,nv,len(indices))
    clips=CLIPS+([('vault',1,True,25)] if kind=='knightmare' else [])
    out=bytearray(b'BWMESH01'+struct.pack('<III',nv,len(indices),len(clips)));out.extend(uv.astype('<f4').tobytes());out.extend(indices.astype('<u4').tobytes())
    dtype=np.dtype([('p','<u2',3),('n','<i2',3)])
    for clip,seconds,loop,frames in clips:
        poses=[];normals=[]
        skeleton.animation_data_create();action=bpy.data.actions.new(kind+'_'+clip);skeleton.animation_data.action=action
        for f in range(frames):
            u=f/(frames-1);posed=pose(kind,clip,u);q=skin(p,w,rest,posed);nn=np.zeros_like(n)
            for k,i in INDEX.items():
                m,t=transform(*rest[k],*posed[k]);nn+=(n@np.linalg.inv(m))*w[:,i,None]
                pb=skeleton.pose.bones[k];mat=Matrix.Identity(4)
                for row in range(3):
                    for col in range(3):mat[row][col]=m[row,col]
                    mat[row][3]=t[row]
                pb.matrix=mat@skeleton.data.bones[k].matrix_local
                pb.keyframe_insert('location',frame=f+1);pb.keyframe_insert('rotation_quaternion',frame=f+1);pb.keyframe_insert('scale',frame=f+1)
            if clip=='death':q[:,1]-=min(0,q[:,1].min()-.008)
            q[:,1]=np.maximum(.008,q[:,1])
            # Mantle motion follows the same continuous clip phase, never RNG.
            if kind=='knightmare':
                cloth=(uv[:,0]<1.5)&(p[:,2]>.09)&(p[:,1]<1.60)
                q[cloth,2]+=.035*np.sin(u*TAU*2+p[cloth,0]*6)*np.clip(1.6-p[cloth,1],0,1)
            lengths=np.linalg.norm(nn,axis=1);nn[lengths<1e-8]=[0,1,0];nn/=np.maximum(1e-8,np.linalg.norm(nn,axis=1))[:,None]
            poses.append(q);normals.append(nn)
        track=skeleton.animation_data.nla_tracks.new();track.name=clip;strip=track.strips.new(clip,1,action);track.mute=True
        q=np.array(poses);nn=np.array(normals);low=q.min((0,1))-.001;span=q.max((0,1))-low+.001
        packed=np.zeros((frames,nv),dtype=dtype);packed['p']=np.rint((q-low)/span*65535).astype('<u2');packed['n']=np.rint(nn*32767).astype('<i2')
        out.extend(struct.pack('<16sfII6f',clip.encode(),seconds,frames,int(loop),*low,*span));out.extend(packed.tobytes())
    assert len(out)<64*1024*1024
    skeleton.animation_data.action=bpy.data.actions[kind+'_idle'];bpy.context.scene.frame_set(1)
    for obj in objects+[skeleton]:obj.location.x={'harpy':-1.3,'knightmare':0,'teleporter':1.3}[kind]
    (ASSETS/(kind+'.bwm')).write_bytes(out)
    report={'file':kind+'.bwm','vertices':nv,'triangles':len(indices)//3,'clips':len(clips),'frames':sum(c[3] for c in clips),'bytes':len(out),'sha256':hashlib.sha256(out).hexdigest(),'source':'MakeHuman CC0 body anatomy and weights; retained original head; original sculpt, costume and animations','license':'CC0 base anatomy and weights; original references/details','body_texture':'textures/'+kind+'_body.png','authoring':'tools/infected_bodies/infected_bodies.blend','gait':{'harpy':'alternating diagonal quadrupedal crawl and bound','knightmare':'asymmetric broken-shadow shuffle with delayed shoulder movement','teleporter':'quick high-knee avian steps with tucked forelimbs'}[kind]}
    (ASSETS/(kind+'.json')).write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report),flush=True)

def main():
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
    for kind in ('harpy','knightmare','teleporter'):bake(kind)
    bpy.context.scene['source']='MakeHuman CC0 anatomy and original generated body references. Retained anatomical heads. Original per-character animation.'
    bpy.context.scene['coordinates']='metres; Y up; face -Z; display offsets only; runtime exports are local'
    bpy.context.scene.unit_settings.system='METRIC';bpy.context.scene.render.fps=30
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'infected_bodies.blend'),compress=True)

if __name__=='__main__':main()
