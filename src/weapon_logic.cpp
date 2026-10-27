#include "game.h"
#include "weapon_logic.h"

#include <algorithm>

namespace {

// out, swap, in, ret (fractions of reloadTime), charge, chargeAlways, dropAt, grabAt, chargeSndAt, boltOpenSnd, magKind
const ReloadProfile PROF_M4     = {0.22f, 0.32f, 0.26f, 0.20f, 0.38f, false, 0.18f, 0.56f, 0.68f, false, 0};
const ReloadProfile PROF_G22    = {0.22f, 0.30f, 0.28f, 0.20f, 0.34f, false, 0.22f, 0.62f, 0.40f, false, 0};
const ReloadProfile PROF_M134   = {0.26f, 0.36f, 0.26f, 0.12f, 0.00f, false, 0.20f, 0.64f, 0.50f, false, 0};
// bolt action: open bolt, grab rounds, load them, close bolt (0.14 of the time is always spent on the bolt)
const ReloadProfile PROF_M24    = {0.20f, 0.24f, 0.34f, 0.08f, 0.14f, true,  0.20f, 0.60f, 0.45f, true,  1};
// pump shotgun: open the loading port, one shell per SHELL_TIME (see computeDurations), pump when it was empty
const ReloadProfile PROF_PUMP   = {0.0f, 0.0f, 0.0f, 0.0f, 0.35f, false, 0.0f, 0.0f, 0.30f, false, 1, true};
// break-open launcher: open + eject casing, take a round, load it, close the breech (always)
const ReloadProfile PROF_M320   = {0.30f, 0.25f, 0.25f, 0.08f, 0.12f, true,  0.0f, 0.55f, 0.50f, false, 1};
const ReloadProfile PROF_MP7    = {0.22f, 0.30f, 0.26f, 0.20f, 0.26f, false, 0.22f, 0.62f, 0.42f, false, 0};
const ReloadProfile PROF_AK     = {0.24f, 0.30f, 0.26f, 0.20f, 0.40f, false, 0.22f, 0.62f, 0.42f, false, 0};
const ReloadProfile PROF_DEAGLE = {0.22f, 0.30f, 0.28f, 0.20f, 0.30f, false, 0.22f, 0.62f, 0.40f, false, 0};
const float SHELL_TIME = 0.5f, SHELL_OPEN = 0.30f, SHELL_RET = 0.25f;

float baseTime(int wi) { return WEAPONS[wi].reloadTime; }

void computeDurations(ReloadState& r, int wi, int mag = 0, int reserve = 1 << 20) {
    const ReloadProfile& p = reloadProfile(wi);
    float T = baseTime(wi);
    for (int i = 0; i < RP_COUNT; i++) r.dur[i] = 0;
    if (p.shell) {
        r.shellN = std::max(1, std::min(WEAPONS[wi].magSize - mag, reserve));
        r.dur[RP_MAG_OUT] = SHELL_OPEN;
        r.dur[RP_MAG_SWAP] = r.shellN * SHELL_TIME;
        r.dur[RP_CHARGE] = r.empty ? p.charge : 0.0f;
        r.dur[RP_RETURN] = SHELL_RET;
        r.total = 0;
        for (int i = RP_MAG_OUT; i <= RP_RETURN; i++) r.total += r.dur[i];
        return;
    }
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
    if (p.shell) {
        // one shell at a time: each is committed (ammo +1) when it is pushed in; COMMIT = the last one
        float t0 = r.dur[RP_MAG_OUT];
        while (r.shellDone < r.shellN && r.t >= t0 + (r.shellDone + 1) * SHELL_TIME - 1e-5f) {
            if (!r.dbgFrozen && w.reserve > 0 && w.mag < WEAPONS[wi].magSize) { w.mag++; w.reserve--; }
            r.shellDone++;
            ev |= RE_SHELL;
        }
        if (r.shellDone >= r.shellN && !(r.fired & RE_COMMIT)) {
            r.fired |= RE_COMMIT; ev |= RE_COMMIT;
            if (!r.dbgFrozen) { r.committed = true; r.commitCount = 1; }
        }
        if (r.dur[RP_CHARGE] > 0) fire(RE_CHARGE, reloadPhaseStart(r, RP_CHARGE) + p.chargeSndAt * r.dur[RP_CHARGE]);
        return ev;
    }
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
        case 5: return PROF_PUMP;
        case 6: return PROF_M320;
        case 7: return PROF_MP7;
        case 8: return PROF_AK;
        case 9: return PROF_DEAGLE;
        default: return PROF_M4;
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
    if ((d.kind != 0 && d.kind != 2) || d.magSize <= 0) return 0;
    if (w.reloading || w.mag >= d.magSize || w.reserve <= 0) return 0;
    w.rl = ReloadState();
    w.rl.empty = (w.mag <= 0);
    computeDurations(w.rl, wi, w.mag, w.reserve);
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

// ====================================================================================================
//  Weapon overhaul helpers (see weapon_logic.h)
// ====================================================================================================
void recoilPatternStep(int weaponIdx, int shot, float& pitchMul, float& yawMul) {
    static const float vert[4] = {1.00f, 1.15f, 1.30f, 1.20f};
    if (shot < 0) shot = 0;
    if (shot < 4) { pitchMul = vert[shot]; yawMul = 0.0f; return; }
    int k = shot - 4;
    float side = (((k / 2) + weaponIdx) & 1) ? -1.0f : 1.0f;     // blocks of two shots to one side, then the other
    pitchMul = 1.0f - 0.10f * (k > 6 ? 6 : k) / 6.0f;             // the climb eases off to 0.9 x
    float grow = 0.45f + 0.05f * (k > 8 ? 8 : k);                 // 0.45 .. 0.85 x kick of sideways drift
    yawMul = side * grow;
}

float sprintFireDelay(int weaponIdx) {
    switch (weaponIdx) {
        case 0: return 0.12f;     // M4 (rifle)
        case 1: return 0.08f;     // G22
        case 2: return 0.15f;     // minigun
        case 3: return 0.30f;     // sniper
        case 5: return 0.14f;     // SPAS
        case 6: return 0.15f;     // launcher
        case 7: return 0.08f;     // MP7 (SMG)
        case 8: return 0.12f;     // AK (rifle)
        case 9: return 0.10f;     // deagle
        default: return 0.0f;
    }
}

int weaponStockOptic(int w) {
    switch (w) { case 0: return OPT_ACOG; case 3: return OPT_SCOPE; case 7: return OPT_REDDOT; default: return OPT_IRON; }
}

int weaponOpticMask(int w) {
    switch (w) {
        case 0: case 7: case 8: return (1 << OPT_IRON) | (1 << OPT_REDDOT) | (1 << OPT_ACOG);
        case 1: case 5: case 9: return (1 << OPT_IRON) | (1 << OPT_REDDOT);
        default: return 0;
    }
}

int weaponOpticOf(int w, int stored) {
    int stock = weaponStockOptic(w);
    if (stored < 0 || stored >= OPT_COUNT) return stock;
    if (weaponOpticMask(w) & (1 << stored)) return stored;
    return stock;
}

int weaponNextOptic(int w, int cur) {
    int mask = weaponOpticMask(w);
    if (!mask) return weaponStockOptic(w);
    for (int i = 1; i <= OPT_COUNT; i++) {
        int o = (cur + i + OPT_COUNT) % OPT_COUNT;
        if (mask & (1 << o)) return o;
    }
    return weaponStockOptic(w);
}

bool weaponCanSuppress(int w) { return w == 0 || w == 1 || w == 3 || w == 5 || w == 7 || w == 8 || w == 9; }
bool weaponCanGrip(int w) { return w == 0 || w == 7 || w == 8 || w == 5; }

int packAttach(int optic, bool suppressor, bool grip) {
    int o = (optic >= OPT_IRON && optic <= OPT_ACOG) ? optic + 1 : 0;
    return o | (suppressor ? 4 : 0) | (grip ? 8 : 0);
}

void unpackAttach(int packed, int w, int& optic, bool& suppressor, bool& grip) {
    int o = (packed & 3) - 1;                  // -1 = stock
    optic = (o >= 0 && (weaponOpticMask(w) & (1 << o))) ? o : -1;
    suppressor = (packed & 4) && weaponCanSuppress(w);
    grip = (packed & 8) && weaponCanGrip(w);
}
