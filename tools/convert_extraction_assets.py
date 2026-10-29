"""Bake the licensed horror character rigs into BREACH's bounded mesh format.

Run with official Blender 3.6 LTS:
  blender -b --factory-startup --disable-autoexec --python tools/convert_extraction_assets.py

Sources are read from build_assets_research/{horror_monster,thin_zombie}; see
assets/extraction/creatures/sources.json for their original downloads/licenses.
No runtime Blender, FBX SDK, Python or external animation dependency is needed.
"""
import json
import hashlib
import math
import struct
import sys
import argparse
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

ROOT = Path.cwd()
OUT = ROOT / "assets/extraction/creatures"
FPS = 15
BASIS = Matrix(((-1, 0, 0), (0, 0, 1), (0, 1, 0)))  # Blender Z-up/-Y-forward -> engine Y-up/-Z-forward


def open_source(path):
    # Rebuild only the audited source inputs, never an accidentally substituted
    # project file. Scripts in downloaded .blend files remain disabled as well.
    provenance = json.loads((OUT / "sources.json").read_text())
    relative = path.relative_to(ROOT / "build_assets_research").as_posix()
    expected = next(x["sha256"] for x in provenance["original_geometry_files"] if x["file"] == relative)
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError("Source checksum does not match audited provenance: " + relative)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if path.suffix == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(path), use_scripts=False)
    else:
        bpy.ops.import_scene.fbx(filepath=str(path), use_anim=True)
    mesh = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    rig = max((o for o in bpy.data.objects if o.type == "ARMATURE"), key=lambda o: len(o.data.bones))
    return mesh, rig


def geometry(mesh):
    graph = bpy.context.evaluated_depsgraph_get()
    obj = mesh.evaluated_get(graph)
    data = obj.to_mesh()
    data.calc_loop_triangles()
    data.calc_normals()
    normal_matrix = obj.matrix_world.to_3x3().inverted().transposed()
    pos = np.array([tuple(BASIS @ (obj.matrix_world @ v.co)) for v in data.vertices], dtype=np.float32)
    normal = np.array([tuple((BASIS @ normal_matrix @ v.normal).normalized()) for v in data.vertices], dtype=np.float32)
    uv = data.uv_layers.active.data
    refs, tex, indices, lookup = [], [], [], {}
    for triangle in data.loop_triangles:
        for loop in triangle.loops:
            source = data.loops[loop].vertex_index
            value = uv[loop].uv
            key = (source, round(value.x, 6), round(value.y, 6))
            if key not in lookup:
                lookup[key] = len(refs)
                refs.append(source)
                tex.append((value.x, 1 - value.y))
            indices.append(lookup[key])
    obj.to_mesh_clear()
    return pos, normal, np.array(refs), np.array(tex, dtype="<f4"), np.array(indices, dtype="<u4")


def frame(value):
    bpy.context.scene.frame_set(math.floor(value), subframe=value % 1)
    bpy.context.view_layer.update()


def ground(pos, normal, scale, root):
    p = pos.copy()
    p[:, 0] -= root.x
    p[:, 2] -= root.z
    p *= scale
    p[:, 1] += .025 - p[:, 1].min()
    return p, normal.copy()


def root_position(rig, name):
    return BASIS @ (rig.matrix_world @ rig.pose.bones[name].head)


def save(name, uv, indices, clips):
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / (name + ".bwm")
    report = {"name": name, "vertices": len(uv), "triangles": len(indices) // 3, "clips": []}
    with path.open("wb") as f:
        f.write(struct.pack("<8sIII", b"BWMESH01", len(uv), len(indices), len(clips)))
        f.write(uv.tobytes())
        f.write(indices.tobytes())
        for clip_name, duration, loop, poses in clips:
            p = np.stack([pose[0] for pose in poses])
            n = np.stack([pose[1] for pose in poses])
            low = p.min(axis=(0, 1))
            span = np.maximum(p.max(axis=(0, 1)) - low, .001)
            qp = np.round(np.clip((p - low) / span, 0, 1) * 65535).astype("<u2")
            qn = np.round(np.clip(n, -1, 1) * 32767).astype("<i2")
            packed = np.empty(p.shape[:2] + (6,), dtype="<u2")
            packed[:, :, :3] = qp
            packed[:, :, 3:] = qn.view("<u2")
            f.write(struct.pack("<16sfII6f", clip_name.encode(), duration, len(poses), int(loop), *low, *span))
            f.write(packed.tobytes())
            report["clips"].append({"name": clip_name, "seconds": duration, "frames": len(poses), "min": low.tolist(), "max": (low + span).tolist()})
    print("BAKED", path, path.stat().st_size, flush=True)
    return report


def smooth(t):
    t = max(0, min(1, t))
    return t * t * (3 - 2 * t)


def tumble(pos, normal, t):
    """A planted collapse and side settle, used with the creature's bent rig pose."""
    angle = smooth(t) * 1.53
    matrix = np.array(Matrix.Rotation(angle, 3, "Z") @ Matrix.Rotation(.20 * smooth(t), 3, "X"))
    p = pos @ matrix.T
    n = normal @ matrix.T
    p[:, 1] += .025 - p[:, 1].min()
    return p.astype(np.float32), n.astype(np.float32)


def export_horror():
    folder = ROOT / "build_assets_research/horror_monster/Poses"
    mesh, rig = open_source(folder / "Idle.fbx")
    frame(2)
    p, n, refs, uv, indices = geometry(mesh)
    scale = 1.96 / (p[:, 1].max() - p[:, 1].min())
    clips = []
    for name, file in (("idle", "Idle"), ("walk", "Walk"), ("run", "Run")):
        mesh, rig = open_source(folder / (file + ".fbx"))
        action = rig.animation_data.action
        start, end = action.frame_range
        duration = (end - start) / bpy.context.scene.render.fps
        poses = []
        for t in np.linspace(0, 1, math.ceil(duration * FPS) + 1):
            frame(start + t * (end - start))
            p, n, r, u, ix = geometry(mesh)
            assert np.array_equal(refs, r) and np.array_equal(indices, ix) and np.allclose(uv, u)
            p, n = ground(p, n, scale, root_position(rig, "joint1"))
            poses.append((p[refs], n[refs]))
        # Close the original locomotion/idle loops exactly before interpolation.
        poses[-1] = poses[0]
        clips.append((name, duration, True, poses))
    mesh, rig = open_source(folder / "Poses.fbx")
    poses = []
    for t in np.linspace(0, 1, 25):
        # Original authored anticipation, two-arm strike and recovery poses.
        source_frame = float(np.interp(t, [0, .30, .55, .78, 1], [2, 3, 5, 6, 2]))
        frame(source_frame)
        p, n, r, u, ix = geometry(mesh)
        assert np.array_equal(refs, r) and np.array_equal(indices, ix)
        p, n = ground(p, n, scale, root_position(rig, "joint1"))
        poses.append((p[refs], n[refs]))
    clips.append(("attack", 1.6, False, poses))
    poses = []
    for t in np.linspace(0, 1, 25):
        # Bend knees/shoulders using original rig poses before the side collapse.
        frame(2 + smooth(t * 1.6) * 2)
        p, n, r, u, ix = geometry(mesh)
        p, n = ground(p, n, scale, root_position(rig, "joint1"))
        p, n = tumble(p, n, t)
        poses.append((p[refs], n[refs]))
    clips.append(("death", 1.6, False, poses))
    return save("horror", uv, indices, clips)


def point_bone(rig, name, head, tail):
    bone = rig.pose.bones[name]
    rest = bone.bone.matrix_local.copy()
    direction = (Vector(tail) - Vector(head)).normalized()
    old_direction = (bone.bone.tail_local - bone.bone.head_local).normalized()
    rot = old_direction.rotation_difference(direction).to_matrix().to_4x4()
    matrix = rot @ rest
    matrix.translation = Vector(head)
    bone.matrix = matrix
    bpy.context.view_layer.update()


def limb(rig, upper, lower, origin, target, bend):
    a, b = rig.data.bones[upper].length, rig.data.bones[lower].length
    origin, target = Vector(origin), Vector(target)
    direction = target - origin
    d = min(direction.length, a + b - .001)
    direction.normalize()
    target = origin + direction * d
    along = (d*d + a*a - b*b) / (2*d)
    bend = Vector(bend)
    bend = (bend - direction * direction.dot(bend)).normalized()
    joint = origin + direction * along + bend * math.sqrt(max(0, a*a - along*along))
    point_bone(rig, upper, origin, joint)
    point_bone(rig, lower, joint, target)
    return target


def crawl_pose(rig, t, motion=0, strike=0, collapse=0):
    for bone in rig.pose.bones:
        bone.matrix_basis.identity()
        for constraint in bone.constraints:
            constraint.influence = 0
    bpy.context.view_layer.update()
    bob = math.sin(t * math.tau * 2) * .015 * motion
    # Collapse the actual articulated rig into a low prone rest. Rolling the
    # spread crawl stance as a rigid body leaves hands and knees propped aloft.
    fold = smooth(collapse)
    hip = Vector((0, .12, .43 + bob - .33 * fold))
    point_bone(rig, "hips", hip, hip + Vector((0, -.215, .075 - .065 * fold)))
    for name, pitch in (("spine", .19), ("ribs", .13)):
        b = rig.pose.bones[name]
        head = b.head.copy()
        point_bone(rig, name, head, head + Vector((0, -1, pitch * (1-fold) - .025 * fold)) * b.bone.length)
    b = rig.pose.bones["neck"]
    point_bone(rig, "neck", b.head.copy(), b.head + Vector((0, -.035 - .05*fold, .085 * (1-fold))))
    b = rig.pose.bones["head"]
    point_bone(rig, "head", b.head.copy(), b.head + Vector((0, -.04 - .16*fold, .20 * (1-fold) - .025*fold)))
    for side, sign in (("L", 1), ("R", -1)):
        phase = t * math.tau + (0 if sign == 1 else math.pi)
        step = math.sin(phase) * .15 * motion
        lift = max(0, math.cos(phase)) * .08 * motion
        b = rig.pose.bones["thigh." + side]
        ankle = limb(rig, "thigh." + side, "shin." + side, b.head.copy(), (sign*(.30-.12*fold), .43 + step - .12*fold, .12 + lift - .065*fold), (sign, -.15 + .5*fold, .1*(1-fold)))
        # Heel vertices are parented to the independent IK control in the source
        # rig. Move that control too, otherwise the heel stretches back to rest.
        point_bone(rig, "lk_foot." + side, ankle, ankle + Vector((0, -.10*fold, -.12*(1-fold))))
        point_bone(rig, "foot." + side, ankle, ankle + Vector((0, -.09, -.08*(1-fold)-.01*fold)))
        b = rig.pose.bones["upper_arm." + side]
        hand = limb(rig, "upper_arm." + side, "forearm." + side, b.head.copy(), (sign*(.41-.13*fold), -.62 - step - strike*.38 - .10*fold, .12 + lift + strike*.24 - .075*fold), (sign, .15, .05*(1-fold)))
        point_bone(rig, "hand." + side, hand, hand + Vector((0, -.07, -.03*(1-fold))))


def export_thin(crawler=False):
    mesh, rig = open_source(ROOT / "build_assets_research/thin_zombie/new_thin_zombie.blend")
    rig.animation_data.action = bpy.data.actions["idle"]
    frame(0)
    p, n, refs, uv, indices = geometry(mesh)
    scale = 1.96 / (p[:, 1].max() - p[:, 1].min())
    clips = []
    if crawler:
        rig.animation_data_clear()
    for name, source in (("idle", "idle"), ("walk", "walk"), ("run", "run"), ("attack", "attack2"), ("death", "dead1")):
        action = bpy.data.actions[source]
        start, end = action.frame_range
        duration = (end - start) / 24
        if crawler:
            duration = {"idle": 2, "walk": 1.3, "run": .9, "attack": 1.5, "death": 1.6}[name]
        else:
            rig.animation_data.action = action
        poses = []
        for t in np.linspace(0, 1, math.ceil(duration * FPS) + 1):
            if crawler:
                motion = 1 if name in ("walk", "run") else 0
                strike = math.sin(t * math.pi)**2 if name == "attack" else 0
                crawl_pose(rig, t, motion, strike, t if name == "death" else 0)
            else:
                frame(start + t * (end - start))
            p, n, r, u, ix = geometry(mesh)
            assert np.array_equal(refs, r) and np.array_equal(indices, ix)
            p, n = ground(p, n, scale, root_position(rig, "hips"))
            if crawler:
                p[:, 2] += .22  # align the actual head to the low-creature hit volume
            poses.append((p[refs], n[refs]))
        loop = name in ("idle", "walk", "run")
        if loop:
            poses[-1] = poses[0]
        clips.append((name, duration, loop, poses))
    return save("crawler" if crawler else "thin", uv, indices, clips)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", choices=("all", "horror", "thin", "crawler"), default="all")
    options = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    reports = []
    if options.model == "all":
        reports = [export_horror(), export_thin(), export_thin(True)]
    else:
        report = export_horror() if options.model == "horror" else export_thin(options.model == "crawler")
        previous = json.loads((OUT / "models.json").read_text())
        reports = [report if item["name"] == options.model else item for item in previous["models"]]
    # Match the repository's LF attributes so checksums survive Windows checkout.
    metadata = OUT / "models.json"
    metadata.write_bytes((json.dumps({"format": "BWMESH01", "sample_fps": FPS, "models": reports}, indent=2) + "\n").encode("utf-8"))
    manifest = OUT / "sources.json"
    provenance = json.loads(manifest.read_text())
    for entry in provenance["models"] + provenance["metadata_files"]:
        path = OUT / entry["file"]
        entry["sha256"] = hashlib.sha256(path.read_bytes()).hexdigest()
        entry["bytes"] = path.stat().st_size
        if path.suffix == ".bwm":
            report = next(item for item in reports if item["name"] == path.stem)
            entry["clips"] = [{key: clip[key] for key in ("name", "seconds", "frames")} for clip in report["clips"]]
    manifest.write_bytes((json.dumps(provenance, indent=2) + "\n").encode("utf-8"))
