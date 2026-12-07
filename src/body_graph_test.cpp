// Headless third-person body + locomotion packet suite.   Breach.exe --bodytest --mute
#include "game.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

static float seconds_() { return GetTickCount() * .001f; }   // Net keeps its own clock; this only paces the pump

int runBodyTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok, const char* detail = "") {
        (ok ? passed : failed)++;
        logLine("[bodytest] %s %s (%s)", ok ? "PASS" : "FAIL", name, detail);
    };
    char buf[200] = {0};

    auto sample = [](Loco state) {
        LocoState s;
        s.state = state; s.stateT = .2f; s.vel = {1.5f, 0, -5}; s.speed01 = .6f; s.moveDir = .3f; s.tacCharge = .5f; s.gaitPhase = 2.5f;
        s.grounded = state != Loco::Air; s.actionDur = .5f; s.from = {1, 0, 2}; s.to = {1, 1.2f, 1};
        return s;
    };

    // ---- operator bot "B" lines ----
    {
        NetBot b;
        b.id = 99010; b.pvpId = 20; b.pvpTeam = 1; b.pvpWeapon = W_M4; b.pvpSkin = 2; b.pvpLife = 3; b.x = 4; b.z = -7;
        b.hasLoco = true; b.loco = sample(Loco::Mantle); b.pitch = .45f; b.pose.flags = WP_AIM | WP_RELOAD; b.pose.phase = 2; b.pose.phaseU = 400; b.pose.actionU = 250;
        NetBotRepl r;
        const std::string line = netEncodeB(b);
        const bool ok = r.onLine(line.c_str(), 1.f) && r.bots.size() == 1;
        const NetBot got = ok ? r.bots[0] : NetBot();
        check("bot line carries loco, pitch and presentation", ok && got.hasLoco && got.loco.state == Loco::Mantle && std::fabs(got.loco.to.y - 1.2f) < .02f &&
              std::fabs(got.pitch - .45f) < .002f && got.pose.flags == (WP_AIM | WP_RELOAD) && got.pose.phaseU == 400 && got.pvpLife == 3 && got.coopId == 0, line.c_str());
        NetBot coop = b; coop.pvpId = coop.pvpTeam = coop.pvpLife = 0; coop.coopId = 21; coop.id = 99011;
        check("co-op bot line carries the same block", r.onLine(netEncodeB(coop).c_str(), 1.f) && r.bots.size() == 2 && r.bots[1].hasLoco && r.bots[1].coopId == 21);
        const std::string cut = line.substr(0, line.size() - 6), junk = line + " 5";
        check("truncated or padded bot blocks are rejected", !r.onLine(cut.c_str(), 2.f) && !r.onLine(junk.c_str(), 2.f) && std::fabs(r.bots[0].seen - 1.f) < .001f);
        NetBot plain = b; plain.hasLoco = false;
        check("a bot line without a block still reads", r.onLine(netEncodeB(plain).c_str(), 3.f) && !r.bots[0].hasLoco);
    }

    // ---- "P" over the real sockets, both directions ----
    {
        Net host, client;
        const int port = 25931;
        const auto pump = [&](float seconds) {
            for (int i = 0; i < (int)(seconds / .01f); i++) { host.update(0); client.update(0); Sleep(10); }
        };
        bool hosted = host.host(port, true, 0, "BODYHOST");
        check("loopback host starts", hosted);
        if (hosted) {
            client.beginJoin(port, "127.0.0.1", "BODYCLIENT");
            for (int i = 0; i < 80 && client.status() != NET_READY; i++) pump(.05f);
            const bool joined = client.status() == NET_READY;
            check("loopback client joins on protocol 82", joined, client.statusText().c_str());
            if (joined) {
                const LocoState mine = sample(Loco::Slide), theirs = sample(Loco::TacSprint);
                for (int i = 0; i < 30; i++) {
                    host.setLocalLoco(theirs); client.setLocalLoco(mine);
                    host.pushLocal(0, 0, 0, 0, 0, 100, true, W_M4, 0, 0);
                    client.pushLocal(1, 0, 2, .5f, .1f, 100, true, W_M4, 0, 0);
                    pump(.02f);
                }
                const auto* atHost = host.findById(client.myId());
                const auto* atClient = client.findById(host.myId());
                check("host receives the client's locomotion block", atHost && atHost->hasLoco && atHost->loco.state == Loco::Slide && std::fabs(atHost->loco.from.z - 2) < .02f);
                check("client receives the host's locomotion block", atClient && atClient->hasLoco && atClient->loco.state == Loco::TacSprint && std::fabs(atClient->loco.vel.z + 5) < .02f);
                const int before = atClient ? atClient->motion.accepted : 0;
                const float start = seconds_();
                while (seconds_() - start < 1.f) { client.pushLocal(1, 0, 2, .5f, .1f, 100, true, W_M4, 0, 0); pump(.01f); }
                atClient = client.findById(host.myId());
                const int rate = atClient ? atClient->motion.accepted - before : 0;
                std::snprintf(buf, sizeof(buf), "%d snapshots in about 1 s", rate);
                check("movement snapshots arrive near 30 Hz", rate >= 23 && rate <= 34, buf);

                // ---- malformed / stale blocks never change a player
                const auto* p = host.findById(client.myId());
                if (p) {
                    const auto token = netArmoryEncode(p->armoryConfig);
                    const auto packet = [&](unsigned seq, const std::string& tail) {
                        char line[500];
                        std::snprintf(line, sizeof line, "P %d 0 1 0 2 0 0 100 1 %d 0 0 BODYCLIENT 0 %u %.3f %d %d 0 0 0 0 0 0 0 %s%s",
                                      client.myId(), p->armoryConfig.weapon, seq, p->moveTime + 1, host.pvpEpoch, p->pvpLife, token.c_str(), tail.c_str());
                        return std::string(line);
                    };
                    std::ostringstream air; air << ' '; locoWrite(air, sample(Loco::Air));
                    const sockaddr_in from = p->addr;
                    const unsigned seq = p->moveSeq + 100;
                    host.addPlayerLine(packet(seq, " 99 0 0"), 5.f, &from);
                    host.addPlayerLine(packet(seq, air.str() + " 7"), 5.f, &from);
                    p = host.findById(client.myId());
                    check("a malformed locomotion block drops the whole snapshot", p && p->moveSeq < seq && p->loco.state == Loco::Slide);
                    host.addPlayerLine(packet(seq, air.str()), 5.f, &from);
                    p = host.findById(client.myId());
                    check("a valid block is adopted", p && p->loco.state == Loco::Air && p->moveSeq == seq);
                    std::ostringstream old; old << ' '; locoWrite(old, sample(Loco::Idle));
                    host.addPlayerLine(packet(seq - 1, old.str()), 5.f, &from);
                    p = host.findById(client.myId());
                    check("a reordered snapshot cannot restore an old state", p && p->loco.state == Loco::Air);
                } else check("client is on the host roster", false);
            }
        }
        client.leave(); host.leave();
    }

    // ---- remote convergence: gait phase is pulled onto the sender's footfalls ----
    {
        LocoState owner = sample(Loco::Sprint), live;
        owner.vel = {0, 0, -6.3f}; owner.gaitPhase = 3.f;
        live = owner; live.gaitPhase = .5f;
        for (int i = 0; i < 90; i++) {
            owner.gaitPhase = std::fmod(owner.gaitPhase + 6.3f * 1.45f / 30, 2 * PI);
            for (int f = 0; f < 2; f++) locoAdvance(live, 1.f / 60);
            locoApplySnapshot(live, owner);
        }
        check("remote gait phase converges", std::fabs(std::remainder(live.gaitPhase - owner.gaitPhase, 2 * PI)) < .05f);
        int steps = 0; float phase = 0;
        for (int i = 0; i < 600; i++) { const float next = std::fmod(phase + 2 * PI * 5 / 600, 2 * PI); steps += bodyFootfalls(phase, next); phase = next; }
        check("two footfalls per gait cycle", steps >= 9 && steps <= 10);
    }

    // ---- poses ----
    struct Case { const char* name; Loco state; float speed, dir; int flags; };
    const Case cases[] = {
        {"idle", Loco::Idle, 0, 0, 0}, {"walk", Loco::Walk, 2.8f, 0, 0}, {"run", Loco::Run, 5.3f, 0, 0}, {"sprint", Loco::Sprint, 6.3f, 0, WP_SPRINT},
        {"tac sprint", Loco::TacSprint, 7.6f, 0, WP_SPRINT}, {"crouch", Loco::Crouch, 0, 0, WP_CROUCH}, {"crouch walk", Loco::CrouchWalk, 2.6f, 0, WP_CROUCH},
        {"slide", Loco::Slide, 7.f, 0, WP_CROUCH}, {"air", Loco::Air, 4.f, 0, 0}, {"land", Loco::Land, 1.f, 0, 0}, {"mantle", Loco::Mantle, 0, 0, 0},
        {"ladder", Loco::Ladder, 0, 0, 0}, {"swim", Loco::Swim, 2.f, 0, 0},
        {"strafe right", Loco::Run, 4.8f, PI / 2, 0}, {"strafe left", Loco::Run, 4.8f, -PI / 2, 0}, {"backpedal", Loco::Walk, 3.4f, PI, 0},
        {"forward right", Loco::Run, 5.f, PI / 4, 0}, {"back left", Loco::Walk, 3.4f, -3 * PI / 4, 0}, {"aim down sights", Loco::Walk, 0, 0, WP_AIM},
    };
    const int N = int(sizeof(cases) / sizeof(cases[0]));
    auto actor = []() {
        Enemy e;
        e.operatorId = 0; e.operatorWeapon = W_M4; e.passive = true; e.alive = true; e.seed = 1.3f;
        return e;
    };
    const float dt = 1.f / 60;
    auto drive = [&](Enemy& e, const Case& c, int frames, float& t) {
        for (int i = 0; i < frames; i++, t += dt) {
            e.body.driven = true;
            LocoState& s = e.body.loco;
            if (s.state != c.state) { s.prev = s.state; s.state = c.state; s.stateT = 0; }
            const Vec3 v(std::sin(c.dir) * c.speed, c.state == Loco::Air ? 2.f : 0.f, -std::cos(c.dir) * c.speed);
            s.vel = v; s.moveDir = c.dir; s.grounded = c.state != Loco::Air; s.actionDur = .4f; s.to = e.pos + Vec3(0, 1.1f * (1 - clampf(s.stateT / .4f, 0, 1)), -.6f);   // the body closes on the ledge
            locoAdvance(s, dt);
            e.presentation.flags = c.flags;
            if (c.state != Loco::Mantle) e.pos += Vec3(v.x, 0, v.z) * dt;
            enemyAnimUpdate(e, dt, t);
        }
    };
    // pose relative to the actor, one sample every 6 frames over a second
    auto signature = [&](const Case& c) {
        Enemy e = actor(); float t = 0;
        drive(e, c, 30, t);
        std::vector<Vec3> all, pose;
        for (int k = 0; k < 6; k++) {
            drive(e, c, 4, t);
            enemyPoseSignature(e, t, pose);
            for (const Vec3& v : pose) all.push_back(v - e.pos);
        }
        return all;
    };
    std::vector<std::vector<Vec3>> poses;
    bool finite = true;
    for (const Case& c : cases) {
        poses.push_back(signature(c));
        for (const Vec3& v : poses.back()) finite = finite && std::isfinite(v.x + v.y + v.z) && length(v) < 3.f;
    }
    check("every state poses with finite, body-sized limbs", finite && !poses[0].empty());
    std::string same;
    for (int i = 0; i < N; i++)
        for (int j = i + 1; j < N; j++) {
            float worst = 0;
            for (size_t k = 0; k < poses[i].size() && k < poses[j].size(); k++) worst = std::max(worst, length(poses[i][k] - poses[j][k]));
            if (worst < .07f) same += std::string(cases[i].name) + "=" + cases[j].name + " ";
        }
    check("walk, run, sprint, tactical sprint, stances and eight directions all look different", same.empty(), same.c_str());

    // transitions between any two states never teleport a limb
    {
        Enemy e = actor(); float t = 0, worst = 0;
        int worstPart = -1, worstFrame = 0;
        const char* where = "";
        std::vector<Vec3> prev, now;
        drive(e, cases[0], 10, t);
        enemyPoseSignature(e, t, prev);
        Vec3 at = e.pos;
        for (int k = 1; k < 60; k++) {
            const Case& c = cases[(k * 7) % N];
            for (int f = 0; f < 24; f++) {
                drive(e, c, 1, t);
                std::vector<int> parts;
                enemyPoseSignature(e, t, now, &parts);
                for (size_t i = 0; i < now.size() && i < prev.size(); i++) {
                    const float step = length((now[i] - e.pos) - (prev[i] - at));
                    if (step > worst) { worst = step; where = c.name; worstPart = parts[i]; worstFrame = f; }
                }
                prev = now; at = e.pos;
            }
        }
        std::snprintf(buf, sizeof(buf), "largest per-frame limb step %.3f m entering %s (part %d, frame %d)", worst, where, worstPart, worstFrame);
        check("state changes blend without teleporting a limb", worst < .5f, buf);   // arbitrary jumps, e.g. mid-ladder to backpedal
    }

    // planted feet: slowest 20% of each foot's frames should hardly move over the ground
    for (const Case& c : cases) {
        if (c.speed <= 0 || c.state == Loco::Slide || c.state == Loco::Air || c.state == Loco::Swim || c.state == Loco::Land) continue;
        Enemy e = actor(); float t = 0;
        drive(e, c, 60, t);
        std::vector<Vec3> prev, now;
        std::vector<int> ids;
        std::vector<float> speeds;
        float lowest = 9;
        enemyPoseSignature(e, t, prev);
        for (int f = 0; f < 180; f++) {
            drive(e, c, 1, t);
            enemyPoseSignature(e, t, now, &ids);
            for (size_t i = 0; i + 1 < now.size() && i < prev.size(); i += 2) {
                if (now[i].y - e.pos.y > .13f || now[i].y > now[i + 1].y + .35f) continue;      // ankles near the ground only
                if (now[i].y - e.pos.y < .095f && prev[i].y - e.pos.y < .095f) speeds.push_back(length(Vec3(now[i].x - prev[i].x, 0, now[i].z - prev[i].z)) / dt);
                lowest = std::min(lowest, now[i].y - e.pos.y);
            }
            prev = now;
        }
        std::sort(speeds.begin(), speeds.end());
        const float slide = speeds.empty() ? 99 : speeds[speeds.size() / 2];
        std::snprintf(buf, sizeof(buf), "%s: planted ankle %.2f m/s at %.1f m/s, %d samples", c.name, slide, c.speed, (int)speeds.size());
        check("planted feet do not skate", slide < c.speed * .30f && lowest > -.02f, buf);
    }

    // aim offset: spine, neck and gun follow the pitch; the feet do not
    {
        Enemy e = actor(); float t = 0;
        drive(e, cases[0], 40, t);
        const float headLevel = enemyHeadMatrix(e, t).transformDir({0, 0, -1}).y;
        const Vec3 level = enemyMuzzleWorld(e, t);
        const float gap = enemyAnkleGroundGap(e, t, 0);
        e.operatorPitch = .9f;
        const float headUp = enemyHeadMatrix(e, t).transformDir({0, 0, -1}).y;
        check("aim pitch bends head and gun upward", headUp > headLevel + .3f && enemyMuzzleWorld(e, t).y > level.y + .25f);
        check("aim pitch leaves the feet planted", std::fabs(enemyAnkleGroundGap(e, t, 0) - gap) < .01f && std::fabs(gap) < .03f);
    }
    // turn in place: small turns twist the spine, large ones step the feet round
    {
        Enemy e = actor(); float t = 0;
        drive(e, cases[0], 30, t);
        e.yaw = .6f; drive(e, cases[0], 30, t);
        const float held = std::remainder(e.body.footYaw - e.yaw, 2 * PI);
        e.yaw = 1.7f; drive(e, cases[0], 90, t);
        check("feet stay planted for a small turn and step round for a large one", held < -.4f && std::fabs(std::remainder(e.body.footYaw - e.yaw, 2 * PI)) < .15f);
    }
    // draw, bash, derived (non-networked) motion and footfalls
    {
        Enemy e = actor(); float t = 0;
        drive(e, cases[0], 40, t);
        const Vec3 held = enemyMuzzleWorld(e, t);
        e.operatorWeapon = W_DEAGLE; drive(e, cases[0], 7, t);
        const bool drawing = e.body.draw > 0 && enemyMuzzleWorld(e, t).y < held.y - .15f;
        drive(e, cases[0], 40, t);
        check("a weapon change holsters and draws", drawing && e.body.draw == 0);
        e.operatorWeapon = W_M4; drive(e, cases[0], 40, t);
        const Vec3 rest = enemyMuzzleWorld(e, t);
        e.presentation.flags = WP_MELEE; e.presentation.actionU = 450;
        check("gun bash swings the weapon", length(enemyMuzzleWorld(e, t) - rest) > .2f);
        Enemy bot = actor();
        for (int i = 0; i < 90; i++) { bot.pos.z -= 5.f * dt; enemyAnimUpdate(bot, dt, i * dt); }
        check("an undriven operator derives its own locomotion", bot.body.loco.state == Loco::Run && bot.animSteps >= 3 && bot.animSteps <= 6);
        Enemy slope = actor(); float ts = 0;
        drive(slope, cases[0], 20, ts);
        for (int i = 0; i < 60; i++) bodyGroundFeet(slope.body, slope.pos, slope.yaw, [&](float x, float) { return x > slope.pos.x ? .15f : 0.f; }, dt);
        check("foot IK raises the foot that stands on higher ground", slope.body.ground[0] > .13f && std::fabs(slope.body.ground[1]) < .02f);
    }

    logLine("[bodytest] ---- %d passed, %d failed ----", passed, failed);
    return failed;
}
