"""Export anatomical operator heads from CC0 MakeHuman graphical assets.

Python standard library only. Source assets are kept outside the runtime package.
See assets/operators/ASSET_SOURCES.md for upstream URLs and licensing.
The runtime OBJs contain complete 3D heads, including their sculpted features;
the cylindrical UVs wrap the surface and are not a planar face patch.
"""
import argparse
import json
import math
from pathlib import Path


def export_uniform_parts(base, groups, male_target, output):
    """Fit anatomical sleeve/trouser surfaces to the game's articulated bone lengths."""
    def sub(a,b): return tuple(x-y for x,y in zip(a,b))
    def dot(a,b): return sum(x*y for x,y in zip(a,b))
    def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
    def norm(a):
        length=math.sqrt(dot(a,a))
        return tuple(x/length for x in a)
    vertices=[tuple(v[k]+male_target.get(i,(0,0,0))[k] for k in range(3)) for i,v in enumerate(base)]
    joint_ids={}
    for group, face in groups:
        if group.startswith("joint-"): joint_ids.setdefault(group,set()).update(face)
    def joint(name):
        ids=joint_ids["joint-l-"+name]
        return tuple(sum(vertices[i][k] for i in ids)/len(ids) for k in range(3))
    parts=[("upperarm","shoulder","elbow",.290,.130,1.0,1.20),
           ("forearm","elbow","hand",.265,.125,.82,2.60),
           ("thigh","upper-leg","knee",.430,.110,1.0,.45),
           ("shin","knee","ankle",.415,.112,1.0,.75)]
    for name,start,end,length,radial,reach,min_x in parts:
        origin=joint(start); delta=sub(joint(end),origin); distance=math.sqrt(dot(delta,delta)); direction=norm(delta)
        y_axis=tuple(-x for x in direction)
        z_axis=norm(sub((0,0,-1),tuple(y_axis[k]*dot((0,0,-1),y_axis) for k in range(3))))
        x_axis=norm(cross(y_axis,z_axis))
        def coords(i):
            v=sub(vertices[i],origin)
            return dot(v,x_axis),dot(v,y_axis),dot(v,z_axis)
        def inside(i):
            x,y,z=coords(i); t=-y/(distance*reach)
            return -.06<=t<=1.06 and x*x+z*z<1.05**2 and vertices[i][0]>min_x
        faces=[face for group,face in groups if group=="body" and all(inside(i) for i in face)]
        used=sorted({i for f in faces for i in f})
        samples=[]
        for i in used:
            x,y,z=coords(i); t=-y/(distance*reach); angle=math.atan2(z,x)
            samples.append((t,angle,math.hypot(x,z)*radial))
        # Retopologize the sampled anatomical cross-sections into complete rings.
        # Directly cutting a skin mesh leaves open joint boundaries when limbs bend.
        nr,ns=21,32
        positions=[];tex=[];triangles=[]
        for r in range(nr):
            t=-.045+r/(nr-1)*1.09
            for j in range(ns+1):
                angle=j/ns*2*math.pi
                weights=[]
                for st,sa,sr in samples:
                    da=abs((sa-angle+math.pi)%(2*math.pi)-math.pi)
                    weight=math.exp(-((st-t)/.13)**2-(da/.42)**2)
                    weights.append((weight,sr))
                total=sum(w for w,rad in weights)
                radius=sum(w*rad for w,rad in weights)/max(total,1e-12)
                lower,upper=(.028,.088) if name in ('upperarm','forearm') else ((.060,.130) if name=='thigh' else (.039,.091))
                radius=max(lower,min(upper,radius))
                fold=.035*math.sin(t*math.pi*15+angle*2.0)*math.exp(-((t-.85)/.27)**2)
                radius*=1.13+fold
                positions.append((math.cos(angle)*radius,-t*length,math.sin(angle)*radius))
                tex.append((j/ns*2,(t+.045)/1.09*2))
        for r in range(nr-1):
            for j in range(ns):
                a=r*(ns+1)+j;b=a+1;c=a+ns+2;d=a+ns+1
                triangles.extend(((a,b,c),(a,c,d)))
        for end in (0,nr-1):
            center=len(positions); positions.append((0,positions[end*(ns+1)][1],0));tex.append((.5,.5))
            for j in range(ns):
                a=end*(ns+1)+j;b=a+1
                triangles.append((center,b,a) if end==0 else (center,a,b))
        rows=["# Anatomical uniform segment, MakeHuman-derived CC0 graphical data; closed joint boundaries."]
        rows.extend("v %.7f %.7f %.7f"%p for p in positions)
        rows.extend("vt %.7f %.7f"%uv for uv in tex)
        rows.extend("f "+" ".join(f"{i+1}/{i+1}" for i in tri) for tri in triangles)
        (output/f"uniform_{name}.obj").write_text("\n".join(rows)+"\n")
        print(name,len(positions),"vertices,",len(triangles),"triangles")


def load_obj(path, with_attributes=False):
    vertices, faces, group = [], [], ""
    coordinates, normals, attribute_faces = [], [], []
    for line in path.read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "v":
            vertices.append(tuple(map(float, fields[1:4])))
        elif fields[0] == "vt":
            coordinates.append(tuple(map(float, fields[1:3])))
        elif fields[0] == "vn":
            normals.append(tuple(map(float, fields[1:4])))
        elif fields[0] == "g":
            group = fields[1]
        elif fields[0] == "f":
            faces.append((group, [int(x.split("/")[0])-1 for x in fields[1:]]))
            if with_attributes:
                corners=[]
                for field in fields[1:]:
                    values=field.split('/')
                    if len(values)!=3 or not all(values):raise ValueError('OBJ conversion requires position/UV/normal corners')
                    corner=[]
                    for value,count in zip(values,(len(vertices),len(coordinates),len(normals))):
                        index=int(value);index=index-1 if index>0 else count+index
                        if index<0 or index>=count:raise ValueError('OBJ corner index outside source arrays')
                        corner.append(index)
                    corners.append(tuple(corner))
                attribute_faces.append((group,corners))
    if with_attributes:return {'positions':vertices,'uv':coordinates,'normals':normals,'faces':attribute_faces}
    return vertices, faces


def target(path):
    result = {}
    for line in path.read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        fields = line.split()
        result[int(fields[0])] = tuple(map(float, fields[1:4]))
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--guide", type=Path)
    args = parser.parse_args()
    base, groups = load_obj(args.source / "base.obj")
    targets = {p.stem: target(p) for p in args.source.glob("*.target")}
    variants = {
        "ghost": {"caucasian-male-young": 1.0, "head-square": .15},
        "price": {"caucasian-male-young": .65, "caucasian-male-old": .35, "head-square": .25},
        "soap": {"caucasian-male-young": 1.0, "head-square": .30},
        "farah": {"caucasian-female-young": 1.0},
    }
    args.out.mkdir(parents=True, exist_ok=True)
    export_uniform_parts(base,groups,targets["caucasian-male-young"],args.out)
    for name, weights in variants.items():
        vertices = [list(v) for v in base]
        for key, weight in weights.items():
            for i, delta in targets[key].items():
                for k in range(3):
                    vertices[i][k] += weight * delta[k]
        faces = [ids for group, ids in groups
                 if (group == "body" and min(base[i][1] for i in ids) >= 5.90)
                 or group in ("helper-l-eye", "helper-r-eye")]
        used = sorted({i for face in faces for i in face})
        neck_y = min(vertices[i][1] for i in used)
        crown_y = max(vertices[i][1] for i in used)
        indices = {old: new+1 for new, old in enumerate(used)}
        out = ["# Anatomical operator head; MakeHuman-derived CC0 graphical data.",
               "# X right, Y up, facing -Z. Neck attachment at the origin.",
               "# Cylindrical UVs: full circumference, continuous across the facial surface."]
        positions, texcoords = [], []
        # Landmark-fit the authored cylindrical textures to the mesh, rather than
        # stretching a photograph over an unrelated face. Values are top-row image coordinates.
        def height(i):
            return (vertices[i][1]-neck_y)/(crown_y-neck_y)
        eye_u, mouth_y = {"ghost": (.588,.640), "price": (.574,.592), "soap": (.574,.575), "farah": (.585,.572)}[name]
        eye_x, _, eye_z = vertices[14634]
        u_gain = (eye_u-.5)/(math.atan2(eye_x,eye_z-.50)/(2*math.pi))
        anchors = [(0.0, .98), (height(554), mouth_y), (height(164), .500), (height(14634), .395), (1.0, .02)]
        def image_y(t):
            for (a, u), (b, v) in zip(anchors, anchors[1:]):
                if t <= b:
                    return u+(v-u)*max(0.0, min(1.0, (t-a)/(b-a)))
            return .02
        for i in used:
            x, y, z = vertices[i]
            # Preserve true facial relief; the existing skeleton scales head space by .78.
            head_y = (y-neck_y)/(crown_y-neck_y)*.40
            positions.append((x*.16, head_y, -(z-.50)*.16))
            theta = math.atan2(x, z-.50)
            texcoords.append((max(.001,min(.999,.5+theta/(2*math.pi)*u_gain)), image_y(head_y/.40)))
        # A fitted neck bridge closes the cropped source boundary beneath the jaw.
        # It overlaps the torso collar, including during head turns and death poses.
        neck_start=len(positions)
        neck_rows=[-.035,.005,.050,.105,.155,.200]
        neck_segments=32
        neck_faces=[]
        for row,y in enumerate(neck_rows):
            radius=(.054 if name=='farah' else .060)*(1-.07*row/(len(neck_rows)-1))
            for j in range(neck_segments+1):
                angle=j/neck_segments*2*math.pi
                positions.append((math.cos(angle)*radius,y,.020+math.sin(angle)*radius*.94))
                texcoords.append((j/neck_segments,.97-row/(len(neck_rows)-1)*.09))
        for row in range(len(neck_rows)-1):
            for j in range(neck_segments):
                a=neck_start+row*(neck_segments+1)+j;b=a+1;c=a+neck_segments+2;d=a+neck_segments+1
                neck_faces.extend(((a,c,b),(a,d,c)))
        for row in (0,len(neck_rows)-1):
            center=len(positions);positions.append((0,neck_rows[row],.020));texcoords.append((.5,.94))
            for j in range(neck_segments):
                a=neck_start+row*(neck_segments+1)+j;b=a+1
                neck_faces.append((center,a,b) if row==0 else (center,b,a))
        for v in positions:
            out.append("v %.7f %.7f %.7f" % v)
        for uv in texcoords:
            out.append("vt %.7f %.7f" % uv)
        for face in faces:
            for k in range(1, len(face)-1):
                tri = (face[0], face[k+1], face[k])  # +Z -> -Z reflection reverses winding
                # Trim the ragged cropped back-neck boundary; the fitted bridge replaces it.
                if any(positions[indices[i]-1][1]<.145 and positions[indices[i]-1][2]>-.05 for i in tri):
                    continue
                out.append("f " + " ".join(f"{indices[i]}/{indices[i]}" for i in tri))
        for tri in neck_faces:
            out.append("f "+" ".join(f"{i+1}/{i+1}" for i in tri))
        (args.out / f"{name}_head.obj").write_text("\n".join(out)+"\n")
        if name == "farah":
            cap_faces=[]
            for face in faces:
                for k in range(1,len(face)-1):
                    tri=(face[0],face[k+1],face[k])
                    if min(positions[indices[i]-1][1] for i in tri)>.262:
                        cap_faces.append(tuple(indices[i]-1 for i in tri))
            cap_used=sorted({i for face in cap_faces for i in face})
            cap_ids={old:i+1 for i,old in enumerate(cap_used)}
            cap=["# Fitted head-wrap surface derived from the anatomical scalp; CC0 base anatomy."]
            for i in cap_used:
                x,y,z=positions[i]; delta=(x,y-.25,z-.02); ln=math.sqrt(sum(v*v for v in delta))
                cap.append("v %.7f %.7f %.7f"%(x+delta[0]/ln*.0035,y+delta[1]/ln*.0035,z+delta[2]/ln*.0035))
            cap.extend("vt %.7f %.7f"%(texcoords[i][0]*1.3,texcoords[i][1]*1.3) for i in cap_used)
            cap.extend("f "+" ".join(f"{cap_ids[i]}/{cap_ids[i]}" for i in tri) for tri in cap_faces)
            (args.out/"farah_wrap.obj").write_text("\n".join(cap)+"\n")
        if args.guide and name == "soap":
            guide_faces = []
            for face in faces:
                for k in range(1,len(face)-1):
                    ids = [indices[i]-1 for i in (face[0],face[k],face[k+1])]
                    uv = [texcoords[i] for i in ids]
                    if max(t[0] for t in uv)-min(t[0] for t in uv) < .5:
                        guide_faces.append({"uv":uv,"p":[positions[i] for i in ids]})
            args.guide.write_text(json.dumps(guide_faces))
        print(name, len(positions), "vertices,", sum(row.startswith("f ") for row in out), "triangles")


if __name__ == "__main__":
    main()
