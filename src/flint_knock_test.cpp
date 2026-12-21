// Headless Flint-Knock checks: Breach.exe --alltests --suites flintknock --mute
// Pure rules first (flint_knock.h), then the roster/Armory/Evolution wiring,
// then the real Game flow offline: fire, self-launch, reload, enemy shove.
#include <cmath>
#include <memory>
#include <set>
#define private public
#include "game.h"
#undef private
#include "flint_knock.h"
#include "models.h"
#include "pvp_evolution.h"

int runFlintKnockTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? passed : failed)++;
        logLine("[flintknock] %s %s", ok ? "PASS" : "FAIL", name);
    };
    auto nearEq = [](float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; };
    const float S2 = 0.70710678f;

    // ---- pure self-knockback math ----
    Vec3 down = flint::selfKnockVelocity({0, 0, 0}, {0, -1, 0}, true);
    check("aim straight down launches straight up at full impulse",
          nearEq(down.y, flint::SELF_IMPULSE) && nearEq(down.x, 0) && nearEq(down.z, 0));
    check("down-shot apex clears a jump by about 3x",
          down.y * down.y / 40.0f > 3.4f && down.y * down.y / 40.0f < 3.8f);   // v^2/2g, g=20
    Vec3 level = flint::selfKnockVelocity({0, 0, 0}, {0, 0, -1}, true);
    check("level grounded shot hops backward with the minimum pop",
          nearEq(level.z, flint::SELF_IMPULSE) && nearEq(level.y, flint::GROUND_POP));
    Vec3 levelAir = flint::selfKnockVelocity({0, 0, 0}, {0, 0, -1}, false);
    check("level air shot gets no pop, pure backward impulse",
          nearEq(levelAir.z, flint::SELF_IMPULSE) && nearEq(levelAir.y, 0));
    Vec3 upAir = flint::selfKnockVelocity({0, 3, 0}, {0, 1, 0}, false);
    check("aim up mid-air slams the shooter back down",
          nearEq(upAir.y, 3.0f - flint::SELF_IMPULSE));
    Vec3 upGround = flint::selfKnockVelocity({0, 0, 0}, {0, S2, -S2}, true);
    check("steep-up grounded shot shoves back without the pop",
          upGround.y < 0 && nearEq(upGround.z, flint::SELF_IMPULSE * S2));
    Vec3 diag = flint::selfKnockVelocity({0, 0, 0}, {0, -S2, -S2}, false);
    check("45-degree down shot splits back and up evenly",
          nearEq(diag.y, flint::SELF_IMPULSE * S2) && nearEq(diag.z, flint::SELF_IMPULSE * S2));
    Vec3 momentum = flint::selfKnockVelocity({0, 0, -7}, {0, 0, -1}, false);
    check("impulse adds to momentum instead of replacing it",
          nearEq(momentum.z, flint::SELF_IMPULSE - 7.0f));
    Vec3 capped = flint::selfKnockVelocity({0, 0, 14}, {0, 0, -1}, false);
    check("total speed is capped after the impulse",
          nearEq(length(capped), flint::MAX_SPEED) && capped.z > 0);
    Vec3 chained = {0, 0, 0};
    for (int i = 0; i < 20; i++) chained = flint::selfKnockVelocity(chained, {0, -1, 0}, false);
    check("chained air shots cannot accelerate past the cap",
          length(chained) <= flint::MAX_SPEED + 0.01f);
    Vec3 bot = flint::selfKnockVelocity({0, 0, 0}, {0, 0, -1}, true, flint::BOT_SCALE);
    check("bot impulse and pop are capped to the bot share",
          nearEq(bot.z, flint::SELF_IMPULSE * flint::BOT_SCALE) &&
          nearEq(bot.y, flint::GROUND_POP * flint::BOT_SCALE));
    check("degenerate aim leaves velocity alone",
          nearEq(flint::selfKnockVelocity({1, 2, 3}, {0, 0, 0}, true).y, 2.0f));

    // ---- fall protection ----
    check("self-launch landing is protected inside the window",
          flint::fallProtected(3.0f, 13.5f) && flint::fallProtected(0.1f, flint::FALL_PROTECT_IMPACT));
    check("protection expires and has an impact ceiling",
          !flint::fallProtected(0.0f, 13.5f) && !flint::fallProtected(3.0f, flint::FALL_PROTECT_IMPACT + 1.0f));

    // ---- enemy knockback ----
    Vec3 shove = flint::enemyKnockback({0, -0.9f, -0.44f});
    check("enemy shove is flat-forward plus fixed up, even on a down shot",
          nearEq(shove.z, -flint::ENEMY_FORWARD) && nearEq(shove.y, flint::ENEMY_UP));
    check("enemy shove eases with distance to the floor scale",
          nearEq(flint::enemyScale(5.0f), 1.0f) && nearEq(flint::enemyScale(40.0f), flint::ENEMY_MIN_SCALE) &&
          flint::enemyScale(25.0f) < 1.0f && flint::enemyScale(25.0f) > flint::ENEMY_MIN_SCALE);
    check("enemy shove is gentler than the dropkick launch",
          flint::ENEMY_FORWARD < dropkick::KNOCK_FORWARD && flint::ENEMY_UP < dropkick::KNOCK_UP);
    // Feel retune: close-range shove is a visible throw that bounces
    // (touchdown over the 8.5 rpg_game.cpp threshold), far shove still moves.
    check("enemy shove throws and bounces, far shove still shoves",
          flint::ENEMY_FORWARD >= 12.0f && flint::ENEMY_UP > 8.5f && flint::ENEMY_UP < 13.0f &&
          flint::ENEMY_FORWARD * flint::enemyScale(40.0f) > 5.0f &&
          flint::enemyScale(flint::ENEMY_FULL_RANGE) == 1.0f);

    // ---- weapon definition vs the other hand cannons ----
    const WeaponDef& d = WEAPONS[W_FLINTKNOCK];
    check("appended id preserves every existing weapon id",
          W_FLINTKNOCK == 87 && WEAPON_COUNT == 88 && !isArsenalWeapon(W_FLINTKNOCK) && isFlintKnock(W_FLINTKNOCK));
    check("single shot, full reload after every ball",
          d.magSize == 1 && !d.automatic && d.pellets == 1 && d.kind == 0 &&
          d.reloadTime > 1.5f && d.reloadTime < 1.8f && nearEq(60.0f / d.rpm, d.reloadTime, 0.05f));
    check("close damage sits with the hand cannons, far damage falls off hard",
          d.damage >= WEAPONS[W_MARSHAL].damage && d.damage < WEAPONS[W_DEAGLE].damage &&
          nearEq(d.damage * weaponFalloff(d, 60.0f), 25.8f, 0.5f) &&
          d.damage * d.headMul > 100.0f && d.damage < 100.0f);
    check("strongest pistol recoil, iron sights only, no case to eject",
          d.recoil > WEAPONS[W_ARSENAL_RV_03].recoil && weaponStockOptic(W_FLINTKNOCK) == OPT_IRON &&
          weaponOpticMask(W_FLINTKNOCK) == 0 && !weaponCanSuppress(W_FLINTKNOCK) &&
          weaponEjectProfile(W_FLINTKNOCK).when == EJ_NONE &&
          weaponFireSound(W_FLINTKNOCK) == SND_PISTOL);

    // ---- Armory / loadout inventory ----
    const armory::WeaponMeta* meta = armory::weaponMeta(W_FLINTKNOCK);
    check("armory lists it as a standard pistol (sidearm-eligible)",
          meta && meta->category == armory::PISTOL && meta->collection == armory::STANDARD &&
          armory::isSidearm(W_FLINTKNOCK) && armory::eligible(W_FLINTKNOCK, 0) &&
          operatorCanUseWeapon(W_FLINTKNOCK, 0));
    armory::Inventory inv;
    check("inventory owns it by default like every standard gun",
          armory::ownsWeapon(inv, W_FLINTKNOCK));
    armory::Loadout loadout;
    loadout.build[1].weapon = W_FLINTKNOCK;
    prog::Profile profile;
    armory::normalize(loadout, profile);
    check("equips as the secondary without Overkill and survives normalize",
          loadout.build[1].weapon == W_FLINTKNOCK);
    check("no magazine or muzzle-device attachments, ammo and barrel only",
          !armory::compatible(W_FLINTKNOCK, armory::MAGAZINE, armory::EXTENDED_MAG) &&
          !armory::compatible(W_FLINTKNOCK, armory::MAGAZINE, armory::QUICK_MAG) &&
          !armory::compatible(W_FLINTKNOCK, armory::MUZZLE, armory::COMPENSATOR) &&
          !armory::compatible(W_FLINTKNOCK, armory::MUZZLE, armory::SUPPRESSOR) &&
          !armory::compatible(W_FLINTKNOCK, armory::OPTIC, armory::RED_DOT) &&
          armory::compatible(W_FLINTKNOCK, armory::AMMUNITION, armory::SOFT_POINT_AMMO) &&
          armory::compatible(W_FLINTKNOCK, armory::BARREL, armory::LONG_BARREL));
    {
        armory::WeaponConfig cfg; cfg.weapon = W_FLINTKNOCK;
        cfg.attachments[armory::AMMUNITION] = armory::SOFT_POINT_AMMO;
        const auto stats = armory::resolve(cfg);
        check("attachments can never grow the one-ball magazine", stats.magazine == 1);
    }
    {
        std::array<int, 10> keys; keys.fill(-1);
        check("assignable to a number key like other standard guns",
              armory::assignWeaponKey(keys, 3, W_FLINTKNOCK) && keys[3] == W_FLINTKNOCK);
    }

    // ---- Evolution pool + shaping ----
    check("classified as a hard/trick stage", pvpEvolutionHardStage(W_FLINTKNOCK));
    {
        bool shaped = true, seen = false;
        for (int count : {10, 20, 30, 40}) {   // the host-selectable rotation sizes
            for (unsigned seed = 1; seed <= 512; seed++) {
                for (int round = 0; round < 2; round++) {
                    std::set<int> unique;
                    int launchers = 0, hard = 0;
                    for (int i = 0; i < count; i++) {
                        const int w = pvpEvolutionWeapon(round * count + i, seed, count);
                        unique.insert(w);
                        launchers += WEAPONS[w].kind == 2;
                        hard += pvpEvolutionHardStage(w);
                        if (w == W_FLINTKNOCK) {
                            seen = true;
                            shaped &= i >= 2 && i < count - 1;   // never opens or closes
                        }
                        if (i + 1 < count)
                            shaped &= !(pvpEvolutionHardStage(w) &&
                                        pvpEvolutionHardStage(pvpEvolutionWeapon(round * count + i + 1, seed, count)));
                    }
                    shaped &= (int)unique.size() == count && launchers <= count / 10 && hard <= (count + 2) / 3;
                }
                shaped &= pvpEvolutionWeapon(count * 2, seed, count) == W_KATANA;
            }
        }
        check("shaped rotations hold with the Flint-Knock in the 87-gun pool", shaped);
        check("the Flint-Knock actually appears in rotations", seen);
    }

    // ---- reload state machine: one ball, committed once ----
    {
        WeaponState w; w.mag = 0; w.reserve = 12;
        const int started = reloadStart(w, W_FLINTKNOCK);
        float total = w.rl.total;
        for (int i = 0; i < 400 && w.reloading; i++) reloadAdvance(w, W_FLINTKNOCK, 1.0f / 60);
        check("reload loads exactly one ball in about 1.65 s",
              started != 0 && total > 1.5f && total < 1.8f && w.mag == 1 && w.reserve == 11 && !w.reloading);
    }

    // ---- model + icon are real geometry, not the katana fallback ----
    {
        MeshBuilder mesh[VMM_COUNT];
        buildWeaponModel(W_FLINTKNOCK, mesh);
        size_t verts = 0; bool valid = true;
        float minZ = 0;
        for (const auto& part : mesh) {
            verts += part.vertices.size();
            for (auto idx : part.indices) valid &= idx < part.vertices.size();
            for (const auto& v : part.vertices) minZ = std::min(minZ, v.pos.z);
        }
        check("viewmodel builds a long-barrelled pistol", valid && verts > 500 && minZ < -0.58f);
        MeshBuilder horn;
        buildViewMagazine(horn, W_FLINTKNOCK);
        check("reload prop (powder horn) builds", !horn.vertices.empty() && !horn.indices.empty());
        std::vector<unsigned char> icon(192 * 96 * 4);
        check("armory icon renders non-empty", renderWeaponIcon(W_FLINTKNOCK, 192, 96, icon.data()) > 400);
    }

    // ---- Game flow, offline ----
    const auto settings = g_set; const auto profile0 = prog::g_prof;
    const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    prog::g_profReadOnly = true; prog::g_prof.inventory.active = -1;
    auto fixture = std::make_unique<Game>(); Game& gm = *fixture;
    auto fresh = [&]() {
        gm.pvpStop(); gm.net.leave(); gm.resetGame();
        gm.enemies.clear(); gm.colliders.clear(); gm.ramps.clear(); gm.trav.clear();
        gm.ballisticWorld.clear(); gm.buildCollisionGrid();
        gm.state = ST_PLAY; gm.gameMode = MODE_PRACTICE; gm.demo = false; gm.mute = true;
        gm.curWeapon = gm.lastWeapon = W_FLINTKNOCK; gm.hostilesEnabled = false;
        gm.player.pos = {0, 0.5f, 0}; gm.player.vel = {0, 0, 0};
        gm.player.yaw = gm.player.pitch = 0; gm.player.onGround = true;
        gm.player.health = 100; gm.player.crouched = false;
        gm.meleeTimer = gm.throwTimer = 0; gm.clearGameplayInput();
        auto& w = gm.weapons[W_FLINTKNOCK];
        w = WeaponState(); w.mag = 1; w.reserve = 12;
        gm.flintFallProtectT = 0;
    };

    fresh(); gm.player.pitch = -1.2f;   // aim at the feet
    gm.tryFire();
    check("firing empties the one-ball magazine", gm.weapons[W_FLINTKNOCK].mag == 0);
    check("aim-down shot launches the shooter up and back",
          gm.player.vel.y > 9.0f && gm.player.vel.z > 2.0f && !gm.player.onGround);
    check("self-launch arms fall protection", gm.flintFallProtectT > 2.9f);
    check("shot starts the reload-length cooldown",
          gm.weapons[W_FLINTKNOCK].cooldown > 1.5f);

    fresh();   // level shot from the ground
    gm.tryFire();
    check("level grounded shot hops the shooter backward",
          gm.player.vel.z > 9.0f && nearEq(gm.player.vel.y, flint::GROUND_POP, 0.2f) && !gm.player.onGround);

    fresh(); gm.player.onGround = false; gm.player.pitch = 1.2f;   // aim up mid-air
    gm.tryFire();
    check("aim-up air shot pushes the shooter down and back",
          gm.player.vel.y < -9.0f && gm.player.vel.z > 2.0f);

    fresh();
    gm.weapons[W_FLINTKNOCK].mag = 0;
    gm.tryFire();
    check("dry fire does not launch the shooter",
          nearEq(gm.player.vel.y, 0) && nearEq(gm.player.vel.z, 0) && gm.flintFallProtectT == 0);

    fresh();   // enemy shove on hit (ADS + seeded spread, like deagle_test)
    {
        Enemy e; e.pos = {0, 0, -6}; e.health = e.maxHealth = 500; e.scale = 1; e.zombie = true;
        gm.enemies.push_back(e);
    }
    gm.player.pos = {0, 0, 0}; gm.player.eye = gm.player.eyeTarget = 1.2f;
    gm.adsT = 1; gm.aiming = true; gm.bloom = 0; rnd01Seed(831);
    gm.tryFire();
    check("hit enemy takes damage and is shoved away",
          gm.enemies[0].health < 500 && gm.enemies[0].launch.active && gm.enemies[0].flyVel.z < -10.0f &&
          gm.enemies[0].flyVel.y > 7.0f);

    g_set = settings; prog::g_prof = profile0;
    prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly;
    logLine("[flintknock] %d passed, %d failed", passed, failed);
    return failed ? 1 : 0;
}
