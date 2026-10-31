// --exportgeo <dir>: dump every registered map's engine-neutral data to JSON for the Unity pipeline.
//
// One file per map (<dir>/map_<key>.json) plus <dir>/index.json. Contents:
//   identity       id / key / name / hidden / mode bits
//   bounds         playable rectangle
//   spawns         player, nine LAN / co-op points, enemy candidates
//   lighting       the MapLighting preset (fog, sun, ambient, point-light caps)
//   geoItems       the data-driven GeoItem manifest (empty for the five legacy builders)
//   colliders      gameplay AABBs with material + ColFlag bits
//   ramps          walkable wedges
//   lamps          light positions / colours
//   traversal      ladders, kill volumes, water planes
//
// Headless: no window, no GL context, no GPU. Run: Breach.exe --exportgeo <dir>
#include "game.h"
#include "mapdef.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>

namespace {

struct J {
    std::string s;
    J& raw(const char* t) { s += t; return *this; }
    J& str(const std::string& v) {
        s += '"';
        for (unsigned char c : v) {
            switch (c) {
            case '"': s += "\\\""; break;
            case '\\': s += "\\\\"; break;
            case '\n': s += "\\n"; break;
            case '\r': s += "\\r"; break;
            case '\t': s += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); s += b; }
                else s += (char)c;
            }
        }
        s += '"';
        return *this;
    }
    J& num(float v) {
        if (!std::isfinite(v)) v = 0.0f;
        char b[40];
        std::snprintf(b, sizeof b, "%.4f", v);
        s += b;
        return *this;
    }
    J& i(int v) { char b[24]; std::snprintf(b, sizeof b, "%d", v); s += b; return *this; }
};

const char* matName(int m) {
    switch (m) {
    case MAT_GROUND: return "ground";
    case MAT_ASPHALT: return "asphalt";
    case MAT_CONCRETE: return "concrete";
    case MAT_METAL: return "metal";
    case MAT_WOOD: return "wood";
    case MAT_SAND: return "sand";
    case MAT_WHITE: return "white";
    default: return "unknown";
    }
}
const char* matIdName(int m) {
    switch (m) {
    case MAT_GROUND: return "MAT_GROUND";
    case MAT_ASPHALT: return "MAT_ASPHALT";
    case MAT_CONCRETE: return "MAT_CONCRETE";
    case MAT_METAL: return "MAT_METAL";
    case MAT_WOOD: return "MAT_WOOD";
    case MAT_SAND: return "MAT_SAND";
    case MAT_WHITE: return "MAT_WHITE";
    default: return "MAT_UNKNOWN";
    }
}
const char* catName(int c) {
    static const char* n[GC_COUNT] = { "wall", "floor", "door", "window", "stairs", "cover", "prop", "volume" };
    return (c >= 0 && c < GC_COUNT) ? n[c] : "prop";
}
const char* kindName(int k) {
    static const char* n[GK_COUNT] = {
        "wall", "slab", "door", "window", "stairs",
        "box", "crate", "container", "car", "jersey", "sandbag_wall", "sandbag_cluster", "fence", "chainlink",
        "house", "fuselage", "scaffold",
        "prop_box", "barrel", "awning", "ladder",
        "vol_kill", "vol_ladder", "vol_water", "vol_safe", "vol_dom"
    };
    return (k >= 0 && k < GK_COUNT) ? n[k] : "box";
}

void vec(J& j, const Vec3& v) { j.raw("[").num(v.x).raw(",").num(v.y).raw(",").num(v.z).raw("]"); }

void vec4(J& j, float a, float b, float c, float d) { j.raw("[").num(a).raw(",").num(b).raw(",").num(c).raw(",").num(d).raw("]"); }

std::string jsonString(J& j) { return j.s; }

bool writeFile(const std::string& path, const std::string& body) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(body.data(), 1, body.size(), f);
    std::fclose(f);
    return true;
}

std::string joinPath(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    char last = dir[dir.size() - 1];
    return (last == '\\' || last == '/') ? dir + name : dir + "\\" + name;
}

// CreateDirectoryA only makes the last component, so walk the path.
void makeDirs(const std::string& dir) {
    std::string cur;
    for (size_t i = 0; i < dir.size(); i++) {
        cur += dir[i];
        if (dir[i] == '\\' || dir[i] == '/') continue;
        if (i + 1 == dir.size() || dir[i + 1] == '\\' || dir[i + 1] == '/') CreateDirectoryA(cur.c_str(), nullptr);
    }
}

void exportVertices(J& j, const std::vector<Vec3>& pts) {
    j.raw("[");
    for (size_t i = 0; i < pts.size(); i++) { if (i) j.raw(","); vec(j, pts[i]); }
    j.raw("]");
}

}   // namespace

int Game::runGeoExport(const std::string& dirIn) {
    std::string dir = dirIn;
    for (char& c : dir) if (c == '/') c = '\\';
    while (!dir.empty() && dir.back() == '\\') dir.pop_back();
    if (dir.empty()) dir = "geo-export";
    makeDirs(dir);

    const int savedMap = mapIndex;
    const int count = mapDefCount();

    std::string index = "{";
    {
        J j;
        j.raw("\"format\":\"breach-geo-export\",\"version\":1,\"generated\":\"--exportgeo\",\"maps\":[");
        index = j.s;
    }

    int written = 0;
    for (int i = 0; i < count; i++) {
        mapIndex = i;
        g_geoCapture.clear();
        g_geoExportCapture = true;
        buildLevel();
        g_geoExportCapture = false;

        const MapDef& d = mapDef(i);
        const std::vector<GeoItem> items = g_geoCapture;

        J j;
        j.raw("{\"format\":\"breach-map\",\"version\":1");
        j.raw(",\"id\":").i(i);
        j.raw(",\"key\":").str(d.key);
        j.raw(",\"name\":").str(d.name);
        j.raw(",\"hidden\":").raw(d.hidden ? "true" : "false");
        j.raw(",\"modes\":").i((int)d.modes);
        j.raw(",\"bounds\":");
        vec4(j, bounds.minX, bounds.minZ, bounds.maxX, bounds.maxZ);
        j.raw(",\"playerSpawn\":"); vec(j, playerSpawn);
        j.raw(",\"lanSpawns\":");
        {
            std::vector<Vec3> sp;
            for (int s = 0; s < 9; s++) sp.push_back(spawnPoints[s]);
            exportVertices(j, sp);
        }
        j.raw(",\"enemySpawns\":");
        {
            std::vector<Vec3> es;
            for (int s = 0; s < enemySpawnCount && s < 12; s++) es.push_back(enemySpawns[s]);
            exportVertices(j, es);
        }
        j.raw(",\"lighting\":{");
        j.raw("\"fog\":"); vec(j, fogColor);
        j.raw(",\"fogDensity\":"); j.num(fogDensity);
        j.raw(",\"sunDir\":"); vec(j, sunDir);
        j.raw(",\"sunColor\":"); vec(j, sunColor);
        j.raw(",\"ambient\":"); vec(j, ambient);
        j.raw(",\"skyNight\":"); j.num(skyNight);
        j.raw(",\"noSun\":").raw(noSun ? "true" : "false");
        j.raw(",\"pointLimit\":").i(pointLimit);
        j.raw(",\"lampRadius\":"); j.num(lampRadius);
        j.raw(",\"lampGain\":"); j.num(lampGain);
        j.raw("}");

        j.raw(",\"geoItems\":[");
        for (size_t n = 0; n < items.size(); n++) {
            const GeoItem& it = items[n];
            if (n) j.raw(",");
            j.raw("{");
            j.raw("\"id\":"); j.str(it.id);
            j.raw(",\"cat\":").str(catName(it.cat));
            j.raw(",\"kind\":").str(kindName(it.kind));
            j.raw(",\"pos\":"); vec(j, it.pos);
            j.raw(",\"yawDeg\":"); j.num(it.yawDeg);
            j.raw(",\"dim\":"); vec(j, it.dim);
            j.raw(",\"mat\":").str(matIdName(it.mat));
            j.raw(",\"color\":"); vec(j, it.color);
            j.raw(",\"flags\":").i((int)it.flags);
            j.raw(",\"param\":").i(it.param);
            if (!it.ops.empty()) {
                j.raw(",\"openings\":[");
                for (size_t o = 0; o < it.ops.size(); o++) {
                    if (o) j.raw(",");
                    j.raw("{\"a\":"); j.num(it.ops[o].a);
                    j.raw(",\"b\":"); j.num(it.ops[o].b);
                    j.raw(",\"y0\":"); j.num(it.ops[o].y0);
                    j.raw(",\"y1\":"); j.num(it.ops[o].y1);
                    j.raw(",\"side\":").i(it.ops[o].side);
                    j.raw("}");
                }
                j.raw("]");
            }
            if (!it.notes.empty()) { j.raw(",\"notes\":"); j.str(it.notes); }
            j.raw("}");
        }
        j.raw("]");

        j.raw(",\"colliders\":[");
        for (size_t n = 0; n < colliders.size(); n++) {
            const AABB& b = colliders[n];
            if (n) j.raw(",");
            j.raw("{\"mn\":"); vec(j, b.mn);
            j.raw(",\"mx\":"); vec(j, b.mx);
            j.raw(",\"mat\":").str(matName(b.mat));
            j.raw(",\"flags\":").i((int)b.flags);
            j.raw("}");
        }
        j.raw("]");

        j.raw(",\"ramps\":[");
        for (size_t n = 0; n < ramps.size(); n++) {
            const Ramp& r = ramps[n];
            if (n) j.raw(",");
            j.raw("{\"pos\":"); vec(j, r.pos);           // pos.y = low edge height
            j.raw(",\"size\":"); vec(j, r.size);
            j.raw(",\"dir\":").i(r.dir);
            j.raw(",\"rise\":"); j.num(r.rise);
            j.raw(",\"mat\":").str(matName(r.mat));
            j.raw("}");
        }
        j.raw("]");

        j.raw(",\"lamps\":[");
        for (size_t n = 0; n < lamps.size(); n++) {
            if (n) j.raw(",");
            j.raw("{\"pos\":"); vec(j, lamps[n].pos);
            j.raw(",\"color\":"); vec(j, lamps[n].color);
            j.raw("}");
        }
        j.raw("]");

        j.raw(",\"ladders\":[");
        for (size_t n = 0; n < trav.ladders.size(); n++) {
            const Ladder& l = trav.ladders[n];
            if (n) j.raw(",");
            j.raw("{\"pos\":"); vec(j, l.pos);
            j.raw(",\"top\":"); j.num(l.top);
            j.raw(",\"dir\":").i(l.dir);
            j.raw(",\"width\":"); j.num(l.width);
            j.raw(",\"lip\":"); j.num(l.lip);
            j.raw("}");
        }
        j.raw("],\"killVolumes\":[");
        for (size_t n = 0; n < trav.kills.size(); n++) {
            const KillVolume& k = trav.kills[n];
            if (n) j.raw(",");
            j.raw("{\"mn\":"); vec(j, k.box.mn);
            j.raw(",\"mx\":"); vec(j, k.box.mx);
            j.raw(",\"dps\":"); j.num(k.dps);
            j.raw("}");
        }
        j.raw("],\"waters\":[");
        for (size_t n = 0; n < trav.waters.size(); n++) {
            const WaterPlane& w = trav.waters[n];
            if (n) j.raw(",");
            j.raw("{\"x0\":"); j.num(w.x0);
            j.raw(",\"z0\":"); j.num(w.z0);
            j.raw(",\"x1\":"); j.num(w.x1);
            j.raw(",\"z1\":"); j.num(w.z1);
            j.raw(",\"surfaceY\":"); j.num(w.surfaceY);
            j.raw(",\"floorY\":"); j.num(w.floorY);
            j.raw(",\"slow\":"); j.num(w.slow);
            j.raw(",\"stepSnd\":").i(w.stepSnd);
            j.raw("}");
        }
        j.raw("]");

        j.raw("}\n");

        const std::string file = joinPath(dir, std::string("map_") + d.key + ".json");
        if (writeFile(file, j.s)) {
            written++;
            logLine("geoexport: %s  items %d  colliders %d  ramps %d  lamps %d  (%d KB)", d.key,
                    (int)items.size(), (int)colliders.size(), (int)ramps.size(), (int)lamps.size(), (int)(j.s.size() / 1024));
            char entry[256];
            std::snprintf(entry, sizeof entry, "%s{\"id\":%d,\"key\":\"%s\",\"file\":\"map_%s.json\"}", written > 1 ? "," : "", i, d.key, d.key);
            index += entry;
        } else {
            logLine("geoexport: FAILED to write %s", file.c_str());
        }
    }

    index += "]}";
    writeFile(joinPath(dir, "index.json"), index);
    logLine("geoexport: wrote %d/%d maps to %s", written, count, dir.c_str());

    mapIndex = savedMap;
    buildLevel();

    return written;
}
