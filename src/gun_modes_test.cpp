// "gunmodes": every mode with every gun it allows. Each gun is equipped, aimed, fired, reloaded and scored through the
// same calls a match uses, so a gun that is offered in a mode but does nothing there is reported by name.
#include "game.h"
#include "armory_game.h"
#include "mapdef.h"
#include "weapon_logic.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

int runGunModesTests(Game&) {
    int passed = 0, failed = 0;
    const Settings saved = g_set;
    constexpr float DT = 1 / 60.f;
    auto check = [&](bool ok, const char* mode, int gun, const char* what) {
        ok ? passed++ : failed++;
        if (!ok) logLine("[gunmodes] FAIL %s / %s: %s", mode, gun >= 0 ? WEAPONS[gun].name : "-", what);
    };
    auto release = [](Game& g) { g.clearGameplayInput(); g.aiming = g.adsLatch = false; };
    auto ready = [&](Game& g, int gun) {
        release(g);
        for (auto& w : g.weapons) { reloadCancel(w); w.cooldown = w.switchTimer = 0; }
        g.curWeapon = gun; g.actQueue = ActionQueue(); g.player.sprinting = false; g.sprintOutT = 0; g.player.health = 100;
        auto& w = g.weapons[gun];
        w.mag = weaponMagSize(w, gun); w.reserve = weaponMaxReserve(w, gun);
        for (auto& e : g.pvpm.pl) { e.health = 100; e.protectUntil = 0; }
        g.updateWeapons(DT);
        w.cooldown = w.switchTimer = 0;
    };
    // `endless`: the mode refills the reserve. `scoring`: the rival can be shot through the common damage path.
    auto exercise = [&](Game& g, const char* mode, int gun, bool aims, bool endless, bool scoring) {
        ready(g, gun);
        auto& w = g.weapons[gun];
        check(g.curWeapon == gun, mode, gun, "allowed gun is taken away");
        if (g.curWeapon != gun) return;
        if (aims) {
            for (int n = 0; n < 60; n++) { g.mouseDown[1] = true; g.updateWeapons(DT); }
            check(g.adsT > .95f, mode, gun, "does not aim");
            release(g);
            for (int n = 0; n < 45; n++) g.updateWeapons(DT);
        }
        const bool bottomless = g.deathRaceOn() && WEAPONS[gun].kind == 2;      // Death Race launchers never use up a magazine
        const int before = w.mag, shots = g.presentationShots;
        auto fired = [&] { return bottomless ? g.presentationShots > shots : w.mag < before; };
        g.mousePressed[0] = g.mouseDown[0] = true; g.updateWeapons(DT); g.mousePressed[0] = false;
        for (int n = 0; n < 90 && !fired(); n++) g.updateWeapons(DT);      // spin-up and charge guns need the trigger held
        g.mouseDown[0] = false;
        for (int n = 0; n < 6; n++) g.updateWeapons(DT);
        check(fired(), mode, gun, "does not fire");
        if (bottomless) check(w.mag == before && !w.reloading, mode, gun, "uses up its magazine in Death Race");
        ready(g, gun);
        w.mag = 0; w.reserve = endless ? 0 : weaponMaxReserve(w, gun);
        g.updateWeapons(DT);
        if (bottomless) check(!w.reloading && w.mag == weaponMagSize(w, gun), mode, gun, "still needs a reload in Death Race");
        if (!w.reloading) g.startReload();
        float seconds = 0;
        for (; seconds < 9 && w.mag < weaponMagSize(w, gun); seconds += DT) { g.updateWeapons(DT); if (!w.reloading && w.mag < weaponMagSize(w, gun)) g.startReload(); }
        check(w.mag == weaponMagSize(w, gun), mode, gun, "does not reload to a full magazine");
        if (endless) check(w.reserve > 0, mode, gun, "reserve is not endless");
        if (scoring && WEAPONS[gun].kind == 0) {
            ready(g, gun);
            const Vec3 from = g.player.pos + Vec3(0, 1.6f, 0);
            auto* rival = g.pvpm.find(2);
            check(rival && rival->alive && g.pvpDamage(g.pvpLocalId(), 2, std::min(20.f, WEAPONS[gun].damage), false, from, gun), mode, gun, "deals no damage");
            if (rival) { rival->alive = true; rival->health = 100; }
        }
        release(g);
    };
    auto replaced = [&](Game& g, const char* mode) {       // a gun the mode forbids must not stay in the hands
        int kept = -1;
        for (int gun = 0; gun < WEAPON_COUNT; gun++) if (!g.pvpEvolutionAllowedWeapon(gun)) {
            g.curWeapon = gun; g.updateWeapons(DT);
            if (g.curWeapon == gun) kept = gun;
        }
        check(kept < 0, mode, kept, "forbidden gun stays equipped");
    };
    auto fixture = std::make_unique<Game>();
    Game& g = *fixture;
    int built = -1;
    auto openMap = [&](int map, int gameMode) {
        g.pvpStop(); g.gameMode = gameMode; g.mapIndex = map;
        if (built != map) { g.buildLevel(); built = map; }
        g.resetGame(); g.state = ST_PLAY; g.hostilesEnabled = false; release(g);
    };
    // Each operator owns some guns: pick one who can hold this gun, or report that nobody can.
    auto owner = [](int gun) { for (int s = 0; s < SIGNATURE_COUNT; s++) if (operatorCanUseWeapon(gun, s)) return s; return -1; };

    struct Row { int mode; const char* name; };
    static const Row FULL[] = {{PVP_TDM,"TEAM DEATHMATCH"},{PVP_FFA,"FREE FOR ALL"},{PVP_DOM,"DOMINATION"},{PVP_SND,"SEARCH & DESTROY"},{PVP_HP,"HARDPOINT"},
        {PVP_CASTEL,"CASTEL"},{PVP_TRAIN,"TRAIN"},{PVP_INFECTION,"INFECTION"},{PVP_DEATH_RACE,"DEATH RACE"},{PVP_EVOLUTION,"EVOLUTION"},{PVP_WW2,"WWII"},
        {PVP_ROCKET_RIOT,"ROCKET RIOT"},{PVP_KNOCKOUT,"KNOCKOUT"},{PVP_SKYFALL,"SKYFALL"}};
    for (const Row& row : FULL) {
        int map = -1;
        for (int m = 0; m < mapDefCount() && map < 0; m++) if (const auto* r = pvpRulesForMap(m)) if (r->supports(row.mode)) map = m;
        check(map >= 0, row.name, -1, "no map supports the mode");
        if (map < 0) continue;
        const int before = passed + failed, badBefore = failed;
        openMap(map, MODE_DEATHMATCH);
        g_set.skin = 0;
        const bool started = g.pvpStart(row.mode);
        check(started, row.name, -1, "match does not start");
        if (!started) continue;
        const int me = g.pvpLocalId();
        if (!g.pvpm.find(2)) g.pvpm.addPlayer(2, 1, "RIVAL");
        g.pvpUpdate(DT);
        auto* self = g.pvpm.find(me); auto* rival = g.pvpm.find(2);
        self->alive = rival->alive = true; rival->connected = true;
        if (row.mode != PVP_FFA && row.mode != PVP_EVOLUTION && row.mode != PVP_INFECTION && self->team == rival->team) rival->team = 1 - self->team;
        g.state = ST_PLAY;
        if (row.mode == PVP_KNOCKOUT) { g.pvpm.riotWaiting = g.knockout.waiting = false; g.knockout.kickoff = 0; g.knockout.epoch = g.pvpm.epoch; }   // play has begun: nobody may fire while waiting for players or during the kick-off
        const bool race = row.mode == PVP_DEATH_RACE, arena = pvpRocketArenaMode(row.mode) || row.mode == PVP_SKYFALL;
        if (row.mode == PVP_INFECTION) {
            g.pvpm.infection.phase = INFECTION_ACTIVE; self->team = INFECTION_SURVIVOR; rival->team = INFECTION_INFECTED;
            g.pvpAppliedLife = self->life; g.infectionSpawnLoadout();
        }
        if (race) {
            g.deathRaceUpdate(.02f); g.race.phase = DR_RACING; g.race.time = DEATH_RACE_WEAPONS_GRACE + 1;
            for (auto& car : g.race.cars) { car.passed = DEATH_RACE_WEAPONS_GATE; car.protect = 0; }
        }
        int guns = 0;
        auto perGun = [&](int gun) {
            if (race) for (auto& car : g.race.cars) car.launchers = DEATH_RACE_LAUNCHERS_PER_LAP;
            guns++;
            exercise(g, row.name, gun, !race && !arena, row.mode == PVP_INFECTION || (race && WEAPONS[gun].kind == 2), !race && !arena);
        };
        if (row.mode == PVP_EVOLUTION) {
            for (int stage = 0; stage < g.pvpm.evolutionStageCount(); stage++) {
                self->evolutionStage = stage;
                const int gun = g.pvpm.evolutionWeapon(stage);
                if (WEAPONS[gun].kind == 1) continue;
                g.pvpEvolutionSyncLoadout(true);
                perGun(gun);
            }
        } else if (row.mode == PVP_INFECTION) {
            for (int gun = 0; gun < WEAPON_COUNT; gun++) if (armory::loadoutGun(gun) && !armory::explosive(gun) && owner(gun) >= 0) {
                g_set.skin = owner(gun); g.infectionGuns[0] = gun; perGun(gun);
            }
            for (int n = 0; n < armory::GUN_SLOTS; n++) g.infectionGuns[n] = armory::Loadout().build[n].weapon;
        } else for (int gun = 0; gun < WEAPON_COUNT; gun++) {
            if (WEAPONS[gun].kind == 1) continue;
            if (owner(gun) >= 0) g_set.skin = owner(gun);
            else if (race) continue;                       // cut and mode-only guns cannot reach a race through a loadout
            if (g.pvpEvolutionAllowedWeapon(gun)) perGun(gun);
        }
        const int most = row.mode == PVP_WW2 ? 1 : arena ? 1 : row.mode == PVP_EVOLUTION ? 19 : 40;
        check(guns >= most, row.name, -1, "too few guns reach the mode");
        if (!race) { g_set.skin = 0; replaced(g, row.name); }
        g.pvpStop();
        logLine("[gunmodes] %-17s %2d guns, %4d checks, %d failed", row.name, guns, passed + failed - before, failed - badBefore);
    }
    // Wave modes: the same guns against an AI opponent.
    for (int mode : {int(MODE_SURVIVAL), int(MODE_PRACTICE), int(MODE_ZOMBIE)}) {
        const int before = passed + failed, badBefore = failed; int guns = 0;
        openMap(0, mode);
        g.hostilesEnabled = true; g.enemies.clear();
        for (int n = 0; n < 20 && g.enemies.empty(); n++) g.spawnEnemy();
        g.hostilesEnabled = false;
        check(!g.enemies.empty(), MODE_NAMES[mode], -1, "no opponent to shoot");
        for (int gun = 0; gun < WEAPON_COUNT; gun++) if (WEAPONS[gun].kind != 1 && owner(gun) >= 0) {
            g_set.skin = owner(gun); guns++;
            exercise(g, MODE_NAMES[mode], gun, true, false, false);
            if (WEAPONS[gun].kind == 0 && !g.enemies.empty()) {
                auto& e = g.enemies.front(); e.alive = true; e.health = 100000;
                const float health = e.health;
                g.damageEnemy(e, WEAPONS[gun].damage, false, e.pos + Vec3(0, 1.2f, 0), false, gun);
                check(e.health < health, MODE_NAMES[mode], gun, "deals no damage");
            }
        }
        check(guns >= 40, MODE_NAMES[mode], -1, "too few guns reach the mode");
        logLine("[gunmodes] %-17s %2d guns, %4d checks, %d failed", MODE_NAMES[mode], guns, passed + failed - before, failed - badBefore);
    }
    g_set = saved;
    if (passed) logLine("[gunmodes] PASS %d checks", passed);
    logLine("[gunmodes] end: %d passed, %d failed", passed, failed);
    return failed;
}
