// Headless reload / ammo logic test.   MW4.exe --reloadtest   (results go to mw4.log, exit code = number of failures)
// Drives the real Game::updateWeapons / startReload / switchWeapon / throwGrenade / melee code with synthetic input.
#include "game.h"
#include "weapon_logic.h"
#include "models.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <algorithm>

namespace {

int g_pass = 0, g_fail = 0;

void report(const char* name, bool ok, const char* fmt = "", int a = 0, int b = 0, int c = 0, int d = 0) {
    char detail[160];
    snprintf(detail, sizeof(detail), fmt, a, b, c, d);
    if (ok) g_pass++; else g_fail++;
    logLine("[reloadtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

struct Rng {
    uint32_t s = 20241025u;
    uint32_t next() { s = s * 1664525u + 1013904223u; return s >> 8; }
    float f() { return (next() & 0xffff) / 65536.0f; }
};

const float DT = 1.0f / 60.0f;

} // namespace

int Game::runReloadTests() {
    g_pass = g_fail = 0;
    logLine("[reloadtest] ---- begin ----");
    state = ST_PLAY;
    mouseCaptured = false;

    auto resetAll = [&]() {
        resetGame();
        state = ST_PLAY;
        for (int i = 0; i < 256; i++) { keys[i] = false; pressed[i] = false; }
        for (int i = 0; i < 3; i++) { mouseDown[i] = false; mousePressed[i] = false; }
        player.sprinting = false;
        grenades = 3;
        vm.dbgReload = -1.0f; vm.dbgFlags = 0; vm.dbgInit = true;
    };
    auto tick = [&](int n = 1, float dt = DT) {
        for (int i = 0; i < n; i++) {
            gameTime += dt;
            updateLocomotion(dt);
            updateWeapons(dt);
            for (int k = 0; k < 256; k++) pressed[k] = false;
            mousePressed[0] = mousePressed[1] = mousePressed[2] = false;
        }
    };
    auto press = [&](char c) { pressed[(unsigned char)c] = true; };
    auto W = [&](int i) -> WeaponState& { return weapons[i]; };
    auto setAmmo = [&](int wi, int mag, int reserve) { weapons[wi].mag = mag; weapons[wi].reserve = reserve; };
    auto selectWeapon = [&](int wi) { curWeapon = wi; weapons[wi].switchTimer = 0; adsT = 0; };
    auto total = [&](int wi) { return weapons[wi].mag + weapons[wi].reserve; };

    // run a full reload from R press to the end; returns elapsed seconds, counts ammo-changing ticks
    struct Run { float time = 0; int changes = 0; bool sawCharge = false; bool commitAfterIn = true; int phases = 0; float nominal = 0; };
    auto fullReload = [&](int wi, float dt, float maxTime = 12.0f) {
        Run r;
        WeaponState& w = weapons[wi];
        int m0 = w.mag, r0 = w.reserve;
        press('R');
        float t = 0;
        bool first = true;
        int lastPhase = RP_NONE;
        while (t < maxTime) {
            tick(1, dt);
            t += dt;
            if (first) { r.nominal = w.rl.total; first = false; }
            if (w.reloading && w.rl.phase == RP_CHARGE) r.sawCharge = true;
            if (w.reloading && w.rl.phase != lastPhase) { r.phases++; lastPhase = w.rl.phase; }
            if (w.mag != m0 || w.reserve != r0) {
                r.changes++;
                // commit must happen no earlier than the end of MAG_IN
                float inEnd = reloadPhaseStart(w.rl, RP_MAG_IN) + w.rl.dur[RP_MAG_IN];
                if (w.reloading && w.rl.t + 1e-4f < inEnd) r.commitAfterIn = false;
                m0 = w.mag; r0 = w.reserve;
            }
            if (!w.reloading) break;
        }
        r.time = t;
        return r;
    };

    // ------------------------------------------------------------------ 1/2: normal + empty reload for every reloadable weapon
    for (int wi = 0; wi < 4; wi++) {
        const WeaponDef& d = WEAPONS[wi];
        for (int empty = 0; empty < 2; empty++) {
            resetAll(); selectWeapon(wi);
            int mag0 = empty ? 0 : std::max(1, d.magSize / 2);
            int res0 = d.magSize * 3;
            setAmmo(wi, mag0, res0);
            int tot0 = total(wi);
            Run r = fullReload(wi, DT);
            char nm[96];
            snprintf(nm, sizeof(nm), "%s %s reload", d.name, empty ? "EMPTY" : "tactical");
            WeaponState& w = W(wi);
            bool ammoOk = w.mag == d.magSize && w.reserve == tot0 - d.magSize && total(wi) == tot0;
            report(nm, ammoOk && !w.reloading && r.changes == 1 && r.commitAfterIn,
                   "mag %d reserve %d changes %d", w.mag, w.reserve, r.changes);
            float extra = r.nominal - d.reloadTime;
            bool timeOk = extra >= -0.01f && extra <= (empty ? 0.40f : 0.01f) && std::fabs(r.time - r.nominal) < 0.05f;
            snprintf(nm, sizeof(nm), "%s %s duration", d.name, empty ? "EMPTY" : "tactical");
            report(nm, timeOk, "nominal %d ms (base %d ms), measured %d ms", (int)(r.nominal * 1000), (int)(d.reloadTime * 1000), (int)(r.time * 1000));
            snprintf(nm, sizeof(nm), "%s %s phases", d.name, empty ? "EMPTY" : "tactical");
            bool chargeExpected = reloadProfile(wi).chargeAlways || (empty && reloadProfile(wi).charge > 0.0f);
            report(nm, r.sawCharge == chargeExpected, "charge seen %d expected %d, phases %d", r.sawCharge, chargeExpected, r.phases);
            // dropped magazine (box-mag guns only), exactly one
            int expectDrop = reloadProfile(wi).magKind == 0 ? 1 : 0;
            snprintf(nm, sizeof(nm), "%s %s dropped mag count", d.name, empty ? "EMPTY" : "tactical");
            report(nm, (int)droppedMags.size() == expectDrop, "dropped %d expected %d", (int)droppedMags.size(), expectDrop);
        }
    }

    // ------------------------------------------------------------------ 3: pure event counts under different frame times
    {
        const float dts[4] = {1.0f / 240.0f, 1.0f / 60.0f, 1.0f / 15.0f, 0.37f};
        bool all = true; int bad = 0;
        for (int wi = 0; wi < 4; wi++) for (int empty = 0; empty < 2; empty++) for (int k = 0; k < 4; k++) {
            WeaponState w; w.mag = empty ? 0 : 2; w.reserve = 500;
            int cnt[8] = {0}; int ev = reloadStart(w, wi);
            auto acc = [&](int e) {
                if (e & RE_COMMIT) cnt[0]++; if (e & RE_DONE) cnt[1]++; if (e & RE_MAG_CLEAR) cnt[2]++;
                if (e & RE_DROP_MAG) cnt[3]++; if (e & RE_CHARGE) cnt[4]++; if (e & RE_BOLT_OPEN) cnt[5]++;
                if (e & RE_STARTED) cnt[6]++;
            };
            acc(ev);
            for (int s = 0; s < 4000 && w.reloading; s++) acc(reloadAdvance(w, wi, dts[k]));
            const ReloadProfile& p = reloadProfile(wi);
            bool charge = p.chargeAlways || (empty && p.charge > 0);
            bool ok = cnt[0] == 1 && cnt[1] == 1 && cnt[6] == 1 && cnt[2] == (p.boltOpenSnd ? 0 : 1) &&
                      cnt[3] == (p.magKind == 0 ? 1 : 0) && cnt[4] == (charge ? 1 : 0) && cnt[5] == (p.boltOpenSnd ? 1 : 0) &&
                      w.mag == WEAPONS[wi].magSize && w.reserve == 500 + (empty ? 0 : 2) - WEAPONS[wi].magSize;
            if (!ok) { all = false; bad++; }
        }
        report("one-shot events (commit/done/clear/drop/charge) at 240/60/15 fps and 0.37 s hitch", all, "bad combos %d", bad);
    }

    // ------------------------------------------------------------------ 4: interrupted by weapon switch BEFORE commit
    {
        resetAll(); selectWeapon(0); setAmmo(0, 10, 90);
        press('R'); tick(1);
        WeaponState& w = W(0);
        float inEnd = reloadPhaseStart(w.rl, RP_MAG_IN) + w.rl.dur[RP_MAG_IN];
        while (w.reloading && w.rl.t < inEnd * 0.6f) tick(1);
        bool midReload = w.reloading && !w.rl.committed;
        press('2'); tick(1);
        report("switch before commit: ammo unchanged, reload cleared",
               midReload && curWeapon == 1 && !W(0).reloading && W(0).rl.phase == RP_NONE && W(0).mag == 10 && W(0).reserve == 90,
               "mid %d mag %d reserve %d cur %d", midReload, W(0).mag, W(0).reserve, curWeapon);
        tick(40);   // finish equip, nothing else must change
        report("switch before commit: no late commit after the weapon is gone", W(0).mag == 10 && W(0).reserve == 90, "mag %d reserve %d", W(0).mag, W(0).reserve);
        press('1'); tick(1); tick(40);
        press('R'); tick(1);
        Run r2 = fullReload(0, DT);
        report("switch before commit: weapon reloads fine afterwards", W(0).mag == 30 && W(0).reserve == 70 && r2.changes == 1, "mag %d reserve %d", W(0).mag, W(0).reserve);
    }

    // ------------------------------------------------------------------ 5: interrupted AFTER commit (charge / return phase)
    {
        resetAll(); selectWeapon(0); setAmmo(0, 0, 90);
        press('R'); tick(1);
        WeaponState& w = W(0);
        float inEnd = reloadPhaseStart(w.rl, RP_MAG_IN) + w.rl.dur[RP_MAG_IN];
        while (w.reloading && w.rl.t < inEnd + 0.05f) tick(1);
        bool committed = w.reloading && w.rl.committed && w.mag == 30;
        press('2'); tick(1);
        report("switch after commit: committed ammo kept, total conserved",
               committed && !W(0).reloading && W(0).mag == 30 && W(0).reserve == 60 && total(0) == 90,
               "committed %d mag %d reserve %d", committed, W(0).mag, W(0).reserve);
    }

    // ------------------------------------------------------------------ 6: repeated R presses
    {
        resetAll(); selectWeapon(0); setAmmo(0, 5, 100);
        press('R'); tick(1);
        float nominal = W(0).rl.total;
        float t = 0; int changes = 0; int m0 = 5, r0 = 100;
        while (W(0).reloading && t < 10.0f) {
            press('R'); tick(1); t += DT;
            if (W(0).mag != m0 || W(0).reserve != r0) { changes++; m0 = W(0).mag; r0 = W(0).reserve; }
        }
        report("repeated R presses: one reload, one commit, duration unchanged",
               changes == 1 && std::fabs(t + DT - nominal) < 0.06f && W(0).mag == 30 && W(0).reserve == 75,
               "changes %d mag %d reserve %d", changes, W(0).mag, W(0).reserve);
        press('R'); tick(1);
        report("R on a full magazine is ignored", !W(0).reloading, "reloading %d", W(0).reloading);
    }

    // ------------------------------------------------------------------ 7: firing + ADS during the reload
    {
        resetAll(); selectWeapon(0); setAmmo(0, 10, 100);
        press('R'); tick(1);
        int shotsBefore = (int)casings.size();
        mouseDown[0] = true; mouseDown[1] = true;
        bool clean = true; bool adsBlocked = true;
        WeaponState& w = W(0);
        float inEnd = reloadPhaseStart(w.rl, RP_MAG_IN) + w.rl.dur[RP_MAG_IN];
        while (w.reloading && w.rl.t < inEnd - 0.05f) {
            tick(1);
            if (w.mag != 10 || w.reserve != 100) clean = false;
            if (aiming) adsBlocked = false;
        }
        report("firing during reload is blocked (no ammo change, no shots)", clean && (int)casings.size() == shotsBefore,
               "mag %d reserve %d casings %d", w.mag, w.reserve, (int)casings.size() - shotsBefore);
        report("ADS blocked during reload", adsBlocked && adsT < 0.2f, "aiming ok %d", adsBlocked);
        while (w.reloading) tick(1);
        mouseDown[0] = false; mouseDown[1] = false;
        report("after the reload the magazine is full (a shot on the very last frame is allowed)", (w.mag == 30 || w.mag == 29) && w.reserve == 80, "mag %d reserve %d", w.mag, w.reserve);
        mouseDown[0] = true; tick(3); mouseDown[0] = false;
        report("firing after reload consumes ammo", w.mag < 30, "mag %d", w.mag);
    }

    // ------------------------------------------------------------------ 8: reserve smaller than needed / no reserve
    {
        resetAll(); selectWeapon(0); setAmmo(0, 5, 7);
        fullReload(0, DT);
        report("reserve smaller than need: partial refill, nothing created", W(0).mag == 12 && W(0).reserve == 0 && total(0) == 12, "mag %d reserve %d", W(0).mag, W(0).reserve);
        setAmmo(0, 12, 0);
        press('R'); tick(1);
        report("no reserve: reload refused", !W(0).reloading, "reloading %d", W(0).reloading);
        setAmmo(0, 0, 0);
        press('R'); tick(1);
        report("empty weapon without reserve: reload refused", !W(0).reloading && W(0).mag == 0, "mag %d", W(0).mag);
    }

    // ------------------------------------------------------------------ 9: grenade / melee / sprint cancel the reload
    {
        resetAll(); selectWeapon(0); setAmmo(0, 10, 90);
        press('R'); tick(30);
        bool was = W(0).reloading && !W(0).rl.committed;
        press('G'); tick(1);
        report("grenade throw cancels the reload (no ammo change)", was && !W(0).reloading && W(0).mag == 10 && W(0).reserve == 90 && grenades == 2,
               "mag %d reserve %d grenades %d", W(0).mag, W(0).reserve, grenades);
        tick(60);
        press('R'); tick(30);
        was = W(0).reloading;
        press('V'); tick(1);
        report("melee cancels the reload (no ammo change)", was && !W(0).reloading && W(0).mag == 10 && W(0).reserve == 90, "mag %d reserve %d", W(0).mag, W(0).reserve);
        tick(60);
        press('R'); tick(30);
        was = W(0).reloading;
        player.sprinting = true; tick(1);
        report("sprint start cancels the reload (no ammo change)", was && !W(0).reloading && W(0).mag == 10 && W(0).reserve == 90, "mag %d reserve %d", W(0).mag, W(0).reserve);
        player.sprinting = false; tick(5);
    }

    // ------------------------------------------------------------------ 10: cancelled reload leaves no floating mag
    {
        resetAll(); selectWeapon(0); setAmmo(0, 10, 90);
        press('R'); tick(1);
        WeaponState& w = W(0);
        float swapEnd = reloadPhaseStart(w.rl, RP_MAG_SWAP) + w.rl.dur[RP_MAG_SWAP];
        while (w.reloading && w.rl.t < swapEnd - 0.05f) tick(1);   // old mag already dropped, new one in hand
        int dropped = (int)droppedMags.size();
        press('2'); tick(1);
        press('1'); tick(1); tick(40);
        // after the cancel: gun shows its own seated magazine, exactly one drawable mag, exactly one prop in the world
        report("cancel after drop: 1 world prop, viewmodel mag back on the gun (not in hand)",
               dropped == 1 && (int)droppedMags.size() == 1 && vm.drawMag, "props %d drawMag %d", (int)droppedMags.size(), vm.drawMag);
        // seated magazine matrix must equal the model * seat (i.e. attached to the gun, not left over from the hand)
        tick(600);   // 10 s: the prop must be gone
        report("dropped magazine prop disappears after its lifetime", droppedMags.empty(), "props %d", (int)droppedMags.size());
    }

    // ------------------------------------------------------------------ 11: single huge frame (hitch) still commits exactly once
    {
        resetAll(); selectWeapon(3); setAmmo(3, 1, 20);
        press('R'); tick(1);
        tick(1, 30.0f);
        report("M24 reload finished by one huge dt: committed once", !W(3).reloading && W(3).mag == 3 && W(3).reserve == 18, "mag %d reserve %d", W(3).mag, W(3).reserve);
    }

    // ------------------------------------------------------------------ 12: random fuzz of inputs, invariants every tick
    {
        resetAll();
        Rng rng;
        for (int i = 0; i < 4; i++) setAmmo(i, WEAPONS[i].magSize / 2, WEAPONS[i].magSize * 2);
        selectWeapon(0);
        bool inv = true; int negative = 0, over = 0, grow = 0, silent = 0, ticks = 60000;
        int prevTot[WEAPON_COUNT];
        for (int i = 0; i < WEAPON_COUNT; i++) prevTot[i] = total(i);
        for (int n = 0; n < ticks; n++) {
            float r = rng.f();
            if (r < 0.010f) press('R');
            if (r > 0.010f && r < 0.014f) press('1' + (int)(rng.next() % 4));
            if (r > 0.014f && r < 0.016f) press('Q');
            if (r > 0.016f && r < 0.018f) press('G');
            if (r > 0.018f && r < 0.020f) press('V');
            if (r > 0.020f && r < 0.025f) player.sprinting = !player.sprinting;
            if (r > 0.025f && r < 0.030f) mouseDown[1] = !mouseDown[1];
            bool wasReloading[WEAPON_COUNT];
            for (int i = 0; i < WEAPON_COUNT; i++) wasReloading[i] = weapons[i].reloading;
            int cw = curWeapon;
            bool fireWanted = rng.f() < 0.6f;
            mouseDown[0] = fireWanted && (n / 400) % 3 == 0;      // bursts of firing
            mousePressed[0] = mouseDown[0] && rng.f() < 0.3f;
            if (grenades < 2) grenades = 3;
            tick(1, 1.0f / 60.0f);
            for (int i = 0; i < WEAPON_COUNT; i++) {
                WeaponState& w = weapons[i];
                if (w.mag < 0 || w.reserve < 0) negative++;
                if (w.mag > WEAPONS[i].magSize) over++;
                int t = total(i);
                if (t > prevTot[i]) grow++;
                // a total may only drop through a shot of the current weapon that was not reloading at the start of this tick
                if (t < prevTot[i] && !((i == cw || i == curWeapon) && mouseDown[0])) silent++;
                prevTot[i] = t;
            }
        }
        inv = negative == 0 && over == 0 && grow == 0 && silent == 0;
        report("fuzz 60000 ticks: never negative / over magSize / created / lost silently", inv,
               "neg %d over %d grow %d lostSilently %d", negative, over, grow, silent);
    }

    // ------------------------------------------------------------------ 13: pure logic guards
    {
        WeaponState w; w.mag = 0; w.reserve = 30;
        int a = reloadStart(w, 4);            // katana
        report("melee weapon cannot reload", a == 0 && !w.reloading, "ev %d", a);
        WeaponState l; l.mag = WEAPONS[6].magSize; l.reserve = 9;   // M320 holds 6 rounds now: the full-mag guard is the same rule
        int b = reloadStart(l, 6);            // launcher (kind 2)
        report("launcher cannot reload a full magazine", b == 0 && !l.reloading, "ev %d", b);
        WeaponState x; x.mag = 3; x.reserve = 20;
        reloadStart(x, 0);
        bool c1 = reloadCancel(x), c2 = reloadCancel(x);
        report("reloadCancel: true once, false when idle, ammo untouched", c1 && !c2 && x.mag == 3 && x.reserve == 20, "mag %d reserve %d", x.mag, x.reserve);
    }

    // ------------------------------------------------------------------ 13b: reload animation continuity (no hand / gun / mag pops)
    for (int wi = 0; wi < 4; wi++) for (int empty = 0; empty < 2; empty++) {
        resetAll(); selectWeapon(wi);
        setAmmo(wi, empty ? 0 : WEAPONS[wi].magSize / 2, WEAPONS[wi].magSize * 3);
        tick(90);   // let the pose settle
        press('R');
        Vec3 pHand, pGun, pMag; bool have = false;
        float maxHand = 0, maxGun = 0, maxRel = 0, maxRot = 0;
        Mat4 pHandM;
        bool prevInHand = false; Mat4 relPrev;
        for (int i = 0; i < 700 && (i == 0 || W(wi).reloading); i++) {
            tick(1);
            Vec3 h(vm.handM.m[12], vm.handM.m[13], vm.handM.m[14]);
            Vec3 g(vm.model.m[12], vm.model.m[13], vm.model.m[14]);
            if (have) {
                maxHand = std::max(maxHand, length(h - pHand));
                maxGun = std::max(maxGun, length(g - pGun));
                float dr = 0;   // rotation step of the hand: change of its axes
                for (int c = 0; c < 3; c++) dr = std::max(dr, length(Vec3(vm.handM.m[c * 4] - pHandM.m[c * 4], vm.handM.m[c * 4 + 1] - pHandM.m[c * 4 + 1], vm.handM.m[c * 4 + 2] - pHandM.m[c * 4 + 2])));
                maxRot = std::max(maxRot, dr);
                if (length(h - pHand) > 0.05f || dr > 0.14f)
                    logLine("[reloadtest]   spike w%d e%d phase %d t=%.3f/%.3f hand step %.3f rot step %.3f", wi, empty, W(wi).rl.phase, W(wi).rl.t, W(wi).rl.total, length(h - pHand), dr);
            }
            pHand = h; pGun = g; pHandM = vm.handM; have = true;
        }
        char nm[96];
        snprintf(nm, sizeof(nm), "%s %s reload animation continuous (no hand/gun pops)", WEAPONS[wi].name, empty ? "EMPTY" : "tactical");
        report(nm, maxHand < 0.05f && maxGun < 0.02f && maxRot < 0.14f, "max hand step*1000 %d gun step*1000 %d rot step*1000 %d", (int)(maxHand * 1000), (int)(maxGun * 1000), (int)(maxRot * 1000));
        (void)pMag; (void)maxRel; (void)prevInHand; (void)relPrev;
    }

    // ------------------------------------------------------------------ 14: viewmodel feel (springs, bob, wall, equip, landing)
    {
        resetAll(); selectWeapon(0); player.pos = Vec3(0, 0, 25); player.yaw = 0; player.pitch = 0;
        tick(120);
        // sway lags behind the view rotation (turn left => gun shifts right in view) and returns
        player.yaw += 0.10f; tick(1);
        float sx = vm.swayX, sry = vm.swayRY;
        tick(150);
        report("sway: turning left shifts/rotates the gun the opposite way, then recovers", sx > 0.01f && sry < -0.01f && std::fabs(vm.swayX) < 0.001f,
               "swayX*1000 %d swayRY*1000 %d after %d", (int)(sx * 1000), (int)(sry * 1000), (int)(vm.swayX * 1000));
        player.pitch += 0.06f; tick(1);
        float sy = vm.swayY; tick(150);
        report("sway: looking up drops the gun, then recovers", sy < -0.01f && std::fabs(vm.swayY) < 0.001f, "swayY*1000 %d", (int)(sy * 1000));

        // recoil: kick rises within a few frames then recovers smoothly; firing itself is instant (mag drops on the same tick)
        int m0 = W(0).mag;
        mouseDown[0] = true; tick(1); mouseDown[0] = false;
        bool instant = W(0).mag == m0 - 1;
        float k1 = vm.kickZ; tick(2); float k3 = vm.kickZ; float pk = k3;
        for (int i = 0; i < 6; i++) { tick(1); pk = std::max(pk, vm.kickZ); }
        tick(120);
        report("recoil: shot is instant, kick builds quickly and fully recovers", instant && pk > 0.01f && pk < 0.07f && std::fabs(vm.kickZ) < 0.0007f,
               "instant %d peak*1000 %d final*10000 %d", instant, (int)(pk * 1000), (int)(vm.kickZ * 10000));
        (void)k1;

        // landing dip
        player.landDip = 0.2f; tick(1);
        float ly = 0; for (int i = 0; i < 8; i++) { tick(1); ly = std::min(ly, vm.landY); }
        tick(120);
        report("landing impact dips the gun and recovers", ly < -0.01f && std::fabs(vm.landY) < 0.0005f, "dip*1000 %d", (int)(ly * 1000));
        player.landDip = 0;

        // sprint blend is continuous (no hard switch)
        player.sprinting = true; player.vel = Vec3(0, 0, -7.9f);
        float prev = vm.sprint, maxStep = 0; bool mono = true;
        for (int i = 0; i < 90; i++) { tick(1); maxStep = std::max(maxStep, std::fabs(vm.sprint - prev)); if (vm.sprint < prev - 1e-4f) mono = false; prev = vm.sprint; }
        report("sprint pose blends in smoothly", maxStep < 0.12f && vm.sprint > 0.97f && mono, "max step*1000 %d final*1000 %d", (int)(maxStep * 1000), (int)(vm.sprint * 1000));
        player.sprinting = false; tick(120);
        report("sprint pose blends out", vm.sprint < 0.02f, "final*1000 %d", (int)(vm.sprint * 1000));

        // walk bob: phase never jumps when the speed changes
        player.onGround = true; player.vel = Vec3(0, 0, -5.3f);
        float ph = vm.bobPhase, maxJump = 0, maxAmpStep = 0, pa = vm.bobAmp;
        for (int i = 0; i < 240; i++) {
            if (i == 80) player.vel = Vec3(0, 0, -2.0f);
            if (i == 160) player.vel = Vec3(0, 0, 0);
            tick(1);
            float hs = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
            float d = vm.bobPhase - ph; ph = vm.bobPhase;
            if (d < -1e-5f || d > 5.3f * DT * 1.45f * 1.01f) maxJump = 99;
            (void)hs;
            maxAmpStep = std::max(maxAmpStep, std::fabs(vm.bobAmp - pa)); pa = vm.bobAmp;
        }
        report("walk bob: phase continuous across speed changes, amplitude smoothed", maxJump < 1.0f && maxAmpStep < 0.06f && vm.bobAmp < 0.02f,
               "amp step*1000 %d final amp*1000 %d", (int)(maxAmpStep * 1000), (int)(vm.bobAmp * 1000));
        player.vel = Vec3(0, 0, 0); tick(60);

        // wall: pull back when a wall is 0.6 m ahead, release when it is gone
        float zFree = vm.model.m[14];
        colliders.push_back(AABB{Vec3(-6, 0, 24.0f), Vec3(6, 6, 24.4f)}); buildCollisionGrid();
        tick(60);
        float zWall = vm.model.m[14], wallBlend = vm.wall;
        colliders.clear(); buildCollisionGrid(); tick(60);
        float zBack = vm.model.m[14];
        report("wall: gun is pulled back / tilted near a wall and returns afterwards", wallBlend > 0.5f && zWall > zFree + 0.04f && std::fabs(zBack - zFree) < 0.005f && vm.wall < 0.02f,
               "blend*100 %d dz*1000 %d residual*1000 %d", (int)(wallBlend * 100), (int)((zWall - zFree) * 1000), (int)((zBack - zFree) * 1000));

        // equip: gun rises from below and settles without a pop
        selectWeapon(0); tick(80);
        float yRest = vm.model.m[13];
        press('2'); tick(1);
        float yStart = vm.model.m[13], yMin = yStart; bool noPop = true; float pyv = yStart;
        for (int i = 0; i < 100; i++) { tick(1); if (std::fabs(vm.model.m[13] - pyv) > 0.08f) noPop = false; pyv = vm.model.m[13]; yMin = std::min(yMin, vm.model.m[13]); }
        // after the switch the pistol is the current weapon: compare its own steady state
        float yPistol = vm.model.m[13];
        report("equip: weapon starts well below its rest height and settles", (yStart < yPistol - 0.20f) && noPop && std::fabs(vm.model.m[13] - yPistol) < 0.002f,
               "start-rest*1000 %d", (int)((yStart - yPistol) * 1000));
        (void)yRest; (void)yMin;

        // muzzle comes out of the viewmodel matrix: in front of the camera, offset sideways/down in hip-fire
        selectWeapon(0); tick(60);
        Vec3 mz = vmToWorld(vm.muzzleV), cp = cameraPos();
        float fwdD = dot(mz - cp, cameraForward());
        report("muzzle position is derived from the viewmodel matrix (in front of the camera)", fwdD > 0.8f && fwdD < 2.5f && length(mz - cp) < 2.6f,
               "forward dist*100 %d", (int)(fwdD * 100));
    }

    // ------------------------------------------------------------------ 15: aim down sights / scope
    {
        // transition time, eased and fixed (0.18 - 0.28 s) for every weapon, both ways
        bool timesOk = true; int tIn[4] = {0}, tOut[4] = {0};
        for (int wi = 0; wi < 4; wi++) {
            resetAll(); selectWeapon(wi); player.pos = Vec3(0, 0, 25); tick(30);
            mouseDown[1] = true; int n = 0;
            while (adsT < 0.999f && n < 120) { tick(1); n++; }
            tIn[wi] = (int)(n * DT * 1000);
            mouseDown[1] = false; int m = 0;
            while (adsT > 0.001f && m < 120) { tick(1); m++; }
            tOut[wi] = (int)(m * DT * 1000);
            if (n * DT < 0.17f || n * DT > 0.29f || m * DT > 0.29f || m == 0) timesOk = false;
        }
        report("ADS in/out takes 0.18-0.28 s per weapon (M4/G22/M134/M24 ms in)", timesOk, "%d %d %d %d", tIn[0], tIn[1], tIn[2], tIn[3]);

        // zoom FOV follows the same eased value as the gun pose
        resetAll(); selectWeapon(0); tick(30); mouseDown[1] = true; tick(40);
        bool fovFull = std::fabs(std::tan(deg2rad(currentFov())*.5f) / std::tan(deg2rad(80.f)*.5f) - 1.f/3.f) < 0.005f;
        mouseDown[1] = false; tick(40);
        report("FOV zooms to the weapon's ADS FOV and back (M4)", fovFull && std::fabs(currentFov() - 80.0f) < 0.5f, "full %d", (int)currentFov());

        // sensitivity scales only with the FOV ratio
        auto sensAt = [&](int wi, bool wheel) {
            resetAll(); selectWeapon(wi); tick(30); mouseDown[1] = true; tick(90);
            if (wheel) { vm.zoomStep = 1; tick(90); }
            fovNow = currentFov();
            float r = sensScale();
            mouseDown[1] = false; tick(60); fovNow = currentFov();
            return r;
        };
        float s0 = (resetAll(), selectWeapon(0), tick(30), fovNow = currentFov(), sensScale());
        float sM4 = sensAt(0, false), sM24 = sensAt(3, false), sM24x = sensAt(3, true);
        float eM4 = 1.0f / 3.0f;
        float eM24 = std::tan(deg2rad(WEAPONS[3].adsFov) * 0.5f) / std::tan(deg2rad(40.0f));
        report("mouse sensitivity = FOV ratio (hip 1.0, M4 ADS, M24 4x, M24 8x)",
               std::fabs(s0 - 1.0f) < 0.01f && std::fabs(sM4 - eM4) < 0.02f && std::fabs(sM24 - eM24) < 0.01f && std::fabs(sM24x - eM24 * 0.5f * 1.0f) < 0.03f,
               "x1000: %d %d %d %d", (int)(s0 * 1000), (int)(sM4 * 1000), (int)(sM24 * 1000), (int)(sM24x * 1000));

        // scope only on the M24, enters late in the transition, hides gun / reticle state, leaves on release
        resetAll(); selectWeapon(0); tick(30); mouseDown[1] = true; tick(40);
        bool m4NoScope = !vm.scoped && scopeFade < .001f;      // M4: physical optic stays on the gun
    resetAll(); selectWeapon(1); tick(30); mouseDown[1] = true; tick(40);
    m4NoScope = m4NoScope && !vm.scoped && scopeFade == 0.0f;                  // pistol: irons, never a lens
        resetAll(); selectWeapon(3); tick(30);
        mouseDown[1] = true; bool early = true, entered = false; float prevFade = 0, maxJump = 0;
        for (int i = 0; i < 60; i++) {
            tick(1);
            if (vm.scoped && adsCurve(adsT) < 0.77f) early = false;
            if (vm.scoped) entered = true;
            maxJump = std::max(maxJump, std::fabs(scopeFade - prevFade)); prevFade = scopeFade;
        }
        bool inOk = entered && early && scopeFade > 0.99f && maxJump < 0.35f;
        mouseDown[1] = false; for (int i = 0; i < 40; i++) tick(1);
        report("scope: M24 only, enters at ~78% of the transition, fades in/out without a hard cut",
               m4NoScope && inOk && !vm.scoped && scopeFade < 0.01f, "m4 %d in %d fade*100 %d", m4NoScope, inOk, (int)(scopeFade * 100));

        // shot from the scope: no latency, scope drops for the bolt cycle and comes back while RMB is held
        resetAll(); selectWeapon(3); tick(30); mouseDown[1] = true; tick(50);
        bool wasScoped = vm.scoped; int mg = W(3).mag;
        mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
        bool instantShot = W(3).mag == mg - 1;
        tick(1);
        bool dropped = !vm.scoped;
        float tBack = -1;
        for (int i = 0; i < 180; i++) { tick(1); if (vm.scoped && tBack < 0) tBack = i * DT; }
        report("scope: shot is instant, bolt cycle drops the scope view and it re-enters (RMB still held)",
               wasScoped && instantShot && dropped && tBack > 0.3f && tBack < 1.1f, "instant %d dropped %d back after %d ms", instantShot, dropped, (int)(tBack * 1000));
        mouseDown[1] = false; tick(60);

        // ADS is cancelled smoothly by reload and by a weapon switch; firing is never delayed by ADS progress
        resetAll(); selectWeapon(3); setAmmo(3, 1, 30); tick(30); mouseDown[1] = true; tick(50);   // M24 mag is 3 now: start below full
        press('R'); tick(1);
        bool cancelled = !aiming && W(3).reloading;
        float prevA = adsT; bool smooth = true; int n2 = 0;
        while (adsT > 0.001f && n2 < 60) { tick(1); if (prevA - adsT > 0.3f) smooth = false; prevA = adsT; n2++; }
        report("reload cancels ADS smoothly (scope drops, no jump)", cancelled && smooth && n2 > 2 && scopeFade < 0.01f, "steps %d", n2);
        resetAll(); selectWeapon(3); tick(30); mouseDown[1] = true; tick(50);
        press('1'); tick(1);
        float f1 = scopeFade; tick(3); float f2 = scopeFade;
        for (int i = 0; i < 20; i++) tick(1);
        report("weapon switch from the scope: scope fades out in a few frames", f1 > 0.5f && f2 < f1 && scopeFade < 0.01f, "fade %d -> %d", (int)(f1 * 100), (int)(f2 * 100));
        resetAll(); selectWeapon(0); tick(30); mouseDown[1] = true; tick(2);
        mg = W(0).mag; mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false; mouseDown[1] = false;
        report("ADS never delays firing (shot fires on the first frame of the ADS transition)", W(0).mag == mg - 1, "mag %d", W(0).mag);

        // hold breath: Shift drains the reserve while scoped, locks out at 0, recovers; sway reduced while held
        resetAll(); selectWeapon(3); tick(30); mouseDown[1] = true; tick(50);
        keys[VK_SHIFT] = true; tick(60);
        float b1 = vm.breath; float k1 = vm.breathK;
        tick(220);
        bool locked = vm.breathLock > 0.0f || vm.breath <= 0.001f;
        keys[VK_SHIFT] = false; tick(600);
        report("hold breath (Shift): drains, reduces sway, locks out, recovers", b1 < 0.9f && k1 < 0.5f && locked && vm.breath > 0.95f,
               "after1s %d k %d locked %d final %d", (int)(b1 * 100), (int)(k1 * 100), locked, (int)(vm.breath * 100));
        mouseDown[1] = false; tick(60);
    }

    // ------------------------------------------------------------------ 16: new weapons, auto reload, shells, launcher, pickups
    {
        report("weapon table: 10 weapons, new ones present", WEAPON_COUNT == 10 && WEAPONS[7].magSize == 40 && WEAPONS[8].magSize == 30 && WEAPONS[9].magSize == 7 &&
               WEAPONS[7].automatic && !WEAPONS[9].automatic, "count %d", WEAPON_COUNT);

        // every weapon: pose stays finite through idle, ADS, reload (both kinds), sprint
        bool finite = true; int badW = -1;
        for (int wi = 0; wi < WEAPON_COUNT && finite; wi++) {
            for (int mode = 0; mode < 3 && finite; mode++) {
                resetAll(); selectWeapon(wi); setAmmo(wi, mode == 1 ? 0 : WEAPONS[wi].magSize / 2, 200); tick(20);
                if (mode == 0) mouseDown[1] = true;
                if (mode == 1) press('R');
                if (mode == 2) { player.sprinting = true; player.vel = Vec3(0, 0, -7.9f); }
                for (int i = 0; i < 400; i++) {
                    tick(1);
                    for (int k = 0; k < 16; k++) if (!std::isfinite(vm.model.m[k]) || !std::isfinite(vm.handM.m[k]) || !std::isfinite(vm.magM.m[k])) finite = false;
                }
                if (!finite) badW = wi;
                mouseDown[1] = false; player.sprinting = false;
            }
        }
        report("all 10 weapons: viewmodel matrices finite in idle / ADS / reload / sprint", finite, "bad weapon %d", badW);

        // number keys: 1..9 and 0 select every weapon
        bool keysOk = true;
        for (int i = 0; i < WEAPON_COUNT; i++) {
            resetAll(); selectWeapon(i == 0 ? 1 : 0);
            press(i < 9 ? (char)('1' + i) : '0'); tick(1);
            if (curWeapon != i) keysOk = false;
        }
        report("keys 1-9 and 0 select all weapons", keysOk, "last cur %d", curWeapon);

        // ---- auto reload
        resetAll(); selectWeapon(0); setAmmo(0, 2, 60); tick(30);
        int starts = 0; bool prevR = false; int tot0 = total(0);
        mousePressed[0] = true; mouseDown[0] = true; tick(1);            // bang 1
        mouseDown[0] = false;
        for (int i = 0; i < 200; i++) {
            if (i == 6) { mousePressed[0] = true; mouseDown[0] = true; }   // bang 2 empties the magazine
            else if (i == 7) { mouseDown[0] = false; }
            tick(1);
            if (W(0).reloading && !prevR) starts++;
            prevR = W(0).reloading;
        }
        report("auto reload: starts once after the last shot, mag full, ammo conserved",
               starts == 1 && W(0).mag == 30 && !W(0).reloading && total(0) == tot0 - 2, "starts %d mag %d total %d", starts, W(0).mag, total(0));

        resetAll(); selectWeapon(0); setAmmo(0, 1, 0); tick(30);
        mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false; tick(90);
        report("auto reload: no reserve = no reload (gun stays empty)", !W(0).reloading && W(0).mag == 0 && W(0).reserve == 0, "mag %d", W(0).mag);

        {   // delay of ~0.25 s
            resetAll(); selectWeapon(0); setAmmo(0, 1, 60); tick(30);
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            float t = 0; while (!W(0).reloading && t < 2.0f) { tick(1); t += DT; }
            report("auto reload: waits about 0.25 s after the empty shot", t > 0.2f && t < 0.45f, "ms %d", (int)(t * 1000));
        }
        {   // switch cancels it cleanly, switching back reloads again, ammo conserved
            resetAll(); selectWeapon(0); setAmmo(0, 1, 60); tick(30);
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            while (!W(0).reloading) tick(1);
            tick(20);
            press('2'); tick(1);
            bool cancelled = !W(0).reloading && W(0).mag == 0 && W(0).reserve == 60;
            tick(60);
            bool stayed = !W(0).reloading && W(0).mag == 0;       // not reloading in the background
            press('1'); tick(1);
            float t = 0; while (!W(0).reloading && t < 2.0f) { tick(1); t += DT; }
            while (W(0).reloading) tick(1);
            report("auto reload: weapon switch cancels it; switching back reloads again, no ammo lost",
                   cancelled && stayed && t < 1.0f && W(0).mag == 30 && W(0).reserve == 30, "cancelled %d stayed %d mag %d res %d", cancelled, stayed, W(0).mag, W(0).reserve);
        }
        {   // sprinting does not start it (no flicker), it starts when the sprint ends
            resetAll(); selectWeapon(0); setAmmo(0, 0, 60); player.sprinting = true; tick(60);
            bool held = !W(0).reloading;
            player.sprinting = false; tick(30);
            report("auto reload: not while sprinting, starts afterwards", held && W(0).reloading, "held %d", held);
        }
        {   // fire pressed on an empty gun: one dry click, reload begins at once
            resetAll(); selectWeapon(0); setAmmo(0, 0, 60); player.sprinting = true; tick(2); player.sprinting = false;
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            report("fire on an empty gun with reserve: dry click, then the reload starts immediately", W(0).reloading, "reloading %d", W(0).reloading);
        }

        // ---- shotgun: shell-by-shell reload
        {
            resetAll(); selectWeapon(5); setAmmo(5, 0, 30); tick(20);
            press('R'); tick(1);
            int prev = W(5).mag, steps = 0; float firstT = -1, t = 0; bool mono = true;
            while (W(5).reloading && t < 12.0f) {
                tick(1); t += DT;
                if (W(5).mag != prev) { if (W(5).mag != prev + 1) mono = false; steps++; if (firstT < 0) firstT = t; prev = W(5).mag; }
            }
            report("SPAS reload: 7 shells one at a time (+1 each), total conserved, ~0.5 s per shell",
                   steps == 7 && mono && W(5).mag == 7 && W(5).reserve == 23 && firstT > 0.65f && firstT < 0.95f && t > 4.0f && t < 5.0f,
                   "steps %d first %d ms total %d ms", steps, (int)(firstT * 1000), (int)(t * 1000));
            // fire interrupts it and keeps the loaded shells
            resetAll(); selectWeapon(5); setAmmo(5, 1, 30); tick(20);
            press('R'); tick(1);
            float t2 = 0; while (W(5).mag < 4 && t2 < 6.0f) { tick(1); t2 += DT; }
            int loaded = W(5).mag, resBefore = W(5).reserve;
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            report("SPAS: firing interrupts shell loading, loaded shells are kept",
                   !W(5).reloading && loaded >= 4 && W(5).mag == loaded - 1 && W(5).reserve == resBefore, "loaded %d mag %d res %d", loaded, W(5).mag, W(5).reserve);
            // switch interrupts it too
            resetAll(); selectWeapon(5); setAmmo(5, 0, 30); tick(20);
            press('R'); tick(1);
            t2 = 0; while (W(5).mag < 2 && t2 < 4.0f) { tick(1); t2 += DT; }
            press('1'); tick(1);
            report("SPAS: weapon switch interrupts shell loading, shells kept, total conserved",
                   !W(5).reloading && W(5).mag >= 2 && W(5).mag + W(5).reserve == 30, "mag %d res %d", W(5).mag, W(5).reserve);
            // pump: no second shot before the rack finished
            resetAll(); selectWeapon(5); setAmmo(5, 7, 30); tick(20);
            mousePressed[0] = true; mouseDown[0] = true; tick(1);
            int m1 = W(5).mag; bool blocked = true;
            for (int i = 0; i < 40; i++) { mousePressed[0] = true; mouseDown[0] = true; tick(1); if (W(5).mag != m1) blocked = false; }
            mouseDown[0] = false;
            report("SPAS: cannot fire again during the pump rack", blocked && m1 == 6, "mag %d", W(5).mag);
            // pellets: aim at the torso, so the check does not depend on a random head-height pellet grazing the skull
            resetAll(); selectWeapon(5); setAmmo(5, 7, 30); player.pos = Vec3(0, 0, 25); player.yaw = 0; player.pitch = -.09f; mouseDown[1] = true; tick(30);
            enemies.clear(); Enemy e; e.pos = Vec3(0, 0, 19); e.passive = true; e.health = e.maxHealth = 400; enemies.push_back(e);
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            float dmg = 400.0f - enemies[0].health;
            report("SPAS: pellet spread hits an enemy at 6 m for several pellets (13 dmg each)", dmg >= 3 * 13.0f * 0.6f && dmg <= 9 * 13.0f + 1.0f, "damage %d", (int)dmg);
            enemies.clear();
        }

        // ---- M320 launcher
        {
            resetAll(); selectWeapon(6); setAmmo(6, 1, 9); player.pos = Vec3(0, 0, 25); player.yaw = 0; player.pitch = 0; tick(30);
            enemies.clear(); Enemy e; e.pos = Vec3(0, 0, -5); e.passive = true; e.health = e.maxHealth = 1000; enemies.push_back(e);
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            bool spawned = grenadesList.size() == 1 && grenadesList[0].impact && W(6).mag == 0;
            int n = 0;
            while (!grenadesList.empty() && n < 400) { updateGrenades(DT); n++; }
            float hurt = 1000.0f - enemies[0].health;
            report("M320: fires an arcing impact grenade that detonates and hurts an enemy at 30 m",
                   spawned && grenadesList.empty() && hurt > 50.0f && n < 200, "spawned %d dmg %d frames %d", spawned, (int)hurt, n);
            enemies.clear();
            int st = 0; bool pr = false;
            for (int i = 0; i < 400; i++) { tick(1); if (W(6).reloading && !pr) st++; pr = W(6).reloading; }
            report("M320: auto reload after the shot loads the round (ammo conserved)", st == 1 && W(6).mag == 6 && W(6).reserve == 3 && !W(6).reloading, "starts %d mag %d res %d", st, W(6).mag, W(6).reserve);
            // close wall: explosion near the player hurts the player
            resetAll(); selectWeapon(6); setAmmo(6, 1, 9); player.pos = Vec3(0, 0, 25); player.yaw = 0; player.pitch = 0; tick(30);
            colliders.clear(); colliders.push_back(AABB{Vec3(-8, 0, 21), Vec3(8, 6, 22)}); buildCollisionGrid();
            float hp0 = player.health;
            mousePressed[0] = true; mouseDown[0] = true; tick(1); mouseDown[0] = false;
            n = 0; while (!grenadesList.empty() && n < 200) { updateGrenades(DT); n++; }
            colliders.clear(); buildCollisionGrid();
            report("M320: explosion at a wall 3 m away hurts the player (self damage)", player.health < hp0 - 10.0f, "hp %d -> %d", (int)hp0, (int)player.health);
        }

        // ---- ammo pickups / start loadout cover the new weapons
        {
            resetAll();
            for (int i = 0; i < WEAPON_COUNT; i++) W(i).reserve = 0;
            Pickup pk; pk.pos = player.pos; pk.type = 0; pk.life = 10.0f; pickups.clear(); pickups.push_back(pk);
            updatePickups(DT);
            bool ok = true;
            for (int i = 0; i < WEAPON_COUNT; i++) if (WEAPONS[i].magSize > 0 && W(i).reserve <= 0) ok = false;
            report("ammo pickup refills reserves of all weapons incl. SPAS, M320, MP7, AK-47, Deagle", ok, "spas %d m320 %d mp7 %d ak %d", W(5).reserve, W(6).reserve, W(7).reserve, W(8).reserve);
            bool start = true;
            resetAll();
            for (int i = 0; i < WEAPON_COUNT; i++) if (W(i).mag != WEAPONS[i].magSize || W(i).reserve != WEAPONS[i].startReserve) start = false;
            report("start loadout covers all weapons", start, "ok %d", start);
        }
    }

    // ---- combat feedback (hud_fx.cpp): armor, regen rule, combo, damage numbers, kill feed, accuracy
    {
        resetAll(); gameMode = MODE_SURVIVAL; enemies.clear(); hfx.dbg = 0;
        // armor soaks 60% of a hit until it runs out
        player.armor = 100.0f; player.health = 100.0f;
        damagePlayer(50.0f, player.pos + Vec3(0, 0, -5));
        report("armor: 50 dmg hit with a full vest costs 20 HP and 30 vest points", std::fabs(player.health - 80.0f) < 0.01f && std::fabs(player.armor - 70.0f) < 0.01f, "hp %d armor %d", (int)player.health, (int)player.armor);
        player.armor = 10.0f; player.health = 100.0f;
        damagePlayer(50.0f, player.pos + Vec3(0, 0, -5));
        report("armor: a nearly empty vest absorbs only what it has left (10 pts), the rest hurts", std::fabs(player.health - 60.0f) < 0.01f && player.armor <= 0.01f, "hp %d armor %d", (int)player.health, (int)player.armor);
        player.armor = 0.0f; player.health = 100.0f;
        damagePlayer(25.0f, player.pos + Vec3(0, 0, -5));
        report("armor: without a vest the full damage lands", std::fabs(player.health - 75.0f) < 0.01f, "hp %d", (int)player.health);
        report("damage direction arcs are recorded and merge when the attacker stays in the same direction", dmgInds.size() == 1, "arcs %d", (int)dmgInds.size());
        // regen rule per mode
        resetAll(); gameMode = MODE_SURVIVAL; player.health = 30.0f; player.lastDamage = 6.0f;
        for (int i = 0; i < 60; i++) updateHealthRegen(DT);
        report("regen: survival keeps the legacy rule (5 s delay, fast, up to 100)", player.health > 40.0f, "hp %d", (int)player.health);
        for (int i = 0; i < 60 * 8; i++) updateHealthRegen(DT);
        report("regen: legacy rule reaches full health", player.health >= 99.9f, "hp %d", (int)player.health);
        resetAll(); gameMode = MODE_ZOMBIE; player.health = 30.0f; player.lastDamage = 6.0f;
        for (int i = 0; i < 60; i++) updateHealthRegen(DT);
        report("regen: zombie waits 10 s after the last hit", std::fabs(player.health - 30.0f) < 0.01f, "hp %d", (int)player.health);
        player.lastDamage = 11.0f;
        for (int i = 0; i < 60 * 3; i++) updateHealthRegen(DT);
        report("regen: zombie regenerates slowly after the delay", player.health > 35.0f && player.health < 50.0f, "hp %d", (int)player.health);
        for (int i = 0; i < 60 * 30; i++) updateHealthRegen(DT);
        report("regen: zombie regen stops at 60%", std::fabs(player.health - 60.0f) < 0.01f, "hp %d", (int)player.health);
        gameMode = MODE_SURVIVAL;
        // damage numbers stack, kill feed, combo multiplier, accuracy
        resetAll(); enemies.clear();
        Enemy a; a.pos = Vec3(0, 0, 10); a.passive = true; a.health = a.maxHealth = 1000; a.netId = 901; a.armorMul = 1.0f; enemies.push_back(a);
        creditKill = true;
        damageEnemy(enemies[0], 20.0f, false, Vec3(0, 1.4f, 10));
        damageEnemy(enemies[0], 20.0f, false, Vec3(0, 1.4f, 10));
        report("damage numbers: two quick hits on one target stack into one number", hfx.nums.size() == 1 && std::fabs(hfx.nums[0].amount - 40.0f) < 0.5f, "numbers %d amount %d", (int)hfx.nums.size(), hfx.nums.empty() ? 0 : (int)hfx.nums[0].amount);
        report("hit marker pops on a hit", hfx.hmT > 0.0f && !hfx.hmKill, "t %d", (int)(hfx.hmT * 100));
        enemies.clear();
        wave = 1; score = 0; hfx.combo = 0; hfx.streak = 0; hfx.lastKillTime = -99.0f;
        // (lethal damageEnemy builds GL meshes, so the kill bookkeeping is driven directly here)
        Enemy b; b.pos = Vec3(0, 0, 10); b.netId = 902; b.faceId = 6;
        float t0 = gameTime;
        int g1 = hudFxKillScore(false);
        hudFxEnemyHit(b, 50.0f, false, Vec3(0, 1.4f, 10), true, true);
        gameTime = t0 + 1.0f;
        int g2 = hudFxKillScore(false);
        hudFxEnemyHit(b, 50.0f, true, Vec3(0, 1.4f, 10), true, true);
        report("combo: first kill 105 points, second kill inside 4 s is x1.1 (115.5 rounds to 116)", g1 == 105 && g2 == 116, "first %d second %d", g1, g2);
        report("combo: a double kill banner is queued", !hfx.banners.empty() && hfx.banners[0].text == "DOUBLE KILL", "banners %d", (int)hfx.banners.size());
        report("kill feed records both kills, newest first, with the headshot flag", hfx.killFeed.size() == 2 && hfx.killFeed[0].byYou && hfx.killFeed[0].head && !hfx.killFeed[1].head, "entries %d", (int)hfx.killFeed.size());
        report("kill hit marker is the red kill variant", hfx.hmKill && hfx.hmT > 0.3f, "kill %d", hfx.hmKill);
        gameTime = t0 + 10.0f;
        int g3 = hudFxKillScore(true);
        report("combo resets after the 4 s window (headshot kill = 150 + wave bonus 5)", g3 == 155 && hfx.combo == 1, "gain %d combo %d", g3, hfx.combo);
        hfx.streak = 0; hfx.banners.clear();
        for (int i = 0; i < 5; i++) { gameTime += 1.0f; hudFxKillScore(false); }
        report("kill streak 5 raises a KILLING SPREE banner", hfx.streak == 5 && hfx.banners[0].text == "KILLING SPREE", "streak %d", hfx.streak);
        enemies.clear();
        hfx.stats.shotsFired = 1; hfx.stats.shotsHit = 0; hfx.lastHitShot = -1;
        hudFxBulletHit(); hudFxBulletHit(); hudFxBulletHit();
        report("accuracy: nine pellets of one blast count as one hit", hfx.stats.shotsHit == 1 && accuracyPct() == 100, "hits %d acc %d", hfx.stats.shotsHit, accuracyPct());
        // pickups: vest grants armor, full vest does not waste the pickup
        resetAll(); pickups.clear();
        Pickup v; v.pos = player.pos; v.type = 3; v.armor = ARMOR_VEST; v.life = 10.0f; pickups.push_back(v);
        updatePickups(DT);
        report("armor vest pickup grants vest points", std::fabs(player.armor - ARMOR_VEST) < 0.01f && pickups.empty(), "armor %d left %d", (int)player.armor, (int)pickups.size());
        player.armor = 100.0f; pickups.push_back(v);
        updatePickups(DT);
        report("armor vest is left on the ground when the vest is already full", pickups.size() == 1, "left %d", (int)pickups.size());
        pickups.clear();
    }

    // M4 action: last-round hold-open, timed bolt-release tap, and a separate tactical reload.
    {
        bool savedAutoReload = g_set.autoReload;
        g_set.autoReload = false;
        resetAll(); selectWeapon(0); setAmmo(0, 0, 90); tick(30);
        report("M4 empty magazine holds the bolt carrier open", vm.slideBack > .060f,
               "carrier travel mm %d", (int)(vm.slideBack * 1000));
        press('R'); tick(1);
        bool openBeforeRelease = true, seatedBeforeRelease = false, sawRelease = false;
        int releases = 0; bool wasOpen = vm.slideBack > .020f;
        for (int i = 0; i < 300 && W(0).reloading; i++) {
            tick(1);
            const ReloadState& r = W(0).rl;
            if (W(0).reloading && r.phase < RP_CHARGE && vm.slideBack < .060f) openBeforeRelease = false;
            if (W(0).mag == 30 && vm.slideBack > .060f) seatedBeforeRelease = true;
            bool open = vm.slideBack > .020f;
            if (wasOpen && !open) { releases++; sawRelease = r.phase == RP_CHARGE; }
            wasOpen = open;
        }
        report("M4 empty reload seats the magazine before one bolt-release tap",
               openBeforeRelease && seatedBeforeRelease && sawRelease && releases == 1 && vm.slideBack < .001f && W(0).mag == 30 && total(0) == 90,
               "held %d seated %d releases %d magazine %d", openBeforeRelease, seatedBeforeRelease, releases, W(0).mag);

        resetAll(); selectWeapon(0); setAmmo(0, 12, 60); tick(30); press('R'); tick(1);
        bool stayedClosed = vm.slideBack < .001f;
        for (int i = 0; i < 300 && W(0).reloading; i++) { tick(1); stayedClosed = stayedClosed && vm.slideBack < .001f; }
        report("M4 tactical reload leaves the action closed", stayedClosed && W(0).mag == 30 && total(0) == 72,
               "closed %d magazine %d", stayedClosed, W(0).mag);

        resetAll(); selectWeapon(0); setAmmo(0, 3, 0); tick(30);
        mouseDown[0] = true; tick(1); mouseDown[0] = false;
        float cycleMax = 0;
        for (int i = 0; i < 8; i++) { tick(1); cycleMax = std::max(cycleMax, vm.slideBack); }
        report("M4 bolt carrier cycles after firing and returns closed", cycleMax > .040f && vm.slideBack < .001f && W(0).mag == 2,
               "peak travel mm %d magazine %d", (int)(cycleMax * 1000), W(0).mag);
        setAmmo(0, 1, 0); mouseDown[0] = true; tick(1); mouseDown[0] = false; tick(8);
        report("M4 final shot locks the action open", W(0).mag == 0 && vm.slideBack > .060f,
               "magazine %d carrier travel mm %d", W(0).mag, (int)(vm.slideBack * 1000));
        selectWeapon(7); tick(30);
        report("M4 bolt animation does not carry over to another weapon", vm.slideBack < .001f,
               "carrier travel mm %d", (int)(vm.slideBack * 1000));
        g_set.autoReload = savedAutoReload;
    }

    // Running stays tied to footfalls and actual movement, with a calm camera and smooth exits.
    {
        resetAll(); selectWeapon(0); gameTime = 0;
        player.sprinting = true; player.vel = Vec3(0, 0, -7.9f); tick(90);
        float minX = 99, maxX = -99, minY = 99, maxY = -99, cameraMotion = 0;
        bool synced = true; Vec3 aim = cameraForward(false);
        for (int i = 0; i < 120; i++) {
            tick(1);
            minX = std::min(minX, vm.model.m[12]); maxX = std::max(maxX, vm.model.m[12]);
            minY = std::min(minY, vm.model.m[13]); maxY = std::max(maxY, vm.model.m[13]);
            cameraMotion = std::max(cameraMotion, length(cameraPos() - player.pos - Vec3(0, player.eye, 0)));
            synced = synced && std::fabs(vm.bobPhase - player.bobPhase) < .0001f;
        }
        report("running: weapon stride shares the footstep phase", synced && maxX - minX > .035f && maxY - minY > .020f,
               "side travel mm %d vertical travel mm %d", (int)((maxX - minX) * 1000), (int)((maxY - minY) * 1000));
        report("running: camera motion is bounded and aiming direction is unchanged", cameraMotion < .04f && length(cameraForward(false) - aim) < .0001f,
               "maximum camera travel mm %d", (int)(cameraMotion * 1000));
        player.vel = Vec3(0, 0, 0); tick(90);
        report("running: holding sprint against a wall does not pump the arms", vm.sprint < .001f && vm.bobAmp < .002f && player.camBob < .001f,
               "sprint blend*1000 %d camera bob*1000 %d", (int)(vm.sprint * 1000), (int)(player.camBob * 1000));

        player.vel = Vec3(0, 0, -7.9f); tick(60);
        player.onGround = false; float takeoffPhase = player.bobPhase; tick(60);
        report("running: airborne movement fades the stride without advancing footsteps", std::fabs(player.bobPhase - takeoffPhase) < .0001f && vm.bobAmp < .02f && player.camBob < .001f,
               "arm amplitude*1000 %d", (int)(vm.bobAmp * 1000));
        player.onGround = true; tick(30);
        report("running: landing resumes the existing stride", player.bobPhase > takeoffPhase && vm.sprint > .8f && vm.bobAmp > 1.0f);
        player.sprinting = false; mouseDown[1] = true; tick(45);
        report("running: aiming returns the weapon to its sight line", vm.sprint < .001f && adsT > .99f);

        struct RunSample { Mat4 pose; float phase, cameraBob; };
        auto sampleRun = [&](float dt) {
            resetAll(); selectWeapon(0); gameTime = 0;
            player.sprinting = true; player.vel = Vec3(0, 0, -7.9f);
            tick((int)std::lround(2.0f / dt), dt);
            return RunSample{vm.model, player.bobPhase, player.camBob};
        };
        RunSample a = sampleRun(1.0f / 30.0f), b = sampleRun(1.0f / 60.0f), c = sampleRun(1.0f / 144.0f);
        float poseDiff = 0;
        for (int k = 0; k < 16; k++) poseDiff = std::max(poseDiff, std::max(std::fabs(a.pose.m[k] - b.pose.m[k]), std::fabs(c.pose.m[k] - b.pose.m[k])));
        report("running: 30 / 60 / 144 FPS keep matching stride and pose", poseDiff < .004f && std::fabs(a.phase - c.phase) < .001f && std::fabs(a.cameraBob - c.cameraBob) < .001f,
               "maximum pose difference*100000 %d", (int)(poseDiff * 100000));
    }

    // Mounted optics must have a clear aperture and align with the real aiming axis.
    for (int opticWeapon : {0, 7}) {
        MeshBuilder mp7[VMM_COUNT];
        buildWeaponModel(opticWeapon, mp7);
        auto blocked = [&](float x, float y) {
            Vec3 origin(x, y, opticWeapon == 0 ? -.34f : -.18f), direction(0, 0, -1);
            for (const MeshBuilder& mesh : mp7) for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                Vec3 a = mesh.vertices[mesh.indices[i]].pos;
                Vec3 ab = mesh.vertices[mesh.indices[i + 1]].pos - a;
                Vec3 ac = mesh.vertices[mesh.indices[i + 2]].pos - a;
                Vec3 p = cross(direction, ac);
                float det = dot(ab, p);
                if (std::fabs(det) < 1e-9f) continue;
                Vec3 delta = origin - a;
                float u = dot(delta, p) / det;
                if (u < 0 || u > 1) continue;
                Vec3 q = cross(delta, ab);
                float v = dot(direction, q) / det, t = dot(ac, q) / det;
                if (v >= 0 && u + v <= 1 && t > 0 && t < (opticWeapon == 0 ? .35f : .23f)) return true;
            }
            return false;
        };
        float axis=opticWeapon == 0 ? .150f : .087f;
        float edge=opticWeapon == 0 ? .029f : .020f;
        report(opticWeapon == 0 ? "M4 3x optic has a clear centre and surrounding sight picture" : "MP7 optic has an unobstructed centre and surrounding sight picture",
               !blocked(0,axis) && !blocked(edge,axis) && !blocked(-edge,axis) && !blocked(0,axis+edge) && !blocked(0,axis-edge));
        resetAll(); selectWeapon(opticWeapon); tick(30); mouseDown[1] = true; tick(60);
        Vec3 sight = vm.model.transformPoint(Vec3(0,axis,opticWeapon == 0 ? -.5f : -.30f));
        report(opticWeapon == 0 ? "M4 physical optic stays aligned with no full-screen scope mask" : "MP7 red-dot bore aligns with the aiming direction without a scope mask",
               adsT > .99f && !vm.scoped && scopeFade < .001f && std::fabs(sight.x) < .002f && std::fabs(sight.y) < .002f && sight.z < -.20f,
               "sight offset x/y mm %d/%d", (int)(sight.x * 1000), (int)(sight.y * 1000));
    }

    {
        float savedFov=g_set.fov;
        bool magnification=true;
        for(float base : {60.f,80.f,110.f}) {
            resetAll(); selectWeapon(0); g_set.fov=base; tick(90);
            mouseDown[1]=true; tick(90);
            float ratio=std::tan(deg2rad(base)*.5f)/std::tan(deg2rad(currentFov())*.5f);
            magnification=magnification && std::fabs(ratio-3.f)<.015f && !vm.scoped && scopeFade<.001f;
        }
        g_set.fov=savedFov;
        report("M4 mounted optic provides 3x magnification at 60 / 80 / 110 hip FOV",magnification);
        setAmmo(0,14,90); startReload(); tick(30);
        report("M4 leaves the optic smoothly for reload without entering a scope overlay",adsT<.001f && vm.knifeVis==0 && !vm.scoped && scopeFade<.001f, "ads %d reload %d melee %d scope %d",(int)(adsT*1000),W(0).reloading,(int)(meleeTimer*1000),(int)(scopeFade*1000));
    }

    // A V swing owns the hands, strikes once at the animation's contact frame,
    // and checks the scene between the player and the target.
    {
        auto target = [&]() {
            Enemy e; e.pos=player.pos+Vec3(0,0,-1.8f); e.health=e.maxHealth=1000;
            e.alive=true; e.passive=true; enemies.push_back(e);
        };
        colliders.clear(); ramps.clear(); buildCollisionGrid();
        resetAll(); selectWeapon(0); target();
        setAmmo(0,15,60); startReload();
        press('V'); tick(1);
        report("knife: V cancels reload and begins a visible swing without early damage", !W(0).reloading && meleeTimer>0 && enemies[0].health==1000 && vm.knifeVis>0);
        bool alternate=vm.knifeSlash;
        switchWeapon(7); throwGrenade(); mouseDown[0]=true;
        tick(12);
        report("knife: wind-up blocks firing, grenade throws and weapon switching", curWeapon==0 && grenades==3 && W(0).mag==15 && enemies[0].health==1000);
        mouseDown[0]=false; tick(5);
        report("knife: damage lands at contact, once per swing", enemies[0].health==780 && meleeStruck);
        tick(20);
        report("knife: recovery restores the gun and does not repeat damage", enemies[0].health==780 && meleeTimer==0 && vm.knifeVis==0);
        press('V'); tick(1);
        report("knife: consecutive V presses alternate stab and diagonal slash", vm.knifeSlash!=alternate);
        tick(40);
        resetAll(); selectWeapon(0); target();
        colliders.push_back(AABB{player.pos+Vec3(-1,0,-1.2f),player.pos+Vec3(1,2.5f,-1.f)}); buildCollisionGrid();
        melee(); tick(40);
        report("knife: a wall blocks melee damage", enemies[0].health==1000);
        colliders.clear(); buildCollisionGrid();
        bool consistent=true;
        for(float dt : {1.f/30,1.f/60,1.f/144}) {
            resetAll(); selectWeapon(0); target(); melee();
            tick((int)std::ceil(.6f/dt),dt);
            consistent=consistent && enemies[0].health==780 && meleeTimer==0 && vm.knifeVis==0;
        }
        report("knife: 30 / 60 / 144 FPS deliver one strike and complete recovery",consistent);
        resetAll(); selectWeapon(4); target(); melee(); tick(40);
        report("katana: uses its equipped blade and separate melee damage", enemies[0].health==800 && vm.knifeVis==0);
    }

    resetAll();
    logLine("[reloadtest] ---- %d passed, %d failed ----", g_pass, g_fail);
    return g_fail;
}
