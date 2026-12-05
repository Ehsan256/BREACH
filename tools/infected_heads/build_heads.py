"""Blender authoring pipeline for three proportional Infected heads.

Run Blender --background --factory-startup --python this_file.py.
Uses the repository's MakeHuman-derived CC0 anatomy, original facial images,
mesh sculpt offsets, subdivision/decimation and modeled teeth/eyes/lip edges.
Exports editable .blend and runtime source meshes for the existing BWM baker.
All coordinates are game coordinates (metres, Y up, facing -Z).
"""
from pathlib import Path
import bpy, bmesh, json, math
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[2]
OUT=Path(__file__).resolve().parent
TEX=ROOT/'assets/extraction/creatures/textures'
SCALE=.68
Y_BASE=1.668
Z_BASE=-.225

def gauss(x,center,width): return math.exp(-((x-center)/width)**2)
def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)

def anatomy(kind):
    name='farah' if kind=='harpy' else 'soap'
    rows=(ROOT/f'assets/operators/models/{name}_head.obj').read_text().splitlines()
    points=[];uv=[];faces=[]
    for line in rows:
        p=line.split()
        if not p:continue
        if p[0]=='v':points.append(tuple(map(float,p[1:4])))
        elif p[0]=='vt':uv.append(tuple(map(float,p[1:3])))
        elif p[0]=='f':faces.append(tuple(int(v.split('/')[0])-1 for v in p[1:]))
    # Real topology supplies the sockets, nostrils, ears, lips, chin and neck.
    original=points.copy();sculpt=[]
    for x,y,z in points:
        front=smooth(.01,.09,-z)
        if kind=='knightmare':
            mouth=gauss(y,.145,.045)*front
            x*=1+.50*mouth
            y+=.030*mouth*min(1,(abs(x)/.085)**1.5)
            z+=.018*gauss(y,.192,.04)*gauss(abs(x),.068,.035)*front
            z-=.012*gauss(y,.256,.025)*gauss(abs(x),.045,.045)*front
        elif kind=='harpy':
            x*=1-.08*gauss(y,.18,.10)
            y+=.012*gauss(y,.228,.03)*min(1,abs(x)/.065)*front
            z-=.015*gauss(y,.196,.055)*gauss(x,0,.025)*front
            z+=.012*gauss(y,.15,.04)*gauss(abs(x),.065,.025)*front
            if abs(x)>.108:y+=.020*smooth(.108,.13,abs(x))*gauss(y,.21,.06)
        else:
            x*=1-.055*gauss(y,.18,.085)
            z+=.012*gauss(y,.18,.04)*gauss(abs(x),.065,.03)*front
        # Fit the anatomical neck into the hunched source body's neckline.
        # The lower neck broadens into the shoulders and curves rearward;
        # crown, face and jaw dimensions are unaffected.
        collar=1-smooth(0,.14,y)
        sculpt.append((x*SCALE*(1+.7*collar),Y_BASE+y*SCALE-.10*collar,Z_BASE+z*SCALE+.10*collar))
    mesh=bpy.data.meshes.new(kind+'_anatomy');mesh.from_pydata(sculpt,[],faces);mesh.update()
    layer=mesh.uv_layers.new(name='FaceProjection')
    anchors=[(.02,.012),(.395,.405 if kind!='harpy' else .419),(.50,.565),(.572 if kind=='harpy' else .575,.690),(.64,.815),(.98,.99)]
    def remap(v):
        for (a,u),(b,w) in zip(anchors,anchors[1:]):
            if v<=b:return u+(w-u)*max(0,min(1,(v-a)/(b-a)))
        return .99
    for poly in mesh.polygons:
        poly.use_smooth=True
        for loop in poly.loop_indices:
            i=mesh.loops[loop].vertex_index;x=original[i][0]
            layer.data[loop].uv=(max(.02,min(.98,.5+x*(2.42 if kind=='harpy' else 2.35))),remap(uv[i][1]))
    obj=bpy.data.objects.new(kind+'_head',mesh);bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    # Round facial planes while keeping a practical runtime mesh budget.
    sub=obj.modifiers.new('Sculpt surface','SUBSURF');sub.levels=1
    bpy.ops.object.modifier_apply(modifier=sub.name)
    dec=obj.modifiers.new('Game topology','DECIMATE');dec.ratio=.14
    bpy.ops.object.modifier_apply(modifier=dec.name)
    obj.select_set(False)
    return obj

def material(kind):
    m=bpy.data.materials.new(kind+'_skin');m.use_nodes=True
    shader=m.node_tree.nodes.get('Principled BSDF');shader.inputs['Roughness'].default_value=.96
    texture=m.node_tree.nodes.new('ShaderNodeTexImage');texture.image=bpy.data.images.load(str(TEX/(kind+'_face.png')))
    texture.image.pack()
    # Blender UV origin is bottom-left. Runtime image loading uses top rows.
    uv=m.node_tree.nodes.new('ShaderNodeTexCoord');mapping=m.node_tree.nodes.new('ShaderNodeVectorMath');mapping.operation='MULTIPLY_ADD'
    mapping.inputs[1].default_value=(1,-1,1);mapping.inputs[2].default_value=(0,1,0)
    m.node_tree.links.new(uv.outputs['UV'],mapping.inputs[0]);m.node_tree.links.new(mapping.outputs[0],texture.inputs[0])
    m.node_tree.links.new(texture.outputs['Color'],shader.inputs['Base Color'])
    return m

def make_mesh(name,verts,faces,uv,mat,surface='head'):
    # Parametric eye/lip rings run clockwise from their exterior. Reverse
    # them so backface culling and distance expansion face out of the skull.
    if surface=='glow':faces=[tuple(reversed(f)) for f in faces]
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(verts,[],faces);mesh.update()
    layer=mesh.uv_layers.new(name='FaceProjection')
    for poly in mesh.polygons:
        poly.use_smooth=True
        for loop in poly.loop_indices:layer.data[loop].uv=uv[mesh.loops[loop].vertex_index]
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj);obj.data.materials.append(mat);obj['surface']=surface
    return obj

def front_surface(obj,x,y):
    hit,p,n,i=obj.ray_cast(Vector((x,y,-1)),Vector((0,0,1)))
    return p.z if hit else -.33

def details(kind,head,skin):
    result=[]
    if kind=='teleporter':return result
    # Individually beveled teeth sit inside the real modeled mouth opening.
    count=15 if kind=='knightmare' else 8
    for j in range(count):
        t=(j-(count-1)/2)/((count-1)/2);x=t*(.061 if kind=='knightmare' else .031)
        y=Y_BASE+(.144 if kind=='knightmare' else .128)*SCALE+(t*t*.018 if kind=='knightmare' else 0)
        z=front_surface(head,x,y)-.002
        width=.0035 if kind=='knightmare' else .003
        length=.012+(j%3)*.001 if kind=='knightmare' else (.021 if j in (1,6) else .010)
        v=[(x-width,y,z-.003),(x+width,y,z-.003),(x+width*.75,y-length,z),(x-width*.75,y-length,z),
           (x-width*.65,y-.002,z+.005),(x+width*.65,y-.002,z+.005),(x,y-length,z+.004)]
        f=[(0,1,2,3),(1,5,6,2),(5,4,6),(4,0,3,6),(3,2,6),(4,5,1,0)]
        tex=[(.5+t*.105,.657 if kind=='knightmare' else .691)]*len(v)
        tooth=make_mesh(kind+'_tooth_'+str(j),v,f,tex,skin)
        bpy.context.view_layer.objects.active=tooth
        bevel=tooth.modifiers.new('Rounded enamel','BEVEL');bevel.width=.0007;bevel.segments=2
        bpy.ops.object.modifier_apply(modifier=bevel.name)
        result.append(tooth)
    if kind=='knightmare':
        glow=bpy.data.materials.new('Crimson eye and smile');glow.diffuse_color=(.8,.002,.001,1);glow.use_nodes=True
        bsdf=glow.node_tree.nodes.get('Principled BSDF');bsdf.inputs['Base Color'].default_value=(.3,.001,.001,1);bsdf.inputs['Emission Color'].default_value=(1,.001,.0005,1);bsdf.inputs['Emission Strength'].default_value=2
        # Recessed crimson irises, not a detached smile billboard.
        for side in (-1,1):
            x=side*.038;y=Y_BASE+.238*SCALE;z=front_surface(head,x,y)-.001
            verts=[];faces=[]
            for row in range(9):
                phi=math.pi*row/8
                for col in range(17):
                    a=2*math.pi*col/16
                    verts.append((x+math.cos(a)*math.sin(phi)*.007,y+math.cos(phi)*.005,z-math.sin(a)*math.sin(phi)*.003))
                    if row and col:
                        k=(row-1)*17+col-1;faces.append((k,k+1,k+18,k+17))
            result.append(make_mesh('knightmare_eye_'+str(side),verts,faces,[(.82,.94)]*len(verts),glow,'glow'))
        verts=[];faces=[]
        for j in range(49):
            t=j/48*2-1;x=t*.065;y=Y_BASE+.120*SCALE+.027*t*t
            z=front_surface(head,x,y)-.003
            for k in range(8):
                a=k*math.pi/4;verts.append((x,y+math.sin(a)*.0025,z+math.cos(a)*.0025))
                if j:
                    v=(j-1)*8+k;n=(j-1)*8+(k+1)%8;faces.append((v,n,n+8,v+8))
        result.append(make_mesh('knightmare_smile_edge',verts,faces,[(.82,.94)]*len(verts),glow,'glow'))
    return result

def export(kind,objects):
    positions=[];normals=[];uv=[];indices=[]
    for obj in objects:
        mesh=obj.data;mesh.calc_loop_triangles();layer=mesh.uv_layers.active.data;table={}
        for tri in mesh.loop_triangles:
            for loop in tri.loops:
                i=mesh.loops[loop].vertex_index;t=tuple(layer[loop].uv)
                key=(i,tuple(round(x,7) for x in t))
                if key not in table:
                    table[key]=len(positions);positions.append(list(mesh.vertices[i].co));normals.append(list(mesh.vertices[i].normal))
                    uv.append(list(t) if obj.get('surface')=='glow' else [2+t[0],t[1]])
                indices.append(table[key])
    head_points=[p for p,t in zip(positions,uv) if t[0]>1.5]
    low=[min(p[k] for p in head_points) for k in range(3)];high=[max(p[k] for p in head_points) for k in range(3)]
    result={'tool':'Blender '+bpy.app.version_string,'source':'MakeHuman CC0 anatomy (existing operator meshes), original sculpt and details','kind':kind,'positions':positions,'normals':normals,'uv':uv,'indices':indices,'bounds':[low,high]}
    (OUT/(kind+'.head.json')).write_text(json.dumps(result,separators=(',',':'))+'\n')
    print(kind,len(positions),'vertices',len(indices)//3,'triangles','size',[round(b-a,4) for a,b in zip(low,high)])

def main():
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
    for i,kind in enumerate(('knightmare','harpy','teleporter')):
        head=anatomy(kind);skin=material(kind);head.data.materials.append(skin);head['surface']='head'
        objects=[head]+details(kind,head,skin);export(kind,objects)
        for obj in objects:obj.location.x=(i-1)*.48
    bpy.context.scene['credits']='Base anatomy: MakeHuman CC0, assets/operators/MAKEHUMAN_CC0.txt. Original facial references and sculpt modifications.'
    bpy.context.scene['units']='Game coordinates in metres: X right, Y up, face -Z.'
    bpy.context.scene.unit_settings.system='METRIC'
    for mat in list(bpy.data.materials):
        if mat.users==0:bpy.data.materials.remove(mat)
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'infected_heads.blend'))

if __name__=='__main__':main()
