"""Author and bake Shape Shifter from continuous CC0 anatomy and the image reference.

The bitmap is used unchanged for reference UVs. Geometry, coat, hair, parasite
filaments and animation are authored here; this is not automatic image-to-3D.
Uses the existing fixed-length skeleton and BWM exporter, with no runtime Blender.
"""
from pathlib import Path
import sys, math, json
import bpy
import numpy as np
from mathutils import Matrix

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/infected_mind'))
import build_mind as m
b=m.b
v=b.v
KIND='shape_shifter'
REST=b.rest_bones(KIND)
HERE=Path(__file__).resolve().parent

def project(p,back=False):
    return ((1224-p[0]*420 if back else 294+p[0]*420)/1536,
        np.interp(p[1],[0,.105,.54,.98,1.4,1.61,1.79,1.96,2.05],[1006,934,725,471,274,184,118,40,8])/1024)

def uv_body(p,w,back):
    joints={'hip':(0,470),'spine':(0,383),'chest':(0,269),'neck':(0,171),'head':(0,120),'top':(0,42),
        'shoulder':(77,200),'elbow':(131,359),'wrist':(190,495),'hand':(202,574),
        'thigh':(45,470),'knee':(66,725),'ankle':(80,935),'foot':(92,1004)}
    pairs={'hips':('hip','spine'),'spine':('spine','chest'),'chest':('chest','neck'),'neck':('neck','head'),'head':('head','top')}
    for side in ['L','R']:
        for key,a,z in [('arm','shoulder','elbow'),('forearm','elbow','wrist'),('hand','wrist','hand'),('thigh','thigh','knee'),('shin','knee','ankle'),('foot','ankle','foot')]:pairs[key+side]=(a,z)
    result=np.zeros(2)
    for name,i in b.INDEX.items():
        if w[i]<1e-7:continue
        a,z=REST[name];axis=z-a;length=np.linalg.norm(axis);unit=axis/length;t=np.dot(p-a,unit)/length
        across=np.dot(p-a,v(unit[1],-unit[0],0)/max(1e-6,np.linalg.norm(v(unit[1],-unit[0],0))))
        q0=np.array(joints[pairs[name][0]],float);q1=np.array(joints[pairs[name][1]],float)
        sign=-1 if name.endswith('R') else 1;q0[0]*=sign;q1[0]*=sign
        q=q0+(q1-q0)*t;q[0]+=across*(425 if name=='head' else 390)
        q[0]=(1224-q[0]) if back else (294+q[0]);result+=q*w[i]
    result[1]=np.clip(result[1],12,990)
    return result/np.array([1536,1024])

def anatomy():
    faces=[tuple(reversed(f)) for group,f in b.faces if group=='body']
    used=sorted({i for f in faces for i in f});remap={old:i for i,old in enumerate(used)}
    p=b.skin(np.array([b.coord(b.source[i]) for i in used]),b.SW[used],b.source_bones,REST);w=b.SW[used]
    for i,x in enumerate(p):
        waist=math.exp(-((x[1]-1.14)/.22)**2)*math.exp(-(x[0]/.26)**6)
        x[0]*=1-.18*waist;x[2]*=1-.10*waist
        if w[i,b.INDEX['head']]>.45:x[0]*=.92
    obj=b.obj_mesh('shifter_connected_body_head',p,[tuple(remap[i] for i in f) for f in faces],w,KIND,uv=[(0,0)]*len(p))
    for face in obj.data.polygons:
        for loop in face.loop_indices:
            i=obj.data.loops[loop].vertex_index;obj.data.uv_layers.active.data[loop].uv=uv_body(p[i],w[i],face.normal.z>0)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    dec=obj.modifiers.new('Continuous game topology','DECIMATE');dec.ratio=.48
    bpy.ops.object.modifier_apply(modifier=dec.name);obj.select_set(False)
    return obj

def hair_and_veins():
    objects=[]
    for i in range(36):
        angle=-1.58+3.16*i/35
        x=.099*math.sin(angle);z=.07*math.cos(angle)
        points=[]
        for j in range(10):
            t=j/9
            points.append(v(x*(1+.5*t)+.008*math.sin(t*11+i),1.99-.43*t+.012*math.sin(i),z+.06*math.sin(t*math.pi)+.08*t))
        obj=m.tendril('swept_black_hair',points,[.012*(1-j/11) for j in range(10)],'head',False,6)
        for poly in obj.data.polygons:
            for loop in poly.loop_indices:obj.data.uv_layers.active.data[loop].uv=((1224+x*220)/1536,(40+(1.99-obj.data.vertices[obj.data.loops[loop].vertex_index].co.y)*220)/1024)
        objects.append(obj)
    for side in [-1,1]:
        objects.append(m.tendril('subtle_neck_parasite',[v(side*.045,1.60,-.075),v(side*.056,1.68,-.071),v(side*.032,1.77,-.068)],[.002,.003,.001],'neck',True,6))
    return objects

def coat():
    objects=[]
    # Closed, individually weighted coat panels leave room for both legs.
    for i in range(10):
        angle=-2.62+5.24*i/9;p=[];weights=[];faces=[]
        for j in range(9):
            t=j/8;y=1.16*(1-t)+(.27+.055*(i%3))*t
            spread=1+.35*math.sin(t*math.pi)
            for da,thickness in [(-.29,-.004),(.29,-.004),(.29,.004),(-.29,.004)]:
                a=angle+da*(1-.32*t)
                p.append(v(math.sin(a)*(.22*spread+thickness),y,math.cos(a)*(.13*spread+thickness)+.06*t))
                leg='thighL' if math.sin(angle)>0 else 'thighR'
                weights.append(m.weight('hips')*(1-.35*t)+m.weight(leg)*(.35*t))
        for j in range(8):
            for k in range(4):a=j*4+k;c=j*4+(k+1)%4;faces.append((a,c,c+4,a+4))
        faces.extend([(3,2,1,0),(32,33,34,35)])
        # Keep hem UVs on intact fabric; the reference has open space between
        # its legs, which must never be projected onto a closed coat panel.
        cloth_uv=[((1224-q[0]*260)/1536,(240+(1.2-q[1])*500)/1024) for q in p]
        objects.append(b.obj_mesh('ragged_coat_panel',np.array(p),faces,np.array(weights),KIND,uv=cloth_uv))
    for side in [-1,1]:
        points=[v(side*.16,1.45,-.065),v(side*.18,1.57,-.035),v(side*.12,1.69,.012),v(side*.08,1.64,.07)]
        objects.append(m.tendril('folded_organic_collar',points,[.035,.051,.037,.018],'chest',False,8))
    return objects

original_pose=m.pose
def pose(clip,u):
    r=original_pose(clip,u)
    if clip in ['cast','channel']:
        for side,sign in [('L',1),('R',-1)]:
            shoulder=r['arm'+side][0];l1=np.linalg.norm(REST['arm'+side][1]-REST['arm'+side][0]);l2=np.linalg.norm(REST['forearm'+side][1]-REST['forearm'+side][0])
            blend=math.sin(u*math.pi) if clip=='cast' else .2
            desired=shoulder+v(-sign*.15,-.14,-.23)
            hand=r['forearm'+side][1]*(1-blend)+desired*blend
            elbow,hand=m.ik(shoulder,hand,l1,l2,v(sign,.1,.6));r['arm'+side]=(shoulder,elbow);r['forearm'+side]=(elbow,hand)
            direction=REST['hand'+side][1]-REST['hand'+side][0];r['hand'+side]=(hand,hand+direction)
    if clip!='death':
        a,z=r['head'];r['head']=(a,a+np.array(Matrix.Rotation(.055*math.sin(u*math.tau),3,'Z'))@(z-a))
    return r

if __name__=='__main__':
    m.KIND=KIND;m.HERE=HERE;m.REST=REST;m.project=project;m.uv_body=uv_body
    m.body=anatomy;m.crown=hair_and_veins;m.shroud=coat;m.pose=pose
    m.main()
    report_path=m.OUT/(KIND+'.json');report=json.loads(report_path.read_text())
    report.update(texture='textures/shape_shifter_body.png',authoring='tools/infected_shifter/shape_shifter.blend',
        source='CC0 MakeHuman connected anatomy; original feminine sculpt, coat panels, collar, volumetric hair, subtle veins and fixed-length animation')
    report_path.write_text(json.dumps(report,indent=2)+'\n')
