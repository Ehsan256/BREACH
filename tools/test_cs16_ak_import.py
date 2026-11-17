#!/usr/bin/env python3
"""Source-independent importer regression tests; optional local original-model audit.

Run: python tools/test_cs16_ak_import.py [--source path/to/v_ak47.mdl]
The synthetic fixture below is authored test data, not extracted game content.
"""
import argparse
import contextlib
import hashlib
import io
import json
import math
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

import import_cs16_ak as importer


SOURCE = None
MATERIALS = ("wood.bmp", "lower_body.bmp", "forearm.bmp", "barrel.bmp",
             "upper_body.bmp", "reticle.bmp", "handle.bmp", "magazine.bmp")


class Fixture:
    """Small complete MDL with arms excluded, eight skins, and three action bones."""
    def __init__(self):
        self.data = bytearray(244)
        self.data[:4] = b"IDST"
        self.write("<i", 4, 10)
        self.name(8, "synthetic_ak.mdl")
        self.bones = self.alloc(3*112)
        self.write("<2i", 140, 3, self.bones)
        for index, name in enumerate(("Bone_AK47", "Bone50", "Bone52")):
            at = self.bones+112*index
            self.name(at, name)
            self.write("<i", at+32, -1 if index == 0 else 0)
            self.write("<6f", at+64, 0, -2*index, index, 0, 0, 0)
            self.write("<6f", at+88, *([.25]*6))
        self.sequence = self.alloc(176)
        self.write("<2i", 164, 1, self.sequence)
        self.name(self.sequence, "idle1")
        self.write("<f", self.sequence+32, 30.)
        self.write("<i", self.sequence+56, 2)
        self.write("<i", self.sequence+120, 1)
        self.channels = self.alloc(3*12)
        self.write("<i", self.sequence+124, self.channels)
        self.rle = self.alloc(4)
        self.write("<H", self.channels+12+2, self.rle-(self.channels+12))
        self.write("<BBh", self.rle, 1, 2, 4)

        self.bodyparts = self.alloc(3*76)
        self.write("<2i", 204, 3, self.bodyparts)
        for index, name in enumerate(("rhand", "lhand", "weapon")):
            self.name(self.bodyparts+76*index, name)
        self.model = self.alloc(112)
        self.name(self.model, "synthetic_weapon")
        self.write("<i", self.bodyparts+2*76+64, 1)
        self.write("<i", self.bodyparts+2*76+72, self.model)
        self.meshes = self.alloc(8*20)
        self.write("<2i", self.model+72, 8, self.meshes)
        self.vertices = self.alloc(24*12)
        self.vertex_bones = self.alloc(24)
        self.normals = self.alloc(3*12)
        self.normal_bones = self.alloc(3)
        self.write("<3i", self.model+80, 24, self.vertex_bones, self.vertices)
        self.write("<3i", self.model+92, 3, self.normal_bones, self.normals)
        for index in range(3):
            self.write("<3f", self.normals+index*12, 0, 0, 1)
            self.data[self.normal_bones+index] = index
        self.streams = []
        for index in range(8):
            bone = 1 if index == 7 else 2 if index == 1 else 0
            for corner, position in enumerate(((-.3, -index, 2), (.3, -index, 2), (0, -index+.4, 2))):
                vi = index*3+corner
                self.write("<3f", self.vertices+12*vi, *position)
                self.data[self.vertex_bones+vi] = bone
            stream = self.alloc(28)
            self.streams.append(stream)
            self.write("<h", stream, 3)
            for corner in range(3):
                self.write("<4h", stream+2+8*corner, index*3+corner, bone, corner, corner)
            self.write("<3i", self.meshes+20*index, 1, stream, index)

        self.textures = self.alloc(8*80)
        self.write("<2i", 180, 8, self.textures)
        self.skins = self.alloc(16)
        self.write("<3i", 192, 8, 1, self.skins)
        self.write("<8H", self.skins, *range(8))
        self.palette_offsets = []
        for index, name in enumerate(MATERIALS):
            at = self.textures+80*index
            self.name(at, name)
            pixels = self.alloc(16+768)
            self.write("<3i", at+68, 4, 4, pixels)
            self.data[pixels:pixels+16] = bytes(range(15))+b"\xff"
            self.palette_offsets.append(pixels+16)
            for color in range(256):
                self.data[pixels+16+3*color:pixels+16+3*color+3] = bytes((color, index*20, 255-color))
        self.finish()

    def alloc(self, size):
        at = len(self.data)
        self.data.extend(bytes(size))
        return at

    def write(self, fmt, at, *values):
        struct.pack_into(fmt, self.data, at, *values)

    def name(self, at, name):
        self.data[at:at+len(name)+1] = name.encode("ascii")+b"\0"

    def finish(self):
        self.write("<i", 72, len(self.data))
        return bytes(self.data)


def read_png(data):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise AssertionError("invalid PNG signature")
    at, compressed, kinds = 8, b"", []
    width = height = None
    while at < len(data):
        size = struct.unpack_from(">I", data, at)[0]
        kind, payload = data[at+4:at+8], data[at+8:at+8+size]
        crc = struct.unpack_from(">I", data, at+8+size)[0]
        if crc != zlib.crc32(kind+payload)&0xffffffff:
            raise AssertionError("PNG checksum mismatch")
        kinds.append(kind)
        if kind == b"IHDR":
            width, height, depth, color, compression, filtering, interlace = struct.unpack(">2I5B", payload)
            if (depth, color, compression, filtering, interlace) != (8, 6, 0, 0, 0):
                raise AssertionError("unexpected PNG encoding")
        elif kind == b"IDAT":
            compressed += payload
        at += size+12
    raw = zlib.decompress(compressed)
    stride = width*4+1
    if len(raw) != height*stride or kinds != [b"IHDR", b"IDAT", b"IEND"]:
        raise AssertionError("invalid PNG rows/chunks")
    if any(raw[y*stride] != 0 for y in range(height)):
        raise AssertionError("unexpected row filter")
    return width, height, b"".join(raw[y*stride+1:(y+1)*stride] for y in range(height))


def read_pack(data):
    magic, count, width, height = struct.unpack_from("<8s3I", data)
    if magic != b"CSAK0001" or count != 5:
        raise AssertionError("invalid pack header")
    anchors = dict(zip(importer.ANCHOR_NAMES, (struct.unpack_from("<3f", data, 20+12*i) for i in range(13))))
    tilt, travel = struct.unpack_from("<2f", data, 176)
    at, parts = 184, []
    for _ in range(count):
        nv, ni = struct.unpack_from("<2I", data, at)
        at += 8
        vertices = [struct.unpack_from("<8f", data, at+32*i) for i in range(nv)]
        at += nv*32
        indices = struct.unpack_from("<%dI"%ni, data, at)
        at += ni*4
        if ni%3 or any(index >= nv for index in indices):
            raise AssertionError("invalid triangle indices")
        if any(not math.isfinite(v) for vertex in vertices for v in vertex):
            raise AssertionError("non-finite vertex data")
        if any(abs(sum(x*x for x in vertex[3:6])-1.)>1e-5 for vertex in vertices):
            raise AssertionError("non-unit normal")
        if any(not 0<=v<=1 for vertex in vertices for v in vertex[6:]):
            raise AssertionError("UV outside atlas")
        parts.append((vertices, indices))
    if at != len(data):
        raise AssertionError("unparsed trailing pack bytes")
    return anchors, parts, (width, height), (tilt, travel)


class ImportTests(unittest.TestCase):
    def setUp(self):
        self.fixture = Fixture()

    def reject(self, mutate, message=None):
        fixture = Fixture()
        mutate(fixture)
        with self.assertRaises(importer.ImportError) as caught:
            importer.convert(bytes(fixture.data))
        if message:
            self.assertIn(message, str(caught.exception))

    def test_complete_synthetic_conversion_and_binary_contract(self):
        packed, png, manifest = importer.convert(self.fixture.finish())
        anchors, parts, dimensions, movement = read_pack(packed)
        self.assertEqual(dimensions, read_png(png)[:2])
        self.assertEqual(sum(len(p[1])//3 for p in parts), 8)
        self.assertTrue(all(p[0] and p[1] for p in parts))
        self.assertEqual(manifest["excluded_bodyparts"], ["rhand", "lhand"])
        self.assertEqual(manifest["source_bones"], {"root":0, "magazine":1, "bolt":2})
        self.assertEqual(manifest["source_weapon_vertices"], 24)
        self.assertEqual(manifest["source_weapon_triangles"], 8)
        self.assertEqual(manifest["reference_pose"], "idle1 frame 0")
        self.assertAlmostEqual(anchors["ironRear"][1], anchors["ironFront"][1], places=7)
        self.assertLess(anchors["supportAxis"][2], -.99)
        self.assertAlmostEqual(movement[0], 0.)
        self.assertAlmostEqual(movement[1], .080316, places=7)
        for name, data in (("pack.bin", packed), ("atlas.png", png)):
            self.assertEqual(manifest["runtime_sha256"][name], hashlib.sha256(data).hexdigest())
        self.assertEqual(manifest["source_sha256"], hashlib.sha256(self.fixture.data).hexdigest())
        self.assertEqual(importer.convert(self.fixture.finish()), (packed, png, manifest))

    def test_synthetic_palette_atlas_preserves_texels_orientation_and_repeat_edges(self):
        _, png, manifest = importer.convert(self.fixture.finish())
        width, _, rgba = read_png(png)
        for index, name in enumerate(MATERIALS):
            x, y = manifest["atlas"]["textures"][name]["placement"]
            for dy in range(-4, 8):
                for dx in range(-4, 8):
                    color = (dy%4)*4+dx%4
                    if color == 15:
                        color = 255
                    at = ((y+dy)*width+x+dx)*4
                    self.assertEqual(rgba[at:at+4], bytes((color, index*20, 255-color, 255)))

    def test_reference_pose_decodes_rle_and_root_transform_is_removed(self):
        pack_a, _, _ = importer.convert(self.fixture.finish())
        self.fixture.write("<h", self.fixture.rle+2, 0)
        pack_b, _, _ = importer.convert(self.fixture.finish())
        anchor_a, parts_a, _, _ = read_pack(pack_a)
        anchor_b, parts_b, _, _ = read_pack(pack_b)
        delta = importer.canonical_direction((0., 1., 0.))
        for index in range(3):
            self.assertAlmostEqual(anchor_a["magazineSeat"][index]-anchor_b["magazineSeat"][index], delta[index]*.04, places=6)
        for vertex_a, vertex_b in zip(parts_a[3][0], parts_b[3][0]):
            for a, b in zip(vertex_a, vertex_b):
                self.assertAlmostEqual(a, b, places=6)
        self.fixture.write("<6f", self.fixture.bones+64, 55., 44., -12., 1., .2, -.5)
        self.assertEqual(pack_b, importer.convert(self.fixture.finish())[0])

    def test_magazine_vertices_are_centered_and_normals_face_outward(self):
        packed, _, _ = importer.convert(self.fixture.finish())
        _, parts, _, _ = read_pack(packed)
        for axis in range(3):
            values = [v[axis] for v in parts[3][0]]
            self.assertAlmostEqual(min(values)+max(values), 0., places=6)
        for vertices, indices in parts:
            for at in range(0, len(indices), 3):
                a, b, c = (vertices[i] for i in indices[at:at+3])
                normal = importer.cross(importer.sub(b[:3], a[:3]), importer.sub(c[:3], a[:3]))
                self.assertGreater(importer.dot(normal, a[3:6]), 0.)

    def test_coordinate_transform_preserves_uniform_scale_and_handedness(self):
        basis = [importer.canonical_direction(v) for v in ((1.,0.,0.),(0.,1.,0.),(0.,0.,1.))]
        self.assertAlmostEqual(importer.dot(importer.cross(basis[0], basis[1]), basis[2]), 1.)
        a, b = (1.,2.,3.), (-2.,4.,-5.)
        distance = math.sqrt(importer.dot(importer.sub(a,b), importer.sub(a,b)))
        delta = importer.sub(importer.canonical_point(a), importer.canonical_point(b))
        self.assertAlmostEqual(math.sqrt(importer.dot(delta,delta)), distance*.04)

    def test_triangle_strips_and_fans(self):
        for count, expected in ((5, ((0,1,2),(2,1,3),(2,3,4))), (-5, ((0,1,2),(0,2,3),(0,3,4)))):
            fixture = Fixture()
            at = fixture.alloc(44)
            fixture.write("<h", at, count)
            for i in range(5):
                fixture.write("<4h", at+2+8*i, i, 0, i, 0)
            triangles = importer.Mdl(fixture.finish()).triangles(at, 5, 1, 3)
            self.assertEqual(tuple(tuple(c[0] for c in t) for t in triangles), expected)

    def test_header_and_table_bounds_rejected(self):
        for data in (b"", b"IDST"+bytes(240), self.fixture.finish()[:-1]):
            with self.assertRaises(importer.ImportError):
                importer.convert(data)
        mutations = (
            lambda f:f.write("<i", 4, 11),
            lambda f:f.write("<i", 72, 1),
            lambda f:f.write("<i", 140, -1),
            lambda f:f.write("<i", 140, 129),
            lambda f:f.write("<i", 144, -1),
            lambda f:f.write("<i", 144, len(f.data)-1),
            lambda f:f.write("<i", 184, 2147483647),
            lambda f:f.write("<i", f.model+88, len(f.data)-1),
            lambda f:f.write("<i", f.model+80, 8193),
            lambda f:f.write("<i", f.textures+76, len(f.data)-1),
        )
        for index, mutation in enumerate(mutations):
            with self.subTest(index=index):
                self.reject(mutation)

    def test_nonfinite_and_excessive_geometry_rejected(self):
        for value in (float("nan"), float("inf"), -float("inf"), 1e12, 1000.):
            with self.subTest(value=value):
                self.reject(lambda f:f.write("<f", f.vertices, value))
        self.reject(lambda f:f.write("<3f", f.normals, 0,0,0), "normal")
        self.reject(lambda f:f.write("<f", f.bones+88, float("nan")))

    def test_skeleton_and_animation_validation(self):
        mutations = (
            lambda f:f.name(f.bones+112, "Wrong_Magazine"),
            lambda f:f.name(f.bones+112, "Bone_AK47"),
            lambda f:f.write("<i", f.bones+112+32, 99),
            lambda f:f.write("<i", f.bones+112+32, 1),
            lambda f:f.write("<i", f.bones+112+32, -1),
            lambda f:f.write("<B", f.vertex_bones, 255),
            lambda f:f.write("<B", f.normal_bones, 255),
            lambda f:f.name(f.sequence, "missing_idle"),
            lambda f:f.write("<i", f.sequence+120, 2),
            lambda f:f.write("<i", f.sequence+156, 1),
            lambda f:f.write("<i", f.sequence+56, 0),
            lambda f:f.write("<f", f.sequence+32, 0.),
            lambda f:f.write("<2B", f.rle, 0, 1),
            lambda f:f.write("<2B", f.rle, 2, 1),
            lambda f:f.write("<H", f.channels+14, 65535),
        )
        for index, mutation in enumerate(mutations):
            with self.subTest(index=index):
                self.reject(mutation)

    def test_skin_material_and_bodypart_validation(self):
        mutations = (
            lambda f:f.name(f.bodyparts+2*76, "missing_weapon"),
            lambda f:f.write("<i", f.bodyparts+2*76+64, 2),
            lambda f:f.write("<i", 196, 2),
            lambda f:f.write("<i", f.meshes+8, 8),
            lambda f:f.write("<H", f.skins, 65535),
            lambda f:f.write("<i", f.textures+68, 0),
            lambda f:f.write("<i", f.textures+72, 513),
            lambda f:f.name(f.textures, "unknown_material.bmp"),
            lambda f:f.name(f.textures+80, "wood.bmp"),
            lambda f:f.write("<h", f.streams[0]+6, 4),
            lambda f:f.write("<h", f.streams[0]+8, -1),
        )
        for index, mutation in enumerate(mutations):
            with self.subTest(index=index):
                self.reject(mutation)
        for flag in (1,2,4,8,16,32,64,-1):
            with self.subTest(flag=flag):
                self.reject(lambda f:f.write("<i", f.textures+64, flag), "texture flags")

    def test_malformed_triangle_streams(self):
        mutations = (
            lambda f:f.write("<h", f.streams[0], 2),
            lambda f:f.write("<h", f.streams[0], -32768),
            lambda f:f.write("<h", f.streams[0]+2, -1),
            lambda f:f.write("<h", f.streams[0]+2, 24),
            lambda f:f.write("<h", f.streams[0]+4, 3),
            lambda f:f.write("<i", f.meshes, 0),
            lambda f:f.write("<i", f.meshes, 2),
            lambda f:f.write("<i", f.meshes, 65537),
            lambda f:f.write("<i", f.meshes+4, len(f.data)-1),
            lambda f:f.write("<h", f.streams[0]+26, 3),
            lambda f:f.write("<B", f.vertex_bones, 1),
        )
        for index, mutation in enumerate(mutations):
            with self.subTest(index=index):
                self.reject(mutation)

    def test_cli_writes_manifest_hashes_and_invalid_input_preserves_previous_output(self):
        with tempfile.TemporaryDirectory() as directory:
            source, output = Path(directory)/"v_ak47.mdl", Path(directory)/"converted"
            source.write_bytes(self.fixture.finish())
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(importer.main([str(source), "--output", str(output)]), 0)
            manifest = json.loads((output/"provenance.json").read_text())
            before = {p.name:p.read_bytes() for p in output.iterdir()}
            self.assertEqual(set(before), {"pack.bin","atlas.png","provenance.json"})
            self.assertEqual(manifest["source_file"], source.name)
            self.assertNotIn("source_path", manifest)
            self.assertNotIn(directory, (output/"provenance.json").read_text())
            source.write_bytes(b"invalid")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(importer.main([str(source), "--output", str(output)]), 1)
            self.assertEqual(before, {p.name:p.read_bytes() for p in output.iterdir()})


class LocalOriginalTests(unittest.TestCase):
    def setUp(self):
        if SOURCE is None:
            self.skipTest("use --source to audit an independently supplied local original")
        self.data = SOURCE.read_bytes()

    def test_actual_weapon_inventory_atlas_and_segmentation(self):
        pack, png, manifest = importer.convert(self.data)
        anchors, parts, dimensions, movement = read_pack(pack)
        self.assertEqual(manifest["source_weapon_vertices"], 258)
        self.assertEqual(manifest["source_weapon_triangles"], 454)
        self.assertEqual([p["triangles"] for p in manifest["parts"]], [238,112,48,36,20])
        self.assertEqual([p["vertices"] for p in manifest["parts"]], [374,128,81,48,42])
        self.assertEqual(manifest["excluded_bodyparts"], ["rhand", "lhand"])
        self.assertEqual(set(manifest["atlas"]["textures"]), set(MATERIALS))
        self.assertEqual(len(manifest["source_sequences"]), 6)
        self.assertEqual(sum(len(p[1])//3 for p in parts), 454)
        self.assertEqual(dimensions, read_png(png)[:2])
        self.assertAlmostEqual(anchors["ironRear"][1], anchors["ironFront"][1], places=6)
        self.assertLess(anchors["ironFront"][2], anchors["ironRear"][2])
        self.assertLess(anchors["muzzle"][2], -1.2)
        self.assertGreater(movement[1], .08)
        self.assertEqual(importer.convert(self.data), (pack, png, manifest))

    def test_actual_every_palette_texel_preserved(self):
        _, png, manifest = importer.convert(self.data)
        width, _, rgba = read_png(png)
        mdl = importer.Mdl(self.data)
        table = mdl.table(mdl.i(180), mdl.i(184), 80, 128, "textures")
        checked = 0
        for at in table:
            name = mdl.string(at, 64).lower()
            if name not in manifest["atlas"]["textures"]:
                continue
            w,h,offset = mdl.i(at+68), mdl.i(at+72), mdl.i(at+76)
            x,y = manifest["atlas"]["textures"][name]["placement"]
            palette = mdl.span(offset+w*h, 768)
            for row in range(h):
                expected = b"".join(palette[index*3:index*3+3]+b"\xff" for index in self.data[offset+row*w:offset+(row+1)*w])
                start = ((y+row)*width+x)*4
                self.assertEqual(rgba[start:start+w*4], expected)
                checked += w
        self.assertEqual(checked, 114688)

    def test_actual_corrupt_offsets_and_malformed_bones_rejected(self):
        source = importer.Mdl(self.data)
        texture = source.i(184)+3*80  # First weapon texture; hand textures are deliberately ignored.
        bone = source.i(144)
        for at, fmt, value in ((140,"<i",2147483647), (184,"<i",-4),
                               (texture+76,"<i",len(self.data)-1),
                               (bone+112*40+32,"<i",40),
                               (bone+112*40+64,"<f",float("nan"))):
            with self.subTest(offset=at):
                data = bytearray(self.data)
                struct.pack_into(fmt, data, at, value)
                with self.assertRaises(importer.ImportError):
                    importer.convert(bytes(data))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path)
    args, remaining = parser.parse_known_args()
    SOURCE = args.source
    unittest.main(argv=[__file__]+remaining, verbosity=2)
