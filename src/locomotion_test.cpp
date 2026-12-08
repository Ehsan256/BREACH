// Headless movement suite.   Breach.exe --movetest --mute   (results in mw4.log, exit code = failures)
// Drives the real controller (updatePlayer + updateWeapons) over a flat test floor.
#include "game.h"
#include "armory_game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>

int runMoveTests(Game&) {
    int passed = 0, failed = 0;
    char buf[200] = {0};
    auto check = [&](const char* name, bool ok, const char* detail = "") {
        (ok ? passed : failed)++;
        logLine("[movetest] %s %s (%s)", ok ? "PASS" : "FAIL", name, detail);
    };
    const auto settings = g_set;
    const auto profile = prog::g_prof;
    const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    prog::g_profReadOnly = true; prog::g_prof.inventory.active = -1;
    g_set = Settings();
    auto fixture = std::make_unique<Game>();
    Game& g = *fixture;
    auto cleanup = [&]() { g_set = settings; prog::g_prof = profile; prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly; locoReloadTuning(); };

    // ---- tuning file ----
    {
        const LocoTuning d = locoDefaultTuning();
        LocoTuning t = d;
        std::string text, error;
        if (FILE* f = fopen(locoTuningPath().c_str(), "rb")) {
            char chunk[2048];
            for (size_t n; (n = fread(chunk, 1, sizeof(chunk), f)) > 0;) text.append(chunk, n);
            fclose(f);
        }
        const bool parsed = !text.empty() && locoParseTuning(text, t, &error);
        bool same = parsed;
        for (int c = 0; c < LC_COUNT; c++)
            same = same && t.cls[c].walk == d.cls[c].walk && t.cls[c].sprint == d.cls[c].sprint && t.cls[c].tac == d.cls[c].tac &&
                   t.cls[c].ads == d.cls[c].ads && t.cls[c].crouch == d.cls[c].crouch && t.cls[c].tacTime == d.cls[c].tacTime &&
                   t.cls[c].sprintOutScale == d.cls[c].sprintOutScale;
        check("shipped movement.json parses and matches the built-in class table", same && t.jumpSpeed == d.jumpSpeed && t.slideTime == d.slideTime, error.c_str());
        check("per-weapon override applies only to its weapon", parsed && t.weapon[W_M134].ads == 2.0f && t.weapon[W_BASTION].ads == d.cls[LC_LMG].ads);
        LocoTuning bad = d;
        check("a broken file is rejected and keeps the previous values", !locoParseTuning("{\"accel\": 3,", bad, &error) && bad.accel == d.accel);
        LocoTuning moved = d;
        check("a weapon can move class and still override a field",
              locoParseTuning("{\"classes\":{\"smg\":{\"walk\":6}},\"weapons\":{\"M4A1\":{\"walk\":4,\"class\":\"smg\"}}}", moved) &&
              moved.weapon[W_M4].cls == LC_SMG && moved.weapon[W_M4].walk == 4 && moved.weapon[W_M4].sprint == d.cls[LC_SMG].sprint && moved.weapon[W_MP7].walk == 6);
        check("weapon classes resolve", d.weapon[W_M4].cls == LC_AR && d.weapon[W_MP7].cls == LC_SMG && d.weapon[W_SPAS].cls == LC_SHOTGUN &&
              d.weapon[W_DEAGLE].cls == LC_PISTOL && d.weapon[W_KATANA].cls == LC_PISTOL && d.weapon[W_M24].cls == LC_SNIPER &&
              d.weapon[W_RPG].cls == LC_SNIPER && d.weapon[W_ATLAS].cls == LC_BR && d.weapon[W_M134].cls == LC_LMG);
    }
    locoReloadTuning();

    g.mapIndex = MAP_STREET; g.gameMode = MODE_PRACTICE; g.resetGame();
    g.hostilesEnabled = false; g.enemies.clear();
    auto floorOnly = [&]() {
        g.colliders.clear(); g.ramps.clear(); g.trav.clear(); g.ballisticWorld.clear();
        g.colliders.push_back({{-200, -2, -200}, {200, 0, 200}});
        g.buildCollisionGrid();
    };
    floorOnly();
    int weapon = W_M4;
    auto place = [&](int w, float z = 20.f) {
        weapon = w;
        g.clearGameplayInput();
        g.player = PlayerState();
        g.player.pos = {0, 0, z}; g.player.yaw = 0; g.player.health = 100; g.player.stamina = 1;
        g.state = ST_PLAY; g.curWeapon = g.lastWeapon = w; g.aiming = false; g.adsT = 0; g.sprintOutT = g.fireBufT = 0;
        g.adsLatch = g.crouchLatch = g.sprintLatch = false; g.meleeTimer = g.throwTimer = 0; g.spawnShield = 0;
        g.weapons[w] = WeaponState(); g.weapons[w].mag = WEAPONS[w].magSize; g.weapons[w].reserve = 90;
    };
    float dt = 1.f / 60;
    auto step = [&]() {
        g.updatePlayer(dt); g.updateWeapons(dt);
        std::memset(g.pressed, 0, sizeof(g.pressed));
        g.mousePressed[0] = g.mousePressed[1] = false;
    };
    auto run = [&](float seconds) { for (int i = 0, n = (int)std::lround(seconds / dt); i < n; i++) step(); };
    auto hold = [&](int act, bool on = true) { const int k = g_set.key[act]; if (on && !g.keys[k]) g.pressed[k] = true; g.keys[k] = on; };
    auto tap = [&](int act) { hold(act); step(); hold(act, false); };
    auto speed = [&]() { return std::sqrt(g.player.vel.x * g.player.vel.x + g.player.vel.z * g.player.vel.z); };
    auto near_ = [](float a, float b, float tolerance = .08f) { return std::fabs(a - b) <= tolerance; };
    auto doubleTap = [&]() { tap(ACT_SPRINT); run(.08f); hold(ACT_SPRINT); };

    // ---- class speeds ----
    for (int w : std::initializer_list<int>{W_DEAGLE, W_MP7, W_SPAS, W_M4, W_ARSENAL_AR_08, W_M134, W_M24}) {
        const LocoProfile p = locoProfile(w);
        const float mul = weaponMovementMul(WeaponState(), w);
        auto measure = [&](int dir, bool sprint, bool tactical, bool ads, bool crouch, bool slow) {
            place(w);
            if (crouch) hold(ACT_CROUCH);
            if (slow) g.keys[VK_MENU] = true;
            if (ads) g.mouseDown[1] = true;
            hold(dir);
            if (tactical) doubleTap(); else if (sprint) hold(ACT_SPRINT);
            run(.9f);
            const float v = speed();
            g.clearGameplayInput();
            return v / mul;
        };
        const float walk = measure(ACT_FORWARD, false, false, false, false, false), strafe = measure(ACT_RIGHT, false, false, false, false, false),
                    back = measure(ACT_BACK, false, false, false, false, false), slow = measure(ACT_FORWARD, false, false, false, false, true),
                    sprint = measure(ACT_FORWARD, true, false, false, false, false), tac = measure(ACT_FORWARD, true, true, false, false, false),
                    ads = measure(ACT_FORWARD, false, false, true, false, false), crouch = measure(ACT_FORWARD, false, false, false, true, false);
        snprintf(buf, sizeof(buf), "%s walk %.2f strafe %.2f back %.2f slow %.2f sprint %.2f tac %.2f ads %.2f crouch %.2f",
                 WEAPON_SHORT[w], walk, strafe, back, slow, sprint, tac, ads, crouch);
        check("class speed table", near_(walk, p.walk) && near_(strafe, p.walk * .9f) && near_(back, p.walk * .7f) && near_(slow, p.walk * .55f) &&
              near_(sprint, p.sprint) && near_(tac, p.tac) && near_(ads, p.ads) && near_(crouch, p.crouch), buf);
    }
    {
        place(W_M134); g.mouseDown[1] = true; hold(ACT_BACK); run(1.f);
        check("the slowest aimed backpedal still moves at its scaled speed", near_(speed(), locoProfile(W_M134).ads * .7f * weaponMovementMul(WeaponState(), W_M134)));
        g.clearGameplayInput();
    }

    // ---- acceleration and stopping ----
    {
        place(W_M4); dt = 1.f / 240; hold(ACT_FORWARD);
        float up = 0; while (speed() < 5.3f * .95f && up < 1) { step(); up += dt; }
        run(.4f); hold(ACT_FORWARD, false);
        float down = 0; while (speed() > .05f && down < 1) { step(); down += dt; }
        snprintf(buf, sizeof(buf), "accel %.3f s, stop %.3f s", up, down);
        check("snappy acceleration and stopping", up > .08f && up < .25f && down > .1f && down < .3f, buf);
        dt = 1.f / 60;
    }

    // ---- jump ----
    auto apex = [&]() {
        place(W_M4); tap(ACT_JUMP);
        float top = g.player.pos.y;
        for (float t = 0; t < 1.5f && !(g.player.onGround && t > .1f); t += dt) { step(); top = std::max(top, g.player.pos.y); }
        return top;
    };
    {
        const float h = apex();
        snprintf(buf, sizeof(buf), "apex %.3f m", h);
        check("jump reaches about 1.0-1.1 m", h > 1.0f && h < 1.1f, buf);
        for(int fps:{30,60,144}){
            dt=1.f/fps;place(W_M4);hold(ACT_JUMP);
            int takeoffs=0,airJumps=0;bool grounded=true;
            for(int i=0;i<fps*3;++i){
                const float vy=g.player.vel.y;step();
                if(grounded&&!g.player.onGround)++takeoffs;
                if(!grounded&&vy<0&&g.player.vel.y>0)++airJumps;
                grounded=g.player.onGround;
            }
            snprintf(buf,sizeof(buf),"%d fps, %d takeoffs, %d air jumps",fps,takeoffs,airJumps);
            check("held Space repeats only on landing",takeoffs>=4&&takeoffs<=6&&airJumps==0,buf);
            hold(ACT_JUMP,false);run(1.2f);
            check("releasing Space stops chained hops",g.player.onGround&&std::fabs(g.player.vel.y)<.01f,buf);
        }
        dt=1.f/60;place(W_M4);tap(ACT_JUMP);run(1.5f);
        check("a single tap still lands without re-jumping",g.player.onGround);
        place(W_M4);g.player.rootT=1;hold(ACT_JUMP);run(.3f);
        check("held jump respects movement immobilization",g.player.onGround&&std::fabs(g.player.pos.y)<.01f);
        g.clearGameplayInput();
        place(W_M4); hold(ACT_FORWARD); run(.6f); tap(ACT_JUMP);
        const float takeoff = speed(); float top = takeoff;
        for (int i = 0; i < 120 && !g.player.onGround; i++) {
            g.keys[g_set.key[ACT_RIGHT]] = true; g.player.yaw -= .03f;      // classic air-strafe input
            step(); top = std::max(top, speed());
        }
        snprintf(buf, sizeof(buf), "takeoff %.2f, air max %.2f", takeoff, top);
        check("air-strafing cannot gain speed", takeoff > 5 && top <= takeoff + .01f, buf);
        g.clearGameplayInput();
        place(W_M4); tap(ACT_JUMP); run(.1f); hold(ACT_FORWARD); run(.4f);
        check("a standing jump keeps only minimal air control", speed() > .5f && speed() <= locoTuning().airMinSpeed + .01f);
        g.clearGameplayInput();
    }

    // ---- sprint cancel ----
    auto firstShot = [&](bool tactical) {
        place(W_M4); hold(ACT_FORWARD);
        if (tactical) doubleTap(); else hold(ACT_SPRINT);
        run(.6f);
        const int mag = g.weapons[W_M4].mag;
        g.mouseDown[0] = g.mousePressed[0] = true;
        step();
        const bool cancelled = !g.player.sprinting;
        float t = dt;
        while (g.weapons[W_M4].mag == mag && t < 1) { step(); t += dt; }
        g.clearGameplayInput();
        return cancelled ? t : -1.f;
    };
    {
        dt = 1.f / 240;
        const float expected = g.sprintOutDelay(WeaponState(), W_M4, false), normal = firstShot(false), tactical = firstShot(true);
        snprintf(buf, sizeof(buf), "expected %.3f, sprint %.3f, tac %.3f", expected, normal, tactical);
        check("firing ends the sprint and shoots after the sprint-out delay", normal > 0 && near_(normal, expected, .02f), buf);
        check("sprint-to-fire is longer out of a tactical sprint", tactical > 0 && near_(tactical, expected * 1.4f, .02f), buf);
        dt = 1.f / 60;
        place(W_M4); hold(ACT_FORWARD); hold(ACT_SPRINT); run(.5f);
        g.mouseDown[1] = g.mousePressed[1] = true; step();
        const bool waits = !g.player.sprinting && !g.aiming;
        run(.5f);
        check("aiming ends the sprint, then the sights come up", waits && g.aiming && !g.player.sprinting && speed() < 3.2f);
        g.mouseDown[1] = false; run(.6f);
        check("sprint resumes when the aim is released", g.player.sprinting);
        g.clearGameplayInput();
        place(W_M4); g.weapons[W_M4].mag = 5; hold(ACT_FORWARD); hold(ACT_SPRINT); run(.3f); tap(ACT_RELOAD); run(.2f);
        check("reloading while sprinting is allowed", g.player.sprinting && g.weapons[W_M4].reloading);
        g.clearGameplayInput();
        place(W_M4); g.mouseDown[0] = g.mousePressed[0] = true; step(); g.mouseDown[0] = false;
        check("per-class sprint-out delays differ", g.sprintOutDelay(WeaponState(), W_MP7, false) < g.sprintOutDelay(WeaponState(), W_M4, false) &&
              g.sprintOutDelay(WeaponState(), W_M4, false) < g.sprintOutDelay(WeaponState(), W_M24, false));
        g.clearGameplayInput();
    }

    // ---- tactical sprint ----
    for (int w : {W_MP7, W_M4, W_M134}) {
        place(w, 60); hold(ACT_FORWARD); doubleTap();
        float t = 0; step();
        const bool started = g.player.motion.tacActive && g.player.loco.state == Loco::TacSprint;
        while (g.player.motion.tacActive && t < 8) { step(); t += dt; g.player.pos = {0, 0, 60}; g.player.stamina = 1; }
        snprintf(buf, sizeof(buf), "%s lasted %.2f of %.2f s", WEAPON_SHORT[w], t, locoProfile(w).tacTime);
        check("tactical sprint lasts its class duration then falls back to sprint", started && near_(t, locoProfile(w).tacTime, .1f) && g.player.sprinting, buf);
        g.clearGameplayInput(); run(6.f);
        check("tactical sprint charge recharges", g.player.motion.tacCharge > .99f);
    }
    {
        place(W_M4); hold(ACT_FORWARD); hold(ACT_SPRINT); run(.5f);
        check("a single press is a normal sprint", g.player.sprinting && !g.player.motion.tacActive && g.player.loco.state == Loco::Sprint);
        g.clearGameplayInput();
        place(W_M4); g.weapons[W_M4].mag = 5; hold(ACT_FORWARD); doubleTap(); run(.2f); tap(ACT_RELOAD); run(.1f);
        const bool dropped = g.player.sprinting && !g.player.motion.tacActive && g.weapons[W_M4].reloading;
        hold(ACT_SPRINT, false); run(.05f); doubleTap(); run(.1f);
        check("reload drops tactical sprint and blocks it until done", dropped && g.weapons[W_M4].reloading && !g.player.motion.tacActive && g.player.sprinting);
        g.clearGameplayInput();
        g_set.autoTacSprint = true;
        place(W_M4); hold(ACT_FORWARD); hold(ACT_SPRINT); run(.2f);
        check("auto tactical sprint option starts tactical on one press", g.player.motion.tacActive);
        g_set.autoTacSprint = false; g.clearGameplayInput();
        g_set.sprintToggle = true;
        place(W_M4); hold(ACT_FORWARD); tap(ACT_SPRINT); run(.5f);
        const bool first = g.player.sprinting && !g.player.motion.tacActive;
        tap(ACT_SPRINT); run(.1f);
        const bool second = g.player.sprinting && g.player.motion.tacActive;
        tap(ACT_SPRINT); run(.1f);
        check("toggle sprint: press, press again for tactical, press to stop", first && second && !g.player.sprinting);
        g_set.sprintToggle = false; g.clearGameplayInput();
    }

    // ---- slide ----
    auto sprintUp = [&](float z = 40.f) { place(W_M4, z); hold(ACT_FORWARD); hold(ACT_SPRINT); run(.7f); };
    {
        const LocoTuning& t = locoTuning();
        const float sprint = locoProfile(W_M4).sprint;
        sprintUp(); tap(ACT_SLIDE);
        const float entry = speed();
        snprintf(buf, sizeof(buf), "entry %.2f from sprint %.2f", entry, sprint);
        check("slide entry boosts the sprint by 1.5-2.0 m/s", g.player.slideT > 0 && entry > sprint + 1.3f && entry < sprint + 2.0f && g.player.loco.state == Loco::Slide, buf);
        float t0 = dt, last = entry; bool decays = true;
        while (g.player.slideT > 0 && t0 < 3) { step(); t0 += dt; if (g.player.slideT > 0) { decays &= speed() <= last + .001f; last = speed(); } }
        snprintf(buf, sizeof(buf), "%.2f s, exit %.2f", t0, last);
        check("slide decays over 0.8-1.0 s", decays && t0 > .8f && t0 < 1.0f && last < entry - 3.f, buf);
        g.clearGameplayInput();
        place(W_M4); hold(ACT_FORWARD); run(.7f); tap(ACT_SLIDE); run(.1f);
        check("a slide needs sprint speed", g.player.slideT <= 0);
        g.clearGameplayInput();
        sprintUp(); tap(ACT_SLIDE); run(.25f); tap(ACT_SLIDE); run(.05f);
        check("pressing slide again cancels to standing", g.player.slideT <= 0 && !g.player.crouched);
        g.clearGameplayInput();
        sprintUp(); hold(ACT_SLIDE); run(t.slideCancelHold + .1f);
        const bool sliding = g.player.slideT > 0;
        hold(ACT_SLIDE, false); run(.05f);
        check("releasing a held slide cancels it", sliding && g.player.slideT <= 0);
        g.clearGameplayInput();
        sprintUp(); tap(ACT_SLIDE); run(.1f);
        const float before = speed();
        tap(ACT_JUMP); run(.1f);
        snprintf(buf, sizeof(buf), "before %.2f, air %.2f", before, speed());
        check("slide-jump keeps the momentum", !g.player.onGround && g.player.slideT <= 0 && !g.player.crouched && speed() > before - .5f && speed() > sprint + .3f, buf);
        g.clearGameplayInput();
        sprintUp(); tap(ACT_SLIDE); run(.3f);
        const int mag = g.weapons[W_M4].mag;
        g.mouseDown[0] = g.mouseDown[1] = g.mousePressed[0] = g.mousePressed[1] = true; run(.25f);
        check("firing and aiming work during a slide", g.player.slideT > 0 && g.aiming && g.weapons[W_M4].mag < mag);
        g.clearGameplayInput();
    }
    {
        auto slideRun = [&](float rise, float& duration) {
            floorOnly();
            if (rise > 0) {
                g.colliders.push_back({{-5, 0, 0}, {5, rise, 40}});
                g.ramps.push_back(Ramp{Vec3(0, 0, -15), Vec3(10, 0, 30), 2, rise});
                g.buildCollisionGrid();
            }
            place(W_M4, 6); g.player.pos.y = rise; hold(ACT_FORWARD); hold(ACT_SPRINT);
            for (int i = 0; i < 120 && g.player.pos.z > -.5f; i++) step();
            tap(ACT_SLIDE);
            const float z = g.player.pos.z;
            duration = dt;
            while (g.player.slideT > 0 && duration < 4) { step(); duration += dt; }
            const float travelled = z - g.player.pos.z;
            g.clearGameplayInput();
            return travelled;
        };
        float flatT = 0, downT = 0;
        const float flatD = slideRun(0, flatT), downD = slideRun(7.5f, downT);
        snprintf(buf, sizeof(buf), "flat %.2f m / %.2f s, downhill %.2f m / %.2f s", flatD, flatT, downD, downT);
        check("a downhill slide goes further and longer", downD > flatD * 1.2f && downT > flatT + .2f, buf);
        floorOnly();
    }

    // ---- M5: mantle, high mantle, sprint vault, landing slowdown, timed crouch ----
    {
        auto wall = [&](float height, float thick) {
            floorOnly();
            g.colliders.push_back({{-3, 0, -2 - thick}, {3, height, -2}});
            g.buildCollisionGrid();
        };
        float duration = 0, stall = 0;
        int kind = -1;
        auto climbs = [&](float height) {
            wall(height, 4);
            place(W_M4, -1.55f); hold(ACT_FORWARD); tap(ACT_JUMP); hold(ACT_FORWARD, false);
            duration = g.player.mantleT > 0 ? g.player.mantleDur : 0; kind = duration > 0 ? g.player.motion.mantleKind : -1;
            stall = 0;
            float last = g.player.pos.y;
            for (int i = 0; i < 90; i++) {
                step();
                if (g.player.mantleT > 0 && g.player.pos.y > .5f && g.player.pos.y < height - .3f && (g.player.pos.y - last) / dt < .5f) stall += dt;
                last = g.player.pos.y;
            }
            const bool up = std::fabs(g.player.pos.y - height) < .05f && g.player.onGround;
            g.clearGameplayInput();
            return up;
        };
        check("waist-high cover can be mantled", climbs(.8f) && kind == MK_CLIMB && climbs(1.2f) && kind == MK_CLIMB && duration < .55f);
        const bool mid = climbs(1.6f) && kind == MK_HIGH;
        const bool tall = climbs(2.0f) && kind == MK_HIGH;
        snprintf(buf, sizeof(buf), "%.2f s, hang %.2f s", duration, stall);
        check("ledges up to 2.0 m are a longer two-stage mantle", mid && tall && duration > .85f && stall > .02f, buf);
        check("a 2.3 m wall cannot be mantled", !climbs(2.3f) && duration == 0);
        wall(1.6f, .2f); place(W_M4, -1.55f); hold(ACT_FORWARD); tap(ACT_JUMP); run(1.f);
        check("a tall thin wall is not vaulted", g.player.pos.z > -2 && g.player.pos.y < .05f);
        g.clearGameplayInput();

        wall(1.0f, .25f);
        place(W_M4, 3.f); hold(ACT_FORWARD); hold(ACT_SPRINT);
        for (int i = 0; i < 120 && g.player.pos.z > -1.0f; i++) step();
        tap(ACT_JUMP);
        const bool vaulting = g.player.mantleT > 0 && g.player.motion.mantleKind == MK_VAULT && g.player.loco.state == Loco::Mantle;
        const float vaultTime = g.player.mantleDur;
        float highest = 0;
        for (int i = 0; i < 90 && g.player.mantleT > 0; i++) { step(); highest = std::max(highest, g.player.pos.y); }
        step();
        snprintf(buf, sizeof(buf), "%.2f s, peak %.2f m, exit %.2f m/s at z %.2f", vaultTime, highest, speed(), g.player.pos.z);
        check("sprinting vaults low cover quickly and keeps running", vaulting && vaultTime <= .5f && highest > 1.0f && speed() > 5.f && g.player.pos.z < -2.25f, buf);
        g.clearGameplayInput();
        floorOnly();
    }
    {
        const LocoTuning& t = locoTuning();
        check("landing penalty scales with fall speed", locoLandPenalty(4, t) == 0 && locoLandPenalty(6.5f, t) > 0 && locoLandPenalty(6.5f, t) < .15f &&
              locoLandPenalty(10, t) > locoLandPenalty(6.5f, t) && near_(locoLandPenalty(30, t), t.landMaxPenalty, .001f));
        auto afterDrop = [&](float height) {
            place(W_M4, 40); hold(ACT_FORWARD); run(.6f);
            g.player.pos.y = height; g.player.onGround = false;
            for (int i = 0; i < 200 && !g.player.onGround; i++) step();
            run(.12f);
            const float v = speed();
            run(.8f);
            const float recovered = speed();
            g.clearGameplayInput();
            return recovered > 5.f ? v : -1.f;
        };
        const float small = afterDrop(.3f), big = afterDrop(3.5f);
        snprintf(buf, sizeof(buf), "after 0.3 m %.2f, after 3.5 m %.2f", small, big);
        check("a hard landing slows you down briefly", small > 5.f && big > 0 && big < small - 1.f, buf);
    }
    {
        place(W_M4); run(.1f); dt = 1.f / 240; hold(ACT_CROUCH);
        float down = 0; while (g.player.eye > 1.121f && down < 1) { step(); down += dt; }
        hold(ACT_CROUCH, false);
        float up = 0; while (g.player.eye < 1.699f && up < 1) { step(); up += dt; }
        dt = 1.f / 60;
        snprintf(buf, sizeof(buf), "down %.3f s, up %.3f s", down, up);
        check("crouching and standing take about 0.20 s", down > .15f && down < .23f && up > .15f && up < .23f, buf);
        g.clearGameplayInput();
    }

    // ---- frame-rate independence ----
    {
        float lo[4] = {1e9f, 1e9f, 1e9f, 1e9f}, hi[4] = {0, 0, 0, 0};
        for (int fps : {30, 60, 144, 240}) {
            dt = 1.f / fps;
            float v[4];
            place(W_M4, 40); hold(ACT_FORWARD); hold(ACT_SPRINT); run(2.f); v[0] = 40 - g.player.pos.z; g.clearGameplayInput();
            v[1] = apex();
            place(W_M4, 40); g.player.vel = {0, 0, -6.3f}; g.player.sprinting = true; hold(ACT_FORWARD); hold(ACT_SPRINT); tap(ACT_SLIDE);
            run(1.f); v[2] = 40 - g.player.pos.z; g.clearGameplayInput();
            place(W_M4, 60); hold(ACT_FORWARD); doubleTap(); step();
            float t = 0; while (g.player.motion.tacActive && t < 8) { step(); t += dt; g.player.pos = {0, 0, 60}; g.player.stamina = 1; }
            v[3] = t; g.clearGameplayInput();
            logLine("[movetest] info %d fps: sprint %.3f m, apex %.3f m, slide %.3f m, tac %.3f s", fps, v[0], v[1], v[2], v[3]);
            for (int i = 0; i < 4; i++) { lo[i] = std::min(lo[i], v[i]); hi[i] = std::max(hi[i], v[i]); }
        }
        dt = 1.f / 60;
        check("sprint distance is frame-rate independent", hi[0] - lo[0] < .25f);
        check("jump height is frame-rate independent", hi[1] - lo[1] < .03f);
        check("slide distance is frame-rate independent", hi[2] - lo[2] < .35f);
        check("tactical sprint duration is frame-rate independent", hi[3] - lo[3] < .08f);
    }

    // ---- LocoState ----
    {
        LocoState s; LocoFacts f;
        f.vel = {0, 0, -5}; locoStep(s, f, .01f);
        const bool runState = s.state == Loco::Run && std::fabs(s.moveDir) < .01f;
        f.sprint = true; f.tacSprint = true; locoStep(s, f, .01f);
        const bool tacState = s.state == Loco::TacSprint && s.prev == Loco::Run;
        f.slide = true; locoStep(s, f, .01f);
        const bool slideState = s.state == Loco::Slide;
        f.mantle = true; locoStep(s, f, .01f);
        const bool mantleState = s.state == Loco::Mantle;
        f.down = true; locoStep(s, f, .01f);
        check("transition priority: down > traversal > slide > tactical sprint > run", runState && tacState && slideState && mantleState && s.state == Loco::Down);
        s = LocoState(); f = LocoFacts(); f.grounded = false; f.vel = {0, -6, 0}; locoStep(s, f, .02f);
        f.grounded = true; f.vel = {}; locoStep(s, f, .02f);
        const bool landed = s.state == Loco::Land;
        for (int i = 0; i < 12; i++) locoStep(s, f, .02f);
        check("a hard touchdown passes through Land", landed && s.state == Loco::Idle);
        s = LocoState(); s.state = Loco::Mantle; s.stateT = .2f; s.vel = {1.25f, -2, 3}; s.moveDir = -1.5f; s.stance = .5f; s.tacCharge = .25f;
        s.gaitPhase = 4; s.grounded = false; s.actionDur = .5f; s.from = {1, 2, 3}; s.to = {4, 5, 6};
        std::stringstream wire; locoWrite(wire, s);
        LocoState r;
        const bool read = locoRead(wire, r);
        check("snapshot round trip", read && r.state == s.state && near_(r.vel.z, 3, .01f) && near_(r.moveDir, -1.5f, .01f) && near_(r.tacCharge, .25f, .01f) &&
              !r.grounded && near_(r.to.y, 5, .01f) && near_(r.actionDur, .5f, .01f));
        std::stringstream junk("99 0 0"); LocoState keep = r;
        check("a malformed snapshot is rejected", !locoRead(junk, keep) && keep.state == r.state);
        LocoState live; live.state = Loco::Run;
        locoApplySnapshot(live, r); locoAdvance(live, .1f);
        check("a remote state follows snapshots", live.state == Loco::Mantle && live.prev == Loco::Run && near_(live.stateT, .3f, .01f));
    }

    cleanup();
    logLine("[movetest] ---- %d passed, %d failed ----", passed, failed);
    return failed;
}
