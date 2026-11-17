#!/usr/bin/env python3
"""Import a locally supplied GoldSrc v10 AK-47; never downloads game assets.

The reader is independently implemented from the documented binary layout.
Only the weapon bodypart is retained. Original positions, normals, triangle
topology and palette texels survive one rigid transform and uniform scale.
Requires Python 3.9+; no third-party modules or SDK implementation code.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import zlib

MAGIC = b"CSAK0001"
PART_NAMES = ("body_metal", "body_wood", "body_black", "magazine", "bolt")
ANCHOR_NAMES = ("muzzle", "eject", "primary", "support", "magazineSeat",
                "magazineContact", "charge", "ironRear", "ironFront", "optic",
                "trigger", "primaryAxis", "supportAxis")
SCALE = .04
PITCH = math.atan2(.075, 12.815)
OFFSET = (0.0, -.10, -.43)
IDENTITY = ((1., 0., 0.), (0., 1., 0.), (0., 0., 1.))


class ImportError(ValueError):
    pass


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def unit(v):
    length = math.sqrt(dot(v, v))
    if not math.isfinite(length) or length < 1e-10:
        raise ImportError("invalid zero or non-finite normal/axis")
    return tuple(x / length for x in v)


def rotate(matrix, vector):
    return tuple(dot(row, vector) for row in matrix)


def multiply(a, b):
    return tuple(tuple(sum(a[i][k]*b[k][j] for k in range(3)) for j in range(3)) for i in range(3))


def euler_matrix(a):
    sx, sy, sz = (math.sin(x) for x in a)
    cx, cy, cz = (math.cos(x) for x in a)
    return ((cz*cy, cz*sy*sx-sz*cx, cz*sy*cx+sz*sx),
            (sz*cy, sz*sy*sx+cz*cx, sz*sy*cx-cz*sx), (-sy, cy*sx, cy*cx))


def canonical_direction(v):
    x, y, z = -v[0], v[2], v[1]
    c, s = math.cos(PITCH), math.sin(PITCH)
    return (x, c*y-s*z, s*y+c*z)


def canonical_point(v):
    rotated = canonical_direction((v[0]-.015, v[1], v[2]))
    return add(tuple(SCALE*x for x in rotated), OFFSET)


class Mdl:
    def __init__(self, data):
        self.data = data
        if not 244 <= len(data) <= 16*1024*1024:
            raise ImportError("MDL must be between 244 bytes and 16 MiB")
        if data[:4] != b"IDST" or self.i(4) != 10:
            raise ImportError("expected embedded-texture GoldSrc IDST MDL version 10")
        if self.i(72) != len(data):
            raise ImportError("MDL declared length does not match file length")

    def span(self, offset, size, label="data"):
        if offset < 0 or size < 0 or offset > len(self.data)-size:
            raise ImportError("out-of-bounds " + label)
        return self.data[offset:offset+size]

    def unpack(self, fmt, offset):
        values = struct.unpack(fmt, self.span(offset, struct.calcsize(fmt)))
        if any(isinstance(x, float) and (not math.isfinite(x) or abs(x)>1e8) for x in values):
            raise ImportError("non-finite or excessive floating-point value")
        return values

    def i(self, offset):
        return self.unpack("<i", offset)[0]

    def vec(self, offset):
        return self.unpack("<3f", offset)

    def string(self, offset, size):
        raw = self.span(offset, size).split(b"\0", 1)[0]
        try:
            return raw.decode("ascii")
        except UnicodeDecodeError as error:
            raise ImportError("non-ASCII asset name") from error

    def table(self, count, offset, stride, limit, label):
        if count < 0 or count > limit:
            raise ImportError("invalid " + label + " count")
        self.span(offset, count*stride, label)
        return [offset+i*stride for i in range(count)]

    def triangles(self, offset, vertex_count, normal_count, declared):
        """Expand MDL strips/fans without changing topology or UV corner data."""
        if not 0 <= declared <= 65536:
            raise ImportError("invalid triangle count")
        result = []
        while True:
            count = self.unpack("<h", offset)[0]
            offset += 2
            if count == 0:
                break
            if abs(count) < 3 or abs(count)>8192:
                raise ImportError("invalid strip/fan length")
            corners = []
            for _ in range(abs(count)):
                vi, ni, s, t = self.unpack("<4h", offset)
                offset += 8
                if not 0 <= vi < vertex_count or not 0 <= ni < normal_count:
                    raise ImportError("triangle vertex/normal index outside model")
                corners.append((vi, ni, s, t))
            for i in range(2, len(corners)):
                order = (0, i-1, i) if count < 0 else ((i-2, i-1, i) if i%2 == 0 else (i-1, i-2, i))
                result.append(tuple(corners[j] for j in order))
            if len(result)>declared:
                raise ImportError("triangle stream exceeds declared count")
        if len(result) != declared:
            raise ImportError("triangle stream does not match declared count")
        return result


def chunk(kind, payload):
    return struct.pack(">I", len(payload))+kind+payload+struct.pack(">I", zlib.crc32(kind+payload)&0xffffffff)


def png_rgba(width, height, rgba):
    if len(rgba) != width*height*4:
        raise ImportError("incorrect PNG pixel buffer size")
    rows = b"".join(b"\0"+rgba[y*width*4:(y+1)*width*4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR", struct.pack(">2I5B", width, height, 8, 6, 0, 0, 0))
            +chunk(b"IDAT", zlib.compress(rows, 9))+chunk(b"IEND", b""))


def atlas(textures):
    width, pad = 1024, 4
    x = y = row_height = 0
    placement = {}
    for name, texture in textures.items():
        w, h = texture["width"], texture["height"]
        if w+2*pad > width:
            raise ImportError("texture is wider than atlas")
        if x+w+2*pad > width:
            x = 0
            y += row_height
            row_height = 0
        placement[name] = (x+pad, y+pad)
        x += w+2*pad
        row_height = max(row_height, h+2*pad)
    used = y+row_height
    height = 1 << max(0, (used-1).bit_length())
    if height > 4096:
        raise ImportError("atlas exceeds size limit")
    pixels = bytearray(width*height*4)
    for name, texture in textures.items():
        tx, ty = placement[name]
        w, h, raw = texture["width"], texture["height"], texture["rgba"]
        # Repeat-border texels preserve GL_REPEAT sampling at source UV zero.
        for dy in range(-pad, h+pad):
            for dx in range(-pad, w+pad):
                source = ((dy%h)*w+dx%w)*4
                target = ((ty+dy)*width+tx+dx)*4
                pixels[target:target+4] = raw[source:source+4]
    return width, height, placement, bytes(pixels)


def convert(data):
    mdl = Mdl(data)
    bone_table = mdl.table(mdl.i(140), mdl.i(144), 112, 128, "bones")
    bones = [{"name": mdl.string(p, 32), "parent": mdl.i(p+32),
              "value": mdl.unpack("<6f", p+64), "scale": mdl.unpack("<6f", p+88)} for p in bone_table]
    sequences = []
    sequence_table = mdl.table(mdl.i(164), mdl.i(168), 176, 2048, "sequences")
    idle = None
    for p in sequence_table:
        name, fps, frames = mdl.string(p, 32), mdl.unpack("<f",p+32)[0], mdl.i(p+56)
        if fps<=0 or not 1<=frames<=65536 or mdl.i(p+120)!=1 or mdl.i(p+156)!=0:
            raise ImportError("unsupported animation timing/blend/group")
        mdl.span(mdl.i(p+124),len(bones)*12,"animation channels")
        sequences.append({"name":name,"frames":frames,"fps":fps})
        if name.lower()=="idle1":
            idle = mdl.i(p+124)
    if idle is None:
        raise ImportError("missing original idle1 reference pose")
    # Decode frame zero from the GoldSrc run-length encoded channels. The source
    # bind transforms happen to match this stock model's weapon pose, but the
    # conversion must use the actual reference pose rather than assume that.
    for index, (p, bone) in enumerate(zip(bone_table,bones)):
        values = list(bone["value"])
        for axis in range(6):
            channel = idle+12*index
            offset = mdl.unpack("<H",channel+2*axis)[0]
            if offset:
                if offset<12:
                    raise ImportError("animation channel overlaps its offset table")
                valid,total = mdl.unpack("<2B",channel+offset)
                if not 1<=valid<=total:
                    raise ImportError("invalid animation run-length span")
                mdl.span(channel+offset,2*(valid+1),"animation values")
                values[axis] += mdl.unpack("<h",channel+offset+2)[0]*bone["scale"][axis]
        if any(not math.isfinite(v) or abs(v)>1e8 for v in values):
            raise ImportError("invalid decoded reference pose")
        bone["value"] = tuple(values)
    by_name = {bone["name"]: i for i, bone in enumerate(bones)}
    if len(by_name) != len(bones) or any(b["parent"] >= len(bones) or b["parent"] < -1 for b in bones):
        raise ImportError("duplicate bone names or invalid bone parent")
    for index in range(len(bones)):
        visited = set()
        while index != -1:
            if index in visited:
                raise ImportError("cyclic bone hierarchy")
            visited.add(index)
            index = bones[index]["parent"]
    required = ("Bone_AK47", "Bone50", "Bone52")
    if not all(name in by_name for name in required):
        raise ImportError("unsupported AK skeleton; expected original Bone_AK47/Bone50/Bone52")
    root, magazine, bolt = (by_name[name] for name in required)
    relative = {root: (IDENTITY, (0., 0., 0.))}

    def bone_pose(index, visiting=()):
        if index in relative:
            return relative[index]
        if index < 0 or index >= len(bones) or index in visiting:
            raise ImportError("weapon bone is not a descendant of its root, or cyclic bone hierarchy")
        bone = bones[index]
        rotation, origin = bone_pose(bone["parent"], visiting+(index,))
        value = bone["value"]
        relative[index] = (multiply(rotation, euler_matrix(value[3:])), add(origin, rotate(rotation, value[:3])))
        return relative[index]

    bodyparts = mdl.table(mdl.i(204), mdl.i(208), 76, 32, "bodyparts")
    selected = [p for p in bodyparts if mdl.string(p, 64).lower() == "weapon"]
    if len(selected) != 1 or mdl.i(selected[0]+64) != 1:
        raise ImportError("expected one weapon bodypart/model, separate from the arms")
    model = mdl.i(selected[0]+72)
    mdl.span(model, 112, "weapon model")
    nv, nn = mdl.i(model+80), mdl.i(model+92)
    vertex_table = mdl.table(nv, mdl.i(model+88), 12, 8192, "vertices")
    normal_table = mdl.table(nn, mdl.i(model+100), 12, 8192, "normals")
    vertex_bones = mdl.span(mdl.i(model+84), nv, "vertex bones")
    normal_bones = mdl.span(mdl.i(model+96), nn, "normal bones")
    positions, normals = [], []
    for p, bone in zip(vertex_table, vertex_bones):
        matrix, origin = bone_pose(bone)
        positions.append(canonical_point(add(rotate(matrix, mdl.vec(p)), origin)))
    for p, bone in zip(normal_table, normal_bones):
        matrix, _ = bone_pose(bone)
        normals.append(unit(canonical_direction(rotate(matrix, mdl.vec(p)))))
    if not positions or not normals:
        raise ImportError("empty weapon geometry")
    if any(abs(component)>4 for position in positions for component in position):
        raise ImportError("weapon geometry exceeds runtime bounds")

    texture_table = mdl.table(mdl.i(180), mdl.i(184), 80, 128, "textures")
    skinrefs, families = mdl.i(192), mdl.i(196)
    mdl.table(skinrefs*families, mdl.i(200), 2, 16384, "skin families")
    if skinrefs<=0 or families!=1:
        raise ImportError("expected one embedded skin family")
    textures, meshes, total_triangles = {}, [], 0
    for p in mdl.table(mdl.i(model+72), mdl.i(model+76), 20, 256, "meshes"):
        skinref = mdl.i(p+8)
        if not 0 <= skinref < skinrefs:
            raise ImportError("mesh skin reference outside skin table")
        ti = mdl.unpack("<H", mdl.i(200)+2*skinref)[0]
        if ti >= len(texture_table):
            raise ImportError("skin texture index outside texture table")
        t = texture_table[ti]
        name = mdl.string(t, 64).lower()
        if name in textures and textures[name]["source_index"] != ti:
            raise ImportError("ambiguous duplicate texture name")
        if name not in textures:
            w, h, offset, flags = mdl.i(t+68), mdl.i(t+72), mdl.i(t+76), mdl.i(t+64)
            if flags != 0:
                raise ImportError("unsupported texture flags; the runtime supports original opaque AK materials only")
            if not 1<=w<=512 or not 1<=h<=512:
                raise ImportError("unsupported embedded texture dimensions")
            indices = mdl.span(offset, w*h, "texture pixels")
            palette = mdl.span(offset+w*h, 768, "texture palette")
            rgba = bytearray()
            for color in indices:
                rgba.extend(palette[color*3:color*3+3])
                rgba.append(255)
            textures[name] = {"width":w, "height":h, "flags":flags, "rgba":bytes(rgba), "source_index":ti}
        declared = mdl.i(p)
        total_triangles += declared
        if total_triangles > 131072:
            raise ImportError("combined triangle count exceeds runtime limit")
        triangles = mdl.triangles(mdl.i(p+4), nv, nn, declared)
        for triangle in triangles:
            for _, _, s, t in triangle:
                if not 0<=s<textures[name]["width"] or not 0<=t<textures[name]["height"]:
                    raise ImportError("out-of-range source UV; refusing to distort tiled texture coordinates")
        meshes.append((name, triangles))
    expected_textures = {"wood.bmp", "lower_body.bmp", "forearm.bmp", "barrel.bmp", "upper_body.bmp", "reticle.bmp", "handle.bmp", "magazine.bmp"}
    if set(textures) != expected_textures:
        raise ImportError("unsupported AK skin/material inventory")

    aw, ah, placement, pixels = atlas(textures)
    mag_points = [p for p, b in zip(positions, vertex_bones) if b==magazine]
    if not mag_points or bolt not in vertex_bones:
        raise ImportError("missing detachable magazine or charging handle geometry")
    seat = tuple((min(p[a] for p in mag_points)+max(p[a] for p in mag_points))*.5 for a in range(3))
    # Contact points are inside the original geometry. They are not new meshes.
    anchors = {
        "muzzle":canonical_point((.015,-19.55,3.34)),
        "eject":canonical_point((-.43,-5.35,3.90)),
        "primary":canonical_point((.015,1.0,.55)),
        "support":canonical_point((.015,-9.7,2.75)),
        "magazineSeat":seat,"magazineContact":(0.,-.035,0.),
        "charge":canonical_point((-.60,-5.0,3.85)),
        "ironRear":canonical_point((.015,-6.245,5.075)),
        "ironFront":canonical_point((.015,-19.06,5.0)),
        "optic":canonical_point((.015,-6.245,5.075)),
        "trigger":canonical_point((.015,-1.15,2.0)),
        "primaryAxis":unit(canonical_direction((0.,-.57,.82))),
        "supportAxis":unit(canonical_direction((0.,-1.,0.))),
    }
    parts = [{"vertices":[], "indices":[], "lookup":{}} for _ in PART_NAMES]
    reversed_faces = 0
    for material, triangles in meshes:
        tx, ty = placement[material]
        for corners in triangles:
            roles = {3 if vertex_bones[v]==magazine else 4 if vertex_bones[v]==bolt else 0 for v,_,_,_ in corners}
            if len(roles)!=1:
                raise ImportError("triangle crosses independent weapon action parts")
            role = roles.pop()
            if role==0:
                role = 1 if material in ("wood.bmp","forearm.bmp","handle.bmp") else 2 if material=="reticle.bmp" else 0
            part = parts[role]
            face = []
            for vi, ni, s, t in corners:
                key = (vi, ni, s, t, material)
                if key not in part["lookup"]:
                    pos = sub(positions[vi], seat) if role==3 else positions[vi]
                    value = pos+normals[ni]+((tx+s)/aw,(ty+t)/ah)
                    part["lookup"][key] = len(part["vertices"])
                    part["vertices"].append(value)
                face.append(part["lookup"][key])
            v0,v1,v2=(part["vertices"][i] for i in face)
            face_normal=cross(sub(v1[:3],v0[:3]),sub(v2[:3],v0[:3]))
            average=tuple(v0[i]+v1[i]+v2[i] for i in range(3,6))
            if dot(face_normal, average)<0:
                face[1],face[2]=face[2],face[1]
                reversed_faces+=1
            part["indices"].extend(face)
    packed=bytearray(struct.pack("<8s3I",MAGIC,5,aw,ah))
    if sum(len(part["vertices"]) for part in parts)>65536:
        raise ImportError("combined vertex count exceeds runtime limit")
    for name in ANCHOR_NAMES:
        packed.extend(struct.pack("<3f",*anchors[name]))
    packed.extend(struct.pack("<2f",0.,2.0079*SCALE))
    for part in parts:
        packed.extend(struct.pack("<2I",len(part["vertices"]),len(part["indices"])))
        for vertex in part["vertices"]:
            packed.extend(struct.pack("<8f",*vertex))
        if part["indices"]:
            packed.extend(struct.pack("<%dI"%len(part["indices"]),*part["indices"]))
    png=png_rgba(aw,ah,pixels)
    manifest={
        "format":MAGIC.decode(),"source_sha256":hashlib.sha256(data).hexdigest(),
        "source_bytes":len(data),"source_name":mdl.string(8,64),"source_mdl_version":10,
        "source_weapon_vertices":nv,"source_weapon_triangles":sum(len(t) for _,t in meshes),
        "excluded_bodyparts":[mdl.string(p,64) for p in bodyparts if p!=selected[0]],
        "source_sequences":sequences,"reference_pose":"idle1 frame 0","source_bones":{"root":root,"magazine":magazine,"bolt":bolt},
        "transform":{"scale":SCALE,"axis":"(-X,Z,Y)","source_center_x":.015,"pitch_radians":PITCH,"offset":OFFSET,"determinant_sign":1},
        "anchors":anchors,"magazine_tilt":0.,"bolt_travel":2.0079*SCALE,
        "atlas":{"width":aw,"height":ah,"padding":4,"uv":"source pixel coordinates, no vertical flip","textures":{
            name:{"width":t["width"],"height":t["height"],"flags":t["flags"],"placement":placement[name],"rgba_sha256":hashlib.sha256(t["rgba"]).hexdigest()} for name,t in textures.items()}},
        "parts":[{"name":name,"vertices":len(p["vertices"]),"triangles":len(p["indices"])//3} for name,p in zip(PART_NAMES,parts)],
        "faces_reoriented_to_source_normals":reversed_faces,
        "runtime_sha256":{"pack.bin":hashlib.sha256(packed).hexdigest(),"atlas.png":hashlib.sha256(png).hexdigest()},
        "provenance":"Converted only from a user-supplied local model. Original game assets remain the property of their rights holders. No redistribution permission is implied."
    }
    return bytes(packed),png,manifest


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path,help="locally supplied cstrike/models/v_ak47.mdl")
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args(argv)
    try:
        if args.source.stat().st_size>16*1024*1024:
            raise ImportError("source exceeds 16 MiB")
        packed,png,manifest=convert(args.source.read_bytes())
        # Review builds may be shared: retain identity/hash without disclosing
        # the importing computer's directory layout or account name.
        manifest["source_file"]=args.source.name
        args.output.mkdir(parents=True,exist_ok=True)
        # Compute/validate everything before writing any output; manifest last.
        for name,content in (("pack.bin",packed),("atlas.png",png),("provenance.json",(json.dumps(manifest,indent=2)+"\n").encode())):
            temporary=args.output/(name+".tmp")
            temporary.write_bytes(content)
            temporary.replace(args.output/name)
        print("Imported AK-47: %d original weapon triangles, %d textures, five render parts"%(manifest["source_weapon_triangles"],len(manifest["atlas"]["textures"])))
        print("Output: "+str(args.output.resolve()))
        return 0
    except (OSError,ImportError,struct.error) as error:
        print("AK-47 import failed: "+str(error),file=sys.stderr)
        return 1


if __name__=="__main__":
    raise SystemExit(main())
