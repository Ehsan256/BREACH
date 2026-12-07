// Headless posed hit volume suite.   Breach.exe --alltests --suites hitpose --mute
// Ground truth is the rendered body (enemyHeadMatrix / enemyEmitParts), not the hit code's own joints.
#include "game.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

int runHitPoseTests(Game& g) {
    int passed = 0, failed = 0;
    auto check = [&](const std::string& name, bool ok, const char* detail = "") {
        (ok ? passed : failed)++;
        logLine("[hitpose] %s %s (%s)", ok ? "PASS" : "FAIL", name.c_str(), detail);
    };
    char buf[200] = {0};
    const Vec3 feet(3, 0, -4);
    const float yaw = .7f;
    const int PEER = 7;

    struct Stance { const char* name; Loco state; int flags; float speed; bool low; };
    const Stance stances[] = {
        {"standing", Loco::Idle, 0, 0, false},
        {"aiming", Loco::Idle, WP_AIM, 0, false},
        {"running", Loco::Run, 0, 5, false},
        {"crouch", Loco::Crouch, WP_CROUCH, 0, true},
        {"crouch aim", Loco::Crouch, WP_CROUCH | WP_AIM, 0, true},
        {"slide", Loco::Slide, 0, 7, true},
        {"swim", Loco::Swim, 0, 2, false},
    };

    {   // the local pose cache must not serve its empty initial value: time 0, weapon 0, idle
        auto fresh = std::make_unique<Game>();
        std::snprintf(buf, sizeof buf, "top %.2f", fresh->actorTop(fresh->pvpLocalId()));
        check("a fresh game poses the local player standing", fresh->actorTop(fresh->pvpLocalId()) > 1.7f, buf);
    }

    for (const Stance& st : stances) {
        LocoState loco;
        loco.state = st.state; loco.stateT = .3f; loco.actionDur = .9f;
        loco.vel = Vec3(-std::sin(yaw), 0, -std::cos(yaw)) * st.speed;
        Enemy e;
        e.pos = feet; e.yaw = yaw; e.alive = true; e.passive = true;
        e.operatorId = 0; e.operatorWeapon = W_M4; e.presentation.flags = st.flags;
        e.body.driven = true; e.body.loco = loco;
        for (int i = 0; i < 90; i++) enemyAnimUpdate(e, 1.f / 60, i / 60.f);

        // the drawn head, and the torso: the one part whose (0, .51, 0) is the neck the head hangs from
        const Mat4 headM = enemyHeadMatrix(e, 1.5f);
        const Vec3 headAt = headM.transformPoint({0, .2f, -.015f}), crown = headM.transformPoint({0, .39f, 0}),
                   neck = headM.transformPoint({0, 0, 0});
        Mat4 torso; bool haveTorso = false;
        enemyEmitParts(e, 1.5f, false, [&](const Mat4& m, int) {
            if (!haveTorso && length(m.transformPoint({0, .51f, 0}) - neck) < .002f && length(m.transformPoint({0, 0, 0}) - neck) > .3f) { torso = m; haveTorso = true; }
        });
        const std::string n = st.name;
        check(n + ": the drawn torso is found", haveTorso);
        if (!haveTorso) continue;
        const Vec3 chestAt = torso.transformPoint({0, .33f, 0}), bellyAt = torso.transformPoint({0, .10f, 0});

        g.enemies.assign(1, e);
        g.net.players().clear(); g.remoteAnimations.clear();
        NetPlayer np;
        np.id = PEER; np.x = np.rx = feet.x; np.y = np.ry = feet.y; np.z = np.rz = feet.z; np.yaw = np.rYaw = yaw;
        np.weapon = W_M4; np.alive = true; np.hasLoco = true; np.loco = loco; np.presentation.flags = st.flags;
        g.net.players().push_back(np);
        g.player.pos = feet; g.player.yaw = yaw; g.player.pitch = 0; g.player.loco = loco; g.player.vel = loco.vel;
        g.player.crouched = (st.flags & WP_CROUCH) != 0; g.player.slideT = st.state == Loco::Slide ? .5f : 0;
        g.player.sprinting = false; g.aiming = (st.flags & WP_AIM) != 0; g.curWeapon = W_M4;
        g.player.eye = st.low ? 1.1f : 1.7f;

        // 0 bot, 1 remote human from the snapshot (host / not drawn), 2 remote human from the drawn body, 3 local player
        const char* who[] = {"bot", "peer snapshot", "peer drawn", "local"};
        for (int path = 0; path < 4; path++) {
            g.remoteAnimations.clear();
            if (path == 2) { g.remoteAnimations[PEER] = e; g.remoteAnimations[PEER].poseStamp = g.gameTime; }
            const auto shoot = [&](const Vec3& ro, const Vec3& rd, bool& head) {
                float t = 0;
                if (path == 0) { int i = -1; float mult = 1; const bool hit = g.rayEnemy(ro, rd, 40, t, i, mult); head = mult > 2.f; return hit; }
                if (path == 3) { const PlayerHit h = g.rayPlayer(ro, rd, 40); head = h.mult > 1.5f; return h.hit; }
                return g.rayPeer(g.net.players()[0], feet, yaw, ro, rd, 40, t, head);
            };
            const auto from = [&](float turn) { return Vec3(-std::sin(yaw + turn), 0, -std::cos(yaw + turn)) * 8.f; };
            int heads = 0, chests = 0, bellies = 0, headshots = 0;
            const float turns[] = {0, .6f, -.6f, PI * .5f, -PI * .5f, PI};
            for (float turn : turns) {
                bool head = false;
                Vec3 ro = headAt + from(turn) + Vec3(0, .4f, 0);
                if (shoot(ro, normalize(headAt - ro), head)) { heads++; if (head) headshots++; }
                ro = chestAt + from(turn) + Vec3(0, .4f, 0);
                chests += shoot(ro, normalize(chestAt - ro), head);
                ro = bellyAt + from(turn) + Vec3(0, .4f, 0);
                bellies += shoot(ro, normalize(bellyAt - ro), head);
            }
            std::snprintf(buf, sizeof buf, "head %d/6 (headshot %d) chest %d/6 belly %d/6, drawn head y %.2f", heads, headshots, chests, bellies, headAt.y);
            check(n + " " + who[path] + ": shots at the drawn head and torso hit", heads == 6 && chests == 6 && bellies == 6, buf);
            // swimming tips the head below the shoulders from some sides, so only upright stances demand every headshot
            check(n + " " + who[path] + ": the drawn head counts as a headshot", headshots >= (st.state == Loco::Swim ? 3 : 6), buf);

            // level shots over the drawn crown, sweeping the whole footprint
            int over = 0, shots = 0;
            for (float turn : {0.f, PI * .5f}) {
                const Vec3 back = from(turn), side = normalize(Vec3(-back.z, 0, back.x));
                for (float x = -.9f; x <= .9f; x += .05f, shots++) {
                    bool head = false;
                    over += shoot(Vec3(feet.x, crown.y + .09f, feet.z) + side * x + back, normalize(back) * -1.f, head);
                }
            }
            std::snprintf(buf, sizeof buf, "%d of %d hit at y %.2f", over, shots, crown.y + .09f);
            check(n + " " + who[path] + ": shots just above the body miss", over == 0, buf);
        }
        if (st.low) {
            std::snprintf(buf, sizeof buf, "crown %.2f, top %.2f, aim %.2f", crown.y, g.actorTop(PEER), g.actorPoint(PEER, feet, Game::AP_CHEST).y);
            check(n + ": the body, its top and the bot aim point are below standing height",
                  crown.y < 1.55f && g.actorTop(PEER) < 1.6f && g.actorPoint(PEER, feet, Game::AP_CHEST).y < 1.15f &&
                  g.actorPoint(PEER, feet, Game::AP_HEAD).y < 1.45f, buf);
        }
    }

    // a stale drawn body is not trusted: the snapshot wins
    {
        Enemy old;
        old.operatorId = 0; old.operatorWeapon = W_M4; old.alive = true; old.pos = feet;
        for (int i = 0; i < 30; i++) enemyAnimUpdate(old, 1.f / 60, i / 60.f);
        g.net.players()[0].loco = LocoState(); g.net.players()[0].loco.state = Loco::Crouch;
        g.net.players()[0].presentation.flags = WP_CROUCH;
        g.remoteAnimations[PEER] = old; g.remoteAnimations[PEER].poseStamp = g.gameTime - 1.f;
        std::snprintf(buf, sizeof buf, "top %.2f", g.actorTop(PEER));
        check("a stale drawn body falls back to the snapshot", g.actorTop(PEER) < 1.6f, buf);
    }
    g.enemies.clear(); g.net.players().clear(); g.remoteAnimations.clear();
    g.player.crouched = false; g.player.slideT = 0; g.aiming = false; g.player.loco = LocoState(); g.player.vel = Vec3(); g.player.eye = 1.7f;
    logLine("[hitpose] %d passed, %d failed", passed, failed);
    return failed;
}
