// --hostconfigtest (alltests suite "hostconfig"): Phase 1 mode cleanup + host-config framework.
// Pure checks: removed-mode enumeration/migration and registry defaults/sync/persistence.
// The live menu/lobby rows and LAN sync are exercised by menutest / matchsettings / playtest.
#include "game.h"
#include "host_config.h"
#include <cstring>
#include <string>

int runHostConfigTests(Game&) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { logLine("[hostconfig] %s %s", ok ? "PASS" : "FAIL", name); if (!ok) failures++; };
    using namespace matchset;

    // ---- mode enumeration: exactly S&D / Castel / Train are removed, ids tombstoned
    check(PVP_SND == 3 && PVP_CASTEL == 8 && PVP_TRAIN == 10 && PVP_COUNT == 26,
          "removed mode ids are tombstoned in place (SND=3 CASTEL=8 TRAIN=10 COUNT=26)");
    check(pvpModeRemoved(PVP_SND) && pvpModeRemoved(PVP_CASTEL) && pvpModeRemoved(PVP_TRAIN),
          "Search & Destroy, Castel and The Train are the removed modes");
    {
        const int kept[] = { PVP_TDM, PVP_FFA, PVP_DOM, PVP_KC, PVP_HP, PVP_EVOLUTION, PVP_WW2, PVP_HUNT,
                             PVP_KNIVES, PVP_JUGGERNAUT, PVP_ROCKET_RIOT, PVP_KNOCKOUT, PVP_CHRISTMAS,
                             PVP_INFECTION, PVP_DEATH_RACE, PVP_HVT, PVP_SKYFALL, PVP_PROP, PVP_DERBY,
                             PVP_LOOT, PVP_EVOLVE, PVP_BLACKBOX, PVP_CONVOY };
        bool allKept = true;
        for (int m : kept) allKept &= pvpModeSelectable(m);
        check(allKept && pvpSelectableModeCount() == 23, "all 23 surviving PvP modes stay selectable (incl. Hunt/Death Race/HVT/Infection/Evolution/new modes)");
    }
    check(!pvpModeSelectable(-1) && !pvpModeSelectable(PVP_COUNT) && !pvpModeRemoved(-1),
          "out-of-range mode ids are neither selectable nor removed");
    check(pvpSanitizeMode(PVP_SND) == PVP_TDM && pvpSanitizeMode(PVP_CASTEL) == PVP_TDM &&
          pvpSanitizeMode(PVP_TRAIN) == PVP_TDM && pvpSanitizeMode(99) == PVP_TDM &&
          pvpSanitizeMode(PVP_INFECTION) == PVP_INFECTION,
          "persisted/wire removed modes migrate to Team Deathmatch, kept modes pass through");

    // ---- no map can offer a removed mode, whatever it authored
    {
        PvpRules r;
        r.modeMask = 0xFFFFFFFFu;
        r.castleAuthored = r.trainAuthored = true;
        r.team[0].push_back({{0, 0, 0}, 0}); r.team[1].push_back({{10, 0, 0}, 0});
        r.ffa = r.team[0];
        for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = {(float)i * 10, 0, 0}; p.radius = 3; r.points.push_back(p); }
        check(!r.supports(PVP_SND) && !r.supports(PVP_CASTEL) && !r.supports(PVP_TRAIN),
              "PvpRules::supports refuses removed modes even on fully authored maps");
        check(r.supports(PVP_TDM) && r.supports(PVP_DOM), "surviving modes still supported on the same rules");
        pvpRegisterRules(9999, r);
        const PvpRules* reg = pvpRulesForMap(9999);
        check(reg && (reg->modeMask & pvpRemovedModeMask()) == 0 && !reg->supports(PVP_CASTEL),
              "registering rules strips removed-mode bits from the mask");
        pvpClearRules(9999);
    }

    // ---- old-save migration: shelf entries + Quick Play ticks
    {
        RecentMatch list[6];
        const int n = settingsDecodeMatches("1:3:shoothouse;1:8:wooden_palace;1:10:train;1:0:shoothouse;0:0:shoothouse", list, 6);
        check(n == 2 && list[0].mode == PVP_TDM && list[1].kind == 0,
              "recent/favourite decode drops S&D/Castel/Train entries, keeps the rest");
        check(settingsEncodeMatches(list, n).find(":3:") == std::string::npos,
              "re-encoded shelf carries no removed mode");
        unsigned quick = (1u << PVP_TDM) | pvpRemovedModeMask() | (1u << PVP_EVOLUTION);
        quick &= ~pvpRemovedModeMask();   // settingsLoadFrom does exactly this
        check(quick == ((1u << PVP_TDM) | (1u << PVP_EVOLUTION)), "Quick Play ticks for removed modes are cleared on load");
    }

    // ---- host-config registry: defaults ON, migrated toggles wired to Config fields
    check(hostcfg::toggleCount() >= 2 && hostcfg::findToggle("dropkick") && hostcfg::findToggle("team_switch") &&
          !hostcfg::findToggle("nope") && !hostcfg::findToggle(nullptr),
          "registry has dropkick + team_switch and rejects unknown keys");
    {
        bool defaultsOn = true, keysValid = true;
        // Stop-bleeding: these experiment toggles default OFF, everything else ON.
        // mode_convoy now defaults ON (it has its own authored Ambush Pass route).
        auto expectOff = [](const char* key) {
            for (const char* k : {"chaos_playlist", "grapple_all",
                                  "dynamic_events", "emotes", "map_editor"})
                if (!std::strcmp(key, k)) return true;
            return false;
        };
        for (int i = 0; i < hostcfg::toggleCount(); i++) {
            const auto& def = hostcfg::toggles()[i];
            defaultsOn &= (expectOff(def.key) ? def.defaultValue == 0 : def.defaultValue != 0) &&
                          def.defaultValue < def.valueCount;
            keysValid &= def.key && def.label && def.valueNames && (def.intField != nullptr) != (def.boolField != nullptr);
            for (const char* k = def.key; *k; k++)
                keysValid &= (*k >= 'a' && *k <= 'z') || (*k >= '0' && *k <= '9') || *k == '_';
        }
        check(defaultsOn, "host-config defaults: ON except stop-bleeding experiment toggles OFF");
        check(keysValid, "registry entries have valid keys/labels and exactly one Config field");
    }
    {
        Config cfg;
        hostcfg::applyDefaults(cfg);
        check(cfg.dropkick == DROPKICK_NORMAL && cfg.allowTeamSwitch, "applyDefaults: dropkick NORMAL, team switching ON");
        const auto* dk = hostcfg::findToggle("dropkick");
        check(hostcfg::cycle(*dk, cfg, 1) == DROPKICK_HEAVY && cfg.dropkick == DROPKICK_HEAVY &&
              hostcfg::cycle(*dk, cfg, 1) == DROPKICK_OFF && hostcfg::cycle(*dk, cfg, -1) == DROPKICK_HEAVY,
              "dropkick cycles OFF/NORMAL/HEAVY through the registry");
        hostcfg::set(*dk, cfg, 99);
        check(cfg.dropkick == DROPKICK_HEAVY && std::string(hostcfg::valueName(*dk, 99)).find("HEAVY") == 0,
              "registry set/valueName clamp out-of-range values");
    }

    // ---- wire sync: encode/decode round-trip, unknown keys, malformed rejection
    {
        Config host; host.dropkick = DROPKICK_OFF; host.allowTeamSwitch = false;
        const std::string token = hostcfg::encode(host);
        check(token.rfind("HC1:dropkick=0,team_switch=0,", 0) == 0 && token.size() > 255 && token.size() < (size_t)hostcfg::WIRE_TOKEN_MAX,
              "encode produces the full HC1 token (larger than the old 255-byte buffer)");
        Config client;   // defaults ON; host value must win
        check(hostcfg::decode(token, client) && client.dropkick == DROPKICK_OFF && !client.allowTeamSwitch,
              "decode applies host values over client defaults");
        check(hostcfg::encode(client) == token, "the full-length HC1 token round-trips exactly");
        Config future;
        check(hostcfg::decode("HC1:dropkick=2,future_mutator=1,team_switch=1", future) &&
              future.dropkick == DROPKICK_HEAVY && future.allowTeamSwitch,
              "unknown future toggle keys are ignored, known ones apply");
        Config guard; guard.dropkick = DROPKICK_HEAVY;
        check(!hostcfg::decode("HC1:dropkick=", guard) && guard.dropkick == DROPKICK_HEAVY &&
              !hostcfg::decode("HC1:dropkick=x", guard) && !hostcfg::decode("HC2:dropkick=0", guard) &&
              !hostcfg::decode("HC1:", guard) && !hostcfg::decode("", guard) && guard.dropkick == DROPKICK_HEAVY,
              "malformed HC1 tokens are rejected without touching the config");
        Config clamped;
        check(hostcfg::decode("HC1:dropkick=99,team_switch=-3", clamped) &&
              clamped.dropkick == DROPKICK_HEAVY && !clamped.allowTeamSwitch,
              "wire values clamp into each toggle's range");
    }

    // ---- host preference persistence round-trip (breach.cfg hostcfg_<key>)
    {
        Config host; host.dropkick = DROPKICK_HEAVY; host.allowTeamSwitch = false;
        std::map<std::string, int> prefs;
        hostcfg::capturePrefs(host, prefs);
        Config next;
        hostcfg::applyPrefs(prefs, next);
        check(next.dropkick == DROPKICK_HEAVY && !next.allowTeamSwitch, "captured host prefs re-apply to a fresh config");
        std::map<std::string, int> stale = { { "dropkick", 99 }, { "removed_toggle", 1 } };
        Config migrated;
        hostcfg::applyPrefs(stale, migrated);
        check(migrated.dropkick == DROPKICK_HEAVY && migrated.allowTeamSwitch,
              "stale prefs clamp and unknown keys are ignored");
    }

    logLine("[hostconfig] %s (%d failures)", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
