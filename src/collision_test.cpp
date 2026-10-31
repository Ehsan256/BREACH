// Self tests for collision.cpp / movement. Run with:  MW4.exe --coltest   (results go to mw4.log)
#include "game.h"
#include "level_kit.h"

#include <cmath>
#include <cstring>
#include <cstdint>
#include <algorithm>

namespace {
int g_pass = 0, g_fail = 0;

void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[coltest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

struct Rng {
    uint32_t s = 12345u;
    float next() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xffffff) / 16777216.0f; }
    float range(float a, float b) { return a + (b - a) * next(); }
};

Vec3 randDir(Rng& r) {
    for (;;) {
        Vec3 v(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1));
        float l = length(v);
        if (l > 0.05f && l <= 1.0f) return v / l;
    }
}

double nowMs() {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return 1000.0 * (double)c.QuadPart / (double)f.QuadPart;
}
}

void Game::runCollisionTests() {
    logLine("[coltest] ---- collision self tests ----");
    g_pass = g_fail = 0;

    // save state
    std::vector<AABB> savedColliders = colliders;
    std::vector<Ramp> savedRamps = ramps;
    PlayerState savedPlayer = player;
    std::vector<Enemy> savedEnemies = enemies;
    GameState savedState = state;
    int savedMap = mapIndex;
    bool savedKeys[256];
    std::memcpy(savedKeys, keys, sizeof(keys));
    char buf[256];

    // ---------------------------------------------------------------- 1. brute-force vs grid
    for (int m = 0; m < MAP_COUNT; m++) {
        mapIndex = m;
        buildLevel();
        Rng rng;
        rng.s = 777u + m;
        int mismatches = 0, normalDiff = 0, hits = 0;
        const int N = 10000;
        std::vector<Vec3> ros(N), rds(N);
        std::vector<float> mts(N);
        for (int i = 0; i < N; i++) {
            ros[i] = Vec3(rng.range(-42, 42), rng.range(0.05f, 9.0f), rng.range(-42, 42));
            rds[i] = randDir(rng);
            mts[i] = rng.range(2.0f, 300.0f);
        }
        double tb0 = nowMs();
        std::vector<char> hb(N); std::vector<float> tb(N); std::vector<Vec3> nb(N);
        for (int i = 0; i < N; i++) { float t = 0; Vec3 n; hb[i] = rayWorldBrute(ros[i], rds[i], mts[i], t, n); tb[i] = t; nb[i] = n; }
        double tb1 = nowMs();
        std::vector<char> hg(N); std::vector<float> tg(N); std::vector<Vec3> ng(N);
        for (int i = 0; i < N; i++) { float t = 0; Vec3 n; hg[i] = rayWorldGrid(ros[i], rds[i], mts[i], t, n, false, CF_NO_BULLET); tg[i] = t; ng[i] = n; }
        double tg1 = nowMs();
        for (int i = 0; i < N; i++) {
            if (hb[i] != hg[i]) { mismatches++; continue; }
            if (hb[i]) {
                hits++;
                if (std::fabs(tb[i] - tg[i]) > 1e-3f) mismatches++;
                else if (length(nb[i] - ng[i]) > 0.01f) normalDiff++;
            }
        }
        snprintf(buf, sizeof buf, "map %d: %d colliders, %d/%d rays hit, %d mismatches, %d tie-normals, brute %.1f ms, grid %.1f ms",
                 m, (int)colliders.size(), hits, N, mismatches, normalDiff, tb1 - tb0, tg1 - tb1);
        char nm[64]; snprintf(nm, sizeof nm, "ray brute==grid map %d", m);
        report(nm, mismatches == 0, buf);

        // line of sight equivalence (old formulation through the brute-force ray)
        int losMis = 0;
        for (int i = 0; i < N; i++) {
            Vec3 a = ros[i];
            Vec3 b(a.x + rng.range(-30, 30), rng.range(0.3f, 4.0f), a.z + rng.range(-30, 30));
            Vec3 d = b - a;
            float dist = length(d);
            bool old = true;
            if (dist >= 0.001f) {
                d = d / dist;
                float t; Vec3 n;
                if (rayWorldBrute(a, d, dist, t, n)) old = t >= dist - 0.15f;
            }
            float t;Vec3 normal;
            bool gridSight=dist<.001f||dist<=.15f||!rayWorldGrid(a,d,dist-.15f,t,normal,true,CF_NO_VISION);
            if (old != gridSight) losMis++;
        }
        snprintf(buf, sizeof buf, "%d mismatches of %d", losMis, N);
        snprintf(nm, sizeof nm, "lineOfSight brute==grid map %d", m);
        report(nm, losMis == 0, buf);
    }

    // ---------------------------------------------------------------- 2. rays with ramps in the scene
    {
        mapIndex = MAP_STREET;
        buildLevel();
        Rng rng; rng.s = 4242u;
        ramps.clear();
        for (int i = 0; i < 8; i++) {
            Ramp r;
            r.pos = Vec3(rng.range(-25, 25), rng.range(0, 2), rng.range(-25, 25));
            r.size = Vec3(rng.range(2, 6), 0, rng.range(2, 8));
            r.dir = (int)(rng.next() * 4) & 3;
            r.rise = rng.range(0.5f, 2.5f);
            ramps.push_back(r);
        }
        buildCollisionGrid();
        int mis = 0, hitsOnRamp = 0;
        for (int i = 0; i < 10000; i++) {
            Vec3 ro(rng.range(-40, 40), rng.range(0.1f, 6.0f), rng.range(-40, 40));
            Vec3 rd = randDir(rng);
            float mt = rng.range(2.0f, 200.0f);
            float t1 = 0, t2 = 0; Vec3 n1, n2;
            bool a = rayWorldBrute(ro, rd, mt, t1, n1);
            bool b = rayWorldGrid(ro, rd, mt, t2, n2, false, CF_NO_BULLET);
            if (a != b || (a && std::fabs(t1 - t2) > 1e-3f)) mis++;
            if (a && n1.y > 0.0f && n1.y < 0.999f) hitsOnRamp++;
        }
        snprintf(buf, sizeof buf, "%d mismatches, %d sloped-surface hits", mis, hitsOnRamp);
        report("ray brute==grid with ramps", mis == 0 && hitsOnRamp > 20, buf);
        ramps.clear();
    }

    // ---------------------------------------------------------------- 3. movement scenes
    const float DT = 1.0f / 60.0f;
    auto resetP = [&](Vec3 p) {
        player = PlayerState();
        player.pos = p;
        std::memset(keys, 0, sizeof(keys));
        state = ST_PLAY;
        mouseDX = mouseDY = 0;
    };
    auto scene = [&](std::vector<AABB> boxes, std::vector<Ramp> rs) {
        colliders = boxes; ramps = rs;
        buildCollisionGrid();
    };

    // Shoot-through glass/chainlink must not become an invisible bullet wall in
    // the grid path while still stopping the player's physical hull.
    {
        AABB pane{{-2,0,-.05f},{2,3,.05f}};pane.flags=CF_NO_BULLET|CF_NO_VISION;
        scene({pane},{});
        float t=0;Vec3 normal;
        bool shotPasses=!rayWorld({0,1.4f,2},{0,0,-1},4,t,normal);
        bool brutePasses=!rayWorldBrute({0,1.4f,2},{0,0,-1},4,t,normal);
        bool visible=lineOfSight({0,1.4f,2},{0,1.4f,-2});
        Vec3 walker(0,0,2);moveCircle(walker,.36f,{0,0,-4},1.8f,.5f);
        report("shoot-through flags agree for actual shots, grid and sight while walkers stay blocked",
            shotPasses&&brutePasses&&visible&&walker.z>.40f,"chainlink/glass no longer catches a bullet in its empty collision slab");
        pane.flags=0;scene({pane},{});
        bool solidHit=rayWorld({0,1.4f,2},{0,0,-1},4,t,normal)&&std::fabs(t-1.95f)<.002f;
        report("solid collider control still stops a world shot",solidHit,"CF_NO_BULLET is selective, not a global cover bypass");
    }

    // A: step up a 0.4 m box
    {
        scene({ AABB{ Vec3(-3, 0, -1), Vec3(3, 0.4f, 1) } }, {});
        resetP(Vec3(0, 0, 4));
        float maxY = 0;
        keys['W'] = true;
        for (int i = 0; i < 60 * 3; i++) { updatePlayer(DT); maxY = std::max(maxY, player.pos.y); }
        snprintf(buf, sizeof buf, "maxY %.3f endZ %.2f endY %.3f ground=%d", maxY, player.pos.z, player.pos.y, (int)player.onGround);
        report("step up 0.4 m box", maxY > 0.39f && maxY < 0.42f && player.pos.z < -1.3f && player.onGround, buf);
    }
    // B: blocked by a 0.8 m box
    {
        scene({ AABB{ Vec3(-3, 0, -1), Vec3(3, 0.8f, 1) } }, {});
        resetP(Vec3(0, 0, 4));
        keys['W'] = true;
        float maxY = 0;
        for (int i = 0; i < 60 * 3; i++) { updatePlayer(DT); maxY = std::max(maxY, player.pos.y); }
        snprintf(buf, sizeof buf, "endZ %.3f maxY %.3f", player.pos.z, maxY);
        report("blocked by 0.8 m box", player.pos.z >= 1.3f && maxY < 0.01f, buf);
    }
    // C: ramp + platform
    {
        Ramp r; r.pos = Vec3(0, 0, 0); r.size = Vec3(3, 0, 6); r.dir = 3; r.rise = 1.5f;   // low edge z=+3, high edge z=-3
        scene({ AABB{ Vec3(-1.5f, 0, -9), Vec3(1.5f, 1.5f, -3) } }, { r });
        resetP(Vec3(0, 0, 6));
        keys['W'] = true;
        float yAtMid = -1; bool monotone = true; float lastY = 0;
        for (int i = 0; i < 60 * 4; i++) {
            updatePlayer(DT);
            if (player.pos.z < -6.0f) keys['W'] = false;
            if (yAtMid < 0 && player.pos.z <= 0.0f) yAtMid = player.pos.y;
            if (player.pos.y < lastY - 0.001f) monotone = false;
            lastY = player.pos.y;
        }
        snprintf(buf, sizeof buf, "yAtMid %.3f (expect ~0.75..1.15 incl. hull) endY %.3f endZ %.2f", yAtMid, player.pos.y, player.pos.z);
        report("ramp walking onto platform", yAtMid > 0.6f && yAtMid < 1.2f && std::fabs(player.pos.y - 1.5f) < 0.02f && monotone && player.onGround, buf);

        // ramp is blocked from the side when walking into the tall flank
        resetP(Vec3(-3.5f, 0, 0));
        keys['D'] = true; player.yaw = 0;
        for (int i = 0; i < 60 * 2; i++) updatePlayer(DT);
        snprintf(buf, sizeof buf, "x %.2f y %.2f", player.pos.x, player.pos.y);
        // the flank is the footprint edge; at z=0 the surface is already 0.75 high -> blocked
        report("ramp side wall blocks at height", player.pos.x < -1.5f && player.pos.y < 0.05f, buf);
    }
    // D: jump onto a 1 m crate
    {
        scene({ AABB{ Vec3(-1, 0, -1), Vec3(1, 1.0f, 1) } }, {});
        resetP(Vec3(0, 0, 4));
        bool jumped = false; int jumpFrames = 0;
        keys['W'] = true;
        for (int i = 0; i < 60 * 5; i++) {
            if (!jumped && player.pos.z < 2.2f) { jumped = true; }
            keys[VK_SPACE] = jumped && jumpFrames++ < 4;
            updatePlayer(DT);
            if (player.onGround && player.pos.y > 0.9f) keys['W'] = false;
        }
        snprintf(buf, sizeof buf, "endY %.3f endZ %.2f ground=%d", player.pos.y, player.pos.z, (int)player.onGround);
        report("jump onto 1 m crate and stand", std::fabs(player.pos.y - 1.0f) < 0.02f && player.onGround && std::fabs(player.pos.z) < 1.4f, buf);
    }
    // E: stairs (5 x 0.25 m)
    {
        std::vector<AABB> st;
        for (int k = 1; k <= 5; k++) st.push_back(AABB{ Vec3(-2, 0, -(float)k), Vec3(2, 0.25f * k, -(float)(k - 1)) });
        scene(st, {});
        resetP(Vec3(0, 0, 2));
        keys['W'] = true;
        for (int i = 0; i < 60 * 6; i++) { updatePlayer(DT); if (player.pos.z < -4.3f) keys['W'] = false; }
        snprintf(buf, sizeof buf, "endY %.3f endZ %.2f", player.pos.y, player.pos.z);
        report("climb 5 stairs of 0.25 m", std::fabs(player.pos.y - 1.25f) < 0.02f && player.onGround, buf);
    }
    // F: walk off a ledge and fall
    {
        scene({ AABB{ Vec3(-1, 0, -1), Vec3(1, 1.0f, 1) } }, {});
        resetP(Vec3(0, 1.0f, 0));
        keys['W'] = true;
        bool wasAir = false;
        for (int i = 0; i < 60 * 2; i++) { updatePlayer(DT); if (!player.onGround) wasAir = true; }
        snprintf(buf, sizeof buf, "endY %.3f endZ %.2f wasAir=%d", player.pos.y, player.pos.z, (int)wasAir);
        report("fall off ledge to ground", wasAir && player.pos.y < 0.001f && player.onGround, buf);
    }
    // G: low beam (underside 1.4 m): standing blocked, crouching passes, cannot stand up underneath
    {
        scene({ AABB{ Vec3(-3, 1.4f, -1), Vec3(3, 2.0f, 1) } }, {});
        resetP(Vec3(0, 0, 4));
        keys['W'] = true;
        for (int i = 0; i < 60 * 2; i++) updatePlayer(DT);
        float zStand = player.pos.z;
        resetP(Vec3(0, 0, 1.8f));
        keys['W'] = true; keys[VK_CONTROL] = true;
        for (int i = 0; i < 60 * 1; i++) updatePlayer(DT);
        keys[VK_CONTROL] = false;   // release crouch while (about) under the beam
        bool underBeam = std::fabs(player.pos.z) < 0.9f;
        for (int i = 0; i < 6; i++) updatePlayer(DT);
        bool stillCrouched = player.crouched;
        keys['W'] = false;
        snprintf(buf, sizeof buf, "standing z %.2f, crouched z %.2f under=%d stayedCrouched=%d", zStand, player.pos.z, (int)underBeam, (int)stillCrouched);
        report("low beam: stand blocked / crouch passes / no stand-up under", zStand >= 1.3f && underBeam && stillCrouched, buf);
        keys['W'] = true; keys[VK_CONTROL] = true;
        for (int i = 0; i < 60 * 1; i++) updatePlayer(DT);
        keys[VK_CONTROL] = false;
        for (int i = 0; i < 20; i++) updatePlayer(DT);
        snprintf(buf, sizeof buf, "z %.2f crouched=%d", player.pos.z, (int)player.crouched);
        report("stands up again after clearing beam", player.pos.z < -1.5f && !player.crouched, buf);
    }
    // H: head bump while jumping under a ceiling
    {
        scene({ AABB{ Vec3(-3, 2.2f, -3), Vec3(3, 2.8f, 3) } }, {});
        resetP(Vec3(0, 0, 0));
        float maxHead = 0;
        for (int i = 0; i < 60; i++) { keys[VK_SPACE] = i < 5; updatePlayer(DT); maxHead = std::max(maxHead, player.pos.y + 1.8f); }
        snprintf(buf, sizeof buf, "max head %.3f (ceiling 2.2)", maxHead);
        report("no clipping into overhead box", maxHead <= 2.2f + 0.001f, buf);
    }
    // I: friction / acceleration sanity
    {
        scene({}, {});
        resetP(Vec3(0, 0, 0));
        keys['W'] = true;
        for (int i = 0; i < 60; i++) updatePlayer(DT);
        float v = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        keys['W'] = false;
        for (int i = 0; i < 60; i++) updatePlayer(DT);
        float v2 = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        snprintf(buf, sizeof buf, "run speed %.2f (max 5.3), after 1s release %.3f", v, v2);
        report("ground acceleration + friction", std::fabs(v - 5.3f) < 0.05f && v2 < 0.01f, buf);
    }
    // J: enemy standing on crate / falling
    {
        scene({ AABB{ Vec3(-1, 0, -1), Vec3(1, 0.5f, 1) } }, {});
        Vec3 p(0, 0, 0);
        for (int i = 0; i < 60; i++) settleOnGround(p, 0.34f, DT);
        bool up = std::fabs(p.y - 0.5f) < 0.001f;
        p = Vec3(5, 1.0f, 5);
        for (int i = 0; i < 60; i++) settleOnGround(p, 0.34f, DT);
        snprintf(buf, sizeof buf, "on crate y=%.3f, dropped y=%.3f", 0.5f, p.y);
        report("enemy settles on crate / falls to ground", up && p.y < 0.001f, buf);
    }
    // K: enemy hitboxes
    {
        scene({}, {});
        enemies.clear();
        Enemy e; e.pos = Vec3(0, 0, 0); e.yaw = 0; e.alive = true;
        enemies.push_back(e);
        float t, mult; int idx;
        bool h1 = rayEnemy(Vec3(0, 1.72f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool headOk = h1 && std::fabs(mult - 2.6f) < 0.001f;
        bool h2 = rayEnemy(Vec3(0, 1.30f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool chestOk = h2 && std::fabs(mult - 1.0f) < 0.001f;
        bool h3 = rayEnemy(Vec3(0, 0.95f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool abdOk = h3 && std::fabs(mult - 1.0f) < 0.001f;
        bool h4 = rayEnemy(Vec3(0.14f, 0.30f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool shinOk = h4 && std::fabs(mult - 0.7f) < 0.001f;
        bool h5 = rayEnemy(Vec3(0.14f, 0.65f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool thighOk = h5 && std::fabs(mult - 0.7f) < 0.001f;
        bool miss = !rayEnemy(Vec3(1.0f, 1.3f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool miss2 = !rayEnemy(Vec3(0, 2.3f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool faceHit = rayEnemy(Vec3(0, 1.62f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 2.6f) < 0.001f;
        bool aboveHelmet = !rayEnemy(Vec3(0, 1.88f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool besideHelmet = !rayEnemy(Vec3(0.22f, 1.70f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        report("headshots follow the smaller visible head", faceHit && aboveHelmet && besideHelmet,
               "face hits; shots above and beside the helmet miss");
        // rotated enemy: right arm ends up at world z=-0.34 when yaw = 90 deg
        enemies[0].yaw = PI * 0.5f;
        bool h6 = rayEnemy(Vec3(5, 1.15f, -0.34f), Vec3(-1, 0, 0), 50, t, idx, mult);
        bool armOk = h6 && std::fabs(mult - 0.7f) < 0.001f;
        enemies[0].alive = false;
        bool dead = !rayEnemy(Vec3(0, 1.3f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        enemies[0].alive = true;
        // hitbox follows enemy standing on higher ground
        enemies[0].yaw = 0; enemies[0].pos = Vec3(0, 1.0f, 0);
        bool hHigh = rayEnemy(Vec3(0, 2.72f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 2.6f) < 0.001f;
        snprintf(buf, sizeof buf, "head %d chest %d abdomen %d shin %d thigh %d miss %d/%d arm(rot) %d dead %d elevated %d",
                 headOk, chestOk, abdOk, shinOk, thighOk, miss, miss2, armOk, dead, hHigh);
        report("enemy hitboxes + multipliers", headOk && chestOk && abdOk && shinOk && thighOk && miss && miss2 && armOk && dead && hHigh, buf);
    }

    // L: hit volumes of a scaled enemy (boss / heavy / tank) scale with the model
    {
        scene({}, {});
        enemies.clear();
        Enemy e; e.pos = Vec3(0, 0, 0); e.yaw = 0; e.alive = true; e.scale = 1.55f;
        enemies.push_back(e);
        float t, mult; int idx;
        enemies[0].scale = 1.0f;
        bool normalHead = rayEnemy(Vec3(0, 1.72f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 2.6f) < 0.001f;
        float normalDepth = normalHead ? 5.0f - t : 0.0f;
        enemies[0].scale = 1.55f;
        bool head = normalHead && rayEnemy(Vec3(0, 1.72f * 1.55f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 2.6f) < 0.001f && std::fabs((5.0f - t) - normalDepth * 1.55f) < 0.001f;
        bool aboveHelmet = !rayEnemy(Vec3(0, 1.88f * 1.55f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool besideHelmet = !rayEnemy(Vec3(0.22f * 1.55f, 1.70f * 1.55f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        report("scaled heads keep the revised silhouette", head && aboveHelmet && besideHelmet,
               "head depth scales; shots above and beside the helmet miss");
        bool chest = rayEnemy(Vec3(0, 1.30f * 1.55f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 1.0f) < 0.001f;
        bool belowHead = rayEnemy(Vec3(0, 1.72f, 5), Vec3(0, 0, -1), 50, t, idx, mult) && std::fabs(mult - 1.0f) < 0.001f;   // 1.72 m is chest height on a 1.55x body
        bool above = !rayEnemy(Vec3(0, 3.4f, 5), Vec3(0, 0, -1), 50, t, idx, mult);
        bool wide = rayEnemy(Vec3(0.30f * 1.55f + 0.2f, 1.2f * 1.55f, 5), Vec3(0, 0, -1), 50, t, idx, mult) == false;       // outside the body
        snprintf(buf, sizeof buf, "head %d chest %d 1.72m=chest %d above %d outside %d", head, chest, belowHead, above, wide);
        report("scaled enemy hitboxes (boss / heavy)", head && chest && belowHead && above && wide, buf);
    }

    // ---------------------------------------------------------------- car colliders: body height, not one brick
    {
        std::vector<AABB> c; std::vector<Lamp> l; std::vector<Ramp> r;
        LevelKit kit(c, l, r);
        kit.car(Vec3(0, 0, 0), 0.0f, Vec3(0.55f, 0.55f, 0.55f), false, 1);   // pickup: cab at z=-0.55, bed at z=-1.55
        auto solid = [&](float x, float y, float z) {
            for (auto& b : c)
                if (x > b.mn.x + 1e-3f && x < b.mx.x - 1e-3f && y > b.mn.y + 1e-3f && y < b.mx.y - 1e-3f && z > b.mn.z + 1e-3f && z < b.mx.z - 1e-3f) return true;
            return false;
        };
        bool deck = solid(0, 0.6f, -1.55f);              // bed floor is solid
        bool bedAir = !solid(0, 1.40f, -1.55f);          // was solid to 1.64 before: invisible ceiling above the bed
        bool cab = solid(0, 1.40f, -0.55f);              // the cab is still solid to the roof
        bool hoodAir = !solid(0, 1.40f, 1.55f);
        bool deckTop = false;
        for (auto& b : c) if (std::fabs(b.mx.y - 1.12f) < 0.02f) deckTop = true;
        snprintf(buf, sizeof buf, "deck %d bedAir %d cab %d hoodAir %d deckTop %d", deck, bedAir, cab, hoodAir, deckTop);
        report("pickup: collider follows the deck, only the cab is solid to the roof", deck && bedAir && cab && hoodAir && deckTop, buf);
    }

    // restore
    colliders = savedColliders;
    ramps = savedRamps;
    player = savedPlayer;
    enemies = savedEnemies;
    state = savedState;
    mapIndex = savedMap;
    std::memcpy(keys, savedKeys, sizeof(keys));
    buildLevel();   // rebuilds colliders, grid for the selected map

    logLine("[coltest] ---- done: %d passed, %d failed ----", g_pass, g_fail);
}
