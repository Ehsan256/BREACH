// Development only: takes the menu pictures. MW4_STUDIO names a script; without it nothing here runs.
//   Breach.exe --demo --map N --noai --static --mute --freecam "0,3,0,0,0" --shot x.png     (MW4_SCENEONLY=1 hides HUD and gun)
// Script lines: scan N prefix | shot file ex ey ez tx ty tz fov | op skin weapon x y z yaw aim | ww side weapon x y z yaw aim |
//   z kind x y z yaw form | fire i | blast x y z | clear | settle frames. Actors stay for every later shot until "clear".
#include "game.h"
#include "death_race.h"
#include "mapdef.h"
#include "pvp.h"
#include <algorithm>
#include <fstream>
#include <sstream>

namespace {
struct Shot { std::string file; Vec3 eye, at; float fov = 70; std::vector<Enemy> cast; std::vector<int> fire; std::vector<Vec3> blasts; std::vector<ThrowKnife> knives; int lead = 0, skin = 0, gun = 0; float ambient = 0; };
struct Studio { bool ready = false, on = false; std::vector<Shot> shots; size_t next = 0; int wait = 0, settle = 14; } studio;

}
struct PhotoStudio {
static Vec3 ahead(float yaw, float pitch) { return Vec3(-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)); }

// How much there is to see: a spread of distances, edges, some sky and nothing right in front of the lens.
static float viewScore(const Game& g, const Vec3& eye, float yaw, float pitch) {
    int bucket[7] = {}, sky = 0, close = 0, edges = 0, n = 0;
    float before = 0;
    for (int j = 0; j < 8; j++) for (int i = 0; i < 14; i++) {
        const float a = yaw + deg2rad((i - 6.5f) * 5.6f), b = pitch + deg2rad((3.5f - j) * 5.6f);
        float t = 160; Vec3 normal;
        const bool hit = g.rayWorld(eye, ahead(a, b), 160, t, normal);
        if (!hit) { t = 160; sky++; }
        else bucket[std::max(0, std::min(6, int(std::log2(std::max(1.f, t)))))]++;
        close += hit && t < 4;
        if (i && std::fabs(std::log(t / before)) > .35f) edges++;
        before = t; n++;
    }
    float spread = 0;
    for (int b : bucket) if (b) { const float p = float(b) / n; spread -= p * std::log(p); }
    return spread * 1.6f + edges * .035f - 5.f * close / n - 2.2f * std::fabs(float(sky) / n - .22f);
}
static void scan(Game& g, int count, const std::string& prefix) {
    const MapDef& d = mapDef(g.mapIndex);
    std::vector<Vec3> stand = d.ffaSpawns;
    for (const auto* list : {&d.teamA, &d.teamB, &d.domPoints}) stand.insert(stand.end(), list->begin(), list->end());
    stand.insert(stand.end(), std::begin(d.lanSpawns), std::end(d.lanSpawns));
    if (const auto* r = pvpRulesForMap(g.mapIndex)) for (const auto& s : r->ffa) stand.push_back(s.pos);
    const float w = d.bounds.maxX - d.bounds.minX, l = d.bounds.maxZ - d.bounds.minZ;
    for (int i = 1; i < 8; i++) for (int j = 1; j < 8; j++) {
        Vec3 p(d.bounds.minX + w * i / 8, 0, d.bounds.minZ + l * j / 8);
        p.y = g.groundHeightAt(p.x, p.z, .3f, 1, 1.5f);
        stand.push_back(p);
    }
    struct View { float score; Vec3 eye; float yaw, pitch; int level; };
    std::vector<View> views;
    const float heights[3] = {1.9f, 4.6f, 10.f}, pitches[3] = {.02f, -.16f, -.34f};
    for (const Vec3& p : stand) for (int h = 0; h < 3; h++) {
        const Vec3 eye = p + Vec3(0, heights[h], 0);
        float t; Vec3 normal; bool free = true;
        for (int k = 0; k < 8 && free; k++) free = !g.rayWorld(eye, ahead(k * PI / 4, 0), 1.3f, t, normal);
        if (!free || g.rayWorld(p + Vec3(0, .4f, 0), Vec3(0, 1, 0), heights[h] + .4f, t, normal)) continue;
        for (int k = 0; k < 24; k++) views.push_back({viewScore(g, eye, k * PI / 12, pitches[h]), eye, k * PI / 12, pitches[h], h});
    }
    std::sort(views.begin(), views.end(), [](const View& a, const View& b) { return a.score > b.score; });
    std::vector<View> picked;
    for (int level = 0; level < 3; level++) {
        int got = 0;
        for (const View& v : views) {
            if (v.level != level || got >= count / 3) continue;
            bool fresh = true;
            for (const View& q : picked) fresh &= length(q.eye - v.eye) > std::min(w, l) * .16f || std::cos(q.yaw - v.yaw) < .2f;
            if (fresh) { picked.push_back(v); got++; }
        }
    }
    for (size_t i = 0; i < picked.size(); i++) {
        Shot s; s.file = prefix + std::to_string(i) + ".png"; s.eye = picked[i].eye; s.at = s.eye + ahead(picked[i].yaw, picked[i].pitch) * 10.f; s.fov = 74;
        studio.shots.push_back(s);
        logLine("[studio] %s eye %.1f %.1f %.1f at %.1f %.1f %.1f score %.2f", s.file.c_str(), s.eye.x, s.eye.y, s.eye.z, s.at.x, s.at.y, s.at.z, picked[i].score);
    }
}
static Enemy actor(Game& g, float x, float y, float z, float yaw) {
    Enemy e;
    e.pos = Vec3(x, g.groundHeightAt(x, z, .34f, y + .5f, 1.f), z); e.yaw = deg2rad(yaw);
    e.passive = true; e.targetId = -2; e.health = e.maxHealth = 100; e.lastSeen = e.pos + ahead(e.yaw, 0) * 20.f;
    return e;
}
static void place(Game& g, Shot& t) {
    const Vec3 d = normalize(Vec3(t.at.x - t.eye.x, 0, t.at.z - t.eye.z)), r(-d.z, 0, d.x);
    static const float spots[8][2] = {{4.4f, -1.5f}, {6.6f, 1.9f}, {9.f, -3.4f}, {5.2f, -2.3f}, {8.f, 3.3f}, {11.f, 1.f}, {12.f, -5.f}, {4.8f, 1.7f}};
    const float yaw = rad2deg(std::atan2(-d.x, -d.z));
    for (const auto& s : spots) {
        if ((int)t.cast.size() >= t.lead) break;
        const Vec3 p = t.eye + d * s[0] + r * s[1];
        const float y = g.groundHeightAt(p.x, p.z, .4f, t.eye.y - .9f, .5f);
        if (t.eye.y - y > 3.4f || t.eye.y - y < .8f) continue;
        float hit; Vec3 n; const Vec3 chest(p.x, y + 1.2f, p.z), to = chest - t.eye;
        if (g.rayWorld(t.eye, normalize(to), length(to) + .5f, hit, n) || g.rayWorld(chest, d, 1.2f, hit, n)) continue;
        Enemy e = actor(g, p.x, y, p.z, yaw + (s[1] < 0 ? -9.f : 12.f));
        const int k = (int)t.cast.size();
        static const int guns[4] = {W_M4, W_AK, W_SPAS, W_M24};
        e.operatorId = (t.skin + k) % SKIN_COUNT; e.operatorWeapon = guns[(t.gun + k) % 4]; e.animAim = .55f; e.type = 0;
        e.walkPhase = k * 1.7f; e.seed = 1.3f + k * 2.1f; e.netId = 900 + k;
        t.cast.push_back(e);
    }
}
static void read(Game& g, const char* path) {
    std::ifstream in(path); std::string line; Shot stage;
    while (std::getline(in, line)) {
        std::istringstream s(line); std::string word; s >> word;
        float x = 0, y = 0, z = 0, yaw = 0;
        if (word == "scan") { int n = 12; std::string prefix; s >> n >> prefix; scan(g, n, prefix); }
        else if (word == "settle") s >> studio.settle;
        else if (word == "clear") stage = Shot();
        else if (word == "lead") s >> stage.lead >> stage.skin >> stage.gun;          // operators seen from behind, walking into the picture
        else if (word == "ambient") s >> stage.ambient;
        else if (word == "shot") {
            Shot t = stage; s >> t.file >> t.eye.x >> t.eye.y >> t.eye.z >> t.at.x >> t.at.y >> t.at.z >> t.fov;
            if (t.lead) place(g, t);
            studio.shots.push_back(t);
        } else if (word == "road") {                                   // file, metres along the track, side offset, height, look-ahead, fov
            Shot t = stage; float at = 0, side = 0, up = 3, ahead = 40;
            s >> t.file >> at >> side >> up >> ahead >> t.fov;
            const auto a = deathRaceTrackAt(at), b = deathRaceTrackAt(at + ahead);
            t.eye = a.pos + Vec3(-a.tangent.z, 0, a.tangent.x) * side + Vec3(0, up, 0); t.at = b.pos + Vec3(0, 1.5f, 0);
            studio.shots.push_back(t);
        } else if (word == "op" || word == "ww") {
            int who = 0, weapon = 0; float aim = .7f; s >> who >> weapon >> x >> y >> z >> yaw >> aim;
            Enemy e = actor(g, x, y, z, yaw);
            e.operatorId = word == "op" ? who : who & 1; e.operatorWeapon = weapon; e.animAim = aim; e.type = 0;
            if (word == "ww") e.worldWarFaction = who;
            if (aim > .5f) e.presentation.flags = WP_AIM;
            e.walkPhase = stage.cast.size() * 1.7f; e.seed = 1.3f + stage.cast.size() * 2.1f; e.netId = 900 + (int)stage.cast.size();
            stage.cast.push_back(e);
        } else if (word == "z") {
            int kind = 0; std::string form; s >> kind >> x >> y >> z >> yaw >> form;
            Enemy e = g.makeZombie(kind, Vec3(x, y, z)); const Enemy base = actor(g, x, y, z, yaw);
            e.pos = base.pos; e.yaw = base.yaw; e.passive = true; e.targetId = -2; e.lastSeen = base.lastSeen; e.netId = 900 + (int)stage.cast.size();
            e.faceId = int(stage.cast.size() * 5 % 19); e.seed = 1.3f + stage.cast.size() * 2.1f; e.walkPhase = stage.cast.size() * 1.1f;
            e.screamForm = form == "scream"; e.teleportForm = form == "teleport"; e.mindForm = form == "mind"; e.shifterForm = form == "shifter";
            e.knightmareForm = form == "knightmare"; e.stalkerForm = form == "stalker"; e.flightForm = form == "harpy"; e.swapperForm = form == "swapper"; e.listenerForm = form == "listener";
            stage.cast.push_back(e);
        } else if (word == "pose") {                                   // WeaponPoseFlag bits and walking for the actor listed last
            int bits = 0; float speed = 0, phase = 0, hurl = 0; s >> bits >> speed >> phase >> hurl;
            if (!stage.cast.empty()) { auto& e = stage.cast.back(); e.presentation.flags = bits; e.animSpd = speed; e.walkPhase = phase; e.animThrowT = hurl; }
        } else if (word == "knife") {
            ThrowKnife k; s >> k.pos.x >> k.pos.y >> k.pos.z >> k.vel.x >> k.vel.y >> k.vel.z >> k.spin; k.mirror = true; stage.knives.push_back(k);
        } else if (word == "fire") { int i = 0; s >> i; stage.fire.push_back(i); }
        else if (word == "blast") { s >> x >> y >> z; stage.blasts.push_back({x, y, z}); }
    }
}

// Called once per frame after rendering, before the ordinary --shot capture.
static void frame(Game& g) {
    if (!studio.ready) {
        studio.ready = true;
        const char* path = getenv("MW4_STUDIO");
        if (path && *path && g.demo) { studio.on = true; read(g, path); g.enemies.clear(); }
    }
    if (!studio.on) return;
    g.shotFrame = g.frameNo + 1000;
    if (studio.wait > 0 && --studio.wait == 0) g.saveScreenshot(studio.shots[studio.next++].file.c_str());
    if (studio.wait == 0) {
        if (studio.next >= studio.shots.size()) { g.running = false; return; }
        studio.wait = studio.next ? studio.settle : 110;       // the match fades in first
        g.enemies = studio.shots[studio.next].cast;
    }
    const Shot& s = studio.shots[studio.next];
    const Vec3 d = normalize(s.at - s.eye);
    g.freecam = true; g.freecamPos = s.eye; g.freecamYaw = std::atan2(-d.x, -d.z); g.freecamPitch = std::asin(clampf(d.y, -1, 1));
    g.player.yaw = g.freecamYaw; g.player.pitch = g.freecamPitch; g.player.health = 100;
    g_set.fov = s.fov; g.vm.fovBase = s.fov;
    if (s.ambient > 0) g.ambient = Vec3(.55f, .62f, .85f) * s.ambient;       // very dark arenas: moonlight, so the picture shows the place
    for (size_t i = 0; i < s.cast.size() && i < g.enemies.size(); i++) { g.enemies[i].pos = s.cast[i].pos; g.enemies[i].yaw = s.cast[i].yaw; g.enemies[i].health = 100; g.enemies[i].animThrowT = s.cast[i].animThrowT; g.enemies[i].animSpd = s.cast[i].animSpd; g.enemies[i].walkPhase = s.cast[i].walkPhase; }
    g.knifeList = s.knives;
    if (studio.wait <= 2) for (int i : s.fire) if (i >= 0 && i < (int)g.enemies.size()) g.enemies[i].muzzleFlash = 1;
    if (studio.wait == 6) for (const Vec3& b : s.blasts) g.rpgBlastFx(b, 4.5f, {0, -1, 0}, false);
}
};
void photoStudio(Game& g) { PhotoStudio::frame(g); }
