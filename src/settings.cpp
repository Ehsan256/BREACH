#include "settings.h"
#include "weapon_roster.h"
#include "infection.h"
#include "host_config.h"
#include "pvp.h"   // pvpModeRemoved / pvpRemovedModeMask: migrate removed-mode saves on load

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>

void logLine(const char* fmt, ...);

Settings g_set;
bool g_setDirty = false;

static const char* ACT_NAMES[ACT_COUNT] = {
    "MOVE FORWARD", "MOVE BACKWARD", "MOVE LEFT", "MOVE RIGHT", "JUMP", "CROUCH", "SPRINT",
    "RELOAD", "THROW GRENADE", "MELEE / DROPKICK / VEHICLE CAMERA", "FIRE", "AIM",
    "WEAPON MENU", "INSPECT WEAPON", "CYCLE OPTIC", "SUPPRESSOR", "FOREGRIP / VEHICLE HOOK", "GRENADE TYPE", "SIGNATURE WEAPON", "THERMAL VISION", "PUSH TO TALK", "THROWING KNIFE", "RPG LAUNCHER", "SQUAD PING / VEHICLE LOOK BACK", "COMPANION COMMAND WHEEL", "GROUND SLIDE", "FIELD UPGRADE", "SCORESTREAK", "CHANGE CLASS", "VEHICLE: SWAP SEAT", "VEHICLE: DROP OIL", "VEHICLE: RESET / RECOVER", "PHOTO MODE", "EMOTE WHEEL (HOLD)", "MAP EDITOR LITE"
};
static const char* ACT_CFG[ACT_COUNT] = {
    "key_forward", "key_back", "key_left", "key_right", "key_jump", "key_crouch", "key_sprint",
    "key_reload", "key_grenade", "key_knife", "key_fire", "key_aim",
    "key_weapon_menu", "key_inspect", "key_optic", "key_suppressor", "key_grip", "key_grenade_type", "key_signature", "key_thermal", "key_voice", "key_throw_knife", "key_rpg", "key_squad_ping", "key_coop_command", "key_slide", "key_field_upgrade", "key_streak", "key_change_class", "key_vehicle_swap", "key_vehicle_oil", "key_vehicle_reset", "key_photo", "key_emote", "key_editor"
};

void settingsSetVmPreset(int p) {
    g_set.vmPreset = p < 0 ? 0 : (p >= VMPRESET_COUNT ? VMPRESET_COUNT - 1 : p);
    g_set.vmFov = vmPresetDef(g_set.vmPreset).fov;
    g_set.vmOffX = g_set.vmOffY = g_set.vmOffZ = 0.0f;
    g_setDirty = true;
}

// element order: minimap, compass, kill feed, nameplates, damage numbers, hitmarkers, streak list
static bool* hudElementFlag(int i) {
    bool* flags[] = {&g_set.hudMinimap, &g_set.hudCompass, &g_set.hudKillFeed, &g_set.hudNameplates, &g_set.showDamageNumbers, &g_set.hudHitmarkers, &g_set.hudStreakList};
    return flags[i];
}
static const bool HUD_PRESETS[HUDPRESET_COUNT][7] = {
    {true, true, true, true, true, true, true},
    {true, false, true, true, false, true, false},
    {false, false, false, false, false, false, false},
};
const char* hudPresetName(int p) {
    static const char* n[HUDPRESET_COUNT] = {"DEFAULT", "MINIMAL", "HARDCORE (OFF)"};
    return p >= 0 && p < HUDPRESET_COUNT ? n[p] : "CUSTOM";
}
void settingsApplyHudPreset(int p) {
    if (p < 0 || p >= HUDPRESET_COUNT) return;
    for (int i = 0; i < 7; i++) *hudElementFlag(i) = HUD_PRESETS[p][i];
    g_setDirty = true;
}
int settingsHudPresetIndex() {
    for (int p = 0; p < HUDPRESET_COUNT; p++) {
        int i = 0;
        while (i < 7 && *hudElementFlag(i) == HUD_PRESETS[p][i]) i++;
        if (i == 7) return p;
    }
    return -1;
}

const char* actionName(int act) { return (act >= 0 && act < ACT_COUNT) ? ACT_NAMES[act] : "?"; }

int settingsDefaultKey(int act) {
    static const Settings d;
    return (act >= 0 && act < ACT_COUNT) ? d.key[act] : 0;
}

int settingsAltKey(int act) { return act == ACT_CROUCH ? 'C' : 0; }

void settingsDefaultKeys() {
    Settings d;
    for (int i = 0; i < ACT_COUNT; i++) g_set.key[i] = d.key[i];
}


// ---- recent / favourite matches + recent hosts (compact cfg strings) ----
// Matches: "kind:mode:mapkey;..."  Hosts: "ip:port|name|mode|map|locked;..."
// Separators never survive sanitising, so a hand-edited cfg cannot smuggle
// extra entries; malformed entries are dropped, never guessed at.
static bool validMapKey(const std::string& k) {
    if (k.empty() || k.size() > 24) return false;
    for (char c : k) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    return true;
}
static bool validMatchEntry(const RecentMatch& m) {
    // kind 1 = PvpMode: removed modes (S&D/Castel/Train) never enter or survive the shelf.
    // Solo Practice (MODE_PRACTICE = 2) is intentionally not a shelf entry; PvP matches are
    // recorded as kind 1 with their pvp mode id, never as kind 0/2.
    return (m.kind == 0 || m.kind == 1) && m.mode >= 0 && m.mode < 32 && validMapKey(m.mapKey) &&
           !(m.kind == 0 && m.mode == 2) && !(m.kind == 1 && pvpModeRemoved(m.mode));
}
std::string settingsEncodeMatches(const RecentMatch* list, int count) {
    std::string out;
    for (int i = 0; i < count; i++) {
        if (!validMatchEntry(list[i])) continue;
        if (!out.empty()) out += ';';
        out += std::to_string(list[i].kind) + ':' + std::to_string(list[i].mode) + ':' + list[i].mapKey;
    }
    return out;
}
int settingsDecodeMatches(const std::string& text, RecentMatch* list, int cap) {
    int n = 0;
    size_t at = 0;
    while (at <= text.size() && n < cap) {
        const size_t semi = text.find(';', at);
        const std::string entry = text.substr(at, semi == std::string::npos ? semi : semi - at);
        at = semi == std::string::npos ? text.size() + 1 : semi + 1;
        const size_t c1 = entry.find(':'), c2 = c1 == std::string::npos ? c1 : entry.find(':', c1 + 1);
        if (c1 == std::string::npos || c2 == std::string::npos) continue;
        RecentMatch m;
        m.kind = atoi(entry.substr(0, c1).c_str());
        m.mode = atoi(entry.substr(c1 + 1, c2 - c1 - 1).c_str());
        m.mapKey = entry.substr(c2 + 1);
        // atoi("x") is 0, so reject non-numeric kind/mode explicitly.
        auto numeric = [](const std::string& v) {
            if (v.empty() || v.size() > 2) return false;
            for (char c : v) if (c < '0' || c > '9') return false;
            return true;
        };
        if (!numeric(entry.substr(0, c1)) || !numeric(entry.substr(c1 + 1, c2 - c1 - 1))) continue;
        if (!validMatchEntry(m)) continue;
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= list[i].kind == m.kind && list[i].mode == m.mode && list[i].mapKey == m.mapKey;
        if (!dup) list[n++] = m;
    }
    return n;
}
void settingsRecordRecentMatch(int kind, int mode, const std::string& mapKey) {
    const RecentMatch entry{kind, mode, mapKey};
    if (!validMatchEntry(entry)) return;
    RecentMatch next[5]; int n = 0;
    next[n++] = entry;
    for (int i = 0; i < g_set.recentMatchCount && n < 5; i++) {
        const auto& m = g_set.recentMatches[i];
        if (m.kind == kind && m.mode == mode && m.mapKey == mapKey) continue;
        next[n++] = m;
    }
    for (int i = 0; i < n; i++) g_set.recentMatches[i] = next[i];
    g_set.recentMatchCount = n;
    g_setDirty = true;
}
bool settingsIsFavoriteMatch(int kind, int mode, const std::string& mapKey) {
    for (int i = 0; i < g_set.favoriteMatchCount; i++) {
        const auto& m = g_set.favoriteMatches[i];
        if (m.kind == kind && m.mode == mode && m.mapKey == mapKey) return true;
    }
    return false;
}
bool settingsToggleFavoriteMatch(int kind, int mode, const std::string& mapKey) {
    const RecentMatch entry{kind, mode, mapKey};
    if (!validMatchEntry(entry)) return false;
    for (int i = 0; i < g_set.favoriteMatchCount; i++) {
        const auto& m = g_set.favoriteMatches[i];
        if (m.kind == kind && m.mode == mode && m.mapKey == mapKey) {
            for (int j = i + 1; j < g_set.favoriteMatchCount; j++) g_set.favoriteMatches[j - 1] = g_set.favoriteMatches[j];
            g_set.favoriteMatchCount--;
            g_setDirty = true;
            return false;
        }
    }
    // New favourite goes first; a full shelf evicts the oldest (last).
    const int keep = std::min(g_set.favoriteMatchCount, 5);
    for (int i = keep; i > 0; i--) g_set.favoriteMatches[i] = g_set.favoriteMatches[i - 1];
    g_set.favoriteMatches[0] = entry;
    g_set.favoriteMatchCount = keep + 1;
    g_setDirty = true;
    return true;
}
std::string settingsCleanHostText(const std::string& s, size_t maxLen) {
    std::string out;
    for (char c : s) {
        if (c < 32 || c > 126 || c == '|' || c == ';' || c == '=' || c == '#') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
        if (out.size() >= maxLen) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
static bool validHostIp(const std::string& ip) {
    int parts = 0, digits = 0, value = 0;
    for (size_t i = 0; i <= ip.size(); i++) {
        if (i == ip.size() || ip[i] == '.') {
            if (!digits || value > 255) return false;
            parts++; digits = 0; value = 0;
        } else if (ip[i] >= '0' && ip[i] <= '9') {
            value = value * 10 + (ip[i] - '0'); digits++;
            if (digits > 3) return false;
        } else return false;
    }
    return parts == 4;
}
static bool validHostEntry(const RecentHost& h) {
    return validHostIp(h.ip) && h.port > 0 && h.port < 65536;
}
std::string settingsEncodeHosts(const RecentHost* list, int count) {
    std::string out;
    for (int i = 0; i < count; i++) {
        if (!validHostEntry(list[i])) continue;
        if (!out.empty()) out += ';';
        out += list[i].ip + ':' + std::to_string(list[i].port) + '|' +
               settingsCleanHostText(list[i].name, 16) + '|' +
               settingsCleanHostText(list[i].mode, 16) + '|' +
               settingsCleanHostText(list[i].map, 16) + '|' + (list[i].locked ? '1' : '0');
    }
    return out;
}
int settingsDecodeHosts(const std::string& text, RecentHost* list, int cap) {
    int n = 0;
    size_t at = 0;
    while (at <= text.size() && n < cap) {
        const size_t semi = text.find(';', at);
        const std::string entry = text.substr(at, semi == std::string::npos ? semi : semi - at);
        at = semi == std::string::npos ? text.size() + 1 : semi + 1;
        std::string fields[5]; int f = 0; size_t from = 0;
        while (f < 5) {
            const size_t bar = entry.find('|', from);
            fields[f++] = entry.substr(from, bar == std::string::npos ? bar : bar - from);
            if (bar == std::string::npos) break;
            from = bar + 1;
        }
        if (f != 5) continue;
        const size_t colon = fields[0].rfind(':');
        if (colon == std::string::npos) continue;
        RecentHost h;
        h.ip = fields[0].substr(0, colon);
        const std::string port = fields[0].substr(colon + 1);
        if (port.empty() || port.size() > 5) continue;
        bool numeric = true;
        for (char c : port) numeric &= c >= '0' && c <= '9';
        if (!numeric) continue;
        h.port = atoi(port.c_str());
        h.name = settingsCleanHostText(fields[1], 16);
        h.mode = settingsCleanHostText(fields[2], 16);
        h.map = settingsCleanHostText(fields[3], 16);
        h.locked = fields[4] == "1";
        if (!validHostEntry(h)) continue;
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= list[i].ip == h.ip && list[i].port == h.port;
        if (!dup) list[n++] = h;
    }
    return n;
}
void settingsRecordRecentHost(const RecentHost& host) {
    RecentHost entry = host;
    entry.name = settingsCleanHostText(entry.name, 16);
    entry.mode = settingsCleanHostText(entry.mode, 16);
    entry.map = settingsCleanHostText(entry.map, 16);
    if (!validHostEntry(entry)) return;
    RecentHost next[3]; int n = 0;
    next[n++] = entry;
    for (int i = 0; i < g_set.lastHostCount && n < 3; i++) {
        const auto& h = g_set.lastHosts[i];
        if (h.ip == entry.ip && h.port == entry.port) continue;
        next[n++] = h;
    }
    for (int i = 0; i < n; i++) g_set.lastHosts[i] = next[i];
    g_set.lastHostCount = n;
    g_setDirty = true;
}

std::string settingsPath() {
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);   // the exe (the engine DLL is loaded by Breach.exe in the same folder)
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0; else path[0] = 0;
    return std::string(path) + "breach.cfg";
}

static float clampF(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static int clampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
// Preserve the renderer's supported scale, including the CLI's 40% setting.
// A saved 50% menu choice must not silently become 90% on the next launch.
static float validRenderScale(float v) { return std::isfinite(v) ? clampF(v, 0.4f, 1.0f) : 1.0f; }
static float parseRenderScale(const char* value) {
    char* end = nullptr;
    const double parsed = std::strtod(value, &end);
    // Some Windows CRTs do not recognize nan/inf. Reject failed or partial
    // conversions as well as nonfinite values instead of treating them as 0%.
    if (end == value || *end != 0 || !std::isfinite(parsed)) return 1.0f;
    return (float)std::max(0.4, std::min(1.0, parsed));
}

bool keyReserved(int vk) {
    if (vk == VK_ESCAPE || vk == VK_F11 || vk == VK_TAB || vk == 'Q') return true;
    if (vk >= '0' && vk <= '9') return true;
    return false;
}

static int freeBinding(int action) {
    auto available=[&](int vk){
        if(vk<=0||vk>=256||keyReserved(vk))return false;
        for(int a=0;a<ACT_COUNT;a++)if(a!=action&&g_set.key[a]==vk)return false;
        return true;
    };
    const int preferred=settingsDefaultKey(action);
    if(available(preferred))return preferred;
    // Prefer ordinary unused keys over movement aliases or fixed mode controls.
    const int fallback[]={'L','P','M',VK_OEM_4,VK_OEM_6,VK_OEM_1,VK_OEM_7,VK_OEM_COMMA,VK_OEM_PERIOD,VK_OEM_MINUS,VK_OEM_PLUS,VK_XBUTTON1,VK_XBUTTON2,VK_MBUTTON};
    for(int vk:fallback)
        if(available(vk))return vk;
    for(int vk=1;vk<256;vk++)if(available(vk))return vk;
    return preferred; // ACT_COUNT is far smaller than the available key space.
}

void settingsLoadFrom(const std::string& p) {
    g_set = Settings();
    g_setDirty = false;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return;
    bool bindingSeen[ACT_COUNT]={};
    int settingsVersion = 0;   // absent in pre-stop-bleeding configs
    char line[512];   // last_hosts with three entries needs the room
    while (fgets(line, sizeof(line), f)) {
        char* c = strchr(line, '#');
        if (c) *c = 0;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char* k = line;
        char* v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (char* e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (char* e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'); ) *--e = 0;
        float fv = (float)atof(v);
        int iv = atoi(v);
        if (!strcmp(k, "settings_version")) settingsVersion = iv;
        else if (!strcmp(k, "sensitivity")) g_set.sens = clampF(fv, 0.1f, 3.0f);
        else if (!strcmp(k, "invert_y")) g_set.invertY = iv != 0;
        else if (!strcmp(k, "fov")) g_set.fov = clampF(fv, 60.0f, 110.0f);
        else if (!strcmp(k, "viewmodel_fov")) g_set.vmFov = clampF(fv, 50.0f, 90.0f);
        else if (!strcmp(k, "viewmodel_preset")) g_set.vmPreset = clampI(iv, 0, VMPRESET_COUNT - 1);
        else if (!strcmp(k, "viewmodel_x")) g_set.vmOffX = clampF(fv, -0.15f, 0.15f);
        else if (!strcmp(k, "viewmodel_y")) g_set.vmOffY = clampF(fv, -0.15f, 0.15f);
        else if (!strcmp(k, "viewmodel_z")) g_set.vmOffZ = clampF(fv, -0.20f, 0.20f);
        else if (!strcmp(k, "raw_input")) g_set.rawInput = iv != 0;
        else if (!strcmp(k, "scope_sensitivity")) g_set.scopeSens = clampF(fv, 0.25f, 2.0f);
        else if (!strcmp(k, "ads_toggle")) g_set.adsToggle = iv != 0;
        else if (!strcmp(k, "crouch_toggle")) g_set.crouchToggle = iv != 0;
        else if (!strcmp(k, "sprint_toggle")) g_set.sprintToggle = iv != 0;
        else if (!strcmp(k, "auto_tac_sprint")) g_set.autoTacSprint = iv != 0;
        else if (!strcmp(k, "camera_effects")) g_set.fxScale = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "hud_scale")) g_set.hudScale = clampF(fv, 0.7f, 1.3f);
        else if (!strcmp(k, "hud_opacity")) g_set.hudOpacity = clampF(fv, 0.3f, 1.0f);
        else if (!strcmp(k, "colorblind")) g_set.colorblind = clampI(iv, 0, 3);
        else if (!strcmp(k, "reduce_motion")) g_set.reduceMotion = iv != 0;
        else if (!strcmp(k, "hud_minimap")) g_set.hudMinimap = iv != 0;
        else if (!strcmp(k, "hud_compass")) g_set.hudCompass = iv != 0;
        else if (!strcmp(k, "hud_kill_feed")) g_set.hudKillFeed = iv != 0;
        else if (!strcmp(k, "hud_nameplates")) g_set.hudNameplates = iv != 0;
        else if (!strcmp(k, "hud_hitmarkers")) g_set.hudHitmarkers = iv != 0;
        else if (!strcmp(k, "hud_streak_list")) g_set.hudStreakList = iv != 0;
        else if (!strcmp(k, "minimap_shape")) g_set.minimapShape = clampI(iv, 0, 1);
        else if (!strcmp(k, "minimap_rotate")) g_set.minimapRotate = iv != 0;
        else if (!strcmp(k, "hud_text_size")) g_set.hudTextSize = clampF(fv, 0.8f, 1.4f);
        else if (!strcmp(k, "quick_modes")) g_set.quickModes = (unsigned)strtoul(v, nullptr, 10);
        else if (!strcmp(k, "quick_maps")) g_set.quickMaps = strtoull(v, nullptr, 10);
        else if (!strcmp(k, "recent_matches")) g_set.recentMatchCount = settingsDecodeMatches(v, g_set.recentMatches, 5);
        else if (!strcmp(k, "favorite_matches")) g_set.favoriteMatchCount = settingsDecodeMatches(v, g_set.favoriteMatches, 6);
        else if (!strcmp(k, "last_hosts")) g_set.lastHostCount = settingsDecodeHosts(v, g_set.lastHosts, 3);
        else if (!strcmp(k, "render_scale")) g_set.renderScale = parseRenderScale(v);
        else if (!strcmp(k, "volume_master")) g_set.master = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_sfx")) g_set.sfx = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_music")) g_set.music = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_voice")) g_set.voice = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "quality")) g_set.quality = clampI(iv, 0, 3);
        else if (!strcmp(k, "very_low")) g_set.veryLow = iv != 0;
        else if (!strcmp(k, "fullscreen")) g_set.fullscreen = iv != 0;
        else if (!strcmp(k, "auto_scale")) g_set.autoScale = iv != 0;
        else if (!strcmp(k, "show_fps")) g_set.showFps = iv != 0;
        else if (!strcmp(k, "crosshair_style")) g_set.chStyle = clampI(iv, 0, 4);
        else if (!strcmp(k, "crosshair_color")) g_set.chColor = clampI(iv, 0, 5);
        else if (!strcmp(k, "crosshair_size")) g_set.chSize = clampF(fv, 0.5f, 2.0f);
        else if (!strcmp(k, "damage_numbers")) g_set.showDamageNumbers = iv != 0;
        else if (!strcmp(k, "captions")) g_set.captions = iv != 0;
        else if (!strcmp(k, "voice_mutes")) g_set.voiceMutes = v;
        else if (!strcmp(k, "auto_reload")) g_set.autoReload = iv != 0;
        else if (!strcmp(k, "auto_upgrade")) g_set.autoUpgrade = iv != 0;
        else if (!strcmp(k, "primary_weapon")) g_set.primary = iv >= -1 && iv < WEAPON_COUNT ? iv : clampI(iv, -1, MODERN_WEAPON_COUNT - 1);
        else if (!strcmp(k, "practice_all_weapons")) g_set.practiceAllWeapons = iv != 0;
        else if (!strcmp(k, "infected_class")) g_set.infectedClass = clampI(iv, 0, INFECTION_CLASS_COUNT-1);
        else if (!strcmp(k, "character_skin")) g_set.skin = clampI(iv, 0, SKIN_COUNT - 1);
        else if (!strncmp(k, "hostcfg_", 8)) {
            // Host-config preference; unknown toggle keys are kept out so a config written by a
            // newer build cannot poison this one, values clamp through the registry on apply.
            if (hostcfg::findToggle(k + 8) || !strcmp(k + 8, "mutator_mask")) g_set.hostTogglePrefs[k + 8] = iv;
        }
        else {
            for (int a = 0; a < ACT_COUNT; a++)
                if (!strcmp(k, ACT_CFG[a]) && iv > 0 && iv < 256 && !keyReserved(iv)) {g_set.key[a] = iv;bindingSeen[a]=true;}
        }
    }
    fclose(f);
    // Removed-mode migration (Phase 1): old configs may tick Search & Destroy / Castel / The Train
    // in Quick Play or carry them on the recent/favourite shelf. Drop those references; the rest
    // of the config is untouched and the next save writes the cleaned values back.
    g_set.quickModes &= ~pvpRemovedModeMask();
    // Stop-bleeding migration (settings_version 1, one time): existing configs
    // were saved with Quick Play ticking every new mode and host prefs forcing
    // Chaos/grapple/emotes/editor/events/Convoy ON (capturePrefs writes every
    // toggle, so changing registry defaults alone would not reach them).
    // Reset QP ticks to the polished pool and those prefs to OFF once; every
    // other setting and all key bindings are preserved. Players can re-enable
    // any of it manually afterwards and it will stick.
    if (settingsVersion < 1) {
        g_set.quickModes = Settings::QUICK_MODES_DEFAULT;
        for (const char* key : {"chaos_playlist", "grapple_all", "emotes",
                                "map_editor", "dynamic_events", "mode_convoy",
                                "mutator_mask"})
            g_set.hostTogglePrefs[key] = 0;
        g_setDirty = true;
    }
    {
        auto dropRemoved = [](RecentMatch* list, int& count) {
            int n = 0;
            for (int i = 0; i < count; i++)
                if (!(list[i].kind == 1 && pvpModeRemoved(list[i].mode)) &&
                    !(list[i].kind == 0 && list[i].mode == 2)) list[n++] = list[i];   // legacy mis-recorded Practice shelf rows
            count = n;
        };
        dropRemoved(g_set.recentMatches, g_set.recentMatchCount);
        dropRemoved(g_set.favoriteMatches, g_set.favoriteMatchCount);
    }
    if(g_set.veryLow)g_set.quality=0;
    // Let older migrations choose their established fallback keys first; the
    // newly introduced command action must not steal P from a saved layout.
    if(!bindingSeen[ACT_COOP_COMMAND])g_set.key[ACT_COOP_COMMAND]=0;
    if(!bindingSeen[ACT_CHANGE_CLASS])g_set.key[ACT_CHANGE_CLASS]=0;   // placed after the older migrations
    for(int action:{ACT_VEHICLE_SWAP,ACT_VEHICLE_OIL,ACT_VEHICLE_RESET,ACT_PHOTO,ACT_EMOTE,ACT_EDITOR})
        if(!bindingSeen[action])g_set.key[action]=0;   // placed after the older migrations
    // Upgrade a valid legacy layout without discarding unrelated custom keys.
    // A missing new action gets its default; an older action using T/K moves to
    // its own free default or a deterministic unused key. Explicit new bindings
    // retain the ordinary duplicate-file validation below.
    bool oldDuplicate=false;
    for(int a=0;a<ACT_THERMAL;a++)for(int b=0;b<a;b++)
        if(g_set.key[a]==g_set.key[b])oldDuplicate=true;
    if(!oldDuplicate)for(int action:{ACT_THERMAL,ACT_VOICE})if(!bindingSeen[action]) {
        const int other=action==ACT_THERMAL?ACT_VOICE:ACT_THERMAL;
        if(bindingSeen[other]&&g_set.key[other]==g_set.key[action]) {
            g_set.key[action]=freeBinding(action);g_setDirty=true;
        }
        for(int old=0;old<ACT_THERMAL;old++)if(g_set.key[old]==g_set.key[action]) {
            g_set.key[old]=freeBinding(old);g_setDirty=true;
        }
    }
    // an older file has no throwing-knife key: it takes its default unless one of the player's own bindings already uses it
    if(!bindingSeen[ACT_THROWKNIFE]) {
        for(int old=0;old<ACT_THROWKNIFE;old++)if(g_set.key[old]==g_set.key[ACT_THROWKNIFE]) {
            g_set.key[ACT_THROWKNIFE]=freeBinding(ACT_THROWKNIFE);g_setDirty=true;break;
        }
    }
    // RPG launcher key (added later): an older file without key_rpg keeps every custom binding; the RPG takes its default key
    // unless another action already uses it, then the next free one.
    if(!bindingSeen[ACT_RPG]) {
        bool used=false;
        for(int a=0;a<ACT_RPG;a++)if(g_set.key[a]==g_set.key[ACT_RPG])used=true;
        if(used){g_set.key[ACT_RPG]=freeBinding(ACT_RPG);g_setDirty=true;}
    }
    // Adding squad ping must not reset a legacy layout that already uses Mouse3.
    if(!bindingSeen[ACT_PING]) {
        for(int old=0;old<ACT_PING;old++)if(g_set.key[old]==g_set.key[ACT_PING]) {
            g_set.key[ACT_PING]=freeBinding(ACT_PING);g_setDirty=true;break;
        }
    }
    if(!bindingSeen[ACT_COOP_COMMAND]){g_set.key[ACT_COOP_COMMAND]=settingsDefaultKey(ACT_COOP_COMMAND);for(int old=0;old<ACT_COOP_COMMAND;old++)if(g_set.key[old]==g_set.key[ACT_COOP_COMMAND]){g_set.key[ACT_COOP_COMMAND]=freeBinding(ACT_COOP_COMMAND);g_setDirty=true;break;}}
    // Migrate the former default knife key to L, preserving other custom keys.
    if(!bindingSeen[ACT_SLIDE]) {
        if(g_set.key[ACT_THROWKNIFE]=='C') { g_set.key[ACT_THROWKNIFE]=freeBinding(ACT_THROWKNIFE); g_setDirty=true; }
        for(int a=0;a<ACT_SLIDE;a++)if(g_set.key[a]==g_set.key[ACT_SLIDE]) {
            g_set.key[ACT_SLIDE]=freeBinding(ACT_SLIDE);break;
        }
        g_setDirty=true;
    }
    for(int action:{ACT_FIELD_UPGRADE,ACT_STREAK})if(!bindingSeen[action])
        for(int old=0;old<action;old++)if(g_set.key[old]==g_set.key[action]){g_set.key[action]=freeBinding(action);g_setDirty=true;break;}
    if(!bindingSeen[ACT_CHANGE_CLASS]){
        g_set.key[ACT_CHANGE_CLASS]=settingsDefaultKey(ACT_CHANGE_CLASS);
        for(int old=0;old<ACT_CHANGE_CLASS;old++)if(g_set.key[old]==g_set.key[ACT_CHANGE_CLASS]){g_set.key[ACT_CHANGE_CLASS]=freeBinding(ACT_CHANGE_CLASS);g_setDirty=true;break;}
    }
    // Vehicle + Phase 7 actions: an older file keeps every custom binding; each new
    // (photo/emote/editor were zeroed above and never restored, so the duplicate
    // check below reset ALL bindings for existing players — stop-bleeding fix).
    // action takes its default (F / O / Backspace) unless a saved binding
    // already owns that key, then the next free one. This runs before the
    // duplicate check below so a legacy F/O binding never resets the layout.
    for(int action:{ACT_VEHICLE_SWAP,ACT_VEHICLE_OIL,ACT_VEHICLE_RESET,ACT_PHOTO,ACT_EMOTE,ACT_EDITOR})if(!bindingSeen[action]){
        g_set.key[action]=settingsDefaultKey(action);
        for(int old=0;old<ACT_COUNT;old++)if(old!=action&&g_set.key[old]==g_set.key[action]){g_set.key[action]=freeBinding(action);g_setDirty=true;break;}
    }
    // a duplicated binding in a hand-edited file would make an action unreachable: fall back to all defaults
    bool dup = false;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int b = 0; b < a; b++)
            if (g_set.key[a] == g_set.key[b]) dup = true;
    if (dup) settingsDefaultKeys();
}

bool settingsSaveTo(const std::string& p) {
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) { logLine("settings: cannot write %s", p.c_str()); return false; }
    fprintf(f, "# BREACH settings (edited by the in-game Settings menu; key_* are Windows virtual-key codes)\r\n");
    fprintf(f, "settings_version=1\r\n");
    fprintf(f, "sensitivity=%.3f\r\n", g_set.sens);
    fprintf(f, "invert_y=%d\r\n", g_set.invertY ? 1 : 0);
    fprintf(f, "fov=%.1f\r\n", g_set.fov);
    fprintf(f, "viewmodel_fov=%.1f\r\n", g_set.vmFov);
    fprintf(f, "viewmodel_preset=%d\r\n", g_set.vmPreset);
    fprintf(f, "viewmodel_x=%.3f\r\nviewmodel_y=%.3f\r\nviewmodel_z=%.3f\r\n", g_set.vmOffX, g_set.vmOffY, g_set.vmOffZ);
    fprintf(f, "raw_input=%d\r\n", g_set.rawInput ? 1 : 0);
    fprintf(f, "scope_sensitivity=%.2f\r\n", g_set.scopeSens);
    fprintf(f, "ads_toggle=%d\r\n", g_set.adsToggle ? 1 : 0);
    fprintf(f, "crouch_toggle=%d\r\n", g_set.crouchToggle ? 1 : 0);
    fprintf(f, "sprint_toggle=%d\r\n", g_set.sprintToggle ? 1 : 0);
    fprintf(f, "auto_tac_sprint=%d\r\n", g_set.autoTacSprint ? 1 : 0);
    fprintf(f, "camera_effects=%.2f\r\n", g_set.fxScale);
    fprintf(f, "hud_scale=%.2f\r\n", g_set.hudScale);
    fprintf(f, "hud_opacity=%.2f\r\n", g_set.hudOpacity);
    fprintf(f, "colorblind=%d\r\n", g_set.colorblind);
    fprintf(f, "reduce_motion=%d\r\n", g_set.reduceMotion ? 1 : 0);
    fprintf(f, "hud_minimap=%d\r\nhud_compass=%d\r\nhud_kill_feed=%d\r\nhud_nameplates=%d\r\n", (int)g_set.hudMinimap, (int)g_set.hudCompass, (int)g_set.hudKillFeed, (int)g_set.hudNameplates);
    fprintf(f, "hud_hitmarkers=%d\r\nhud_streak_list=%d\r\nminimap_shape=%d\r\nminimap_rotate=%d\r\n", (int)g_set.hudHitmarkers, (int)g_set.hudStreakList, g_set.minimapShape, (int)g_set.minimapRotate);
    fprintf(f, "hud_text_size=%.2f\r\nquick_modes=%u\r\nquick_maps=%llu\r\n", g_set.hudTextSize, g_set.quickModes, g_set.quickMaps);
    fprintf(f, "recent_matches=%s\r\nfavorite_matches=%s\r\nlast_hosts=%s\r\n",
            settingsEncodeMatches(g_set.recentMatches, g_set.recentMatchCount).c_str(),
            settingsEncodeMatches(g_set.favoriteMatches, g_set.favoriteMatchCount).c_str(),
            settingsEncodeHosts(g_set.lastHosts, g_set.lastHostCount).c_str());
    fprintf(f, "render_scale=%.2f\r\n", validRenderScale(g_set.renderScale));
    fprintf(f, "volume_master=%.3f\r\n", g_set.master);
    fprintf(f, "volume_sfx=%.3f\r\n", g_set.sfx);
    fprintf(f, "volume_music=%.3f\r\n", g_set.music);
    fprintf(f, "volume_voice=%.3f\r\n", g_set.voice);
    fprintf(f, "quality=%d\r\n", g_set.quality);
    fprintf(f, "very_low=%d\r\n", g_set.veryLow ? 1 : 0);
    fprintf(f, "fullscreen=%d\r\n", g_set.fullscreen ? 1 : 0);
    fprintf(f, "auto_scale=%d\r\n", g_set.autoScale ? 1 : 0);
    fprintf(f, "show_fps=%d\r\n", g_set.showFps ? 1 : 0);
    fprintf(f, "crosshair_style=%d\r\n", g_set.chStyle);
    fprintf(f, "crosshair_color=%d\r\n", g_set.chColor);
    fprintf(f, "crosshair_size=%.2f\r\n", g_set.chSize);
    fprintf(f, "damage_numbers=%d\r\n", g_set.showDamageNumbers ? 1 : 0);
    fprintf(f, "captions=%d\r\n", g_set.captions ? 1 : 0);
    fprintf(f, "voice_mutes=%s\r\n", g_set.voiceMutes.c_str());
    fprintf(f, "auto_reload=%d\r\n", g_set.autoReload ? 1 : 0);
    fprintf(f, "auto_upgrade=%d\r\n", g_set.autoUpgrade ? 1 : 0);
    fprintf(f, "primary_weapon=%d\r\n", g_set.primary);
    fprintf(f, "infected_class=%d\r\n", g_set.infectedClass);
    fprintf(f, "practice_all_weapons=%d\r\n", g_set.practiceAllWeapons ? 1 : 0);
    fprintf(f, "character_skin=%d\r\n", g_set.skin);
    for (const auto& kv : g_set.hostTogglePrefs)
        if (hostcfg::findToggle(kv.first.c_str()) || kv.first == "mutator_mask") fprintf(f, "hostcfg_%s=%d\r\n", kv.first.c_str(), kv.second);
    for (int a = 0; a < ACT_COUNT; a++) fprintf(f, "%s=%d\r\n", ACT_CFG[a], g_set.key[a]);
    fclose(f);
    g_setDirty = false;
    return true;
}

void settingsLoad() { settingsLoadFrom(settingsPath()); }
bool settingsSave() { return settingsSaveTo(settingsPath()); }

std::string keyName(int vk) {
    switch (vk) {
        case VK_LBUTTON: return "MOUSE 1";
        case VK_RBUTTON: return "MOUSE 2";
        case VK_MBUTTON: return "MOUSE 3";
        case VK_XBUTTON1: return "MOUSE 4";
        case VK_XBUTTON2: return "MOUSE 5";
        case VK_SPACE: return "SPACE";
        case VK_SHIFT: return "SHIFT";
        case VK_CONTROL: return "CTRL";
        case VK_MENU: return "ALT";
        case VK_RETURN: return "ENTER";
        case VK_BACK: return "BACKSPACE";
        case VK_CAPITAL: return "CAPS LOCK";
        case VK_LEFT: return "LEFT";
        case VK_RIGHT: return "RIGHT";
        case VK_UP: return "UP";
        case VK_DOWN: return "DOWN";
        case VK_TAB: return "TAB";
        case VK_ESCAPE: return "ESC";
        case VK_PRIOR: return "PAGE UP";
        case VK_NEXT: return "PAGE DOWN";
        case VK_HOME: return "HOME";
        case VK_END: return "END";
        case VK_INSERT: return "INSERT";
        case VK_DELETE: return "DELETE";
        case VK_OEM_PERIOD: return ".";
        case VK_OEM_COMMA: return ",";
        case VK_OEM_MINUS: return "-";
        case VK_OEM_PLUS: return "=";
        case VK_OEM_1: return ";";
        case VK_OEM_2: return "/";
        case VK_OEM_3: return "`";
        case VK_OEM_4: return "[";
        case VK_OEM_5: return "\\";
        case VK_OEM_6: return "]";
        case VK_OEM_7: return "'";
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUM " + std::to_string(vk - VK_NUMPAD0);
    char buf[64] = {0};
    UINT sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    if (sc && GetKeyNameTextA((LONG)(sc << 16), buf, sizeof(buf)) > 0) {
        std::string s(buf);
        for (auto& ch : s) if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        return s;
    }
    return "KEY " + std::to_string(vk);
}

// ---- C9: conflict-aware binding
int settingsKeyConflict(int act, int vk) {
    for (int o = 0; o < ACT_COUNT; o++)
        if (o != act && g_set.key[o] == vk) return o;
    return -1;
}

int settingsBindKey(int act, int vk, bool swap) {
    if (act < 0 || act >= ACT_COUNT || vk <= 0 || vk >= 256 || keyReserved(vk)) return -2;
    int o = settingsKeyConflict(act, vk);
    if (o >= 0) {
        if (!swap) return o;
        g_set.key[o] = g_set.key[act];
    }
    g_set.key[act] = vk;
    g_setDirty = true;
    return o;
}

// ---- G15: presets
const char* presetName(int p) {
    static const char* n[PRESET_COUNT] = {"LOW", "MEDIUM", "HIGH", "ULTRA", "VERY LOW"};
    return (p >= 0 && p < PRESET_COUNT) ? n[p] : "CUSTOM";
}

void settingsApplyPreset(int p) {
    if (p < 0 || p >= PRESET_COUNT) return;
    static const int   q[PRESET_COUNT]  = {0, 1, 2, 3, 0};
    static const bool  as[PRESET_COUNT] = {true, true, true, false, true};
    static const float rs[PRESET_COUNT] = {0.9f, 1.0f, 1.0f, 1.0f, .65f};
    g_set.quality = q[p]; g_set.autoScale = as[p]; g_set.renderScale = rs[p];
    g_set.veryLow = p == 4;
    g_setDirty = true;
}

int settingsPresetIndex() {
    for (int p = 0; p < PRESET_COUNT; p++) {
        Settings keep = g_set; bool d = g_setDirty;
        settingsApplyPreset(p);
        bool m = g_set.quality == keep.quality && g_set.veryLow == keep.veryLow && g_set.autoScale == keep.autoScale && std::fabs(g_set.renderScale - keep.renderScale) < 0.005f;
        g_set = keep; g_setDirty = d;
        if (m) return p;
    }
    return -1;
}
