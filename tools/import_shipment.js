#!/usr/bin/env node
/*
 * mp_shipment (Call of Duty / Radiant map source) -> BREACH world data.
 *
 * The .rar that ships with this map contains the Radiant *source* (.map) of
 * "mp_shipment" plus the prefab sources it references. There is no BSP and no
 * texture/model payload, so this tool turns the brush work into BREACH-native
 * triangles and AABB collision, and the C++ loader (src/level_shipment_source.cpp)
 * draws it with the engine's existing procedural PBR material set.
 *
 * It is NOT a generic Radiant converter: it understands the subset used here —
 * `mesh`/`curve` grid patches and planar convex brushes — which is the whole
 * vocabulary of this map.
 *
 *   node tools/import_shipment.js [--source <map_source dir>] [--out <dir>] [--stats]
 *
 * Output (both intentionally excluded from Git; the source is third-party):
 *   <out>/world.bin    SHIPW001: per-material vertex/index buffers + AABB colliders
 *   <out>/meta.json    conversion statistics, bounds and the converted spawn table
 */

'use strict';

const fs = require('fs');
const path = require('path');

// ------------------------------------------------------------------ options
const args = process.argv.slice(2);
function arg(name, fallback) {
    const i = args.indexOf('--' + name);
    return i >= 0 && i + 1 < args.length ? args[i + 1] : fallback;
}
const has = (name) => args.includes('--' + name);

const ROOT = path.resolve(__dirname, '..');
const SOURCE = path.resolve(arg('source', path.join(ROOT, 'mp_shipment_map_source', 'map_source')));
const OUT = path.resolve(arg('out', path.join(ROOT, 'assets', 'maps', 'mp_shipment')));
const STATS_ONLY = has('stats');

// ------------------------------------------------------------------ constants
// Call of Duty source units are inches; BREACH is metres (1 unit = 0.0254 m).
const S = 0.0254;
// The yard surface in the source is z = 192. Subtracting it puts the playable
// floor at engine y = 0, which is the engine's implicit ground plane.
const FLOOR_Z = 192;
// Anything further than this from the yard centre is harbour scenery: the
// visuals keep a useful skyline, but collision only matters inside the arena,
// and every extra box inflates the collision grid.
const COLLIDER_RADIUS = 40;
// The engine collides world-axis-aligned boxes. A yawed brush cannot be one
// AABB: a 6.5 m container wall at 26 degrees would become a 2.8 m wide slab that
// fills the container interior. Rotated brushes are therefore cut into thin
// slabs along their long local axis, each with its own tight AABB. 0.4 m keeps
// the staircase error under ~0.14 m while staying cheap to collide.
const COLLISION_SLICE = 0.4;

// Material ids: src/material_ids.h (append-only).
const M = {
    GROUND: 0, ASPHALT: 1, CONCRETE: 2, METAL: 3, WOOD: 4, SAND: 5, WHITE: 6,
    DESERT_SAND: 7, PLASTER: 8, STUCCO: 9, SANDSTONE: 10, ROCK: 11, GRAVEL: 12,
    DRY_SOIL: 13, MUD: 14, GRASS_DIRT: 15, PALM_BARK: 16, BARK: 17, WILLOW_BARK: 18,
    BRICK: 19, RUSTED_METAL: 20, CORRUGATED_METAL: 21, PAINTED_METAL: 22,
    ROOF_TILES: 23, RUBBER: 24, MOSS_ROCK: 25, STONE_BLOCKS: 26, CANVAS: 27,
    WOOD_PLANKS: 28, COUNT: 29
};

// name fragment -> { mat, color, uv, hidden?, collide? }
// Ordered: first match wins. Colors are linear-ish tints multiplied into the PBR
// albedo, chosen to read as the original texture family without its pixels.
const RULES = [
    [/^sky/, { hidden: true, collide: false }],
    [/^caulk$/, { hidden: true, collide: true }],
    [/^nodraw|^tooltexture|^lightgrid|^trigger|^clip_nosight.*lightgrid|^toolflags|^tool$|^origin$/, { hidden: true, collide: false }],
    [/^ch_dec_|^decal|^overlay/, { hidden: true, collide: false }],
    [/^clip_weap|^clip$|^weaponclip|^clipnosight|^clip_nosight/, { hidden: true, collide: true }],
    [/chainlink/, { hidden: true, collide: true }],
    [/water|pool_water/, { hidden: true, collide: false }],
    // `mantle_on` is an invisible climb volume. The only prefabs that use it here
    // are the two 1980s saloons, shipped as untextured box proxies; hiding it lets
    // the model-only prefab rule drop those boxes entirely. The engine's modelled
    // wrecks (level_shipment_source.cpp) take their place.
    [/^mantle_on$/, { hidden: true, collide: false }],
    [/cargocontainerblue/, { mat: M.PAINTED_METAL, color: [0.19, 0.32, 0.45], uv: 2.2 }],
    [/cargocontainergreen/, { mat: M.PAINTED_METAL, color: [0.21, 0.33, 0.23], uv: 2.2 }],
    [/cargocontainerred/, { mat: M.PAINTED_METAL, color: [0.44, 0.19, 0.16], uv: 2.2 }],
    [/cargocontainer.*(roof|top)/, { mat: M.PAINTED_METAL, color: [0.36, 0.37, 0.36], uv: 2.4 }],
    [/cargocontainer/, { mat: M.PAINTED_METAL, color: [0.40, 0.41, 0.39], uv: 2.2 }],
    [/corrugated/, { mat: M.CORRUGATED_METAL, color: [0.56, 0.56, 0.54], uv: 2.2 }],
    [/rust/, { mat: M.RUSTED_METAL, color: [0.60, 0.38, 0.27], uv: 2.2 }],
    [/asphalt/, { mat: M.ASPHALT, color: [0.42, 0.42, 0.43], uv: 3.0 }],
    [/cinderblock/, { mat: M.CONCRETE, color: [0.70, 0.69, 0.65], uv: 2.6 }],
    [/stainless|trim_metal|chrome/, { mat: M.METAL, color: [0.78, 0.80, 0.82], uv: 1.4 }],
    [/brick/, { mat: M.BRICK, color: [0.62, 0.38, 0.31], uv: 2.6 }],
    [/plaster/, { mat: M.PLASTER, color: [0.72, 0.70, 0.64], uv: 2.6 }],
    [/stucco/, { mat: M.STUCCO, color: [0.74, 0.71, 0.64], uv: 3.0 }],
    [/roof/, { mat: M.ROOF_TILES, color: [0.48, 0.38, 0.32], uv: 2.6 }],
    [/ship_/, { mat: M.PAINTED_METAL, color: [0.34, 0.36, 0.37], uv: 2.2 }],
    [/plastic_wall/, { mat: M.PAINTED_METAL, color: [0.60, 0.60, 0.56], uv: 2.4 }],
    [/com_black|rubber|tire/, { mat: M.RUBBER, color: [0.16, 0.16, 0.17], uv: 1.6 }],
    [/glass|window/, { mat: M.METAL, color: [0.30, 0.36, 0.40], uv: 1.5 }],
    [/sandbag|canvas/, { mat: M.CANVAS, color: [0.62, 0.58, 0.44], uv: 2.0 }],
    [/wood|crate|pallet|plank/, { mat: M.WOOD, color: [0.60, 0.47, 0.32], uv: 2.2 }],
    [/trash|gravel|rubble|dirt|stain/, { mat: M.GRAVEL, color: [0.40, 0.38, 0.34], uv: 2.2 }],
    [/grass|foliage|hedge|bush/, { mat: M.GRASS_DIRT, color: [0.32, 0.40, 0.24], uv: 2.0 }],
    [/metal|steel|iron|grate|vent|pipe/, { mat: M.METAL, color: [0.58, 0.60, 0.61], uv: 2.0 }],
    [/concrete|cement|wall|stone|trim/, { mat: M.CONCRETE, color: [0.64, 0.63, 0.60], uv: 2.6 }],
    [/ground|floor|earth/, { mat: M.GROUND, color: [0.52, 0.50, 0.45], uv: 2.8 }]
];

function materialFor(name) {
    const n = (name || '').toLowerCase();
    for (const [re, info] of RULES) if (re.test(n)) return info;
    return { mat: M.CONCRETE, color: [0.60, 0.59, 0.56], uv: 2.6 };
}

// ------------------------------------------------------------------ parsing
// The iwmap 4 dialect is the Quake .map grammar plus inline `mesh`/`curve`
// blocks. Everything is line oriented, so a small depth-aware reader is enough —
// but the depth tracking matters: a patch brush contains its own `{ ... }`
// block, and a flat "stop at the next closing brace" reader silently swallows
// every brush that follows the first decal patch. That bug hid every container
// wall in this map.
function parseMapFile(text) {
    const lines = text.split(/\r?\n/);
    const entities = [];
    const kvRe = /^"([^"]*)"(?:\s+"([^"]*)")?\s*$/;
    const planeRe = /\(\s*([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*\)/g;
    let i = 0;

    function planePoints(l) {
        const pts = [];
        let m;
        planeRe.lastIndex = 0;
        while ((m = planeRe.exec(l))) pts.push([+m[1], +m[2], +m[3]]);
        return pts;
    }

    // i is just past the row's opening '(' line.
    function readPatchRow() {
        const row = [];
        while (i < lines.length) {
            const l = lines[i++].trim();
            if (!l || l.startsWith('//')) continue;
            if (l === ')') break;
            if (!l.startsWith('v ')) continue;
            const p = l.slice(1).trim().split(/\s+/);
            let k = 3;
            if (p[k] === 'c') k += 5;                            // optional vertex colour
            let u = 0, v = 0;
            if (p[k] === 't') { u = parseFloat(p[k + 1]); v = parseFloat(p[k + 2]); }
            row.push({ x: +p[0], y: +p[1], z: +p[2], u, v });
        }
        return row;
    }

    // The brush's opening '{' has already been consumed.
    function readBrush() {
        const brush = { kind: 'brush', faces: [], contents: '', mat: '', rows: [] };
        let depth = 0;
        while (i < lines.length) {
            const l = lines[i++].trim();
            if (!l || l.startsWith('//')) continue;
            if (l === '{') { depth++; continue; }                // nested mesh/curve block
            if (l === '}') {
                if (depth === 0) break;
                depth--;
                continue;
            }
            if (l.startsWith('contents')) {
                brush.contents = l.replace(/^contents\s*/, '').replace(/;.*/, '').trim();
                continue;
            }
            if (/^(mesh|curve)\b/.test(l)) { brush.kind = 'patch'; continue; }
            if (l === '(') { brush.rows.push(readPatchRow()); continue; }
            if (l.startsWith('(')) {
                const pts = planePoints(l);
                if (pts.length === 3) {
                    const rest = l.replace(planeRe, '').trim().split(/\s+/);
                    brush.faces.push({ pts, mat: rest[0] || '' });
                }
                continue;
            }
            if (/^[\d.\s+-]+$/.test(l)) continue;                // patch subdivision header
            if (brush.kind === 'patch' && !brush.mat) brush.mat = l.split(/\s+/)[0];
        }
        if (brush.kind === 'patch') return brush.rows.length ? brush : null;
        return brush.faces.length ? brush : null;
    }

    function readEntity() {
        const e = { kv: {}, brushes: [] };
        while (i < lines.length) {
            const l = lines[i++].trim();
            if (!l || l.startsWith('//')) continue;
            if (l === '}') break;
            if (l === '{') {
                const b = readBrush();
                if (b) e.brushes.push(b);
                continue;
            }
            const m = l.match(kvRe);
            if (m) e.kv[m[1].toLowerCase()] = m[2] || '';
        }
        return e;
    }

    while (i < lines.length) {
        const l = lines[i++].trim();
        if (!l || l.startsWith('//')) continue;
        if (l === '{') entities.push(readEntity());
    }
    return entities;
}

// ------------------------------------------------------------------ geometry
const cache = new Map();
function loadPrefab(rel) {
    if (cache.has(rel)) return cache.get(rel);
    const file = path.join(SOURCE, rel);
    let ents = null;
    if (fs.existsSync(file)) ents = parseMapFile(fs.readFileSync(file, 'latin1'));
    cache.set(rel, ents);
    return ents;
}

const rad = (d) => (d * Math.PI) / 180;

function makeTransform(kv) {
    const o = (kv.origin || '0 0 0').trim().split(/\s+/).map(Number);
    const a = (kv.angles || '0 0 0').trim().split(/\s+/).map(Number);
    const yaw = rad(a[1] || 0);
    const pitch = a[0] || 0, roll = a[2] || 0;
    const c = Math.cos(yaw), s = Math.sin(yaw);
    return {
        pitch, roll, yaw,
        apply(p) {
            const x = p[0] * c - p[1] * s;
            const y = p[0] * s + p[1] * c;
            return [x + (o[0] || 0), y + (o[1] || 0), p[2] + (o[2] || 0)];
        },
        // Points and normals must rotate together: a yawed container face whose
        // normal is left in source space gets the wrong UV axis and an ambiguous
        // winding test (the stale normal can be perpendicular to the real face).
        applyNormal(n) {
            return [n[0] * c - n[1] * s, n[0] * s + n[1] * c, n[2]];
        }
    };
}

// Plane-brush -> convex polyhedron. All brush vertices are the intersections of
// three planes that lie inside every other half-space; faces are then the hull
// vertices lying on each plane. This is exact for the convex brushes used here
// and never depends on the plane sample points being near the brush.
function hullFromPlanes(faces, extentHint) {
    const planes = [];
    for (const f of faces) {
        const [a, b, c] = f.pts;
        // Quake/Radiant convention: the three points are clockwise seen from the
        // front, so the outward normal is the reversed right-hand cross product.
        let n = [
            (c[1] - a[1]) * (b[2] - a[2]) - (c[2] - a[2]) * (b[1] - a[1]),
            (c[2] - a[2]) * (b[0] - a[0]) - (c[0] - a[0]) * (b[2] - a[2]),
            (c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])
        ];
        const len = Math.hypot(n[0], n[1], n[2]);
        if (len < 1e-9) continue;
        n = [n[0] / len, n[1] / len, n[2] / len];
        const d = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
        // Merge the same plane twice (Radiant often repeats a caulk face).
        let dup = false;
        for (const p of planes) {
            if (Math.abs(p.n[0] - n[0]) < 1e-6 && Math.abs(p.n[1] - n[1]) < 1e-6 && Math.abs(p.n[2] - n[2]) < 1e-6 && Math.abs(p.d - d) < 1e-3) { dup = true; break; }
            // The same geometric plane with the normal reversed is a duplicate too.
            if (Math.abs(p.n[0] + n[0]) < 1e-6 && Math.abs(p.n[1] + n[1]) < 1e-6 && Math.abs(p.n[2] + n[2]) < 1e-6 && Math.abs(p.d + d) < 1e-3) { dup = true; break; }
        }
        if (!dup) planes.push({ n, d, mat: f.mat });
    }
    if (planes.length < 4) return null;

    const EPS = 1e-3;
    const verts = [];
    const n = planes.length;
    for (let i = 0; i < n; i++) for (let j = i + 1; j < n; j++) for (let k = j + 1; k < n; k++) {
        const A = planes[i].n, B = planes[j].n, C = planes[k].n;
        const det =
            A[0] * (B[1] * C[2] - B[2] * C[1]) -
            A[1] * (B[0] * C[2] - B[2] * C[0]) +
            A[2] * (B[0] * C[1] - B[1] * C[0]);
        if (Math.abs(det) < 1e-7) continue;
        const dA = planes[i].d, dB = planes[j].d, dC = planes[k].d;
        const x = (dA * (B[1] * C[2] - B[2] * C[1]) - A[1] * (dB * C[2] - B[2] * dC) + A[2] * (dB * C[1] - B[1] * dC)) / det;
        const y = (A[0] * (dB * C[2] - B[2] * dC) - dA * (B[0] * C[2] - B[2] * C[0]) + A[2] * (B[0] * dC - dB * C[0])) / det;
        const z = (A[0] * (B[1] * dC - dB * C[1]) - A[1] * (B[0] * dC - dB * C[0]) + dA * (B[0] * C[1] - B[1] * C[0])) / det;
        if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(z)) continue;
        let inside = true;
        for (let m = 0; m < n; m++) {
            if (planes[m].n[0] * x + planes[m].n[1] * y + planes[m].n[2] * z > planes[m].d + EPS) { inside = false; break; }
        }
        if (!inside) continue;
        let dup = false;
        for (const v of verts) if (Math.abs(v[0] - x) < 1e-3 && Math.abs(v[1] - y) < 1e-3 && Math.abs(v[2] - z) < 1e-3) { dup = true; break; }
        if (!dup) verts.push([x, y, z]);
        if (verts.length > 96) return null;                          // not a sane brush
    }
    if (verts.length < 4) return null;

    const centroid = [0, 0, 0];
    for (const v of verts) { centroid[0] += v[0]; centroid[1] += v[1]; centroid[2] += v[2]; }
    centroid[0] /= verts.length; centroid[1] /= verts.length; centroid[2] /= verts.length;

    // Make every plane normal point away from the hull centroid.
    for (const p of planes) {
        const s = p.n[0] * (centroid[0]) + p.n[1] * centroid[1] + p.n[2] * centroid[2] - p.d;
        if (s > 0) { p.n = [-p.n[0], -p.n[1], -p.n[2]]; p.d = -p.d; }
    }

    const out = [];
    for (const p of planes) {
        const ring = verts.filter((v) => Math.abs(p.n[0] * v[0] + p.n[1] * v[1] + p.n[2] * v[2] - p.d) < 2e-3);
        if (ring.length < 3) continue;
        // Orthonormal basis with cross(u,v) = n, so sorting by angle keeps the
        // polygon CCW seen from outside.
        let u = Math.abs(p.n[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0];
        u = [
            u[1] * p.n[2] - u[2] * p.n[1],
            u[2] * p.n[0] - u[0] * p.n[2],
            u[0] * p.n[1] - u[1] * p.n[0]
        ];
        let ul = Math.hypot(u[0], u[1], u[2]);
        if (ul < 1e-9) continue;
        u = [u[0] / ul, u[1] / ul, u[2] / ul];
        const v = [
            p.n[1] * u[2] - p.n[2] * u[1],
            p.n[2] * u[0] - p.n[0] * u[2],
            p.n[0] * u[1] - p.n[1] * u[0]
        ];
        let cx = 0, cy = 0, cz = 0;
        for (const q of ring) { cx += q[0]; cy += q[1]; cz += q[2]; }
        cx /= ring.length; cy /= ring.length; cz /= ring.length;
        ring.sort((q, r) => {
            const qa = Math.atan2(
                (q[0] - cx) * v[0] + (q[1] - cy) * v[1] + (q[2] - cz) * v[2],
                (q[0] - cx) * u[0] + (q[1] - cy) * u[1] + (q[2] - cz) * u[2]);
            const ra = Math.atan2(
                (r[0] - cx) * v[0] + (r[1] - cy) * v[1] + (r[2] - cz) * v[2],
                (r[0] - cx) * u[0] + (r[1] - cy) * u[1] + (r[2] - cz) * u[2]);
            return qa - ra;
        });
        out.push({ normal: p.n, ring, mat: p.mat });
    }
    if (out.length < 3) return null;
    return { verts, faces: out };
}

// ------------------------------------------------------------------ conversion
function toEngine(p) {
    return [p[0] * S, (p[2] - FLOOR_Z) * S, -p[1] * S];
}

function engineNormal(n) {
    // direction only: same axis permutation as toEngine without the offset
    return [n[0], n[2], -n[1]];
}

const meshes = Array.from({ length: M.COUNT }, () => ({ verts: [], indices: [] }));
const colliders = [];
const stats = {
    brushes: 0, patches: 0, planes: 0, skipped: 0, degenerate: 0, dropped: 0,
    triangles: 0, vertices: 0, colliders: 0, prefabs: 0, prefabKinds: 0,
    rotations: 0, materials: {}, audit: {}, decorative: 0
};

function uvOf(p, n, scale) {
    const ax = Math.abs(n[0]), ay = Math.abs(n[1]), az = Math.abs(n[2]);
    if (ay >= ax && ay >= az) return [p[0] / scale, p[2] / scale];
    if (ax >= az) return [p[2] / scale, p[1] / scale];
    return [p[0] / scale, p[1] / scale];
}

// Mirror of the checks in src/level_audit.cpp, run on the float32 values the
// engine will actually read so a green converter run means a green polish run.
function auditCount(name, kind) {
    const a = stats.audit[name] || (stats.audit[name] = { degenerate: 0, reversed: 0, unmapped: 0 });
    a[kind]++;
}

const f32 = Math.fround;

function crossOf(a, b, c) {
    return [
        (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
        (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
        (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    ];
}

function auditTri(name, a, b, c) {
    const p = [a, b, c].map((v) => v.p.map(f32));
    const n = [a, b, c].map((v) => v.n.map(f32));
    const uv = [a, b, c].map((v) => v.uv.map(f32));
    const g = crossOf(p[0], p[1], p[2]);
    const twiceArea = Math.hypot(g[0], g[1], g[2]);
    if (!(twiceArea >= 1e-8)) { auditCount(name, 'degenerate'); return false; }
    const sum = [n[0][0] + n[1][0] + n[2][0], n[0][1] + n[1][1] + n[2][1], n[0][2] + n[1][2] + n[2][2]];
    if (g[0] * sum[0] + g[1] * sum[1] + g[2] * sum[2] < -1e-6) auditCount(name, 'reversed');
    const uvArea = Math.abs((uv[1][0] - uv[0][0]) * (uv[2][1] - uv[0][1]) -
                            (uv[1][1] - uv[0][1]) * (uv[2][0] - uv[0][0]));
    if (!(uvArea >= 1e-10)) {
        auditCount(name, 'unmapped');
        const dbg = process.env.SHIP_AUDIT_DUMP;
        if (dbg && (dbg === '1' || dbg === name)) {
            const seen = (stats.audit[name]._dump = (stats.audit[name]._dump || 0) + 1);
            if (seen <= 4) console.log(`[unmapped] ${name} area=${twiceArea.toExponential(2)} uvArea=${uvArea.toExponential(2)}`,
                'p=' + JSON.stringify(p.map((q) => q.map((x) => +x.toFixed(3)))),
                'uv=' + JSON.stringify(uv.map((q) => q.map((x) => +x.toFixed(5)))));
        }
    }
    return true;
}

function emitBrush(brush, xf, decorative = false) {
    if (brush.kind === 'patch') { emitPatch(brush, xf); return; }
    const hull = hullFromPlanes(brush.faces);
    stats.brushes++;
    if (!hull) { stats.skipped++; return; }
    const contents = (brush.contents || '').toLowerCase();
    let solid = false;
    for (const face of hull.faces) {
        const info = materialFor(face.mat);
        if (info.collide !== false) solid = true;
        if (info.hidden) continue;
        const n = engineNormal(xf.applyNormal(face.normal));
        const ring = face.ring.map((p) => toEngine(xf.apply(p)));
        const uv = info.uv || 2.4;
        const color = info.color || [0.6, 0.6, 0.6];
        for (let i = 1; i + 1 < ring.length; i++) {
            pushTri(info.mat, face.mat, ring[0], ring[i], ring[i + 1], n, uv, color);
        }
        stats.materials[face.mat] = (stats.materials[face.mat] || 0) + ring.length;
    }
    // Collision is per brush, not per face: a clip hull is invisible but solid,
    // while a light-grid volume, trigger or decal touches no face at all.
    if (solid && !decorative) addCollisionHull(hull, xf, brush, contents);
}

if (process.env.SHIP_DEBUG_WINDOW) {
    // diagnostic: list every brush overlapping a small yard window
    const [wx, wz] = process.env.SHIP_DEBUG_WINDOW.split(',').map(Number);
    globalThis.__shipDebugWindow = [wx, wz];
}

function solidMaterial(name) {
    const info = materialFor(name);
    return info.collide !== false && !info.hidden;
}

// Bounds of the transformed hull.
function ringBounds(hull, xf) {
    const mn = [1e30, 1e30, 1e30], mx = [-1e30, -1e30, -1e30];
    for (const v of hull.verts) {
        const w = toEngine(xf.apply(v));
        for (let k = 0; k < 3; k++) { if (w[k] < mn[k]) mn[k] = w[k]; if (w[k] > mx[k]) mx[k] = w[k]; }
    }
    return { mn, mx };
}

// Brush collision. A yawed brush is cut into thin local-axis slabs so its AABB
// collision follows the oriented surface; a single world AABB would overfill the
// inside of an open container and build invisible walls around every yawed prop.
function addCollisionHull(hull, xf, brush, contents) {
    if (contents.includes('noncolliding')) return;
    const yaw = xf.yaw || 0;
    // Quarter turns map an AABB onto an AABB exactly, so one box is right there.
    const quarterTurn = Math.abs(Math.sin(2 * yaw)) < 1e-5;
    if (quarterTurn) { addCollision(ringBounds(hull, xf), brush, contents); return; }
    const lo = [1e30, 1e30], hi = [-1e30, -1e30];
    for (const v of hull.verts) for (const k of [0, 1]) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); }
    // Slice along the longer source-horizontal axis (source x/y -> engine x/z).
    const k = (hi[0] - lo[0]) >= (hi[1] - lo[1]) ? 0 : 1;
    const span = hi[k] - lo[k];
    const slices = Math.ceil((span * S) / COLLISION_SLICE);
    if (!(span > 0) || slices <= 1) { addCollision(ringBounds(hull, xf), brush, contents); return; }
    // Unique hull edges: the clipped polyhedron's vertices are the original
    // vertices inside the slab plus the edges crossing the two cut planes.
    const edges = [];
    for (const f of hull.faces) {
        const r = f.ring;
        for (let i = 0; i < r.length; i++) edges.push([r[i], r[(i + 1) % r.length]]);
    }
    const step = span / slices;
    for (let s = 0; s < slices; s++) {
        const a = s === 0 ? -Infinity : lo[k] + s * step;
        const b = s === slices - 1 ? Infinity : lo[k] + (s + 1) * step;
        const mn = [1e30, 1e30, 1e30], mx = [-1e30, -1e30, -1e30];
        const include = (p) => {
            const w = toEngine(xf.apply(p));
            for (let j = 0; j < 3; j++) { if (w[j] < mn[j]) mn[j] = w[j]; if (w[j] > mx[j]) mx[j] = w[j]; }
        };
        for (const v of hull.verts) if (v[k] >= a && v[k] <= b) include(v);
        for (const [p, q] of edges) {
            for (const plane of [a, b]) {
                const dp = p[k] - plane, dq = q[k] - plane;
                if ((dp < 0 && dq > 0) || (dp > 0 && dq < 0)) {
                    const t = dp / (dp - dq);
                    include([p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t]);
                }
            }
        }
        if (mn[0] > mx[0]) continue;
        addCollision({ mn, mx }, brush, contents);
    }
}

function addCollision(bounds, brush, contents) {
    if (!bounds) return;
    if (contents.includes('noncolliding')) return;
    const { mn, mx } = bounds;
    // Keep only boxes a walking body can meet. The floor is the engine's
    // implicit y=0 plane, so slabs ending at or below 0.25 m are dropped.
    if (!(mx[1] > 0.25 && mn[1] < 2.6)) {
        if (process.env.SHIP_DEBUG) console.log(`[col-drop-y] x ${mn[0].toFixed(1)}..${mx[0].toFixed(1)} y ${mn[1].toFixed(2)}..${mx[1].toFixed(2)} z ${mn[2].toFixed(1)}..${mx[2].toFixed(1)}`);
        return;
    }
    if (mx[0] < -COLLIDER_RADIUS || mn[0] > COLLIDER_RADIUS) return;
    if (mx[2] < -COLLIDER_RADIUS || mn[2] > COLLIDER_RADIUS) return;
    if (mx[0] - mn[0] < 0.04 && mx[2] - mn[2] < 0.04) return;
    if (process.env.SHIP_DEBUG_BIG) {
        const area = (mx[0] - mn[0]) * (mx[2] - mn[2]);
        if (area > +process.env.SHIP_DEBUG_BIG) {
            console.log(`[big] area ${area.toFixed(0)} x ${mn[0].toFixed(2)}..${mx[0].toFixed(2)} y ${mn[1].toFixed(2)}..${mx[1].toFixed(2)} z ${mn[2].toFixed(2)}..${mx[2].toFixed(2)}`,
                'contents=' + (contents || '-'), 'mats=' + [...new Set(brush.faces.map((f) => f.mat))].join('|'));
        }
    }
    colliders.push({ mn, mx });
    stats.colliders++;
}

function emitPatch(brush, xf) {
    const rows = brush.rows.filter((r) => r && r.length);
    stats.patches++;
    if (rows.length < 2) { stats.skipped++; return; }
    const cols = Math.min(...rows.map((r) => r.length));
    if (cols < 2) { stats.skipped++; return; }
    const info = materialFor(brush.mat);
    if (info.hidden) return;
    const color = info.color || [0.6, 0.6, 0.6];
    const scale = info.uv || 2.4;
    // Patch control points are {x,y,z,u,v} records; the transform expects arrays.
    const w = rows.map((r) => r.slice(0, cols).map((p) => xf.apply([p.x, p.y, p.z])));
    // A handful of source patches carry collapsed/undefined control points
    // (their vertices read as NaN). They contribute no visible surface, and a
    // single NaN poisons the AO bake, so drop the whole patch.
    for (const row of w) for (const p of row) {
        if (!Number.isFinite(p[0]) || !Number.isFinite(p[1]) || !Number.isFinite(p[2])) {
            stats.skipped++;
            if (process.env.SHIP_DEBUG) console.log(`[patch-nan] ${brush.mat} ${w.length}x${cols} first=${JSON.stringify(rows[0] && rows[0][0])}`);
            return;
        }
    }
    // The engine's walkable floor is the implicit y = 0 plane, so a ground patch
    // that sits on it is pinned there: the source's dirt mounds (up to ~0.9 m)
    // would otherwise put the visual surface above the player's feet. Patches a
    // metre or more away - the harbour bed, the 3 m awning trims - keep their
    // authored height.
    const groundFloor = [M.GROUND, M.ASPHALT, M.GRAVEL, M.GRASS_DIRT, M.DRY_SOIL, M.MUD, M.SAND]
        .includes(info.mat) && w.every((row) => row.every((p) => Math.abs(p[2] - FLOOR_Z) < 40));
    if (groundFloor) for (const row of w) for (const p of row) p[2] = FLOOR_Z;
    // Quad normals let a curved patch shade smoothly while keeping its edges.
    // Radiant orders a mesh's rows and columns so that cross(rowDir, colDir) is
    // the front face; using the opposite order culls the yard floor, which is a
    // patch (the ~3 m awning trims are authored the other way and stay down).
    const qn = [];
    for (let r = 0; r + 1 < w.length; r++) {
        qn.push([]);
        for (let c = 0; c + 1 < cols; c++) {
            const p0 = w[r][c], p1 = w[r + 1][c], p2 = w[r][c + 1];
            const n = [
                (p1[1] - p0[1]) * (p2[2] - p0[2]) - (p1[2] - p0[2]) * (p2[1] - p0[1]),
                (p1[2] - p0[2]) * (p2[0] - p0[0]) - (p1[0] - p0[0]) * (p2[2] - p0[2]),
                (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
            ];
            const l = Math.hypot(n[0], n[1], n[2]);
            // null marks a collapsed quad: it has no usable normal, so the
            // triangle falls back to its own geometric normal for UVs.
            qn[r].push(l > 1e-9 ? [n[0] / l, n[1] / l, n[2] / l] : null);
        }
    }
    const vn = w.map((r) => r.map(() => [0, 0, 0]));
    for (let r = 0; r + 1 < w.length; r++) for (let c = 0; c + 1 < cols; c++) {
        const n = qn[r][c];
        if (!n) continue;
        for (const [rr, cc] of [[r, c], [r, c + 1], [r + 1, c + 1], [r + 1, c]]) {
            vn[rr][cc][0] += n[0]; vn[rr][cc][1] += n[1]; vn[rr][cc][2] += n[2];
        }
    }
    for (let r = 0; r + 1 < w.length; r++) for (let c = 0; c + 1 < cols; c++) {
        const quad = [[r, c], [r + 1, c], [r + 1, c + 1], [r, c + 1]];
        const e = quad.map(([rr, cc]) => {
            const p = toEngine(w[rr][cc]);
            let n = engineNormal(vn[rr][cc]);
            const l = Math.hypot(n[0], n[1], n[2]);
            n = l > 1e-9 ? [n[0] / l, n[1] / l, n[2] / l] : [0, 1, 0];
            return { p, n };
        });
        tri(info.mat, brush.mat, e[0], e[1], e[2], scale, color);
        tri(info.mat, brush.mat, e[0], e[2], e[3], scale, color);
    }
}

function pushTri(mat, name, a, b, c, n, scale, color) {
    // Invisible slivers still trip the mesh audit, and a triangle this thin is
    // lost in float32 anyway, so drop it before it reaches world.bin.
    const g = crossOf(a, b, c);
    if (!(Math.hypot(g[0], g[1], g[2]) >= 1e-6)) { stats.dropped++; return; }
    const verts = [a, b, c].map((p) => ({ p, n, uv: uvOf(p, n, scale) }));
    if (!auditTri(name, verts[0], verts[1], verts[2])) return;
    const B = meshes[mat];
    const base = B.verts.length;
    for (const v of verts) B.verts.push({ p: v.p, n: v.n, uv: v.uv, c: color });
    // Winding: cross(b-a, c-a) must agree with the outward normal.
    if (g[0] * n[0] + g[1] * n[1] + g[2] * n[2] >= 0) B.indices.push(base, base + 1, base + 2);
    else B.indices.push(base, base + 2, base + 1);
    stats.triangles++;
    stats.vertices += 3;
}

function tri(mat, name, a, b, c, scale, color) {
    // Same winding rule as MeshBuilder::addGrid: follow the averaged vertex normal.
    const g = crossOf(a.p, b.p, c.p);
    const twiceArea = Math.hypot(g[0], g[1], g[2]);
    if (!(twiceArea >= 1e-6)) { stats.dropped++; return; }
    // A patch folds sharply enough that the smoothed normals can be nearly
    // perpendicular to the surface; float32 rounding then decides the winding.
    // Flat-shade those slivers so the stored normals agree unambiguously.
    const gn = [g[0] / twiceArea, g[1] / twiceArea, g[2] / twiceArea];
    let n0 = a.n, n1 = b.n, n2 = c.n;
    const sum = [a.n[0] + b.n[0] + c.n[0], a.n[1] + b.n[1] + c.n[1], a.n[2] + b.n[2] + c.n[2]];
    const sl = Math.hypot(sum[0], sum[1], sum[2]);
    if (sl < 1e-9 || (gn[0] * sum[0] + gn[1] * sum[1] + gn[2] * sum[2]) / sl < 0.2) {
        n0 = n1 = n2 = gn;
    }
    const flip = g[0] * (n0[0] + n1[0] + n2[0]) + g[1] * (n0[1] + n1[1] + n2[1]) +
                 g[2] * (n0[2] + n1[2] + n2[2]) < 0;
    // UVs share one projection basis per triangle: per-vertex normals can pick
    // different dominant axes and collapse the UV area to zero, and a warped
    // quad's normal can be wrong for its second triangle. The triangle's own
    // geometric normal always gives a non-zero projected area.
    const basis = gn;
    const verts = [
        { p: a.p, n: n0, uv: uvOf(a.p, basis, scale) },
        { p: b.p, n: n1, uv: uvOf(b.p, basis, scale) },
        { p: c.p, n: n2, uv: uvOf(c.p, basis, scale) }
    ];
    if (!auditTri(name, verts[0], verts[1], verts[2])) return;
    const B = meshes[mat];
    const base = B.verts.length;
    for (const v of verts) B.verts.push({ p: v.p, n: v.n, uv: v.uv, c: color });
    if (flip) B.indices.push(base, base + 2, base + 1);
    else B.indices.push(base, base + 1, base + 2);
    stats.triangles++;
    stats.vertices += 3;
}

// Some prefabs are just a collision proxy for a model the archive cannot draw:
// every face is an invisible clip and the only visual is a `script_model` /
// `misc_model`. Making those clips solid creates obstacles the player can see
// nothing of. The barrels parked inside the open container mouths are the worst
// case: their staggered clip boxes pinched a 1.2 m doorway down to a ~0.24 m
// sliver, so a 0.36 m player capsule could not walk in. Real brush geometry and
// the container shells still collide; only these invisible decoration props are
// dropped.
function brushDraws(brush) {
    if (brush.kind === 'patch') return !materialFor(brush.mat).hidden;
    return (brush.faces || []).some((f) => !materialFor(f.mat).hidden);
}

function isModelOnlyPrefab(prefab) {
    let draws = false, model = false;
    for (const pe of prefab) {
        for (const b of pe.brushes || []) if (brushDraws(b)) { draws = true; break; }
        const cls = pe.kv.classname || '';
        const m = pe.kv.model || '';
        if (cls !== 'worldspawn' && cls !== 'func_group' && m && !/\.map$/i.test(m)) model = true;
    }
    return model && !draws;
}

// ------------------------------------------------------------------ gather
function gatherBrushes() {
    const mainFile = path.join(SOURCE, 'mp_shipment.map');
    if (!fs.existsSync(mainFile)) {
        console.error('Missing map source: ' + mainFile);
        process.exit(2);
    }
    const entities = parseMapFile(fs.readFileSync(mainFile, 'latin1'));
    const identity = { apply: (p) => p, applyNormal: (n) => n, pitch: 0, roll: 0, yaw: 0 };
    const kinds = new Set();

    for (const e of entities) {
        const cls = e.kv.classname || '';
        if (cls === 'worldspawn' || cls === 'func_group') {
            for (const b of e.brushes) emitBrush(b, identity);
            continue;
        }
        const model = e.kv.model || '';
        if (!/\.map$/i.test(model)) continue;                        // misc_model: no payload in this archive
        const prefab = loadPrefab(model);
        if (!prefab) continue;
        kinds.add(model);
        stats.prefabs++;
        const xf = makeTransform(e.kv);
        if (xf.pitch || xf.roll) stats.rotations++;
        const decorative = isModelOnlyPrefab(prefab);
        if (decorative) stats.decorative = (stats.decorative || 0) + 1;
        for (const pe of prefab) {
            if (pe.kv.classname === 'worldspawn' || pe.kv.classname === 'func_group') {
                for (const b of pe.brushes) emitBrush(b, xf, decorative);
            }
        }
    }
    stats.prefabKinds = kinds.size;
}

// ------------------------------------------------------------------ spawns
// Containers are yawed, and the engine only collides axis-aligned boxes, so a
// rotated container's AABB is fatter than the container and can cover a spawn
// that stands beside it. Move such a spawn to the nearest free cell instead of
// dropping it: an 8-player FFA needs all eight points.
const PLAYER_RADIUS = 0.36, PLAYER_HEIGHT = 1.8;
const SPAWN_BOX = { x0: -18.5, x1: 17.5, z0: -19.0, z1: 15.2 };
// Free-for-all enemies may not start on top of the player: the map test wants
// every enemy spawn at least 8 m away. One of the eight authored dm points is
// 7.2 m from the source player start, so it is pushed outwards along the line
// away from the player until it clears this margin.
const FFA_MIN_PLAYER_DIST = 8.5;

function spawnBlocked(x, z) {
    for (const c of colliders) {
        if (x + PLAYER_RADIUS > c.mn[0] && x - PLAYER_RADIUS < c.mx[0] &&
            z + PLAYER_RADIUS > c.mn[2] && z - PLAYER_RADIUS < c.mx[2] &&
            c.mx[1] > 0.05 && c.mn[1] < PLAYER_HEIGHT) return true;
    }
    return false;
}

function freeSpawn(x, z, avoid, minDist) {
    const inBox = (px, pz) => px > SPAWN_BOX.x0 && px < SPAWN_BOX.x1 && pz > SPAWN_BOX.z0 && pz < SPAWN_BOX.z1;
    const farEnough = (px, pz) => !avoid ||
        Math.hypot(px - avoid[0], pz - avoid[1]) >= minDist - 0.05;   // tolerance keeps points that already clear it
    if (inBox(x, z) && !spawnBlocked(x, z) && farEnough(x, z)) return [+x.toFixed(3), +z.toFixed(3)];
    for (let ring = 0.25; ring <= 8.0; ring += 0.25) {
        for (let a = 0; a < 32; a++) {
            const t = (a * Math.PI) / 16;
            const px = x + Math.cos(t) * ring, pz = z + Math.sin(t) * ring;
            if (inBox(px, pz) && !spawnBlocked(px, pz) && farEnough(px, pz))
                return [+px.toFixed(3), +pz.toFixed(3)];
        }
    }
    return null;
}

function spawnTable(entities) {
    const pick = (cls) => entities.filter((e) => e.kv.classname === cls)
        .map((e) => (e.kv.origin || '').trim().split(/\s+/).map(Number))
        .filter((o) => o.length === 3 && o.every(Number.isFinite));
    const conv = (list, avoid, minDist) => list.map((o) => {
        const p = toEngine(o);
        return freeSpawn(p[0], p[2], avoid, minDist);                // x east, z south, feet on the yard floor
    }).filter(Boolean);
    const player = conv(pick('info_player_start'));
    const out = {
        teamA: conv(pick('mp_tdm_spawn_allies_start')),
        teamB: conv(pick('mp_tdm_spawn_axis_start')),
        ffa: conv(pick('mp_dm_spawn'), player[0], FFA_MIN_PLAYER_DIST),
        player
    };
    return out;
}

// ------------------------------------------------------------------ write
function writeOutput(spawns) {
    if (STATS_ONLY) return;
    fs.mkdirSync(OUT, { recursive: true });
    const chunks = [];
    const header = Buffer.alloc(16);
    header.write('SHIPW001', 0, 'latin1');
    header.writeUInt32LE(M.COUNT, 8);
    header.writeUInt32LE(1, 12);                                     // format revision
    chunks.push(header);
    let totalVerts = 0, totalIndices = 0;
    for (let m = 0; m < M.COUNT; m++) {
        const B = meshes[m];
        const nv = B.verts.length, ni = B.indices.length;
        totalVerts += nv; totalIndices += ni;
        const h = Buffer.alloc(8);
        h.writeUInt32LE(nv, 0); h.writeUInt32LE(ni, 4);
        chunks.push(h);
        if (!nv) continue;
        const vb = Buffer.alloc(nv * 44);
        for (let i = 0; i < nv; i++) {
            const v = B.verts[i];
            const c = v.c || [0.6, 0.6, 0.6];
            // A single NaN would silently poison the whole AO bake in the
            // engine, so treat it as a converter bug instead.
            for (const value of [...v.p, ...v.n, ...v.uv, ...c])
                if (!Number.isFinite(value)) throw new Error(`non-finite vertex in material ${m} (#${i})`);
            const o = i * 44;
            vb.writeFloatLE(v.p[0], o); vb.writeFloatLE(v.p[1], o + 4); vb.writeFloatLE(v.p[2], o + 8);
            vb.writeFloatLE(v.n[0], o + 12); vb.writeFloatLE(v.n[1], o + 16); vb.writeFloatLE(v.n[2], o + 20);
            vb.writeFloatLE(v.uv[0], o + 24); vb.writeFloatLE(v.uv[1], o + 28);
            vb.writeFloatLE(c[0], o + 32); vb.writeFloatLE(c[1], o + 36); vb.writeFloatLE(c[2], o + 40);
        }
        chunks.push(vb);
        const ib = Buffer.alloc(ni * 4);
        for (let i = 0; i < ni; i++) ib.writeUInt32LE(B.indices[i], i * 4);
        chunks.push(ib);
    }
    const ch = Buffer.alloc(4);
    ch.writeUInt32LE(colliders.length, 0);
    chunks.push(ch);
    for (const c of colliders) {
        const b = Buffer.alloc(24);
        b.writeFloatLE(c.mn[0], 0); b.writeFloatLE(c.mn[1], 4); b.writeFloatLE(c.mn[2], 8);
        b.writeFloatLE(c.mx[0], 12); b.writeFloatLE(c.mx[1], 16); b.writeFloatLE(c.mx[2], 20);
        chunks.push(b);
    }
    const body = Buffer.concat(chunks);
    fs.writeFileSync(path.join(OUT, 'world.bin'), body);
    fs.writeFileSync(path.join(OUT, 'meta.json'), JSON.stringify({
        map: 'mp_shipment',
        generatedBy: 'tools/import_shipment.js',
        note: 'Converted from the Community Radiant source (mp_shipment_map_source.rar). No texture or model payload exists in that archive, so materials are mapped onto BREACH procedural sets.',
        scale: S,
        floorSourceZ: FLOOR_Z,
        vertices: totalVerts,
        indices: totalIndices,
        triangles: totalIndices / 3,
        colliders: colliders.length,
        spawns
    }, null, 2) + '\n');
    console.log(`wrote ${path.join(OUT, 'world.bin')} (${(body.length / 1048576).toFixed(2)} MiB)`);
}

// ------------------------------------------------------------------ main
function main() {
    // Rebuild from scratch so the module can also be required for debugging.
    for (const B of meshes) { B.verts.length = 0; B.indices.length = 0; }
    colliders.length = 0;
    gatherBrushes();
    const mainEntities = parseMapFile(fs.readFileSync(path.join(SOURCE, 'mp_shipment.map'), 'latin1'));
    const spawns = spawnTable(mainEntities);

    // Colour is per material family, not per source texture.
    writeOutput(spawns);

    const mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
    for (const B of meshes) for (const v of B.verts) for (let k = 0; k < 3; k++) {
        if (v.p[k] < mn[k]) mn[k] = v.p[k];
        if (v.p[k] > mx[k]) mx[k] = v.p[k];
    }
    const top = Object.entries(stats.materials).sort((a, b) => b[1] - a[1]).slice(0, 14);
    console.log(`brushes ${stats.brushes}, patches ${stats.patches}, skipped ${stats.skipped}`);
    console.log(`triangles ${stats.triangles}, vertices ${stats.vertices}, colliders ${stats.colliders}`);
    console.log(`prefabs ${stats.prefabs} (${stats.prefabKinds} kinds, ${stats.decorative} model-only decoration), non-yaw angles ${stats.rotations}`);
    console.log(`extent x ${mn[0].toFixed(1)}..${mx[0].toFixed(1)} y ${mn[1].toFixed(1)}..${mx[1].toFixed(1)} z ${mn[2].toFixed(1)}..${mx[2].toFixed(1)}`);
    console.log('materials: ' + top.map(([k, v]) => `${k}=${v}`).join(' '));
    const audit = Object.entries(stats.audit).filter(([, a]) => a.degenerate || a.reversed || a.unmapped);
    if (audit.length) {
        console.log(`audit offenders (dropped ${stats.dropped} slivers):`);
        for (const [name, a] of audit.sort((x, y) => y[1].unmapped - x[1].unmapped))
            console.log(`  ${name}: degenerate=${a.degenerate} reversed=${a.reversed} unmapped=${a.unmapped}`);
    } else {
        console.log(`audit clean (dropped ${stats.dropped} slivers)`);
    }
    console.log('spawns: ' + JSON.stringify(spawns));
}

if (require.main === module) main();
else module.exports = {
    parseMapFile, hullFromPlanes, makeTransform, toEngine, ringBounds,
    materialFor, meshes, colliders, stats, S, FLOOR_Z
};
