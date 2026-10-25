#include "game.h"
#include "weapon_logic.h"

#include <algorithm>

namespace {

// out, swap, in, ret (fractions of reloadTime), charge, chargeAlways, dropAt, grabAt, chargeSndAt, boltOpenSnd, magKind
const ReloadProfile PROF_M4     = {0.24f, 0.30f, 0.26f, 0.20f, 0.38f, false, 0.22f, 0.62f, 0.42f, false, 0};
const ReloadProfile PROF_G22    = {0.22f, 0.30f, 0.28f, 0.20f, 0.34f, false, 0.22f, 0.62f, 0.40f, false, 0};
const ReloadProfile PROF_M134   = {0.26f, 0.36f, 0.26f, 0.12f, 0.00f, false, 0.20f, 0.64f, 0.50f, false, 0};
// bolt action: open bolt, grab rounds, load them, close bolt (0.14 of the time is always spent on the bolt)
const ReloadProfile PROF_M24    = {0.20f, 0.24f, 0.34f, 0.08f, 0.14f, true,  0.20f, 0.60f, 0.45f, true,  1};
// pump shotgun: shells in hand, pump at the end
const ReloadProfile PROF_PUMP   = {0.15f, 0.25f, 0.45f, 0.05f, 0.10f, true,  0.20f, 0.60f, 0.45f, true,  1};

float baseTime(int wi) { return WEAPONS[wi].reloadTime; }

void computeDurations(ReloadState& r, int wi) {
    const ReloadProfile& p = reloadProfile(wi);
    float T = baseTime(wi);
    for (int i = 0; i < RP_COUNT; i++) r.dur[i] = 0;
    r.dur[RP_MAG_OUT]  = p.out * T;
    r.dur[RP_MAG_SWAP] = p.swap * T;
    r.dur[RP_MAG_IN]   = p.in * T;
    r.dur[RP_RETURN]   = p.ret * T;
    if (p.chargeAlways) r.dur[RP_CHARGE] = p.charge * T;
    else if (r.empty)   r.dur[RP_CHARGE] = p.charge;
    r.total = 0;
    for (int i = RP_MAG_OUT; i <= RP_RETURN; i++) r.total += r.dur[i];
}

int phaseAt(const ReloadState& r, float t) {
    float acc = 0;
    for (int i = RP_MAG_OUT; i <= RP_RETURN; i++) {
        if (r.dur[i] <= 0) continue;
        acc += r.dur[i];
        if (t < acc) return i;
    }
    return RP_RETURN;
}

void clearRl(WeaponState& w) {
    w.rl = ReloadState();
    w.reloading = false;
    w.reloadTimer = 0;
}

// fires every event whose time has been reached and that has not fired yet
int collectEvents(WeaponState& w, int wi) {
    ReloadState& r = w.rl;
    const ReloadProfile& p = reloadProfile(wi);
    int ev = 0;
    auto fire = [&](int bit, float at) {
        if (!(r.fired & bit) && r.t >= at) { r.fired |= bit; ev |= bit; return true; }
        return false;
    };
    if (p.boltOpenSnd) fire(RE_BOLT_OPEN, 0.0f);
    float tSwap = reloadPhaseStart(r, RP_MAG_SWAP);
    if (!p.boltOpenSnd) fire(RE_MAG_CLEAR, tSwap);
    if (p.magKind == 0) fire(RE_DROP_MAG, tSwap + p.dropAt * r.dur[RP_MAG_SWAP]);
    float tInEnd = reloadPhaseStart(r, RP_MAG_IN) + r.dur[RP_MAG_IN];
    if (!(r.fired & RE_COMMIT) && r.t >= tInEnd) {
        r.fired |= RE_COMMIT;
        ev |= RE_COMMIT;
        if (!r.dbgFrozen && !r.committed) {
            // ---- the ONE place where ammo changes ----
            int need = WEAPONS[wi].magSize - w.mag;
            int take = std::max(0, std::min(need, w.reserve));
            w.mag += take;
            w.reserve -= take;
            r.committed = true;
            r.commitCount++;
        }
    }
    if (r.dur[RP_CHARGE] > 0) fire(RE_CHARGE, reloadPhaseStart(r, RP_CHARGE) + p.chargeSndAt * r.dur[RP_CHARGE]);
    return ev;
}

} // namespace

const ReloadProfile& reloadProfile(int wi) {
    switch (wi) {
        case 0: return PROF_M4;
        case 1: return PROF_G22;
        case 2: return PROF_M134;
        case 3: return PROF_M24;
        default: return PROF_PUMP;
    }
}

float reloadPhaseStart(const ReloadState& r, int phase) {
    float acc = 0;
    for (int i = RP_MAG_OUT; i < phase && i < RP_COUNT; i++) acc += r.dur[i];
    return acc;
}

int reloadStart(WeaponState& w, int wi) {
    if (wi < 0 || wi >= WEAPON_COUNT) return 0;
    const WeaponDef& d = WEAPONS[wi];
    if (d.kind != 0 || d.magSize <= 0) return 0;
    if (w.reloading || w.mag >= d.magSize || w.reserve <= 0) return 0;
    w.rl = ReloadState();
    w.rl.empty = (w.mag <= 0);
    computeDurations(w.rl, wi);
    w.rl.phase = RP_MAG_OUT;
    w.reloading = true;
    w.reloadTimer = w.rl.total;
    return RE_STARTED | collectEvents(w, wi);
}

int reloadAdvance(WeaponState& w, int wi, float dt) {
    if (!w.reloading) {
        if (w.rl.phase != RP_NONE) clearRl(w);   // someone cleared the flag from outside: drop the stale phase
        return 0;
    }
    if (w.rl.dbgFrozen) return 0;
    ReloadState& r = w.rl;
    r.t += std::max(0.0f, dt);
    int ev = collectEvents(w, wi);
    if (r.t >= r.total) {
        // make sure COMMIT can never be skipped (e.g. one huge dt)
        ev |= RE_DONE;
        clearRl(w);
        return ev;
    }
    r.phase = phaseAt(r, r.t);
    w.reloadTimer = std::max(0.0f, r.total - r.t);
    return ev;
}

bool reloadCancel(WeaponState& w) {
    bool was = w.reloading || w.rl.phase != RP_NONE;
    clearRl(w);
    return was;
}

void reloadDebugFreeze(WeaponState& w, int wi, bool empty, float f) {
    w.rl = ReloadState();
    w.rl.empty = empty;
    w.rl.dbgFrozen = true;
    computeDurations(w.rl, wi);
    w.rl.t = std::min(std::max(f, 0.0f), 0.9999f) * w.rl.total;
    w.rl.phase = phaseAt(w.rl, w.rl.t);
    w.reloading = true;
    w.reloadTimer = w.rl.total - w.rl.t;
}
