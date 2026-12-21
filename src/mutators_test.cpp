// --mutatorstest (alltests suite "mutators"): Phase 2 mutators + Chaos Playlist.
// Pure checks: mode compatibility, scales, weapon predicate, derived rules,
// HC1 sync/persistence roundtrip and the chaos roll. Live enforcement (gravity,
// kits, vampire, HUD) is exercised by playtest; see docs/MUTATORS.md.
#include "game.h"
#include "host_config.h"
#include "mutators.h"
#include <string>

int runMutatorsTests(Game&) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { logLine("[mutators] %s %s", ok ? "PASS" : "FAIL", name); if (!ok) failures++; };
    using namespace mutators;
    using matchset::Config;

    // ---- defaults: master ON, chaos OFF (stop-bleeding), no mutators selected
    {
        Config c;
        check(c.mutatorsEnabled && !c.chaosPlaylist && c.mutatorMask == 0 &&
              !c.grappleAll && !c.emotes && !c.mapEditor && !c.dynamicEvents && !c.convoyEnabled,
              "mutators master ON; chaos/grapple/emotes/editor/events/convoy default OFF");
        const hostcfg::ToggleDef* m = hostcfg::findToggle("mutators");
        const hostcfg::ToggleDef* ch = hostcfg::findToggle("chaos_playlist");
        check(m && m->defaultValue == 1 && ch && ch->defaultValue == 0,
              "host-config registry: mutators default ON, chaos_playlist default OFF");
        bool offDefaults = true;
        for (const char* key : {"grapple_all", "emotes", "map_editor", "dynamic_events", "mode_convoy"}) {
            const hostcfg::ToggleDef* d = hostcfg::findToggle(key);
            offDefaults &= d && d->defaultValue == 0;
        }
        check(offDefaults, "host-config registry: grapple/emotes/editor/events/convoy default OFF");
    }

    // ---- compatibility matrix
    {
        bool sealed = true;
        for (int mode : { PVP_DEATH_RACE, PVP_INFECTION, PVP_HUNT, PVP_CHRISTMAS, PVP_SND, PVP_CASTEL, PVP_TRAIN })
            for (int b = 0; b < COUNT; b++) sealed &= !allowedInMode(mode, b);
        check(sealed, "Death Race/Infection/Hunt/Christmas and removed modes allow no mutators");
        check(allowedInMode(PVP_EVOLUTION, LOW_GRAVITY) && allowedInMode(PVP_EVOLUTION, SPEED) &&
              !allowedInMode(PVP_EVOLUTION, PISTOLS_ONLY) && !allowedInMode(PVP_EVOLUTION, RANDOM_LOADOUTS) &&
              !allowedInMode(PVP_EVOLUTION, VAMPIRE) && !allowedInMode(PVP_EVOLUTION, ONE_HIT_MELEE),
              "Evolution excludes weapon/random/vampire/one-hit mutators");
        check(!allowedInMode(PVP_ROCKET_RIOT, PISTOLS_ONLY) && !allowedInMode(PVP_KNOCKOUT, RANDOM_LOADOUTS) &&
              !allowedInMode(PVP_KNIVES, FLINT_KNOCK_ONLY) && !allowedInMode(PVP_WW2, PISTOLS_ONLY) &&
              allowedInMode(PVP_ROCKET_RIOT, LOW_GRAVITY) && allowedInMode(PVP_KNIVES, VAMPIRE),
              "Rocket Riot/Knockout/Knives/WW2 exclude weapon+random mutators");
        bool tdmAll = true;
        for (int b = 0; b < COUNT; b++) tdmAll &= allowedInMode(PVP_TDM, b);
        check(tdmAll, "TDM allows every mutator");
        check(std::string(blockedReason(PVP_TDM, FLINT_KNOCK_ONLY, 1 << PISTOLS_ONLY)).size() > 0 &&
              std::string(blockedReason(PVP_TDM, SPEED, 1 << PISTOLS_ONLY)).empty(),
              "weapon mutators are mutually exclusive, with a reason");
        check(sanitizeMask(PVP_TDM, (1 << PISTOLS_ONLY) | (1 << FLINT_KNOCK_ONLY)) == (1 << PISTOLS_ONLY),
              "sanitize resolves a both-weapon-bits mask to pistols only");
        check(sanitizeMask(PVP_INFECTION, ALL_MASK) == 0 && sanitizeMask(PVP_SND, ALL_MASK) == 0,
              "sanitize empties the mask in sealed/removed modes");
    }

    // ---- the on() gate + scales
    {
        Config c;
        c.mutatorMask = (1 << LOW_GRAVITY) | (1 << SPEED) | (1 << ONE_HIT_MELEE) | (1 << VAMPIRE);
        check(on(c, PVP_TDM, LOW_GRAVITY) && !on(c, PVP_INFECTION, LOW_GRAVITY),
              "on() requires mode compatibility");
        c.mutatorsEnabled = false;
        check(!on(c, PVP_TDM, LOW_GRAVITY) && activeMask(c, PVP_TDM) == 0 &&
              gravityScale(c, PVP_TDM) == 1.0f && speedScale(c, PVP_TDM) == 1.0f,
              "master OFF makes every mutator inert");
        c.mutatorsEnabled = true;
        check(gravityScale(c, PVP_TDM) == 0.35f && jumpScale(c, PVP_TDM) > 1.0f &&
              terminalVelocity(c, PVP_TDM) == -12.0f && speedScale(c, PVP_TDM) == 1.5f,
              "low-gravity and speed scales");
        check(meleeDamage(c, PVP_TDM, 55.0f) == 200.0f && meleeCeiling(c, PVP_TDM) == 200.0f &&
              meleeCeiling(Config(), PVP_TDM) == 55.0f,
              "one-hit melee damage and host ceiling (55 normally)");
        check(healOnKill(c, PVP_TDM, 50.0f, 100.0f) == 35.0f &&
              healOnKill(c, PVP_TDM, 90.0f, 100.0f) == 10.0f &&
              healOnKill(c, PVP_TDM, 100.0f, 100.0f) == 0.0f &&
              healOnKill(c, PVP_JUGGERNAUT, 500.0f, 2400.0f) == 0.0f &&
              healOnKill(c, PVP_JUGGERNAUT, 80.0f, 2400.0f) == 20.0f,
              "vampire heals +35 capped at 100 (Juggernaut role included)");
    }

    // ---- weapon predicate (armory categories: PISTOL=5, MELEE=7, AR=0)
    {
        Config pistols; pistols.mutatorMask = 1 << PISTOLS_ONLY;
        Config flint; flint.mutatorMask = 1 << FLINT_KNOCK_ONLY;
        check(weaponAllowed(pistols, PVP_TDM, W_DEAGLE, 5, false) &&
              !weaponAllowed(pistols, PVP_TDM, W_M4, 0, false) &&
              weaponAllowed(pistols, PVP_TDM, -2, -1, false) &&
              weaponAllowed(pistols, PVP_TDM, W_KATANA, 7, false),
              "pistols-only allows sidearms and melee, refuses rifles");
        check(weaponAllowed(flint, PVP_TDM, W_FLINTKNOCK, 5, true) &&
              !weaponAllowed(flint, PVP_TDM, W_DEAGLE, 5, false),
              "flint-knock-only allows only the Flint-Knock");
        check(!grantsAllowed(pistols, PVP_TDM) && grantsAllowed(Config(), PVP_TDM),
              "weapon mutators zero gadget/streak/shop grants");
    }

    // ---- derived rules
    {
        Config c;
        c.mutatorMask = (1 << INFINITE_AMMO) | (1 << HEAVY_DROPKICK);
        c.stamina = matchset::STAMINA_INFINITE;
        applyDerived(c, PVP_TDM);
        check(c.infiniteAmmo && c.dropkick == matchset::DROPKICK_HEAVY && c.stamina == 50,
              "derived: infinite ammo forced, dropkick HEAVY, stamina capped at 50%");
        Config sealed;
        sealed.mutatorMask = ALL_MASK;
        applyDerived(sealed, PVP_DEATH_RACE);
        check(sealed.mutatorMask == 0 && !sealed.infiniteAmmo,
              "derived: sealed mode sanitizes the mask away");
        // Leak regression: derivation is reversible and idempotent. The host's
        // own settings come back when the mutators go away, however often
        // applyDerived runs in between.
        Config leak;
        leak.stamina = 80; leak.dropkick = matchset::DROPKICK_NORMAL; leak.infiniteAmmo = false;
        leak.mutatorMask = (1 << INFINITE_AMMO) | (1 << HEAVY_DROPKICK);
        applyDerived(leak, PVP_TDM);
        applyDerived(leak, PVP_TDM);   // re-derive must not capture derived values as base
        check(leak.infiniteAmmo && leak.dropkick == matchset::DROPKICK_HEAVY && leak.stamina == 50,
              "derived: re-deriving keeps the forced rules");
        leak.mutatorMask = 0;
        applyDerived(leak, PVP_TDM);
        check(!leak.infiniteAmmo && leak.dropkick == matchset::DROPKICK_NORMAL && leak.stamina == 80,
              "derived: mask cleared restores host ammo/dropkick/stamina (no leak)");
        leak.mutatorMask = (1 << INFINITE_AMMO) | (1 << HEAVY_DROPKICK);
        applyDerived(leak, PVP_TDM);
        clearDerived(leak);
        check(!leak.infiniteAmmo && leak.dropkick == matchset::DROPKICK_NORMAL && leak.stamina == 80,
              "derived: clearDerived restores host settings");
    }

    // ---- HC1 sync + persistence roundtrip
    {
        Config host;
        host.mutatorMask = (1 << LOW_GRAVITY) | (1 << VAMPIRE);
        host.mutatorsEnabled = true;
        host.chaosPlaylist = false;
        Config client;
        client.mutatorMask = 1 << SPEED;
        check(hostcfg::decode(hostcfg::encode(host), client) &&
              client.mutatorMask == host.mutatorMask && client.mutatorsEnabled && !client.chaosPlaylist,
              "HC1 roundtrip carries mask + master + chaos (host wins on clients)");
        std::map<std::string, int> prefs;
        hostcfg::capturePrefs(host, prefs);
        Config restored;
        hostcfg::applyPrefs(prefs, restored);
        check(restored.mutatorMask == host.mutatorMask && !restored.chaosPlaylist,
              "host prefs persist the mask and toggles (hostcfg_mutator_mask)");
        Config hostile;
        check(hostcfg::decode("HC1:mutators=1,mutator_mask=-1", hostile) &&
              hostile.mutatorMask == ALL_MASK,
              "a hostile mask is clamped to the known bits");
    }

    // ---- chaos roll
    {
        bool ok = true, varied = false;
        int first = -1;
        for (unsigned seed = 1; seed <= 200; seed++) {
            const int mask = rollChaosMask(seed * 7919u, PVP_TDM, true);
            int bits = 0;
            for (int b = 0; b < COUNT; b++) if (mask & (1 << b)) bits++;
            ok &= bits >= 1 && bits <= CHAOS_MAX;
            ok &= !((mask & (1 << PISTOLS_ONLY)) && (mask & (1 << FLINT_KNOCK_ONLY)));
            ok &= !(mask & (1 << NO_HUD)) && !(mask & (1 << BIG_HEAD));
            ok &= !((mask & (1 << FLINT_KNOCK_ONLY)) && (mask & (1 << INFINITE_AMMO)));
            ok &= !((mask & (1 << FLINT_KNOCK_ONLY)) && (mask & (1 << RANDOM_LOADOUTS)));
            ok &= !((mask & (1 << SPEED)) && (mask & (1 << LOW_GRAVITY)));
            ok &= mask == sanitizeMask(PVP_TDM, mask);
            if (first < 0) first = mask; else if (mask != first) varied = true;
        }
        check(ok && varied, "chaos rolls 1-2 curated, non-conflicting mutators (no No HUD/Big Head)");
        check(rollChaosMask(42, PVP_DEATH_RACE, true) == 0 &&
              rollChaosMask(42, PVP_INFECTION, true) == 0 &&
              rollChaosMask(42, PVP_SND, true) == 0 &&
              rollChaosMask(42, PVP_TDM, false) == 0,
              "chaos never rolls sealed/removed modes or with the master off");
        check(chaosAllowed(PVP_TDM, SPEED) && !chaosAllowed(PVP_TDM, NO_HUD) &&
              !chaosAllowed(PVP_TDM, BIG_HEAD) && allowedInMode(PVP_TDM, NO_HUD) &&
              chaosConflict(FLINT_KNOCK_ONLY, INFINITE_AMMO) &&
              chaosConflict(SPEED, LOW_GRAVITY) && !chaosConflict(SPEED, VAMPIRE),
              "chaos curated pool/exclusions are chaos-only (manual picks unaffected)");
        bool objectiveOk = true;
        for (unsigned seed = 1; seed <= 200; seed++)
            objectiveOk &= !(rollChaosMask(seed * 104729u, PVP_DOM, true) & (1 << NO_HUD));
        check(objectiveOk, "chaos never rolls No HUD in objective modes");
        const int evo = rollChaosMask(1234, PVP_EVOLUTION, true);
        check(evo == sanitizeMask(PVP_EVOLUTION, evo) && !(evo & (1 << VAMPIRE)),
              "chaos respects Evolution exclusions");
        check(maskLabel((1 << LOW_GRAVITY) | (1 << SPEED)) == "LOW GRAVITY + SPEED 1.5X" && maskLabel(0).empty(),
              "mask label for banner/post-match");
    }

    logLine("[mutators] %s (%d failures)", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
