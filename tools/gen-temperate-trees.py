"""Build original pine and dead-tree meshes with licensed scanned maps.

Source downloads stay in assets_src/. No source model geometry is imported.
The existing BMESH writer supplies connected-sprig LODs and wind weights.
"""
from pathlib import Path
import argparse
import hashlib
import importlib.util
import json
import math
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / 'assets_src/graphics/temperate/pine_tree_01'


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT / 'tools' / filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


models = module('tree_models', 'convert-static-model.py')
pbr = module('tree_pbr', 'prepare-pbr.py')
foliage = module('tree_foliage', 'prepare-foliage.py')


def unit(value):
    value = np.asarray(value, dtype=float)
    return value / max(np.linalg.norm(value), 1.e-8)


class Geometry:
    def __init__(self,lod=0):
        self.vertices = []
        self.triangles = []
        self.lod = lod

    def tube(self, points, radii, sides=7, repeat=.9):
        points = np.asarray(points)
        distance = 0
        start = len(self.vertices)
        reference = unit(np.cross(unit(points[-1] - points[0]), [0, 0, 1]))
        if np.linalg.norm(reference) < .1:
            reference = np.array([1., 0., 0.])
        for ring, (center, radius) in enumerate(zip(points, radii)):
            direction = unit(points[min(ring + 1, len(points) - 1)] - points[max(0, ring - 1)])
            right = unit(reference - direction * np.dot(reference, direction))
            forward = unit(np.cross(direction, right))
            if ring:
                distance += np.linalg.norm(points[ring] - points[ring - 1])
            slope = (radii[max(0, ring - 1)] - radii[min(ring + 1, len(points) - 1)]) / max(
                np.linalg.norm(points[min(ring + 1, len(points) - 1)] - points[max(0, ring - 1)]), .001)
            for side in range(sides + 1):
                angle = side / sides * 2 * math.pi
                radial = right * math.cos(angle) + forward * math.sin(angle)
                position = center + radial * radius
                normal = unit(radial + direction * slope)
                self.vertices.append([*position, *normal, side / sides * 2 * math.pi * radii[0] / repeat, distance / repeat])
            if ring:
                for side in range(sides):
                    a = start + (ring - 1) * (sides + 1) + side
                    b = a + sides + 1
                    # right/forward wind counterclockwise when viewed from tip.
                    self.triangles.extend([[a, a + 1, b], [a + 1, b + 1, b]])
        # Close branch tips; trunk base is buried rather than capped above soil.
        tip = len(self.vertices)
        self.vertices.append([*points[-1], *unit(points[-1] - points[-2]), .5, distance / repeat])
        ring = start + (len(points) - 1) * (sides + 1)
        for side in range(sides):
            self.triangles.append([tip, ring + side, ring + side + 1])

    def sprig(self, base, direction, length, roll, crown):
        direction = unit(direction)
        side = unit(np.cross(direction, [0, 1, 0]))
        if np.linalg.norm(side) < .1:
            side = np.array([1., 0., 0.])
        normal = unit(np.cross(side, direction))
        side = side * math.cos(roll) + normal * math.sin(roll)
        start = len(self.vertices)
        width = length * .48
        segments=2 if self.lod==0 else 1
        for row in range(segments+1):
            t = row / segments
            center = base + direction * length * t + np.array([0, .055 * math.sin(math.pi * t) * length, 0])
            for edge in [-1, 1]:
                position = center + side * width * .5 * edge
                # Bent crown normals soften flat cards; tangents remain orthogonal.
                outward = unit(position - crown)
                face = unit(np.cross(side, direction))
                n = unit(face * .35 + outward * .5 + np.array([0, .3, 0]))
                self.vertices.append([*position, *n, (edge + 1) / 2, 1 - t])
        for row in range(segments):
            a = start + row * 2
            self.triangles.extend([[a, a + 1, a + 2], [a + 1, a + 3, a + 2]])

    def part(self, name, flags):
        vertices = np.asarray(self.vertices, dtype='float32')
        triangles = np.asarray(self.triangles, dtype='uint32')
        tangents = models.tangents(vertices[:, :3], vertices[:, 3:6], vertices[:, 6:8], triangles)
        return dict(name=name, flags=flags,
                    vertices=np.column_stack((vertices, tangents, np.zeros((len(vertices), 2)))).astype('float32'),
                    triangles=triangles)


def prepare_atlas():
    cached=CACHE/'sources.json'
    if cached.exists():
        provenance=json.loads(cached.read_text(encoding='utf-8'))
    else:
        # A clean checkout carries the pinned four-map source receipt with the
        # runtime atlas; restore only those maps, without the huge source model.
        shipped=json.loads((ROOT/'assets/foliage/pine_needles/sources.json').read_text(encoding='utf-8'))
        provenance=dict(source_url=shipped['url'],license=shipped['license'],license_url=shipped['license_url'],
                        verified_date=shipped['verified_date'],authors=shipped['authors'],files=list(shipped['source_files'].values()))
        CACHE.mkdir(parents=True,exist_ok=True)
        cached.write_text(json.dumps(provenance,indent=2)+'\n',encoding='utf-8')
    maps=[source for source in provenance['files'] if source['map'].startswith('twig_')]
    if {source['map'] for source in maps}!={'twig_diff','twig_alpha','twig_nor_gl','twig_arm'}:
        raise ValueError('Expected all four pinned needle maps')
    for source in maps:
        path = CACHE / source['file']
        pbr.download(source['url'],path,source.get('md5'))
        if hashlib.sha256(path.read_bytes()).hexdigest() != source['sha256']:
            raise ValueError('Source differs from download receipt: ' + str(path))
    # Isolate the connected needle sprig, excluding opaque cones/branch UV islands.
    # Its stem is connected to every needle; outside atlas regions stay excluded.
    alpha = np.asarray(Image.open(CACHE / 'twig_alpha.png').convert('L'))
    selected = np.zeros(alpha.shape, dtype=bool)
    stack = [(137, 430)]
    while stack:
        x, y = stack.pop()
        if x < 0 or y < 0 or x >= 255 or y >= 464 or selected[y, x] or alpha[y, x] < 128:
            continue
        selected[y, x] = True
        stack.extend(((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)))
    if selected.sum() < 10000 or selected.sum() > 70000:
        raise ValueError('Unexpected pine needle alpha island')
    ys, xs = np.where(selected)
    crop = (max(0, int(xs.min()) - 5), max(0, int(ys.min()) - 5), int(xs.max()) + 6, int(ys.max()) + 6)
    mask = Image.fromarray((selected * 255).astype('uint8')).crop(crop)
    target = ROOT / 'assets/foliage/pine_needles';target.mkdir(parents=True, exist_ok=True)
    color = Image.open(CACHE / 'twig_diff.png').convert('RGBA').crop(crop)
    color.putalpha(mask)
    normal = Image.open(CACHE / 'twig_nor_gl.png').convert('RGB').crop(crop)
    orm = Image.open(CACHE / 'twig_arm.png').convert('RGB').crop(crop)
    # Power-of-two maps avoid awkward one-pixel edge blocks in BC mip levels.
    color = color.resize((256, 512), Image.Resampling.LANCZOS)
    normal = normal.resize((256, 512), Image.Resampling.LANCZOS)
    orm = orm.resize((256, 512), Image.Resampling.LANCZOS)
    color.save(target / 'color.png', optimize=True)
    normal.save(target / 'normal.jpg', quality=96, subsampling=0)
    orm.save(target / 'orm.png', optimize=True)
    foliage.leaf_dds(color, target / 'color.dds')
    pbr.write_dds(normal.transpose(Image.Transpose.FLIP_TOP_BOTTOM), target / 'normal.dds', 'normal')
    pbr.write_dds(orm.transpose(Image.Transpose.FLIP_TOP_BOTTOM), target / 'orm.dds', 'orm')
    record = dict(asset='pine_needles', provider='Poly Haven', url=provenance['source_url'],
                  license=provenance['license'], license_url=provenance['license_url'],
                  verified_date=provenance['verified_date'], authors=provenance['authors'],
                  source_files={s['map']:s for s in maps},
                  conversion=f'Connected needle alpha island; crop {crop}; 256x512, original top-first atlas UVs; coverage-preserving BC3, +Y BC5 normal, BC1 ORM; no source model geometry',
                  runtime_sha256={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(target.iterdir()) if p.suffix in ('.dds', '.png', '.jpg')})
    (target / 'sources.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
    (target / 'LICENSES.txt').write_text('Pine Tree 01 needle maps, Poly Haven\nRob Tuytel (photography), Rico Cilliers (modeling)\nhttps://polyhaven.com/a/pine_tree_01\nCC0 1.0 Universal: https://polyhaven.com/license\nMap hashes and crop: sources.json. Original tree geometry: BREACH.\n', encoding='utf-8')
    manifest = ROOT / 'assets/foliage/sources.json'
    data = json.loads(manifest.read_text(encoding='utf-8'))
    records = {r['asset']:r for r in data['atlases']};records[record['asset']] = record
    manifest.write_text(json.dumps(dict(atlases=list(records.values())), indent=2) + '\n', encoding='utf-8')


def pine(variant,lod=0):
    rng = np.random.default_rng(18917 + variant * 7829)
    height = 9.5 if variant == 0 else 7.8
    bark, needles = Geometry(lod), Geometry(lod)
    def center(t):
        return np.array([.13 * math.sin(t * 2.4) * t, height * t, .09 * t * t])
    rings = np.linspace(0, 1, [16,10,7][lod])
    bark.tube([center(t) for t in rings], [.19 * (1-t)**.85 + .016 + .13*math.exp(-t*35) for t in rings], [11,8,6][lod])
    crown = np.array([0, height*.63, 0])
    tiers = 10 if variant == 0 else 12
    for tier in range(tiers):
        t = (.24 if variant == 0 else .16) + tier * ((.92-(.24 if variant == 0 else .16))/(tiers-1))
        reach = (2.8 if variant == 0 else 3.0) * (1-t)**.65
        count = (7 if variant==0 else 8) if tier < tiers-3 else 5
        for branch in range(count):
            yaw = branch / count * math.tau + tier * 1.21 + rng.uniform(-.13, .13)
            direction = np.array([math.cos(yaw), 0., math.sin(yaw)])
            begin = center(t+rng.uniform(-.022,.022))
            branch_reach = reach*rng.uniform(.79,1.18)
            rise = branch_reach*rng.uniform(-.04,.17)
            def branch_at(along):
                return begin + direction*branch_reach*along + np.array([0.,rise*along-math.sin(along*math.pi)*branch_reach*.15,0.])
            end = branch_at(1)
            samples=np.linspace(0,1,[6,4,3][lod])
            bark.tube([branch_at(along) for along in samples],[(.047*(1-t)+.007)*(1-along)+.003 for along in samples], [6,5,4][lod])
            for node in range(1, 7):
                along = node / 7
                stem = branch_at(along)
                for sign in [-1, 1]:
                    side = np.array([-direction[2], 0., direction[0]]) * sign
                    twig = unit(direction * .35 + side * .80 + np.array([0., .25, 0.]))
                    length = (.28 + (1-along)*.28) * rng.uniform(.85, 1.16)
                    roll = rng.uniform(-.8, .8)
                    cross_roll = math.pi*.5 + rng.uniform(-.35, .35)
                    if lod==0 or (lod==1 and node in (2,4,6)):
                        bark.tube([stem, stem + twig * length*1.6], [.008, .002], [4,3,3][lod])
                    if lod<2 or node in (1,3,5,6):
                        for fan in [-1,0,1]:
                            fan_dir=unit(twig+direction*.33*fan+[0,.18*abs(fan),0])
                            base=stem+twig*length*(.15+.25*(fan+1))
                            needles.sprig(base,fan_dir,length*1.18,roll+fan*.4,crown)
                            if lod<2:
                                needles.sprig(base,fan_dir,length*1.18,cross_roll+fan*.4,crown)
            needles.sprig(end - direction*.12, unit(direction + [0, .4, 0]), .48, 0, crown)
    for yaw in np.arange(6)*math.tau/6:
        direction=unit([math.cos(yaw)*.35,1,math.sin(yaw)*.35])
        needles.sprig(center(.86),direction,height*.145,yaw,crown)
    for yaw in np.arange(5)*math.tau/5:
        direction = np.array([math.cos(yaw), 0., math.sin(yaw)])
        bark.tube([direction*.01+[0,.21,0], direction*.43+[0,.055,0], direction*.65+[0,.008,0]], [.13,.06,.008], [6,5,4][lod])
    return [bark.part('bark', 0), needles.part('pine_needles', 3)]


def dead_tree(variant, lod=0):
    """Bare pine snag or spreading dry woodland tree; no reused scan geometry."""
    rng = np.random.default_rng(62473 + variant * 7919)
    bark = Geometry(lod)
    height = 8.6 if variant == 0 else 5.6
    rings, sides = [15, 10, 7][lod], [10, 7, 5][lod]

    def center(t):
        return np.array([.24 * math.sin(t * 3.8) * t, height * t, .17 * t * t])

    trunk_end = 1.0 if variant == 0 else .61
    ts = np.linspace(0, trunk_end, rings)
    radii = [.24 * (1-t/trunk_end)**.8 + .025 + .16*math.exp(-t*40) for t in ts]
    # The spreading tree's trunk continues into several visible forks.
    if variant:
        radii = [.28 * (1-t*.95) + .15*math.exp(-t*35) for t in ts]
    bark.tube([center(t) for t in ts], radii, sides)

    if variant == 0:
        # Broken limbs alternate irregularly along a snag rather than forming
        # complete living whorls. Keep every main limb at all LODs.
        for limb in range(19):
            t = .20 + limb * .038 + rng.uniform(-.014, .014)
            yaw = limb * 2.39996 + rng.uniform(-.3, .3)
            reach = (1-t)**.65 * rng.uniform(1.5, 2.7)
            direction = np.array([math.cos(yaw), 0., math.sin(yaw)])
            start = center(t)
            rise = rng.uniform(-.24, .23)
            def point(u):
                return start + direction*reach*u + [0, reach*(rise*u-.15*math.sin(u*math.pi)), 0]
            us = np.linspace(0, 1, [5, 4, 3][lod])
            radius = .065*(1-t)+.012
            bark.tube([point(u) for u in us], [radius*(1-u)+.009 for u in us], [6,5,4][lod])
            for node in range(2):
                along = .45 + node*.27
                sign = -1 if (limb+node)%2 else 1
                fork = unit(direction*.30 + np.array([-direction[2], .42, direction[0]])*sign)
                root = point(along)
                length = reach*rng.uniform(.25,.44)
                if lod<2 or node==0:
                    bark.tube([root, root+fork*length*.65+[0,.10,0], root+fork*length], [.022,.012,.004], [5,4,3][lod])
    else:
        # Several bent scaffold limbs make a low, asymmetrical umbrella crown.
        # Curved secondaries attach to the actual scaffold, never float nearby.
        for limb in range(7):
            yaw = limb*math.tau/7 + rng.uniform(-.28,.28)
            direction = np.array([math.cos(yaw), 0., math.sin(yaw)])
            start = center(.36 + rng.uniform(-.03,.10))
            reach = rng.uniform(2.2,3.6)
            rise = rng.uniform(2.0,3.1)
            def point(u):
                return start + direction*reach*u + [0,rise*(1-(1-u)**1.8),0]
            us = np.linspace(0,1,[8,6,4][lod])
            bark.tube([point(u) for u in us], [.17*(1-u)**1.2+.012 for u in us], [8,6,5][lod])
            for node in range(4):
                along = .28+node*.20
                sign = -1 if (limb+node)%2 else 1
                side = np.array([-direction[2],0.,direction[0]])*sign
                fork = unit(direction*.30+side*.85+[0,.33,0])
                root = point(along)
                length = rng.uniform(.70,1.35)*(1-along*.3)
                points = [root,root+fork*length*.5+[0,.12,0],root+fork*length]
                bark.tube(points,[.047,.025,.005],[6,5,4][lod])
                if lod<2:
                    tip = points[1]
                    bark.tube([tip,tip+unit(fork*.35-side*.55+[0,.45,0])*.48], [.015,.003], [4,3,3][lod])

    for index in range(6):
        yaw = index*math.tau/6+.16*math.sin(index*3)
        direction = np.array([math.cos(yaw),0.,math.sin(yaw)])
        bark.tube([direction*.03+[0,.25,0],direction*.42+[0,.08,0],direction*.85+[0,.005,0]], [.18,.09,.008], [7,5,4][lod])
    return [bark.part('bark',0)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--geometry-only', action='store_true')
    parser.add_argument('--dead-only', action='store_true', help='Build the original bare snag and spreading dead tree, reusing attributed bark maps.')
    args = parser.parse_args()
    if not args.geometry_only and not args.dead_only:
        prepare_atlas()
    records = []
    for variant in range(2):
        name = ('dead_pine_snag' if variant==0 else 'dead_spreading_tree') if args.dead_only else 'temperate_pine_' + str(variant+1)
        target = ROOT / 'assets/models/plants' / (name+'.bmesh')
        levels=[(dead_tree if args.dead_only else pine)(variant,lod) for lod in range(3)]
        record = models.write_model(target, levels[0], origin_override=[0, 0, 0],lod_parts=levels)
        record.update(name=name, file=target.relative_to(ROOT/'assets').as_posix(),
                      source_url='Project original geometry: tools/gen-temperate-trees.py',
                      license='Project original geometry; CC0-1.0 scanned maps', source_license='CC0-1.0',
                      authors={'BREACH':'Original trunk, roots, connected branch levels, authored LODs and wind weights' if args.dead_only else 'Original trunk, roots, three branch levels, bent needle cards, LODs and wind weights'},
                      atlas='pbr/bark' if args.dead_only else 'foliage/pine_needles', bark='pbr/bark',
                      conversion='Original metric Y-up bare tree with capped branch tips; source scan maps only; no collider changes' if args.dead_only else 'Original metric Y-up pine; source scan maps only; connected crossed curved sprigs with outward/upward bent normals; no collider changes')
        target.with_suffix('.json').write_text(json.dumps(record, indent=2)+'\n', encoding='utf-8')
        records.append(record)
        print(name, record['lod_triangles'])
    manifest = ROOT / 'assets/models/manifest.json';data = json.loads(manifest.read_text(encoding='utf-8'))
    entries = {m['name']:m for m in data['models']};entries.update({r['name']:r for r in records})
    data['models'] = list(entries.values());manifest.write_text(json.dumps(data, indent=2)+'\n', encoding='utf-8')
    license_path = ROOT / 'assets/models/LICENSES.txt'
    note = ('\nDead pine snag and spreading tree: original BREACH geometry (tools/gen-temperate-trees.py); attributed CC0 scanned bark in pbr/bark. No source tree geometry imported.\n' if args.dead_only else '\nTemperate pine variants: original BREACH geometry (tools/gen-temperate-trees.py); Poly Haven CC0 needle maps in foliage/pine_needles and scanned bark in pbr/bark. No source tree geometry imported.\n')
    text = license_path.read_text(encoding='utf-8')
    if note.strip() not in text:
        license_path.write_text(text+note, encoding='utf-8')


if __name__ == '__main__':
    main()
