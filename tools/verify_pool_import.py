"""Independently verify a local fy_pool_day import against the original BSP.

Reads both formats directly; never imports the converter or trusts vertex-audit.json.
Checks all vertex positions and faces, source UVs, sampled palette/lightmap pixels,
sky pixels/hashes, source alpha, six initial door poses and unchanged source bytes.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import re
import struct

from PIL import Image

EXPECTED_BSP_SHA256 = 'fb22ba78a20d762a7114bdd56d62ec01794695ac48c6777f1bbd676ab769d208'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def position(p):
    return struct.pack('<3f', p[0] / 40, (p[2] + 320) / 40, -p[1] / 40)


class Reader:
    def __init__(self, data):
        self.data, self.offset = data, 0

    def take(self, size):
        require(0 <= size <= len(self.data) - self.offset, 'Truncated binary input')
        result = self.data[self.offset:self.offset + size]
        self.offset += size
        return result

    def values(self, fmt):
        return struct.unpack('<' + fmt, self.take(struct.calcsize('<' + fmt)))

    def mesh(self, count, indices):
        require(count < 1000000 and indices < 3000000 and indices % 3 == 0,
                'Invalid output mesh counts')
        vertices = [self.take(44) for _ in range(count)]
        triangles = list(struct.iter_unpack('<3I', self.take(indices * 4)))
        require(all(i < count for triangle in triangles for i in triangle), 'Invalid triangle index')
        return vertices, triangles

    def finished(self):
        require(self.offset == len(self.data), 'Unexpected trailing binary data')


def output_meshes(directory):
    world = Reader((directory / 'world.bin').read_bytes())
    require(world.take(8) == b'D2WORLD1', 'Wrong world format')
    planes, = world.values('I'); world.take(planes * 16)
    nodes, = world.values('I'); world.take(nodes * 12)
    solids, = world.values('I'); world.take(solids * 16)
    atlas_count, = world.values('I')
    batches = []
    for atlas in range(atlas_count):
        count, indices = world.values('II')
        vertices, triangles = world.mesh(count, indices)
        batches.append((atlas, 1.0, False, vertices, triangles))
    world.finished()
    effects = Reader((directory / 'surfaces.bin').read_bytes())
    require(effects.take(8) == b'BSPFX001', 'Wrong transparent surface format')
    groups, = effects.values('I')
    for _ in range(groups):
        atlas, alpha, water, count, indices = effects.values('IfIII')
        require(atlas < atlas_count and water in (0, 1), 'Invalid transparent metadata')
        vertices, triangles = effects.mesh(count, indices)
        batches.append((atlas, alpha, bool(water), vertices, triangles))
    effects.finished()
    return batches, atlas_count, nodes, solids, groups


def face_groups(vertices, triangles):
    """Recover polygon boundaries from contiguous source triangle fans."""
    at, next_vertex = 0, 0
    while at < len(triangles):
        base = triangles[at][0]
        end = at + 1
        while end < len(triangles) and triangles[end][0] == base:
            end += 1
        indices = {i for triangle in triangles[at:end] for i in triangle}
        last = max(indices)
        require(base == next_vertex and indices == set(range(base, last + 1)),
                'Output does not preserve contiguous source face vertices')
        require(end - at == last - base - 1, 'Source face triangulation changed')
        yield vertices[base:last + 1]
        next_vertex, at = last + 1, end
    require(next_vertex == len(vertices), 'Output contains unreferenced vertices')


def verify(bsp, directory, game=None, sky_atlas=None):
    source = bsp.read_bytes()
    source_hash = sha256(source)
    require(source_hash == EXPECTED_BSP_SHA256, 'Not the verified original Pool Day BSP')
    require(struct.unpack_from('<i', source)[0] == 30, 'Not a GoldSource v30 BSP')
    lumps = [struct.unpack_from('<ii', source, 4 + i * 8) for i in range(15)]

    def lump(index):
        offset, length = lumps[index]
        require(0 <= offset <= len(source) and 0 <= length <= len(source) - offset,
                'Invalid source lump')
        return source[offset:offset + length]

    def records(index, fmt):
        return list(struct.iter_unpack('<' + fmt, lump(index)))

    entities = [dict(re.findall(r'"([^"\n]*)"\s*"([^"\n]*)"', block))
                for block in re.findall(r'\{([^}]*)\}', lump(0).decode('latin1'))]
    model_entities = {int(e['model'][1:]): e for e in entities if e.get('model', '').startswith('*')}
    planes = records(1, '4fi'); source_vertices = records(3, '3f')
    texinfo = records(6, '8fii'); faces = records(7, 'hhiHH4Bi')
    edges = records(12, 'HH'); surfedges = [x[0] for x in records(13, 'i')]
    models = records(14, '9f7i'); light = lump(8)
    texture_data = lump(2)
    texture_count, = struct.unpack_from('<I', texture_data)
    textures = []
    for slot in range(texture_count):
        offset, = struct.unpack_from('<i', texture_data, 4 + 4 * slot)
        if offset == -1:
            textures.append(None)
            continue
        name, width, height, mip0, _, _, mip3 = struct.unpack_from('<16s6I', texture_data, offset)
        require(mip0 > 0, 'Pool verifier expects its original embedded textures')
        palette_at = offset + mip3 + width * height // 64
        require(struct.unpack_from('<H', texture_data, palette_at)[0] == 256,
                'Unexpected source palette size')
        textures.append((name.split(b'\0')[0].decode('latin1').lower(), width, height,
                         texture_data[offset + mip0:offset + mip0 + width * height],
                         texture_data[palette_at + 2:palette_at + 770]))

    expected = defaultdict(list)
    expected_positions = Counter()
    missing_faces, door_faces = [], Counter()
    visible_classes = {'func_breakable', 'func_wall', 'func_illusionary', 'func_water',
                       'func_door_rotating', 'func_door', 'func_button'}
    for model, data in enumerate(models):
        entity = model_entities.get(model, {})
        if model and entity.get('classname') not in visible_classes:
            continue
        alpha = float(entity.get('renderamt', '0')) / 255 if entity.get('rendermode', '0') != '0' else 1.0
        if alpha <= 0:
            continue
        translation = tuple(map(float, entity.get('origin', '0 0 0').split()))
        for face in range(data[14], data[14] + data[15]):
            plane, side, first, count, texture_info, *styles_offset = faces[face]
            mapping = texinfo[texture_info]
            texture = textures[mapping[8]]
            if texture and texture[0] in {'sky', 'clip', 'aaatrigger', 'origin'}:
                continue
            if texture is None:
                missing_faces.append((face, mapping[8]))
            points, uvs = [], []
            for edge_index in surfedges[first:first + count]:
                local = source_vertices[edges[abs(edge_index)][int(edge_index < 0)]]
                transformed = tuple(local[i] + translation[i] for i in range(3))
                points.append(position(transformed))
                uvs.append((sum(local[i] * mapping[i] for i in range(3)) + mapping[3],
                            sum(local[i] * mapping[4 + i] for i in range(3)) + mapping[7]))
            normal = planes[plane][:3]
            sign = -1 if side else 1
            normal = struct.pack('<3f', sign * normal[0], sign * normal[2], -sign * normal[1])
            key = tuple(sorted(points))
            expected[key].append(dict(face=face, model=model, points=points, uvs=uvs,
                                      normal=normal, texture=texture, light=styles_offset[-1],
                                      alpha=alpha, water=entity.get('classname') == 'func_water'))
            expected_positions.update(points)
            if entity.get('classname') == 'func_door_rotating':
                door_faces[model] += 1

    doors = {model: entity for model, entity in model_entities.items()
             if entity.get('classname') == 'func_door_rotating'}
    require(len(doors) == 6 and set(door_faces) == set(doors), 'Expected all six initial door poses')
    require(all(e.get('angles') == '0 0 0' and 'origin' in e for e in doors.values()),
            'Original door transform is different from the supported initial pose')
    require(len(missing_faces) == 4 and {slot for _, slot in missing_faces} == {10},
            'Original missing-texture faces differ from the documented four trim faces')
    batches, atlas_count, nodes, solids, groups = output_meshes(directory)
    actual_positions = Counter(v[:12] for _, _, _, vertices, _ in batches for v in vertices)
    require(actual_positions == expected_positions,
            f'Position mismatch: missing={sum((expected_positions-actual_positions).values())}, '
            f'extra={sum((actual_positions-expected_positions).values())}')
    atlases = [Image.open(directory / f'atlas{i}.png').convert('RGB') for i in range(atlas_count)]
    require(all(image.size == (4096, 4096) for image in atlases), 'Atlas resolution changed')
    pixels_checked, largest_error, faces_checked, water_faces, glass_faces = 0, 0, 0, 0, 0
    for atlas_index, alpha, water, vertices, triangles in batches:
        atlas = atlases[atlas_index]
        for polygon in face_groups(vertices, triangles):
            key = tuple(sorted(v[:12] for v in polygon))
            candidates = expected[key]
            require(candidates, 'Unexpected or duplicated output face')
            match = next((i for i, face in enumerate(candidates)
                          if all(v[12:24] == face['normal'] for v in polygon)), None)
            require(match is not None, 'Output face normals differ from source')
            face = candidates.pop(match)
            require(abs(alpha - face['alpha']) < 1e-6 and water == face['water'], 'Source transparency changed')
            if water:
                require(abs(alpha - 190 / 255) < 1e-6, 'Water alpha differs from original 190/255')
                water_faces += 1
            elif alpha < 1:
                require(abs(alpha - 130 / 255) < 1e-6, 'Shower glass alpha differs from original 130/255')
                glass_faces += 1
            lo = [math.floor(min(uv[i] for uv in face['uvs'])) for i in range(2)]
            hi = [math.ceil(max(uv[i] for uv in face['uvs'])) for i in range(2)]
            size = [max(hi[i] - lo[i], 1) + 8 for i in range(2)]
            shifts = []
            for vertex in polygon:
                values = struct.unpack('<11f', vertex)
                source_index = face['points'].index(vertex[:12])
                uv = face['uvs'][source_index]
                shifts.append([values[6 + i] * 4096 - uv[i] + lo[i] - 4 for i in range(2)])
                require(values[8:] == (1.0, 1.0, 1.0), 'Unexpected source color tint')
            origin = [round(shifts[0][i]) for i in range(2)]
            require(all(abs(shift[i] - origin[i]) < .001 for shift in shifts for i in range(2)),
                    'Source texture mapping changed')
            require(all(0 <= origin[i] and origin[i] + size[i] <= 4096 for i in range(2)), 'Atlas face outside bounds')
            samples = [sorted({0, 4, n // 4, n // 2, n * 3 // 4, n - 5, n - 1}) for n in size]
            lmlo = [math.floor(min(uv[i] for uv in face['uvs']) / 16) for i in range(2)]
            lmhi = [math.ceil(max(uv[i] for uv in face['uvs']) / 16) for i in range(2)]
            lmwidth, lmheight = [lmhi[i] - lmlo[i] + 1 for i in range(2)]
            for sy in samples[1]:
                for sx in samples[0]:
                    u, v = lo[0] + sx - 3.5, lo[1] + sy - 3.5
                    if face['texture'] is None:
                        rgb = (48, 48, 48)
                    else:
                        _, tw, th, indices, palette = face['texture']
                        color = indices[(math.floor(v) % th) * tw + math.floor(u) % tw] * 3
                        rgb = palette[color:color + 3]
                    if face['light'] >= 0:
                        lu = max(0, min(lmwidth - 1, u / 16 - lmlo[0]))
                        lv = max(0, min(lmheight - 1, v / 16 - lmlo[1]))
                        lx, ly = math.floor(lu), math.floor(lv)
                        fx, fy = lu - lx, lv - ly
                        def light_at(x, y, channel):
                            return light[face['light'] + (min(y, lmheight - 1) * lmwidth + min(x, lmwidth - 1)) * 3 + channel]
                        baked = []
                        for channel in range(3):
                            top = light_at(lx, ly, channel) * (1 - fx) + light_at(lx + 1, ly, channel) * fx
                            bottom = light_at(lx, ly + 1, channel) * (1 - fx) + light_at(lx + 1, ly + 1, channel) * fx
                            illumination = min(1, ((top * (1 - fy) + bottom * fy) / 128) ** .65)
                            baked.append(int(rgb[channel] * illumination))
                        rgb = baked
                    actual = atlas.getpixel((origin[0] + sx, origin[1] + sy))
                    error = max(abs(actual[i] - rgb[i]) for i in range(3))
                    require(error <= 1, f'Source palette/lightmap mismatch on face {face["face"]}: error={error}')
                    largest_error = max(largest_error, error); pixels_checked += 1
            faces_checked += 1
    require(not any(expected.values()), 'Some source faces were not recovered from output')
    metadata = json.loads((directory / 'provenance.json').read_text())
    require(metadata['bsp_sha256'] == source_hash and metadata['wad_sha256'] == {}, 'Source hash/texture provenance mismatch')
    require(metadata['vertices'] == sum(actual_positions.values()) and metadata['rendered_faces'] == faces_checked,
            'Geometry provenance counts mismatch')
    require(metadata['triangles'] == sum(len(batch[4]) for batch in batches), 'Triangle provenance mismatch')
    require(metadata['collision_nodes'] == nodes and metadata['solid_models'] == solids and metadata['transparent_faces'] == groups,
            'World provenance counts mismatch')
    require({(f['face'], f['texture_slot']) for f in metadata['missing_texture_faces']} == set(missing_faces),
            'Missing-texture provenance is inaccurate')
    sky = Image.open(directory / 'sky.png').convert('RGB')
    require(sky.size == (1560, 260), 'Sky layout changed')
    fallback = metadata.get('sky_mode') == 'compatible_atlas_fallback'
    if fallback:
        require(sky_atlas is not None, 'Supply --sky-atlas to verify the explicitly substituted sky.')
        require(metadata['sky_atlas_sha256'] == sha256(sky_atlas.read_bytes()), 'Fallback sky provenance mismatch')
        require((directory / 'sky.png').read_bytes() == sky_atlas.read_bytes(), 'Fallback sky differs from the supplied atlas')
    else:
        require(game is not None, 'Supply --game-dir to verify the original map sky.')
        for index, suffix in enumerate(('rt', 'lf', 'bk', 'ft', 'up', 'dn')):
            name = entities[0]['skyname'] + suffix + '.tga'
            candidates = [game / mod / 'gfx/env' / name for mod in ('cstrike', 'valve')]
            original = next((path for path in candidates if path.is_file()), None)
            require(original is not None, 'Missing original sky ' + name)
            require(metadata['sky_sha256'][name] == sha256(original.read_bytes()), 'Sky provenance mismatch')
            face = Image.open(original).convert('RGB')
            require(sky.crop((index * 260 + 2, 2, index * 260 + 258, 258)).tobytes() == face.tobytes(),
                    'Source sky pixels changed')
    if 'runtime_sha256' in metadata:
        for name in ('world.bin', 'surfaces.bin', 'atlas0.png', 'atlas1.png', 'sky.png'):
            require(metadata['runtime_sha256'].get(name) == sha256((directory / name).read_bytes()),
                    'Runtime file checksum mismatch: ' + name)
    require(sha256(bsp.read_bytes()) == source_hash, 'Source BSP was modified during verification')
    return dict(result='PASS', source_bsp_sha256=source_hash, source_bytes_unchanged=True,
                exact_float32_positions=sum(actual_positions.values()), exact_source_faces=faces_checked,
                triangles=sum(len(batch[4]) for batch in batches), source_uv_faces=faces_checked,
                palette_lightmap_pixel_samples=pixels_checked, maximum_rgb_rounding_difference=largest_error,
                source_water_faces=water_faces, water_alpha='190/255', source_shower_glass_faces=glass_faces,
                shower_glass_alpha='130/255', initial_door_models=len(door_faces),
                initial_door_faces=sum(door_faces.values()), door_animation_verified=False,
                original_sky_faces=0 if fallback else 6, compatible_sky_atlas_fallback=fallback,
                documented_missing_texture_faces=missing_faces,
                atlas_pages=atlas_count, collision_nodes=nodes, solid_models=solids,
                limitation='Four source faces lack texture pixels; neutral dark trim fallback verified.' +
                    (' Background uses the explicitly supplied compatible sky atlas, not the original Pool sky.' if fallback else ''))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bsp', required=True, type=Path)
    parser.add_argument('--assets', type=Path, default=Path(__file__).resolve().parents[1] / 'assets/maps/pool_day')
    parser.add_argument('--game-dir', type=Path)
    parser.add_argument('--sky-atlas', type=Path)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    report = verify(args.bsp, args.assets, args.game_dir, args.sky_atlas)
    text = json.dumps(report, indent=2) + '\n'
    if args.report:
        args.report.write_text(text, encoding='utf-8')
    print(text, end='')
