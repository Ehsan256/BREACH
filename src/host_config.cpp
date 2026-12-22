#include "host_config.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace hostcfg {
namespace {

const char* const DROPKICK_VALUES[] = { "OFF", "NORMAL - 35 DMG + KNOCKDOWN", "HEAVY - 55 DMG + KNOCKDOWN" };
const char* const ON_OFF_VALUES[] = { "OFF", "ON" };

// The registry. Append new toggles at the end; keys are persisted in breach.cfg and
// sent on the wire, so never rename or reuse a key. Most feature toggles default ON;
// stop-bleeding defaults OFF: chaos_playlist, grapple_all, dynamic_events, emotes, map_editor.
// (mode_convoy went default ON with its dedicated authored-route map, AMBUSH PASS.)
const ToggleDef TOGGLES[] = {
    { "dropkick", "DROPKICK", "Sprint-jump melee dropkick with knockdown (host damage cap).",
      matchset::DROPKICK_NORMAL, 3, DROPKICK_VALUES, &matchset::Config::dropkick, nullptr, false },
    { "team_switch", "ALLOW TEAM SWITCHING", "Players may move themselves to the other team mid-match.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::allowTeamSwitch, true },
    { "mutators", "MUTATORS", "Master switch for host-selected mutators (docs/MUTATORS.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::mutatorsEnabled, false },
    { "chaos_playlist", "CHAOS PLAYLIST", "Quick Play and chaos rematches roll 1-2 curated mutators (default OFF).",
      0, 2, ON_OFF_VALUES, nullptr, &matchset::Config::chaosPlaylist, false },
    { "mode_skyfall", "MODE: SKYFALL", "Ring-out platform mode (docs/NEW_MODES.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::skyfallEnabled, false },
    { "mode_prop_panic", "MODE: PROP PANIC (EXPERIMENTAL)", "Prop disguise hunt mode (docs/NEW_MODES.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::propPanicEnabled, false },
    { "mode_derby", "MODE: DEMOLITION DERBY", "2v2 stadium car derby (docs/NEW_MODES.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::derbyEnabled, false },
    { "mode_loot_run", "MODE: LOOT RUN", "Carry-and-bank loot mode (docs/NEW_MODES.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::lootRunEnabled, false },
    { "mode_evolve", "MODE: EVOLVE!", "Infected-form class ladder (docs/NEW_MODES.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::evolveEnabled, false },
    { "bot_abilities", "BOT ABILITIES", "Infection bots use class abilities; survivor bots throw gadgets.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::botAbilities, false },
    { "evo_assist", "EVOLUTION ASSIST PROMOTION", "Every 2nd Evolution assist promotes (never into katana); bot katana dash.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::evoAssist, false },
    { "party_lobby", "PARTY LOBBY", "Next-mode queue, host team shuffle and per-player handicaps.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::partyLobby, false },
    { "play_of_match", "PLAY OF THE MATCH", "Superlative cards on the postmatch screen.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::playOfMatch, false },
    { "hunt_race_bots", "HUNT / RACE BOT FILL", "Bots fill Hunt and Death Race seats.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::huntRaceBots, false },
    { "new_gadgets", "BREACH CHARGE + TROPHY", "Breach Charge and Trophy System gadgets in the armory.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::newGadgets, false },
    { "wall_run", "WALL-RUN", "Stamina-gated wall-running momentum.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::wallRun, false },
    { "captions_voice", "CAPTIONS + VOICE MUTE", "Directional captions and per-player voice mute.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::captionsVoice, false },
    { "perf_scaling", "PERF SCALING", "Shadow/prepass/AO quality tiers (docs/PERF.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::perfScaling, false },
    { "skyfall_shrink", "SKYFALL SHRINKING PLATFORM", "Staged platform shrink with warnings (docs/PHASE5.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::skyfallShrink, false },
    { "grapple_all", "GRAPPLE FOR ALL", "Stamina-gated grappling hook for everyone (H).",
      0, 2, ON_OFF_VALUES, nullptr, &matchset::Config::grappleAll, false },
    { "derby_ffa", "DERBY N-CAR FFA", "4-8 car free-for-all derby; OFF is the legacy 2v2.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::derbyFfa, false },
    { "prop_multi_hunter", "PROP PANIC MULTI-HUNTER", "Extra hunters in 6+ player Prop Panic lobbies.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::propMultiHunter, false },
    { "evolve_abilities", "EVOLVE! FORM ABILITIES", "One ability per Evolve! form (G).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::evolveAbilities, false },
    { "potm_replay", "PLAY OF THE MATCH REPLAY", "Ghost-camera replay of the best moment after the match.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::potmReplay, false },
    { "mode_black_box", "MODE: BLACK BOX", "Carrier scores 1 pt/s, marked + pistol-only (docs/PHASE6.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::blackBoxEnabled, false },
    { "mode_convoy", "MODE: CONVOY AMBUSH", "Escort the truck down Ambush Pass vs infected-class ambushers (docs/PHASE6.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::convoyEnabled, false },
    { "mutation_draft", "MUTATION DRAFT", "Pick 1 of 3 upgrades each Zombie/Gauntlet wave.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::mutationDraft, false },
    { "dynamic_events", "DYNAMIC MAP EVENTS", "Airdrops, storms, blackouts and overclock surges.",
      0, 2, ON_OFF_VALUES, nullptr, &matchset::Config::dynamicEvents, false },
    { "photo_mode", "PHOTO MODE", "Free camera + hidden HUD ([); freeze offline/host (docs/PHASE7.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::photoMode, false },
    { "emotes", "EMOTE / TAUNT WHEEL", "Replicated emote poses + sounds, anti-spam cooldown (hold U).",
      0, 2, ON_OFF_VALUES, nullptr, &matchset::Config::emotes, false },
    { "map_editor", "MAP EDITOR LITE", "Custom Skyfall/Derby crate+ramp layouts, host-shared on LAN (]).",
      0, 2, ON_OFF_VALUES, nullptr, &matchset::Config::mapEditor, false },
    { "enemy_batching", "ENEMY DRAW-CALL MERGE", "Instanced enemy part batching + far LOD (docs/PHASE7.md).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::enemyBatching, false },
    { "inf_antidote", "INFECTION: ANTIDOTE GUN", "Two humans left: one cure per round turns an infected human again, +1 minute.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infAntidote, false },
    { "inf_last_stand", "INFECTION: LAST STAND", "Every 3 kills by the last survivor: shockwave stun, full health and ammo.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infLastStand, false },
    { "inf_siren", "INFECTION: EMERGENCY SIREN", "Hold E to repair 3 breakers (the horde can drain them); all three stun the horde 5s.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infSiren, false },
    { "inf_uv", "INFECTION: UV LAMP", "A plantable lamp that slows the horde; 10 seconds per player per round.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infUv, false },
    { "inf_alpha", "INFECTION: ALPHA EVOLUTION", "No conversion for 60s: Patient Zero can become a giant for 20s (H).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infAlpha, false },
    { "inf_blackout", "INFECTION: HORDE BLACKOUT", "The horde spends 3 respawns to cut the lights for 10s (B).",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infBlackout, false },
    { "inf_nest", "INFECTION: CORPSE NEST", "The horde plants a hidden respawn point (N); humans burn it with a flare.",
      1, 2, ON_OFF_VALUES, nullptr, &matchset::Config::infNest, false },
};

int clampValue(const ToggleDef& def, int value) {
    return std::max(0, std::min(def.valueCount - 1, value));
}

} // namespace

const ToggleDef* toggles() { return TOGGLES; }
int toggleCount() { return (int)(sizeof(TOGGLES) / sizeof(TOGGLES[0])); }

const ToggleDef* findToggle(const char* key) {
    if (!key) return nullptr;
    for (const auto& def : TOGGLES) if (!std::strcmp(def.key, key)) return &def;
    return nullptr;
}

int get(const ToggleDef& def, const matchset::Config& cfg) {
    if (def.intField) return clampValue(def, cfg.*def.intField);
    if (def.boolField) return (cfg.*def.boolField) ? 1 : 0;
    return clampValue(def, def.defaultValue);
}

void set(const ToggleDef& def, matchset::Config& cfg, int value) {
    value = clampValue(def, value);
    if (def.intField) cfg.*def.intField = value;
    else if (def.boolField) cfg.*def.boolField = value != 0;
}

int cycle(const ToggleDef& def, matchset::Config& cfg, int dir) {
    const int n = def.valueCount;
    const int next = ((get(def, cfg) + dir) % n + n) % n;
    set(def, cfg, next);
    return next;
}

const char* valueName(const ToggleDef& def, int value) {
    return def.valueNames[clampValue(def, value)];
}

void applyDefaults(matchset::Config& cfg) {
    for (const auto& def : TOGGLES) set(def, cfg, def.defaultValue);
}

std::string encode(const matchset::Config& cfg) {
    std::string out = "HC1:";
    bool first = true;
    for (const auto& def : TOGGLES) {
        if (!first) out += ',';
        first = false;
        out += def.key;
        out += '=';
        out += std::to_string(get(def, cfg));
    }
    // The mutator mask is not a toggle row (its rows are per-bit in the menus),
    // but it rides the same token so host selection syncs/persists with the rest.
    out += ",mutator_mask=";
    out += std::to_string(cfg.mutatorMask & ((1 << 11) - 1));
    return out;
}

bool decode(const std::string& token, matchset::Config& cfg) {
    if (token.rfind("HC1:", 0) != 0 || token.size() >= (size_t)WIRE_TOKEN_MAX) return false;
    matchset::Config next = cfg;   // apply onto a copy: malformed input changes nothing
    size_t at = 4;
    if (at >= token.size()) return false;
    while (at < token.size()) {
        const size_t comma = token.find(',', at);
        const std::string pair = token.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
        const size_t eq = pair.find('=');
        if (eq == std::string::npos || eq == 0 || eq + 1 >= pair.size()) return false;
        const std::string key = pair.substr(0, eq);
        for (char c : key) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
        const std::string raw = pair.substr(eq + 1);
        char* end = nullptr;
        const long value = std::strtol(raw.c_str(), &end, 10);
        if (!end || *end != 0) return false;
        if (key == "mutator_mask") next.mutatorMask = (int)value & ((1 << 11) - 1);
        else if (const ToggleDef* def = findToggle(key.c_str())) set(*def, next, (int)value);
        // Unknown keys are ignored: a newer host may send toggles this build lacks.
        if (comma == std::string::npos) break;
        at = comma + 1;
        if (at >= token.size()) return false;   // trailing comma
    }
    cfg = next;
    return true;
}

void capturePrefs(const matchset::Config& cfg, std::map<std::string, int>& prefs) {
    for (const auto& def : TOGGLES) prefs[def.key] = get(def, cfg);
    prefs["mutator_mask"] = cfg.mutatorMask & ((1 << 11) - 1);
}

void applyPrefs(const std::map<std::string, int>& prefs, matchset::Config& cfg) {
    for (const auto& def : TOGGLES) {
        auto it = prefs.find(def.key);
        if (it != prefs.end()) set(def, cfg, it->second);
    }
    auto mask = prefs.find("mutator_mask");
    if (mask != prefs.end()) cfg.mutatorMask = mask->second & ((1 << 11) - 1);
}

} // namespace hostcfg
