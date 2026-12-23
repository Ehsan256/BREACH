#include "game.h"
#include "weapon_logic.h"
#include "armory_game.h"

#include <algorithm>
#include <cmath>

// Per-weapon audio identity (see audio.h). Class first, then authored trims
// for the named guns; arsenal variants inherit their class row. Fixes the old
// mapping where the M320/RPG fell through to the rifle bank locally, the
// Flint-Knock and revolvers were pistols, SP-02/M134 were rifles, and every
// sniper/LMG/DMR shared the AR report.
WeaponAudioProfile weaponAudioProfile(int w) {
    WeaponAudioProfile p{SND_RIFLE,SND_SUPP_RIFLE,1.0f,1.0f,SND_BOLT};
    if(w<0||w>=WEAPON_COUNT)return p;
    if(w==W_KATANA){p.fire=p.suppressed=SND_KNIFE;p.reloadMech=SND_EQUIP;return p;}
    if(w==W_FLINTKNOCK){p.fire=p.suppressed=SND_FLINTLOCK;p.volume=1.05f;p.reloadMech=SND_RELOAD_BREECH;return p;}
    if(w==W_ARSENAL_SP_04){p.fire=p.suppressed=SND_ENERGY;p.reloadMech=SND_RELOAD_CELL;return p;}
    // launchers: rockets get backblast + motor, 40mm gets the thump alone
    if(w==W_RPG||w==W_ARSENAL_SP_01||w==W_EXP_MANTICORE){
        p.fire=p.suppressed=SND_RPG_LAUNCH;p.volume=1.05f;p.reloadMech=SND_RELOAD_BREECH;return p;}
    if(w==W_M320||w==W_ARSENAL_SP_03||w==W_EXP_FUSEBOX){
        p.fire=p.suppressed=SND_GRENADE_LAUNCHER;p.reloadMech=(w==W_ARSENAL_SP_03)?SND_BOLT:SND_RELOAD_BREECH;return p;}
    if(w==W_M134||w==W_ARSENAL_SP_02){   // rotary cannon
        p.fire=p.suppressed=SND_ROTARY;p.volume=0.82f;p.reloadMech=SND_RELOAD_BELT;
        if(w==W_ARSENAL_SP_02)p.pitch=1.06f;return p;}
    if(w==W_SANDSTORM||w==W_ARSENAL_SR_06){   // .50 anti-materiel
        p.fire=SND_ANTI_MATERIEL;p.suppressed=SND_SUPP_SNIPER;p.volume=1.10f;return p;}
    if(isBoltActionWeapon(w)){
        p.fire=SND_BOLT_SNIPER;p.suppressed=SND_SUPP_SNIPER;p.volume=1.05f;
        p.pitch=(w==W_KAR98)?0.95f:(w==W_EXP_WHITEOUT)?0.94f:(w==W_EXP_BLACKFIN)?0.97f:1.0f;return p;}
    if(w==W_BASTION||isArsenalLmg(w)){
        p.fire=SND_LMG;p.suppressed=SND_SUPP_RIFLE;p.volume=1.02f;p.reloadMech=SND_RELOAD_BELT;
        if(w==W_BASTION)p.pitch=0.94f;return p;}
    if(w==W_MARSHAL||isArsenalRevolver(w)){
        p.fire=p.suppressed=SND_REVOLVER;p.volume=1.02f;p.reloadMech=SND_RELOAD_CYLINDER;
        if(w==W_MARSHAL)p.pitch=0.94f;return p;}
    if(WEAPONS[w].pellets>1){
        p.suppressed=SND_SUPP_SHOTGUN;p.volume=1.05f;
        if(w==W_COACH){p.fire=SND_PUMP_SG;p.pitch=0.84f;p.reloadMech=SND_RELOAD_BREECH;}
        else if(isPumpWeapon(w))p.fire=SND_PUMP_SG;
        else p.fire=SND_AUTO_SG;
        if(w==W_THUNDER)p.pitch=0.94f;
        return p;}
    if(w==W_DEAGLE){p.fire=SND_PISTOL;p.suppressed=SND_SUPP_PISTOL;p.pitch=0.82f;p.volume=1.05f;p.reloadMech=SND_SLIDE;return p;}
    if(w==W_MP7||w==W_THOMPSON||w==W_MP40||w==W_KESTREL||isArsenalSmg(w)){
        p.fire=SND_SMG;p.suppressed=SND_SUPP_SMG;p.volume=0.92f;
        p.pitch=(w==W_THOMPSON)?0.88f:(w==W_MP40)?0.95f:(w==W_KESTREL)?0.92f:(w==W_MP7)?0.98f:1.0f;
        if(w==W_MP7)p.volume=0.88f;return p;}
    // battle rifle / DMR: semi-auto or heavy-calibre precision guns
    if(w==W_ATLAS||w==W_FRONTIER||w==W_GARAND||w==W_EXP_IRONWOLF||w==W_EXP_SENTINEL||
       w==W_ARSENAL_SR_04||w==W_ARSENAL_SR_05||w==W_ARSENAL_AR_08||w==W_EXP_LANCER){
        p.fire=SND_BR_DMR;p.suppressed=SND_SUPP_SNIPER;p.volume=1.02f;
        p.pitch=(w==W_FRONTIER)?0.90f:(w==W_GARAND)?0.96f:(w==W_ATLAS)?0.97f:(w==W_ARSENAL_SR_05)?1.05f:1.0f;
        return p;}
    // assault rifles (and anything unclassified): the AR report, authored trims
    if(w==W_AK)p.pitch=0.90f;
    else if(w==W_TRIDENT)p.pitch=1.08f;
    else if(w==W_SPECTRE){p.pitch=0.94f;p.volume=0.90f;}   // integral suppressor: supp bank when flagged
    else if(isArsenalWeapon(w)||isExpansionWeapon(w))
        p.pitch=clampf(1.0f+(720.0f-WEAPONS[w].rpm)/4000.0f,0.92f,1.08f);
    if(!weaponCanSuppress(w)&&w!=W_SPECTRE)p.suppressed=p.fire;
    return p;
}
SoundId weaponFireSound(int w) { return weaponAudioProfile(w).fire; }

namespace {

// out, swap, in, ret (fractions of reloadTime), charge, chargeAlways, dropAt, grabAt, chargeSndAt, boltOpenSnd, magKind
const ReloadProfile PROF_M4     = {0.22f, 0.32f, 0.26f, 0.20f, 0.38f, false, 0.18f, 0.56f, 0.68f, false, 0};
const ReloadProfile PROF_M134   = {0.26f, 0.36f, 0.26f, 0.12f, 0.00f, false, 0.20f, 0.64f, 0.50f, false, 0};
// bolt action: open bolt, grab rounds, load them, close bolt (0.14 of the time is always spent on the bolt)
const ReloadProfile PROF_M24    = {0.20f, 0.24f, 0.34f, 0.08f, 0.14f, true,  0.20f, 0.60f, 0.45f, true,  1};
// pump shotgun: open the loading port, one shell per SHELL_TIME (see computeDurations), pump when it was empty
const ReloadProfile PROF_PUMP   = {0.0f, 0.0f, 0.0f, 0.0f, 0.35f, false, 0.0f, 0.0f, 0.30f, false, 1, true};
const ReloadProfile PROF_TUBE_AUTO = {0,0,0,0,.30f,false,0,0,.55f,false,1,true};
// Detachable box: remove, exchange, seat, cycle the bolt, return to aim.
const ReloadProfile PROF_BOLT_BOX = {.20f,.28f,.26f,.12f,.14f,true,.18f,.56f,.45f,true,0};
const ReloadProfile PROF_LMG_BOX = {.22f,.36f,.28f,.14f,.55f,false,.18f,.60f,.50f,false,0};
// break-open launcher: open + eject casing, take a round, load it, close the breech (always)
const ReloadProfile PROF_M320   = {0.30f, 0.25f, 0.25f, 0.08f, 0.12f, true,  0.0f, 0.55f, 0.50f, false, 1};
const ReloadProfile PROF_MP7    = {0.22f, 0.30f, 0.26f, 0.20f, 0.26f, false, 0.22f, 0.62f, 0.42f, false, 0};
const ReloadProfile PROF_AK     = {0.24f, 0.30f, 0.26f, 0.20f, 0.40f, false, 0.22f, 0.62f, 0.42f, false, 0};
const ReloadProfile PROF_DEAGLE = {0.22f, 0.31f, 0.27f, 0.20f, 0.34f, false, 0.24f, 0.64f, 0.69f, false, 0};
const ReloadProfile PROF_SPECTRE = {0.18f, 0.30f, 0.30f, 0.22f, 0.32f, false, 0.18f, 0.56f, 0.62f, false, 0};
const ReloadProfile PROF_BASTION = {0.26f, 0.28f, 0.26f, 0.10f, 0.10f, true, 0.20f, 0.62f, 0.65f, false, 0};
const ReloadProfile PROF_THUNDER = {0.26f, 0.30f, 0.28f, 0.16f, 0.42f, false, 0.22f, 0.62f, 0.50f, false, 0};
const ReloadProfile PROF_SANDSTORM = {0.24f, 0.30f, 0.26f, 0.20f, 0.48f, false, 0.22f, 0.62f, 0.50f, false, 0};
const ReloadProfile PROF_KESTREL = {0.18f,0.28f,0.31f,0.23f,0.22f,false,0.20f,0.56f,0.48f,false,0};
const ReloadProfile PROF_TRIDENT = {0.25f,0.28f,0.25f,0.22f,0.30f,false,0.18f,0.58f,0.55f,false,0};
const ReloadProfile PROF_ATLAS = {0.24f,0.30f,0.28f,0.18f,0.38f,false,0.20f,0.60f,0.55f,false,0};
const ReloadProfile PROF_FRONTIER = {0,0,0,0,0.32f,false,0,0,0.55f,false,1,true};
const ReloadProfile PROF_COACH = {0.24f,0.34f,0.25f,0.08f,0.09f,true,0,0.55f,0.55f,true,1};
const ReloadProfile PROF_MARSHAL = {0.22f,0.30f,0.28f,0.10f,0.10f,true,0,0.54f,0.60f,true,1};
const ReloadProfile PROF_REVOLVER = {0.22f,0.30f,0.28f,0.10f,0.10f,true,0,0.54f,0.60f,false,1};
// flintlock: prime the pan, pour powder and ball down the muzzle, ram, cock the hammer (always: it is the reload)
const ReloadProfile PROF_FLINT = {0.26f,0.34f,0.24f,0.06f,0.10f,true,0,0.55f,0.60f,true,1};
const float SHELL_TIME = 0.5f, SHELL_OPEN = 0.30f, SHELL_RET = 0.25f;

void computeDurations(ReloadState& r, int wi, int capacity, float scale, float chargeScale,
                      int mag = 0, int reserve = 1 << 20) {
    const ReloadProfile& p = reloadProfile(wi);
    const float T = WEAPONS[wi].reloadTime * scale;
    r.capacity = capacity;
    r.shellTime = (wi==W_EXP_SAWBUCK?.42f:wi==W_EXP_DOORBREAKER?.46f:wi==W_FRONTIER?.55f:SHELL_TIME) * scale;
    for (int i = 0; i < RP_COUNT; i++) r.dur[i] = 0;
    if (p.shell) {
        r.shellN = std::max(1, std::min(r.capacity - mag, reserve));
        r.dur[RP_MAG_OUT] = SHELL_OPEN * scale;
        r.dur[RP_MAG_SWAP] = r.shellN * r.shellTime;
        r.dur[RP_CHARGE] = r.empty ? p.charge * scale : 0.0f;
        r.dur[RP_RETURN] = SHELL_RET * scale;
        r.total = 0;
        for (int i = RP_MAG_OUT; i <= RP_RETURN; i++) r.total += r.dur[i];
        return;
    }
    r.dur[RP_MAG_OUT]  = p.out * T;
    r.dur[RP_MAG_SWAP] = p.swap * T;
    r.dur[RP_MAG_IN]   = p.in * T;
    r.dur[RP_RETURN]   = p.ret * T;
    if (p.chargeAlways) r.dur[RP_CHARGE] = p.charge * T;
    else if (r.empty)   r.dur[RP_CHARGE] = p.charge * chargeScale;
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
        while (r.shellDone < r.shellN && r.t >= t0 + (r.shellDone + 1) * r.shellTime - 1e-5f) {
            if (!r.dbgFrozen && w.reserve > 0 && w.mag < r.capacity) { w.mag++; w.reserve--; }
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
            int need = r.capacity - w.mag;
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

ReloadState weaponBuildReloadState(const armory::WeaponConfig& config, bool empty) {
    const auto stats = armory::resolve(config);
    if (stats.magazine <= 0) return {};
    const float scale = stats.reload / WEAPONS[stats.weapon].reloadTime;
    ReloadState r;
    r.empty = empty;
    computeDurations(r, stats.weapon, stats.magazine, scale, scale, empty ? 0 : 1);
    r.phase = RP_MAG_OUT;
    return r;
}
float weaponBuildReloadDuration(const armory::WeaponConfig& config, bool empty) {
    return weaponBuildReloadState(config, empty).total;
}

const ReloadProfile& reloadProfile(int wi) {
    if(isExpansionWeapon(wi)) {
        static const auto profiles=[](){
            std::array<ReloadProfile,20> p={{PROF_M4,PROF_AK,PROF_TRIDENT,PROF_KESTREL,PROF_ATLAS,
                PROF_MP7,PROF_MP7,PROF_TRIDENT,PROF_LMG_BOX,PROF_PUMP,PROF_LMG_BOX,PROF_PUMP,
                PROF_M4,PROF_BOLT_BOX,PROF_BOLT_BOX,PROF_LMG_BOX,PROF_LMG_BOX,PROF_LMG_BOX,PROF_M320,PROF_M320}};
            // Individual anticipation/seat/return timing; the existing event
            // machine remains the single authority for ammunition commits.
            const float outs[]={.20f,.27f,.25f,.17f,.23f,.16f,.20f,.26f,.28f,0,.25f,0,.24f,.22f,.24f,.29f,.31f,.24f,.32f,.26f};
            for(int i=0;i<20;i++)if(!p[i].shell){float delta=outs[i]-p[i].out;p[i].out=outs[i];p[i].swap-=delta;
                p[i].grabAt=.53f+.015f*(i%5);p[i].chargeSndAt=.42f+.035f*(i%6);}
            return p;
        }();return profiles[wi-W_EXP_HARRIER];
    }
    if(wi==W_ARSENAL_SP_01)return PROF_M320;
    if(wi==W_ARSENAL_SP_02)return PROF_LMG_BOX;
    if(isArsenalRevolver(wi))return PROF_REVOLVER;
    if(isArsenalLmg(wi))return PROF_LMG_BOX;
    if(isArsenalBoltAction(wi))return PROF_BOLT_BOX;
    if(wi==W_ARSENAL_SG_03)return PROF_TUBE_AUTO;
    if(wi==W_ARSENAL_SG_04)return PROF_M4;
    if(isArsenalSmg(wi))return PROF_MP7;
    if(isPumpWeapon(wi))return PROF_PUMP;
    if (wi == W_RPG) wi = W_M320;   // RPG-7 handles like the M320
    switch (wi) {
        case W_M4: return PROF_M4;
        case W_M134: return PROF_M134;
        case W_M24: return PROF_M24;
        case W_SPAS: return PROF_PUMP;
        case W_M320: return PROF_M320;
        case W_MP7: return PROF_MP7;
        case W_AK: return PROF_AK;
        case W_DEAGLE: return PROF_DEAGLE;
        case W_GARAND: case W_KAR98: return PROF_M24;
        case W_THOMPSON: case W_MP40: return PROF_AK;
        case W_SPECTRE: return PROF_SPECTRE;
        case W_BASTION: return PROF_BASTION;
        case W_THUNDER: return PROF_THUNDER;
        case W_SANDSTORM: return PROF_SANDSTORM;
        case W_KESTREL: return PROF_KESTREL;
        case W_TRIDENT: return PROF_TRIDENT;
        case W_ATLAS: return PROF_ATLAS;
        case W_FRONTIER: return PROF_FRONTIER;
        case W_COACH: return PROF_COACH;
        case W_MARSHAL: return PROF_MARSHAL;
        case W_FLINTKNOCK: return PROF_FLINT;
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
    if (w.reloading || w.mag >= weaponMagSize(w, wi) || w.reserve <= 0) return 0;
    weaponBurstCancel(w);
    w.rl = ReloadState();
    w.rl.empty = (w.mag <= 0);
    const float buildScale = armoryWeaponDef(w, wi).reloadTime / d.reloadTime;
    computeDurations(w.rl, wi, weaponMagSize(w, wi), weaponReloadScale(w, wi), buildScale, w.mag, w.reserve);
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
    weaponBurstCancel(w);
    bool was = w.reloading || w.rl.phase != RP_NONE;
    clearRl(w);
    return was;
}

void weaponBurstCancel(WeaponState& w) { w.burstLeft=0; }
float weaponShotCooldown(WeaponState& w,int wi,float rpm) {
    const float interval=60.f/std::max(1.f,rpm);
    if(wi!=W_TRIDENT){w.burstLeft=0;return interval;}
    if(w.burstLeft<=0)w.burstLeft=3;
    --w.burstLeft;
    if(w.mag<=0)w.burstLeft=0;
    return w.burstLeft>0?interval:std::max(interval,.24f);
}

void reloadDebugFreeze(WeaponState& w, int wi, bool empty, float f) {
    w.rl = ReloadState();
    w.rl.empty = empty;
    w.rl.dbgFrozen = true;
    const float buildScale = armoryWeaponDef(w, wi).reloadTime / WEAPONS[wi].reloadTime;
    computeDurations(w.rl, wi, weaponMagSize(w, wi), weaponReloadScale(w, wi), buildScale);
    w.rl.t = std::min(std::max(f, 0.0f), 0.9999f) * w.rl.total;
    w.rl.phase = phaseAt(w.rl, w.rl.t);
    w.reloading = true;
    w.reloadTimer = w.rl.total - w.rl.t;
}

// ====================================================================================================
//  Weapon overhaul helpers (see weapon_logic.h)
// ====================================================================================================
void recoilPatternStep(int weaponIdx, int shot, float& pitchMul, float& yawMul) {
    // A deliberate trigger pull has a repeatable vertical kick, without the
    // automatic rifle pattern's accumulated sideways drift.
    if (weaponIdx == W_DEAGLE || weaponIdx == W_FLINTKNOCK) { pitchMul = 1.0f; yawMul = 0.0f; return; }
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
    if(isExpansionWeapon(weaponIdx)){const float t[]={.11f,.17f,.13f,.10f,.15f,.07f,.09f,.10f,.13f,.15f,.17f,.12f,.20f,.27f,.24f,.21f,.24f,.19f,.29f,.20f};return t[weaponIdx-W_EXP_HARRIER];}
    if(isArsenalHeavy(weaponIdx)){const float delay[]={.30f,.28f,.23f,.19f};return delay[weaponIdx-W_ARSENAL_SP_01];}
    if(isArsenalRevolver(weaponIdx))return weaponIdx==W_ARSENAL_RV_03?.15f:.10f;
    if(isArsenalPrecision(weaponIdx)){const float delay[]={.25f,.28f,.26f,.20f,.18f,.36f};return delay[weaponIdx-W_ARSENAL_SR_01];}
    if(isArsenalLmg(weaponIdx)){const float delay[]={.18f,.23f,.16f,.20f,.14f,.25f};return delay[weaponIdx-W_ARSENAL_LMG_01];}
    // Arsenal rifles, SMGs and shotguns share their class reference (M4 / MP7 / SPAS).
    if(isArsenalSmg(weaponIdx))return .08f;
    if(isArsenalShotgun(weaponIdx))return .14f;
    if(weaponIdx>=W_ARSENAL_AR_01&&weaponIdx<=W_ARSENAL_AR_10)return .12f;
    if (weaponIdx == W_RPG) weaponIdx = W_M320;   // RPG-7 handles like the M320
    switch (weaponIdx) {
        case W_M4: return 0.12f;     // M4 (rifle)
        case W_M134: return 0.15f;     // minigun
        case W_M24: return 0.30f;     // sniper
        case W_SPAS: return 0.14f;     // SPAS
        case W_M320: return 0.15f;     // launcher
        case W_MP7: return 0.08f;     // MP7 (SMG)
        case W_AK: return 0.12f;     // AK (rifle)
        case W_SPECTRE: return 0.10f; case W_BASTION: return 0.24f; case W_THUNDER: return 0.16f; case W_SANDSTORM: return 0.32f;
        case W_KESTREL: return .075f; case W_TRIDENT: return .11f; case W_ATLAS: return .16f;
        case W_FRONTIER: return .14f; case W_COACH: return .12f; case W_MARSHAL: return .08f;
        case W_DEAGLE: return 0.14f;     // heavy pistol returns from high ready
        case W_FLINTKNOCK: return 0.10f; // light flintlock, quick to present
        default: return 0.0f;
    }
}

int weaponStockOptic(int w) {
    if(isArsenalHeavy(w))return OPT_REDDOT;
    if(isArsenalRevolver(w))return OPT_IRON;
    if(isArsenalPrecision(w))return OPT_SCOPE;
    if(w==W_ARSENAL_SG_06)return OPT_REDDOT;
    if(isArsenalWeapon(w)){const int number=w-PRE_ARSENAL_WEAPON_COUNT+1;return number==2||number==6||number==11||number==13||number==16||isPumpWeapon(w)?OPT_IRON:number==8?OPT_ACOG:OPT_REDDOT;}
    switch (w) { case W_M4: return OPT_ACOG; case W_M24: return OPT_SCOPE; case W_M134: case W_MP7: case W_SPECTRE: case W_BASTION: case W_THUNDER: return OPT_REDDOT; case W_SANDSTORM: return OPT_SCOPE; default: return OPT_IRON; }
}

int weaponOpticMask(int w) {
    if(isArsenalHeavy(w))return (1<<OPT_IRON)|(1<<OPT_REDDOT)|(1<<OPT_ACOG);
    if(isArsenalRevolver(w))return (1<<OPT_IRON)|(1<<OPT_REDDOT);
    if(isArsenalPrecision(w))return (1<<OPT_IRON)|(1<<OPT_ACOG)|(1<<OPT_SCOPE);
    if(isArsenalWeapon(w))return (1<<OPT_IRON)|(1<<OPT_REDDOT)|(isArsenalShotgun(w)?0:1<<OPT_ACOG);
    if (w == W_RPG) w = W_M320;   // RPG-7 handles like the M320
    switch (w) {
        case W_M4: case W_MP7: case W_AK: return (1 << OPT_IRON) | (1 << OPT_REDDOT) | (1 << OPT_ACOG);
        case W_SPAS: case W_DEAGLE: return (1 << OPT_IRON) | (1 << OPT_REDDOT);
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

bool weaponCanSuppress(int w) { if(isArsenalHeavy(w))return false; if(isArsenalRevolver(w))return false;return isArsenalWeapon(w) || w == W_M4 || w == W_M24 || w == W_SPAS || w == W_MP7 || w == W_AK || w == W_DEAGLE; }
bool weaponCanGrip(int w) { return (isArsenalWeapon(w)&&((w<=W_ARSENAL_AR_10&&w!=W_ARSENAL_AR_06)||w==W_ARSENAL_SMG_05||w==W_ARSENAL_SMG_07||w==W_ARSENAL_SG_04||w==W_ARSENAL_SR_05||w==W_ARSENAL_LMG_01||w==W_ARSENAL_LMG_04||w==W_ARSENAL_LMG_05)) || w == W_M4 || w == W_MP7 || w == W_AK || w == W_SPAS; }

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

// ====================================================================================================
//  Plan 3 helpers (see weapon_logic.h)
// ====================================================================================================
void queuePush(ActionQueue& q, int kind, int arg) {
    q.kind = kind; q.arg = arg; q.ttl = ACTION_QUEUE_TTL;      // a newer press replaces the older one
}

bool queueTick(ActionQueue& q, float dt, bool ready, int& kind, int& arg) {
    if (q.kind == QA_NONE) return false;
    if (ready) { kind = q.kind; arg = q.arg; q = ActionQueue(); return true; }
    q.ttl -= std::max(0.0f, dt);
    if (q.ttl <= 0.0f) q = ActionQueue();
    return false;
}

namespace {
struct BloomRow { float perShot, maxB, decay; };      // degrees, degrees, degrees / s  (GUESSES, plan 3 B7 gives no numbers)
BloomRow bloomRow(int w) {
    if (w == W_RPG) w = W_M320;   // RPG-7 handles like the M320
    switch (w) {
        case W_M4: return {0.18f, 1.00f, 1.2f};      // M4
        case W_M134: return {0.10f, 1.50f, 1.0f};      // M134
        case W_M24: return {1.20f, 2.40f, 1.5f};      // M24: hip-firing a sniper punishes
        case W_SPAS: return {0.60f, 1.20f, 1.0f};      // SPAS
        case W_M320: return {0.30f, 0.60f, 0.5f};      // M320
        case W_MP7: return {0.22f, 1.40f, 1.5f};      // MP7
        case W_AK: return {0.28f, 1.30f, 1.2f};      // AK
        case W_SPECTRE: return {0.16f, 0.90f, 1.6f};
        case W_BASTION: return {0.28f, 1.90f, 1.0f};
        case W_THUNDER: return {0.65f, 1.60f, 1.2f};
        case W_SANDSTORM: return {1.50f, 2.80f, 1.0f};
        case W_KESTREL: return {.24f,1.65f,1.8f};
        case W_TRIDENT: return {.13f,.85f,1.9f};
        case W_ATLAS: return {.40f,1.65f,1.25f};
        case W_FRONTIER: return {.65f,1.3f,1.8f};
        case W_COACH: return {.80f,1.6f,1.8f};
        case W_MARSHAL: return {.65f,1.7f,2.2f};
        case W_DEAGLE: return {0.85f, 1.90f, 2.8f};      // .50 AE: recover between deliberate shots
        case W_FLINTKNOCK: return {0.90f, 1.90f, 2.4f};  // one ball: the bloom is gone before the reload ends
        default: return {0, 0, 1.0f};
    }
}
const float D2R = 3.14159265f / 180.0f;
}

float weaponBloomPerShot(int w) { return bloomRow(w).perShot * D2R; }
float weaponBloomMax(int w)     { return bloomRow(w).maxB * D2R; }
float weaponBloomDecay(int w)   { return bloomRow(w).decay * D2R; }
float bloomAfterShot(int w, float b) { return std::min(weaponBloomMax(w), std::max(0.0f, b) + weaponBloomPerShot(w)); }
float bloomRelax(int w, float b, float dt) { return std::max(0.0f, b - weaponBloomDecay(w) * std::max(0.0f, dt)); }
float weaponAdsSettleTime(int w) {
    if(isExpansionWeapon(w)){const float t[]={.21f,.27f,.23f,.19f,.25f,.15f,.18f,.20f,.25f,.25f,.29f,.22f,.29f,.34f,.31f,.33f,.38f,.30f,.38f,.27f};return t[w-W_EXP_HARRIER];}
    if(isArsenalHeavy(w)){const float delay[]={.38f,.42f,.34f,.29f};return delay[w-W_ARSENAL_SP_01];}
    if(isArsenalRevolver(w))return w==W_ARSENAL_RV_03?.29f:.24f;
    if(isArsenalPrecision(w)){const float delay[]={.29f,.31f,.30f,.24f,.23f,.38f};return delay[w-W_ARSENAL_SR_01];}
    if(isArsenalLmg(w)){const float delay[]={.31f,.37f,.27f,.34f,.26f,.40f};return delay[w-W_ARSENAL_LMG_01];}
    if(isArsenalSmg(w))return .17f;   // as the MP7
    if (w == W_RPG) w = W_M320;   // RPG-7 handles like the M320
    switch (w) {
        case W_M134: return 0.28f; case W_M24: return 0.28f; case W_SPAS: return 0.26f;
        case W_SPECTRE: return 0.20f; case W_BASTION: return 0.32f; case W_THUNDER: return 0.25f; case W_SANDSTORM: return 0.35f;
        case W_KESTREL: return .16f; case W_TRIDENT: return .21f; case W_ATLAS: return .27f;
        case W_FRONTIER: return .23f; case W_COACH: return .22f; case W_MARSHAL: return .17f;
        case W_M320: return 0.30f; case W_MP7: return 0.17f; case W_DEAGLE: return 0.19f; case W_FLINTKNOCK: return 0.18f; default: return 0.22f;
    }
}
float bloomAdsScale(float e) { e = std::min(1.0f, std::max(0.0f, e)); return 1.0f - e; }

const char* grenadeName(int t) {
    switch (t) { case GT_FLASH: return "FLASH"; case GT_SMOKE: return "SMOKE"; case GT_DRONE: return "DRONE"; case GT_AIR: return "AIR SUPPORT"; case GT_GUNSHIP: return "C130"; case GT_ANTIAIR: return "ANTI-AIR"; case GT_SENTRY: return "SENTRY"; case GT_DSHK: return "DSHK 38"; case GT_DECOY: return "DECOY"; case GT_SHOCK: return "SHOCK CHARGE"; case GT_EMP: return "EMP CHARGE"; case GT_STIM: return "COMBAT STIM"; case GT_AMMO_CRATE: return "AMMO CRATE"; default: return "FRAG"; }
}
float grenadeFuse(int t) {
    switch (t) { case GT_FLASH: return 1.6f; case GT_SMOKE: case GT_AIR: return 1.4f; case GT_SHOCK: return 1.25f; case GT_EMP: return 1.5f; case GT_DRONE: case GT_GUNSHIP: case GT_ANTIAIR: case GT_SENTRY: case GT_DSHK: case GT_DECOY: case GT_STIM: case GT_AMMO_CRATE: return 0; default: return 2.7f; }
}
float grenadeFuseAfterCook(int t, float cook) { return std::max(0.0f, grenadeFuse(t) - std::max(0.0f, cook)); }
bool grenadeCookable(int t) { return t == GT_FRAG; }

float flashPlayerBlind(float dist, float facingDot, bool los) {
    if (!los || dist >= FLASH_RADIUS) return 0.0f;
    float strength = 1.0f - dist / FLASH_RADIUS;
    float facing = 0.25f + 0.75f * std::min(1.0f, std::max(0.0f, facingDot));
    return 0.8f + 4.2f * strength * facing;
}
float flashEnemyBlind(float dist, bool los) {
    if (!los || dist >= FLASH_RADIUS) return 0.0f;
    float nearD = FLASH_RADIUS * 0.75f;
    if (dist <= nearD) return FLASH_BLIND_AI;
    return 1.0f + (FLASH_BLIND_AI - 1.0f) * (1.0f - (dist - nearD) / (FLASH_RADIUS - nearD));
}
float flashWhiteAlpha(float left, float total) {
    if (left <= 0.0f || total <= 0.0f) return 0.0f;
    float f = std::min(1.0f, left / total);
    if (f > 0.66f) return 1.0f;
    float k = f / 0.66f;
    return k * k * (3.0f - 2.0f * k);
}

float smokeRadiusAt(const SmokeVol& s) {
    if (s.age < 0.0f || s.age >= SMOKE_LIFE) return 0.0f;
    float g = std::min(1.0f, s.age / SMOKE_GROW);
    g = g * g * (3.0f - 2.0f * g);
    float rem = SMOKE_LIFE - s.age;
    float fade = rem >= SMOKE_FADE ? 1.0f : rem / SMOKE_FADE;
    return s.radius * g * fade;
}

bool smokeBlocksSegment(const SmokeVol& s, const Vec3& a, const Vec3& b) {
    float r = smokeRadiusAt(s);
    if (r < 0.8f) return false;                 // a thin wisp does not hide anyone
    Vec3 ab = b - a;
    float l2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
    float t = 0.0f;
    if (l2 > 1e-8f) t = ((s.pos.x - a.x) * ab.x + (s.pos.y - a.y) * ab.y + (s.pos.z - a.z) * ab.z) / l2;
    t = std::min(1.0f, std::max(0.0f, t));
    Vec3 c = a + ab * t - s.pos;
    float rr = r * 0.8f;
    return c.x * c.x + c.y * c.y + c.z * c.z < rr * rr;
}

int weaponCrosshairStyle(int w) {
    if(isArsenalPrecision(w))return 1;
    if(isArsenalSmg(w)||isPumpWeapon(w)||isArsenalShotgun(w)||isArsenalLmg(w))return 2;
    if (w == W_RPG) w = W_M320;   // RPG-7 handles like the M320
    switch (w) {
        case W_M134: case W_MP7: case W_KESTREL: case W_COACH: return 2;      // SMGs / shotguns: dynamic spread ring
        case W_M24: return 1;              // sniper: fixed dot
        case W_SPAS: return 2;              // shotgun: ring that shows the pellet cone
        case W_M320: return 3;              // launcher: T-shape, nothing covers the target
        default: return 0;             // rifles and pistols keep the classic cross (the user's own style applies)
    }
}
bool weaponCrosshairFixed(int w) { return w == W_M24||isArsenalPrecision(w); }

int hitConfirmLayers(bool head, bool kill, bool armored, int streak, int& variant, unsigned rnd, HitLayer out[4]) {
    static const float pitches[4] = {0.94f, 1.00f, 1.07f, 1.13f};
    variant = (variant + 1 + (int)(rnd % 3u)) & 3;            // always a different slot than the last hit
    float p = pitches[variant];
    int n = 0;
    if (kill) {
        float sp = 1.0f + 0.03f * (float)std::min(std::max(streak, 0), 6);      // the ding climbs with the streak
        out[n++] = { SND_KILL, 0.80f, sp * (0.98f + 0.04f * (float)(variant & 1)) };
        if (head) out[n++] = { SND_IMPACT_METAL, 0.20f, 2.0f * p };            // tink under the ding
        if (head) out[n++] = { SND_HITMARKER_HEAD, 0.45f, p };            // a headshot kill still reads as a headshot
        return n;
    }
    if (armored) {
        out[n++] = { SND_HIT, 0.50f, 0.70f * p };             // dull thud: the vest ate it
        out[n++] = { SND_HITMARKER, 0.28f, 0.80f * p };
        return n;
    }
    if (head) {
        out[n++] = { SND_HITMARKER_HEAD, 0.65f, p };
        out[n++] = { SND_IMPACT_METAL, 0.22f, 2.2f * p };      // the tink
        return n;
    }
    out[n++] = { SND_HITMARKER, 0.65f, p };
    return n;
}

float meleeLungeMax(int w, int stage) {
    if (w == W_KATANA) return stage == 2 ? 1.5f : 1.1f;      // katana
    return 0.7f;                                       // knife
}

int meleeAssistPick(const Vec3& eye, const Vec3& fwd, const Vec3* c, int n, float maxDist, float coneDeg) {
    // the cone is horizontal: eye height versus chest height must not eat the 10 degrees
    float fl = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    if (fl < 1e-4f) return -1;
    float fx = fwd.x / fl, fz = fwd.z / fl;
    float cosMin = std::cos(coneDeg * D2R);
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < n; i++) {
        float tx = c[i].x - eye.x, tz = c[i].z - eye.z;
        float d = std::sqrt(tx * tx + tz * tz);
        if (d < 0.01f || d > maxDist) continue;
        float cs = (tx * fx + tz * fz) / d;
        if (cs < cosMin) continue;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

float meleeLungeDist(float dist, float gap, float maxLunge) {
    return std::min(std::max(0.0f, dist - gap), maxLunge);
}

EjectProfile weaponEjectProfile(int w) {
    if(w==W_ARSENAL_SP_04)return {EJ_NONE,0,0,0,0};
    if(isSingleLoadLauncher(w))return {EJ_ON_OPEN,-.7f,-.3f,-.5f,5.f};
    if(w==W_ARSENAL_SP_03)return {EJ_ON_FIRE,2.f,1.f,.1f,5.f};
    if(isArsenalRevolver(w))return {EJ_ON_OPEN,-.7f,-.3f,-.5f,5.f};
    if(isArsenalBoltAction(w))return {EJ_ON_CYCLE,2.3f,2.4f,-.2f,10.f};
    if(isPumpWeapon(w))return {EJ_ON_PUMP,2.6f,2.f,-.2f,7.f};
    if(isArsenalShotgun(w))return {EJ_ON_FIRE,2.6f,2.f,-.2f,7.f};
    if(isArsenalWeapon(w))return isArsenalSmg(w)?EjectProfile{EJ_ON_FIRE,2.4f,1.4f,.5f,14.f}:EjectProfile{EJ_ON_FIRE,3.f,1.8f,0,9.f};
    if(w==W_KAR98)return {EJ_ON_CYCLE,2.3f,2.4f,-.2f,10.f};
    if(w==W_RPG)w=W_M320;
    if(isWorldWarWeapon(w))return {EJ_ON_FIRE,2.8f,1.8f,.1f,10.f};
    switch (w) {
        case W_M4: return {EJ_ON_FIRE, 3.0f, 1.8f, 0.0f, 9.0f};
        case W_M134: return {EJ_ON_FIRE, 1.3f, 0.5f, 0.0f, 6.0f};      // minigun: cases fall almost straight out
        case W_M24: return {EJ_ON_CYCLE, 2.3f, 2.4f, -0.2f, 10.0f};   // bolt action: the case leaves when the bolt is worked
        case W_SPAS: return {EJ_ON_PUMP, 2.6f, 2.0f, -0.2f, 7.0f};
        case W_M320: return {EJ_ON_OPEN, 0.7f, 0.5f, 0.0f, 3.0f};      // break-open: the 40mm case drops when the breech opens
        case W_MP7: return {EJ_ON_FIRE, 2.4f, 1.4f, 0.5f, 14.0f};     // SMG throws cases forward-right
        case W_AK: return {EJ_ON_FIRE, 3.6f, 2.2f, 0.0f, 9.0f};
        case W_SPECTRE: return {EJ_ON_FIRE, 2.4f, 1.6f, 0.0f, 10.0f};
        case W_BASTION: return {EJ_ON_FIRE, 3.2f, 1.2f, 0.0f, 8.0f};
        case W_THUNDER: return {EJ_ON_FIRE, 2.8f, 2.2f, 0.0f, 8.0f};
        case W_SANDSTORM: return {EJ_ON_FIRE, 3.5f, 2.4f, 0.0f, 7.0f};
        case W_KESTREL: return {EJ_ON_FIRE,2.7f,1.5f,.3f,13.f};
        case W_TRIDENT: return {EJ_ON_FIRE,2.6f,1.2f,-.2f,10.f};
        case W_ATLAS: return {EJ_ON_FIRE,3.4f,2.1f,.1f,8.f};
        case W_FRONTIER: return {EJ_ON_CYCLE,2.1f,2.8f,-.2f,9.f};
        case W_COACH: return {EJ_ON_OPEN,.9f,1.1f,.2f,5.f};
        case W_MARSHAL: return {EJ_ON_OPEN,.6f,.6f,.1f,8.f};
        case W_DEAGLE: return {EJ_ON_FIRE, 3.4f, 2.6f, 0.0f, 12.0f};
        default: return {EJ_NONE, 0, 0, 0, 0};
    }
}

int shellInHandPhase(float c) {
    if (c < 0.0f || c >= 1.0f) return 0;
    return c >= 0.5f ? 1 : 0;       // first half: the hand travels to the pouch (empty), second half: the shell rides to the port
}

LauncherProfile weaponLauncherProfile(int w) {
    if(w==W_EXP_MANTICORE)return {78.f,5.f,6.f,WEAPONS[w].damage,255.f,3.5f};
    if(w==W_EXP_FUSEBOX)return {52.f,11.f,4.5f,WEAPONS[w].damage,210.f,3.f};
    if(w==W_ARSENAL_SP_01)return {72.f,6.f,8.f,WEAPONS[w].damage,WEAPONS[w].damage*(65.f/640.f),4.f};
    if(w==W_ARSENAL_SP_03)return {48.f,11.f,5.2f,WEAPONS[w].damage,38.f,3.f};
    return {58.f,11.f,7.2f,756.f,225.f*(58.f/165.f),3.f};
}
