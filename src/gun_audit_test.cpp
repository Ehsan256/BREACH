// "gunaudit": one row per playable gun and hard limits per class, so a single odd gun cannot slip in unnoticed.
// Numbers come from the same functions the game uses (resolve, reload state machine, shot cadence, falloff).
#include "game.h"
#include "armory_game.h"
#include "pvp_evolution.h"
#include "weapon_logic.h"
#include <cmath>
#include <string>

bool pvpEvolutionGunEligible(int weapon);

namespace {
enum GunClass { GC_PISTOL, GC_REVOLVER, GC_SMG, GC_RIFLE, GC_SNIPER, GC_FIFTY, GC_LMG, GC_HEAVY, GC_SHOTGUN, GC_LAUNCHER, GC_SPECIAL };
const char* const CLASS_NAME[] = {"pistol","revolver","smg","rifle","sniper","sniper .50","lmg","heavy lmg","shotgun","launcher","special"};
const float RELOAD_LIMIT[]     = { 2.0f,    2.5f,      2.0f, 2.4f,   2.9f,    3.3f,        3.6f, 4.0f,       2.5f,     2.6f,      2.6f};
const float SHELL_LIMIT = .36f;

GunClass classOf(int w) {
    if (WEAPONS[w].kind == 2) return GC_LAUNCHER;
    if (w == W_FLINTKNOCK) return GC_SPECIAL;      // Skyfall is balanced around its slow reload
    if (w == W_MARSHAL || isArsenalRevolver(w)) return GC_REVOLVER;
    if (w == W_DEAGLE || w == W_VIPER9) return GC_PISTOL;
    if (w == W_SANDSTORM || w == W_ARSENAL_SR_06) return GC_FIFTY;
    if (w == W_M24 || w == W_KAR98 || isArsenalPrecision(w)) return GC_SNIPER;
    if (w == W_M134 || w == W_ARSENAL_SP_02 || w == W_ARSENAL_LMG_02 || w == W_ARSENAL_LMG_06) return GC_HEAVY;
    if (w == W_BASTION || isArsenalLmg(w)) return GC_LMG;
    if (WEAPONS[w].pellets > 1) return GC_SHOTGUN;
    if (w == W_ARSENAL_SP_04) return GC_SPECIAL;
    if (w == W_MP7 || w == W_KESTREL || w == W_THOMPSON || w == W_MP40 || isArsenalSmg(w)) return GC_SMG;
    return GC_RIFLE;
}

float reloadSeconds(int w, bool empty) {
    armory::WeaponConfig c; c.weapon = w;
    return weaponBuildReloadDuration(c, empty);
}

// Milliseconds from the first hit to a kill on a 100 health player without armour, every shot a torso hit.
float killMs(int w, float dist) {
    const WeaponDef& d = WEAPONS[w];
    const float each = d.damage * d.pellets * weaponFalloff(d, dist);
    if (each <= 0) return -1;
    WeaponState s; s.mag = 999;
    float health = 100, t = 0;
    for (int shot = 0; shot < 200; shot++) {
        health -= each * (shot > 0 && isChargeWeapon(w) ? chargeDamageMul(CHARGE_MIN_TIME) : 1.f);
        if (health <= .001f) return t * 1000;
        t += weaponShotCooldown(s, w, d.rpm) + (isChargeWeapon(w) ? CHARGE_MIN_TIME : 0);   // a charged first shot, then quick taps
    }
    return -1;
}
}

int runGunAuditTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](bool ok, const char* gun, const char* rule, float value, float low, float high) {
        ok ? passed++ : failed++;
        if (!ok) logLine("[gunaudit] FAIL %s: %s is %.2f (allowed %.2f to %.2f)", gun, rule, value, low, high);
    };
    int evolution = 0, carried[SKIN_COUNT] = {};
    logLine("[gunaudit] id | gun | class | damage x pellets | rpm | mag | reload / empty | kill ms 10 / 30 / 60 m | aim ms | bloom");
    for (int w = 0; w < WEAPON_COUNT; w++) {
        const bool evo = pvpEvolutionGunEligible(w), loadout = armory::loadoutGun(w);
        if (WEAPONS[w].kind == 1 || (!evo && !loadout && !isWorldWarWeapon(w))) continue;
        evolution += evo;
        for (int skin = 0; skin < SKIN_COUNT; skin++) carried[skin] += armory::eligible(w, skin);
        const WeaponDef& d = WEAPONS[w];
        const GunClass c = classOf(w);
        const float tactical = reloadSeconds(w, false), empty = reloadSeconds(w, true);
        const float k10 = killMs(w, 10), k30 = killMs(w, 30), k60 = killMs(w, 60);
        logLine("[gunaudit] %2d | %-18s | %-10s | %5.1f x%-2d | %4.0f | %3d | %.2f / %.2f | %4.0f / %4.0f / %4.0f | %3.0f | %.2f%s%s",
                w, d.name, CLASS_NAME[c], d.damage, d.pellets, d.rpm, d.magSize, tactical, empty, k10, k30, k60,
                weaponAdsSettleTime(w) * 1000, weaponBloomPerShot(w) * 57.29578f, evo ? " | evolution" : "", loadout ? " | loadout" : "");
        // reloads
        if (reloadProfile(w).shell) {
            armory::WeaponConfig cfg; cfg.weapon = w;
            const float shell = weaponBuildReloadState(cfg, true).shellTime;
            check(shell <= SHELL_LIMIT + .001f, d.name, "seconds per shell", shell, 0, SHELL_LIMIT);
        } else check(empty <= RELOAD_LIMIT[c] + .005f, d.name, "reload with an empty magazine", empty, 0, RELOAD_LIMIT[c]);
        if (d.kind == 2) continue;
        // time to kill
        if (w == W_VIPER9) check(k10 >= 180 && k10 <= 320, d.name, "ms to kill at 10 m", k10, 180, 320);
        if (w == W_HELION) check(k30 >= 180 && k30 <= 320, d.name, "ms to kill at 30 m", k30, 180, 320);
        if (d.automatic && d.pellets == 1 && c == GC_SMG) check(k10 >= 180 && k10 <= 320, d.name, "ms to kill at 10 m", k10, 180, 320);
        if (d.automatic && d.pellets == 1 && (c == GC_RIFLE || c == GC_LMG)) check(k30 >= 180 && k30 <= 320, d.name, "ms to kill at 30 m", k30, 180, 320);
        if (c == GC_SNIPER || c == GC_FIFTY) {
            if (isBoltActionWeapon(w) || c == GC_FIFTY) check(d.damage >= 100, d.name, "bolt-action torso damage", d.damage, 100, 999);
            else check(d.damage >= 50 && d.damage < 100, d.name, "semi-automatic torso damage", d.damage, 50, 99);
        }
        if (d.pellets > 1 && w != W_SPAS) {     // SPAS-12 has separate player and AI values (versusDamageMul)
            const float blast = d.damage * d.pellets;
            check(blast >= (d.automatic ? 75 : 110) && blast <= 220, d.name, "full blast damage", blast, 110, 220);
            check(blast * weaponFalloff(d, 25) < 100, d.name, "blast damage at 25 m", blast * weaponFalloff(d, 25), 0, 100);
        }
        // every bullet loses power somewhere and every gun spreads when it is hosed from the hip
        check(d.minMul < .999f, d.name, "damage left at long range", d.minMul, .1f, .99f);
        check(weaponBloomPerShot(w) > 0, d.name, "hip spread per shot", weaponBloomPerShot(w), .01f, 9);
        // a sight the loadout offers must be the sight the player gets
        for (int o = OPT_IRON; o < OPT_COUNT; o++) {
            const int item = armory::IRON_SIGHT + o;
            if (armory::compatible(w, armory::OPTIC, item))
                check(weaponOpticOf(w, o) == o, d.name, "sight offered but not fitted: optic", (float)o, (float)weaponOpticOf(w, o), (float)weaponOpticOf(w, o));
        }
    }
    check(evolution >= 40, "EVOLUTION", "guns in the pool", (float)evolution, 40, 99);
    for (int skin = 0; skin < SIGNATURE_COUNT; skin++) check(carried[skin] >= 40, "LOADOUT", "guns one operator can carry", (float)carried[skin], 40, 99);
    logLine("[gunaudit] evolution %d guns; loadouts %d / %d / %d / %d", evolution, carried[0], carried[1], carried[2], carried[3]);
    if (passed) logLine("[gunaudit] PASS %d checks inside their limits", passed);
    logLine("[gunaudit] end: %d passed, %d failed", passed, failed);
    return failed;
}
