"""Bake the Swapper from a CC0 character download.

Only the meshes, skin weights and colour maps of the downloads are used. Every
animation is authored here (procedural poses with two-bone IK); the clips inside
the source files are never read. Needs Python with numpy and Pillow, no Blender.

  python -I bake.py swapper <city zombie folder> [preview folder]

Game space: metres, Y up, the creature faces -Z, feet at y = 0.
"""
import hashlib, heapq, io, json, math, struct, sys
from pathlib import Path
import site
sys.path.append(site.getusersitepackages())
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np
from PIL import Image
from fbx_read import parse, kid

OUT = HERE.parents[1] / 'assets/extraction/creatures'
TAU = math.tau
v = lambda *a: np.array(a, float)
unit = lambda a: a / max(1e-9, np.linalg.norm(a))
def smooth(a, b, x):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)
def rx(a): c, s = math.cos(a), math.sin(a); return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
def ry(a): c, s = math.cos(a), math.sin(a); return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
def rz(a): c, s = math.cos(a), math.sin(a); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
# lean > 0 bends forward (towards -Z), turn > 0 looks left, tilt > 0 drops the +X side
def euler(lean=0, turn=0, tilt=0): return ry(turn) @ rz(-tilt) @ rx(-lean)
def arc(a, b):
    a, b = unit(a), unit(b); c = float(a @ b); k = np.cross(a, b)
    if c < -.9999: return -np.eye(3)
    K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)

# ------------------------------------------------------------------ sources
CITY = {'Hips': ('hips', None), 'Spine': ('spine', 'hips'), 'Spine1': ('spine1', 'spine'), 'Spine2': ('chest', 'spine1'),
        'Neck': ('neck', 'chest'), 'Head': ('head', 'neck')}
for src, s in (('Left', 'L'), ('Right', 'R')):
    for name, key, parent in (('Shoulder', 'clav', 'chest'), ('Arm', 'arm', 'clav'), ('ForeArm', 'fore', 'arm'), ('Hand', 'hand', 'fore'),
                              ('UpLeg', 'thigh', 'hips'), ('Leg', 'shin', 'thigh'), ('Foot', 'foot', 'shin'), ('ToeBase', 'toe', 'foot')):
        CITY[src + name] = (key + s, parent if parent in ('chest', 'hips') else parent + s)
    for f in ('Thumb', 'Index', 'Middle', 'Ring', 'Pinky'):
        for i in (1, 2, 3):
            CITY[f'{src}Hand{f}{i}'] = (f'{f}{i}{s}', f'{f}{i-1}{s}' if i > 1 else 'hand' + s)

class Rig:
    """names, parents and bind joints; bones are ordered parents first."""
    def __init__(self, bones):   # {name: (parent, position)}
        self.names = []
        while len(self.names) < len(bones):
            for n, (p, _) in bones.items():
                if n not in self.names and (p is None or p in self.names): self.names.append(n)
        self.parent = {n: bones[n][0] for n in self.names}
        self.bind = {n: np.array(bones[n][1], float) for n in self.names}
        self.index = {n: i for i, n in enumerate(self.names)}

def load_city(folder):
    _, roots = parse(str(folder / 'InfectedCityMan.fbx'))
    top = {n[0]: n for n in roots}
    objects = {n[1][0]: n for n in top['Objects'][2]}
    links = [(c[1][1], c[1][2]) for c in top['Connections'][2] if c[1][0] == b'OO']
    geometry = next(n for n in objects.values() if n[0] == 'Geometry')
    points = kid(geometry, 'Vertices')[0][1][0].reshape(-1, 3)
    corners = kid(geometry, 'PolygonVertexIndex')[0][1][0]
    corners = np.where(corners < 0, -corners - 1, corners)
    layer = kid(geometry, 'LayerElementUV')[0]
    uv = kid(layer, 'UV')[0][1][0].reshape(-1, 2)[kid(layer, 'UVIndex')[0][1][0]]
    material = np.repeat(kid(kid(geometry, 'LayerElementMaterial')[0], 'Materials')[0][1][0], 3)
    turn = np.array([-1, 1, -1]) * .01
    bones, weights = {}, {}
    for key, node in objects.items():
        if node[0] != 'Deformer' or node[1][2] != b'Cluster': continue
        bone = next(a for a, b in links if b == key and objects[a][0] == 'Model')
        name, parent = CITY[objects[bone][1][1].split(b'\0')[0].decode().split(':')[-1]]
        bones[name] = (parent, kid(node, 'TransformLink')[0][1][0].reshape(4, 4)[3, :3] * turn)
        if kid(node, 'Indexes'): weights[name] = (kid(node, 'Indexes')[0][1][0], kid(node, 'Weights')[0][1][0])
    rig = Rig(bones)
    W = np.zeros((len(points), len(rig.names)))
    for name, (i, w) in weights.items(): W[i, rig.index[name]] = w
    W /= W.sum(1, keepdims=True)
    p = points * turn
    # material 0 = outfit, 1 = body, 2 = face interior (body sheet); one atlas: body left, outfit right
    atlas = np.stack([(uv[:, 0] + (material == 0)) * .5, 1 - uv[:, 1]], 1)
    key = np.concatenate([corners[:, None], np.rint(atlas * 16384).astype(int)], 1)
    _, first, index = np.unique(key, axis=0, return_index=True, return_inverse=True)
    index = index.reshape(-1)
    return rig, p[corners[first]], atlas[first], W[corners[first]], index.reshape(-1, 3), corners[first], material[first]

# ------------------------------------------------------------------ mesh work
def decimate(p, faces, weld, target):
    """Quadric half-edge collapse. Vertices on texture seams or open edges never move."""
    n = len(p); locked = np.bincount(weld, minlength=weld.max() + 1)[weld] > 1
    edges = {}
    for f in faces:
        for a, b in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])): edges[(min(a, b), max(a, b))] = edges.get((min(a, b), max(a, b)), 0) + 1
    for (a, b), c in edges.items():
        if c != 2: locked[a] = locked[b] = True
    Q = np.zeros((n, 4, 4)); around = [set() for _ in range(n)]; tri = [list(map(int, f)) for f in faces]
    for i, f in enumerate(tri):
        k = np.cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]); area = np.linalg.norm(k); k = k / max(area, 1e-12)
        plane = np.append(k, -k @ p[f[0]]); q = np.outer(plane, plane) * area
        for a in f: Q[a] += q; around[a].add(i)
    alive = np.ones(n, bool); live = [True] * len(tri); stamp = [0] * n; heap = []
    def push(a):
        if locked[a] or not alive[a]: return
        for b in {x for i in around[a] for x in tri[i]} - {a}:
            h = np.append(p[b], 1)
            heapq.heappush(heap, (float(h @ (Q[a] + Q[b]) @ h) + 1e-9 * float(np.sum((p[a] - p[b]) ** 2)), a, b, stamp[a], stamp[b]))
    for a in range(n): push(a)
    count = n
    while count > target and heap:
        cost, a, b, sa, sb = heapq.heappop(heap)
        if not alive[a] or not alive[b] or sa != stamp[a] or sb != stamp[b]: continue
        shared = [i for i in around[a] if b in tri[i]]
        ring = lambda q: {x for i in around[q] for x in tri[i]} - {q}
        if len(ring(a) & ring(b)) != 2 or len(shared) != 2: continue
        good = True
        for i in around[a]:
            if i in shared: continue
            old = [p[x] for x in tri[i]]; new = [p[b] if x == a else p[x] for x in tri[i]]
            m, k = np.cross(old[1] - old[0], old[2] - old[0]), np.cross(new[1] - new[0], new[2] - new[0])
            if np.linalg.norm(k) < 1e-9 or m @ k < .5 * np.linalg.norm(m) * np.linalg.norm(k): good = False; break
        if not good: continue
        for i in shared:
            live[i] = False
            for x in tri[i]: around[x].discard(i)
        for i in list(around[a]): tri[i] = [b if x == a else x for x in tri[i]]; around[b].add(i)
        around[a].clear(); alive[a] = False; Q[b] += Q[a]; count -= 1; stamp[b] += 1
        push(b)
        for x in ring(b): push(x)
    used = np.where(alive)[0]; remap = np.full(n, -1); remap[used] = np.arange(len(used))
    return used, remap[np.array([t for t, ok in zip(tri, live) if ok])]

def normals(p, faces, weld):
    f = np.cross(p[faces[:, 1]] - p[faces[:, 0]], p[faces[:, 2]] - p[faces[:, 0]])
    total = np.zeros((weld.max() + 1, 3))
    for k in range(3): np.add.at(total, weld[faces[:, k]], f)
    n = total[weld]; size = np.linalg.norm(n, axis=1, keepdims=True)
    return np.where(size > 1e-12, n / np.maximum(size, 1e-12), v(0, 1, 0))

# ------------------------------------------------------------------ posing
class Pose:
    def __init__(self): self.turn, self.root, self.hand, self.foot, self.curl, self.fall = {}, v(0, 0, 0), {}, {}, .35, 0

class Puppet:
    def __init__(self, rig, sole):
        self.rig, self.sole = rig, sole
        b = rig.bind
        self.length = {k + s: (np.linalg.norm(b[m + s] - b[k + s]), np.linalg.norm(b[e + s] - b[m + s]))
                       for k, m, e in (('arm', 'fore', 'hand'), ('thigh', 'shin', 'foot')) for s in 'LR'}
    def sign(self, s): return 1 if self.rig.bind['arm' + s][0] > 0 else -1
    @staticmethod
    def knee(a, target, l1, l2, pole):
        d = target - a; size = np.linalg.norm(d); axis = d / max(size, 1e-7); size = min(l1 + l2 - .003, max(abs(l1 - l2) + .003, size))
        side = unit(pole - axis * (pole @ axis)); along = (l1 * l1 - l2 * l2 + size * size) / (2 * size)
        return a + axis * along + side * math.sqrt(max(0, l1 * l1 - along * along)), a + axis * size
    def solve(self, pose):
        rig, b = self.rig, self.rig.bind; R, P, placed = {}, {}, {}
        for n in rig.names:
            parent = rig.parent[n]
            if parent is None: base, P[n] = np.eye(3), b[n] + pose.root
            else: base, P[n] = R[parent], P[parent] + R[parent] @ (b[n] - b[parent])
            stem, s = n[:-1], n[-1]
            if stem in ('fore', 'hand', 'shin', 'foot') and n in R:     # placed by the limb solver
                P[n] = placed[n]; continue
            R[n] = base @ pose.turn.get(n, np.eye(3))
            if stem[:-1] in ('Thumb', 'Index', 'Middle', 'Ring', 'Pinky'):
                k = self.sign(s); R[n] = base @ (ry(k * pose.curl * .5) if stem[:-1] == 'Thumb' else rz(-k * pose.curl))
            if stem in ('arm', 'thigh') and s in 'LR':
                k = self.sign(s); arm = stem == 'arm'; mid, end = ('fore', 'hand') if arm else ('shin', 'foot')
                if arm:
                    out, up, front = pose.hand[s][:3]; frame = R['chest'] if pose.fall < 1 else R['chest']
                    target = P[n] + frame @ v(k * out, up, -front); pole = frame @ (v(k * pose.hand[s][3][0], pose.hand[s][3][1], -pose.hand[s][3][2]))
                else:
                    x, y, front, pitch = pose.foot[s]
                    world = v(k * x, y + b['foot' + s][1], -front)
                    lying = P[n] + R['hips'] @ (b['foot' + s] - b[n]) * .985
                    target = world * (1 - pose.fall) + lying * pose.fall
                    pole = R['hips'] @ v(k * pose.splay, .1, -1)
                joint, tip = self.knee(P[n], target, *self.length[n], pole)
                R[n] = arc(base @ (b[mid + s] - b[n]), joint - P[n]) @ base
                R[mid + s] = arc(R[n] @ (b[end + s] - b[mid + s]), tip - joint) @ R[n]
                placed[mid + s], placed[end + s] = joint, tip
                if arm: R[end + s] = R[mid + s] @ pose.turn.get('hand' + s, np.eye(3))
                else: R[end + s] = euler(pitch) * (1 - pose.fall) + R['hips'] @ rx(-.5) * pose.fall if pose.fall in (0, 1) else \
                      arc(v(0, 1, 0), unit(v(0, 1, 0) * (1 - pose.fall) + R['hips'] @ v(0, 1, 0) * pose.fall + v(1e-4, 0, 0))) @ euler(pitch * (1 - pose.fall))
        return R, P

def skin(rig, p, n, W, R, P):
    M = np.stack([R[k] for k in rig.names]); T = np.stack([P[k] - R[k] @ rig.bind[k] for k in rig.names])
    q = np.einsum('vb,bij,vj->vi', W, M, p, optimize=True) + W @ T
    m = np.einsum('vb,bij,vj->vi', W, M, n, optimize=True)
    return q, m / np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-8)

def gait(pose, u, stride, lift, width, bob, pitch):
    for s, a in (('L', TAU * u), ('R', TAU * u + math.pi)):
        up = max(0, math.sin(a)); z = -stride * math.cos(a)
        pose.foot[s] = (width, lift * up, z, pitch * (math.sin(a) if math.sin(a) > 0 else 0) - .35 * pitch * max(0, math.cos(a - .5)))
    pose.root = pose.root + v(0, -bob * abs(math.cos(TAU * u)), 0)

def swapper(clip, u):
    """A burned man who never stands quite straight: dropped shoulder, cocked head, restless fingers."""
    q = Pose(); w = TAU * u; q.splay = .18; t = q.turn; q.curl = .32 + .10 * math.sin(w * 2)
    breath = math.sin(w); arm = (.45, -.15, -.9)
    lean, twist, sway = .16, 0, .05
    q.foot = {'L': (.12, 0, .05, 0), 'R': (.13, 0, -.07, 0)}; q.root = v(.012 * breath, -.035 + .006 * math.sin(w * 2), 0)
    left, right = [.13, -.46, .10], [.17, -.43, .16]
    head = [-.02 + .03 * breath, .05 * math.sin(w), .26]
    if clip == 'idle':
        jerk = smooth(.55, .60, u) * (1 - smooth(.66, .80, u)); head[2] -= .42 * jerk; head[1] += .25 * jerk; right[1] += .05 * jerk
    if clip in ('walk', 'run'):
        run = clip == 'run'; q.foot = {}; q.root = v(.014 * math.sin(w), -.045 if not run else -.08, 0)
        gait(q, u, .43 if run else .27, .19 if run else .085, .10, .035 if run else .02, .8 if run else .45)
        lean = .42 if run else .22; twist = (.20 if run else .11) * math.cos(w); swing = .24 if run else .13
        left[2] += swing * math.cos(w); right[2] -= swing * math.cos(w); head[0] = -.26 if run else -.08
        if run: left[1] += .12; right[1] += .14; left[0] += .05; right[0] += .05
    if clip == 'attack':          # right hand rakes across, body follows
        wind = smooth(0, .34, u) * (1 - smooth(.36, .60, u)); hit = smooth(.34, .60, u) * (1 - smooth(.70, 1, u))
        right = [.17 + .20 * wind - .34 * hit, -.43 + .60 * wind + .32 * hit, .16 - .12 * wind + .38 * hit]
        left = [.13 + .05 * hit, -.46 + .10 * wind, .10 + .14 * wind - .18 * hit]
        twist = -.42 * wind + .55 * hit; lean = .16 + .22 * hit; q.curl = .55 - .35 * hit; q.root = q.root + v(0, -.05 * hit, -.07 * hit)
        arm = (.6, -.1, -.7)
    if clip in ('cast', 'channel'):   # both hands seize the air, cross over, and wrench it round
        reach = smooth(0, .30, u); cross = smooth(.35, .86, u); snap = smooth(.88, 1, u); shake = .012 * math.sin(u * 95) * reach
        if clip == 'channel': reach, cross, snap, shake = 1, .5 + .5 * math.sin(w), 0, .012 * math.sin(w * 7)
        left = [.13 + (.10 - .40 * cross) * reach, -.46 + (.42 + .16 * cross) * reach + shake, .10 + (.36 - .06 * cross) * reach]
        right = [.17 + (.08 - .40 * cross) * reach, -.43 + (.42 - .20 * cross) * reach - shake, .16 + (.32 + .04 * cross) * reach]
        for h in (left, right): h[0] += .52 * snap; h[1] += .06 * snap; h[2] -= .10 * snap
        lean = .16 - .20 * reach + .16 * snap; head = [-.12 * reach, .30 * cross, .26 + .30 * cross - .5 * snap]
        q.curl = .10 + .85 * cross - .8 * snap; twist = .30 * cross - .45 * snap; q.root = q.root + v(0, .02 * reach, 0)
    if clip == 'death':
        drop, fall = smooth(0, .42, u), smooth(.30, .82, u); settle = smooth(.80, 1, u)
        q.fall = smooth(.34, .74, u); q.root = v(0, -.035 - .34 * drop * (1 - q.fall) - .78 * q.fall, .10 * drop + .22 * fall)
        t['hips'] = euler(-1.50 * fall, .25 * fall, .10 * fall); lean = .16 + .30 * drop * (1 - fall) - .12 * fall
        left = [.13 + .34 * fall, -.46 + .22 * fall + .02 * settle, .10 - .16 * fall]; right = [.17 + .10 * fall, -.43 + .06 * fall, .16 - .12 * fall]
        head = [.25 * drop - .30 * fall, .5 * fall, .26 + .2 * fall]; arm = (.8, .1, -.4)
    t.setdefault('hips', euler(lean * .25, -twist * .4, sway)); t['spine'] = euler(lean * .4, twist * .5, -sway); t['spine1'] = euler(lean * .3, twist * .5, -.03)
    t['chest'] = euler(lean * .3, twist * .4, .10); t['neck'] = euler(.10 + head[0] * .5, head[1] * .5 - twist * .4, -head[2] * .4)
    t['head'] = euler(-.16 + head[0] * .5 - lean * .5, head[1] * .5 - twist * .3, -head[2] * .6); t['clavR'] = euler(0, 0, .16); t['clavL'] = euler(0, 0, .05)
    q.hand = {'L': (*left, arm), 'R': (*right, arm)}
    return q

CLIPS = [('idle', 3., True, 31), ('walk', 1.1, True, 25), ('run', .72, True, 21), ('attack', .64, False, 17),
         ('cast', 1., False, 21), ('channel', 1.6, True, 21), ('death', 1.6, False, 27)]

def animate(rig, puppet, author, p, n, W, clip, u):
    pose = author(clip, u)
    if not hasattr(pose, 'splay'): pose.splay = .2
    q, m = skin(rig, p, n, W, *puppet.solve(pose))
    low = q[:, 1].min(); floor = .012
    q[:, 1] += (floor - low) if clip == 'death' or low < floor else 0      # corpses settle; living feet never sink
    return q, m

def write(name, rig, author, p, uv, W, faces, weld, texture, source, preview):
    assert len(p) <= 16384 and faces.size <= 98304, (len(p), faces.size)
    n = normals(p, faces, weld); puppet = Puppet(rig, 0)
    out = bytearray(b'BWMESH01' + struct.pack('<III', len(p), faces.size, len(CLIPS))) + uv.astype('<f4').tobytes() + faces.astype('<u4').tobytes()
    record = np.dtype([('p', '<u2', 3), ('n', '<i2', 3)]); bounds = {}
    for clip, seconds, loop, frames in CLIPS:
        baked = [animate(rig, puppet, author, p, n, W, clip, f / (frames - 1)) for f in range(frames)]
        q = np.array([a for a, _ in baked]); m = np.array([b for _, b in baked])
        low = q.min((0, 1)) - .001; span = q.max((0, 1)) - low + .001; bounds[clip] = [low.round(3).tolist(), (low + span).round(3).tolist()]
        packed = np.zeros(q.shape[:2], record); packed['p'] = np.rint((q - low) / span * 65535); packed['n'] = np.rint(m * 32767)
        out += struct.pack('<16sfII6f', clip.encode(), seconds, frames, int(loop), *low, *span) + packed.tobytes()
        if preview: PREVIEW.setdefault(name, []).extend((clip, i, q[i], m[i]) for i in {0: [0], }.get(frames, sorted({0, frames // 4, int(frames * .5), int(frames * .75), frames - 1})))
    (OUT / f'{name}.bwm').write_bytes(out); texture.save(OUT / 'textures' / f'{name}_body.png', optimize=True)
    report = {'vertices': len(p), 'triangles': len(faces), 'clips': [c[0] for c in CLIPS], 'bytes': len(out), 'sha256': hashlib.sha256(out).hexdigest(),
              'bounds': bounds, 'texture': f'textures/{name}_body.png', 'authoring': 'tools/infected_swap_leash/bake.py', 'source': source}
    (OUT / f'{name}.json').write_text(json.dumps(report, indent=2) + '\n', newline='\n')
    print(name, len(p), 'vertices', len(faces), 'triangles', round(len(out) / 1e6, 1), 'MB', bounds['idle'], bounds['death'])
    if preview: PREVIEW[name + '/mesh'] = (uv, faces, texture)

PREVIEW = {}
def draw(q, n, uv, faces, texture, yaw, size=360, height=2.5):
    """Dense point splat with a depth buffer: enough to judge shape, texture and pose."""
    img = np.asarray(texture, float) / 255; R = ry(yaw); q, n = q @ R.T, n @ R.T
    g = 6; bary = np.array([(i / g, j / g, 1 - i / g - j / g) for i in range(g + 1) for j in range(g + 1 - i)])
    mix = lambda a: np.einsum('kc,fcd->fkd', bary, a[faces]).reshape(-1, a.shape[1])
    P, N, T = mix(q), mix(n), mix(np.minimum(uv, 1)); back = np.repeat(np.cross(q[faces[:, 1]] - q[faces[:, 0]], q[faces[:, 2]] - q[faces[:, 0]])[:, 2] > 0, len(bary))
    P, N, T = P[~back], N[~back], T[~back]; scale = size / height
    x = np.rint(size / 2 - P[:, 0] * scale).astype(int); y = np.rint(size * .96 - P[:, 1] * scale).astype(int); ok = (x >= 0) & (x < size) & (y >= 0) & (y < size)
    x, y, P, N, T = x[ok], y[ok], P[ok], N[ok], T[ok]; order = np.argsort(-P[:, 2]); cell = y[order] * size + x[order]
    c = img[np.clip((T[:, 1] * img.shape[0]).astype(int), 0, img.shape[0] - 1), np.clip((T[:, 0] * img.shape[1]).astype(int), 0, img.shape[1] - 1)]
    light = .55 + .9 * np.clip(N @ unit(v(.5, .6, -.75)), 0, 1); out = np.full((size * size, 3), .32); out[cell] = np.clip(c * light[:, None] * 1.5, 0, 1)[order]
    return Image.fromarray((out.reshape(size, size, 3) * 255).astype('u1'))

def build_swapper(folder, preview):
    rig, p, uv, W, faces, weld, material = load_city(folder)
    used, faces = decimate(p, faces, weld, 12200)
    p, uv, W, weld = p[used], uv[used], W[used], np.unique(weld[used], return_inverse=True)[1]
    p[:, 1] -= p[:, 1].min(); 
    sheets = []
    for part in ('City_Infected_Man_Body1', 'City_Man_Infected_Outfit1'):
        colour = np.asarray(Image.open(folder / f'InfectedCityMan_{part}_BaseColor.png').convert('RGB'), float) / 255
        ao = np.asarray(Image.open(folder / f'InfectedCityMan_{part}_OcclusionRoughnessMetallic.png').convert('RGB'), float)[:, :, :1] / 255
        sheets.append(colour * (.45 + .55 * ao))
    image = np.concatenate(sheets, 1)
    grey = image.mean(2, keepdims=True); blood = np.clip((image[:, :, :1] - image[:, :, 1:].max(2, keepdims=True)) * 3 - .15, 0, 1)
    ash = grey * np.array([.92, 1.04, 1.06]) + .01                     # drowned grey-green skin; the burns stay raw
    image = np.clip(ash * (1 - blood) + image * np.array([.30, .22, .20]) * blood, 0, 1)
    write('swapper', rig, swapper, p, uv, W, faces, weld, Image.fromarray((image * 255).astype('u1')),
          'CC0 "Male City Zombie" by Rikindle3D (OpenGameArt): mesh, skin weights and colour maps. Animations authored in tools/infected_swap_leash.', preview)

if __name__ == '__main__':
    preview = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    {'swapper': build_swapper}[sys.argv[1]](Path(sys.argv[2]), preview)
    if preview:
        for name in sys.argv[1:2]:
            mesh = PREVIEW[name + '/mesh']; rows = {}
            for clip, i, q, m in PREVIEW[name]: rows.setdefault(clip, []).append((q, m))
            sheet = Image.new('RGB', (6 * 300, 4 * 300))
            for k, (clip, pick, yaw) in enumerate([('idle', 0, .35), ('idle', 0, math.pi), ('idle', 0, -math.pi / 2), ('idle', 2, .35), ('walk', 0, 1.2), ('walk', 1, 1.2), ('walk', 2, .4), ('run', 0, 1.2), ('run', 1, 1.2), ('run', 2, .4),
                    ('attack', 1, .5), ('attack', 2, .5), ('attack', 3, 1.2), ('cast', 1, .5), ('cast', 2, .5), ('cast', 3, .5), ('cast', 4, .5), ('channel', 1, .9),
                    ('channel', 3, .9), ('death', 1, 1.2), ('death', 2, 1.2), ('death', 3, 1.2), ('death', 4, 1.2), ('death', 4, .2)]):
                sheet.paste(draw(*rows[clip][pick], *mesh, yaw, 300), (k % 6 * 300, k // 6 * 300))
            sheet.save(preview / f'{name}.png')
