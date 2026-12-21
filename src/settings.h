#pragma once
// Player settings (breach.cfg next to the exe) + menu UI state. Read the live values anywhere through the global `g_set`:
//   g_set.showDamageNumbers, g_set.autoReload, g_set.sens, g_set.fov, g_set.key[ACT_*], volumes, crosshair, ...
#include <map>
#include <string>

enum Action {
    ACT_FORWARD = 0, ACT_BACK, ACT_LEFT, ACT_RIGHT, ACT_JUMP, ACT_CROUCH, ACT_SPRINT,
    ACT_RELOAD, ACT_GRENADE, ACT_KNIFE, ACT_FIRE, ACT_AIM,
    ACT_WEAPON_MENU, ACT_INSPECT, ACT_OPTIC, ACT_SUPPRESSOR, ACT_GRIP, ACT_GRENADE_TYPE, ACT_SIGNATURE,   // (Y = grenade type) // weapon quick menu (X), inspect (I), optic cycle (B), suppressor (N), foregrip (H)
    ACT_THERMAL, ACT_VOICE,          // unlimited thermal toggle (T), push-to-talk (K)
    ACT_THROWKNIFE,                  // throwing knife: hold to aim, release to throw (L)
    ACT_RPG,                         // equip the RPG launcher (rpg.h); also reachable through the X menu, the wheel and Q
    ACT_PING,                        // tap contextual marker; hold for an ammunition request
    ACT_COOP_COMMAND,                // hold for companion orders; separate from contextual ping
    ACT_SLIDE,                       // crouch slide from a grounded sprint (C)
    ACT_FIELD_UPGRADE,               // deploy the field upgrade (M)
    ACT_STREAK,                      // call in the next ready scorestreak (Z)
    ACT_CHANGE_CLASS,                // open Change Class during a match (,)
    // Death Race vehicle actions (appended; camera reuses ACT_KNIFE, grapple
    // hook reuses ACT_GRIP, look-back reuses ACT_PING while seated).
    ACT_VEHICLE_SWAP,                // swap driver/gunner seat (F)
    ACT_VEHICLE_OIL,                 // drop an oil slick (O)
    ACT_VEHICLE_RESET,               // hold: fair reset / recover (Backspace)
    ACT_PHOTO,                       // Phase 7 photo mode toggle ([)
    ACT_EMOTE,                       // Phase 7 emote wheel, hold (U)
    ACT_EDITOR,                      // Phase 7 map editor lite toggle (])
    ACT_COUNT
};

// Recent / favourite matches for the main-menu shelf. kind 0 = GameMode,
// kind 1 = PvpMode (Deathmatch); mapKey is the stable MapDef key, resolved
// (and dropped when unresolvable) by the menu layer that owns the registry.
struct RecentMatch { int kind = -1; int mode = 0; std::string mapKey; };
// A LAN host the player successfully joined, for one-press rejoin. Never
// carries a password: locked hosts prompt again on rejoin.
struct RecentHost { std::string ip; int port = 25900; std::string name, mode, map; bool locked = false; };

struct Settings {
    // controls
    float sens = 1.0f;              // mouse sensitivity multiplier (1.0 = the original 0.0022 rad / count); ADS scaling stays multiplicative
    bool invertY = false;
    bool rawInput = true;           // C10: true = WM_INPUT raw deltas (no OS acceleration / smoothing); false = pointer deltas. There is no smoothing filter at all (off by default, nothing to enable)
    float scopeSens = 1.0f;         // C10: extra multiplier applied while aiming down sights / scoped, on top of the FOV ratio (0.25..2)
    bool adsToggle = false;         // C12: aim down sights on press / press again instead of holding
    bool crouchToggle = false;      // C12: crouch latches
    bool sprintToggle = false;      // C12: sprint latches until you stop moving forward
    bool autoTacSprint = false;     // every sprint starts as a tactical sprint while there is charge
    float fxScale = 1.0f;           // C13: camera effects (head-bob, damage shake, FOV kick) 0 = none .. 1 = full
    float hudScale = 1.0f;          // I6: HUD size (0.7..1.3), anchored to the screen edges
    float hudOpacity = 1.0f;        // I6: HUD opacity (0.3..1)
    int colorblind = 0;             // uitheme::Colorblind: team / enemy palette (ui/ui_theme.h)
    bool reduceMotion = false;      // accessibility: no page slides / animated focus (ui/ui_core.h)
    float renderScale = 1.0f;       // G14: base internal resolution factor (0.5..1); the dynamic-resolution governor only lowers it from here
    int key[ACT_COUNT] = {'W', 'S', 'A', 'D', ' ', 0x11 /*VK_CONTROL*/, 0x10 /*VK_SHIFT*/, 'R', 'G', 'V', 0x01 /*VK_LBUTTON*/, 0x02 /*VK_RBUTTON*/,
                        'X', 'I', 'B', 'N', 'H', 'Y', 'J', 'T', 'K', 'L', 0xDC /*VK_OEM_5 backslash*/,0x04 /*VK_MBUTTON*/,'P','C','M','Z',0xBC /*VK_OEM_COMMA*/,'F','O',0x08 /*VK_BACK*/,0xDB /*VK_OEM_4 [*/,'U',0xDD /*VK_OEM_6 ]*/};
    // audio (0..1)
    float master = 1.0f, sfx = 1.0f, music = 1.0f, voice = 1.0f;
    // HUD elements (SETTINGS > HUD). Read them through the hud*() accessors below.
    bool hudMinimap = true, hudCompass = true, hudKillFeed = true, hudNameplates = true, hudHitmarkers = true, hudStreakList = true;
    int minimapShape = 0;           // 0 SQUARE, 1 ROUND
    bool minimapRotate = true;      // true = player-up, false = north-up
    float hudTextSize = 1.0f;       // HUD text multiplier (0.8..1.4), on top of hudScale
    // Quick Play ticks: bit per PvpMode, bit per map id (no map bit = any map).
    // Stop-bleeding (2026-12-21 playtest): Quick Play defaults to the polished
    // pre-Phase-3 modes only. New modes (19-25) stay manually selectable but
    // are never ticked by default / listed in Quick Play until each passes
    // the solo+LAN natural-win gate (docs audit fix plan step 1).
    static constexpr unsigned QUICK_MODES_DEFAULT =
        (1u<<0)|(1u<<1)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<6)|(1u<<9)|(1u<<11)|
        (1u<<12)|(1u<<13)|(1u<<14)|(1u<<16)|(1u<<17);   // TDM FFA DOM KC HP Evolution Hunt Knives Juggernaut RocketRiot Knockout Infection DeathRace
    unsigned quickModes = QUICK_MODES_DEFAULT;
    unsigned long long quickMaps = 0;
    // main-menu shelf + rejoin (breach.cfg: recent_matches / favorite_matches / last_hosts)
    RecentMatch recentMatches[5];   int recentMatchCount = 0;
    RecentMatch favoriteMatches[6]; int favoriteMatchCount = 0;
    RecentHost lastHosts[3];        int lastHostCount = 0;
    // video
    float fov = 80.0f;              // hip field of view in degrees (60..110)
    float vmFov = 62.0f;            // viewmodel (gun + hands) vertical field of view in degrees (50..90), independent of the world FOV
    int vmPreset = 0;               // viewmodel framing preset: 0 CLASSIC (gun mid-size), 1 WIDE, 2 CLOSE (big, CoD-like); see vmPresetDef()
    float vmOffX = 0.0f, vmOffY = 0.0f, vmOffZ = 0.0f;   // viewmodel offset sliders on top of the preset (view units, +x right, +y up, +z toward the eye)
    int quality = 2;                // 0 LOW, 1 MEDIUM, 2 HIGH, 3 ULTRA
    bool veryLow = false;           // Basic textures/effects; preserves the existing four tier numbers.
    bool fullscreen = false;        // Borderless fullscreen; restores the previous window placement.
    bool autoScale = true;          // automatic render-scale governor
    bool showFps = false;
    // gameplay / HUD
    int chStyle = 0;                // crosshair: 0 CROSS, 1 DOT, 2 CIRCLE, 3 T-SHAPE, 4 CROSS + DOT
    int chColor = 0;                // 0 WHITE, 1 GREEN, 2 CYAN, 3 YELLOW, 4 RED, 5 MAGENTA
    float chSize = 1.0f;            // crosshair size multiplier (0.5..2)
    bool showDamageNumbers = true;  // read by the hit-feedback code
    bool captions = true;           // Phase 4 directional captions (default ON)
    std::string voiceMutes;         // Phase 4 per-player voice mute names, comma list
    bool autoUpgrade = false;       // wave modes: level the held weapon automatically whenever the points allow (upgrade.cpp)
    bool autoReload = true;         // start a reload automatically when the magazine runs dry
    int primary = -1;               // Legacy start weapon; used when no Armory loadout is active. -1 = default.
    bool practiceAllWeapons = true; // Practice: keep the whole arsenal instead of only the selected loadout.
    // character
    int infectedClass = 0;          // Preferred form, applied on the next infected spawn.
    int skin = 0;                   // Ghost, Captain Price, Soap, Farah
    // Host-config toggle preferences (host_config.h registry): breach.cfg hostcfg_<key>=<value>.
    // Only keys the player changed from the registry default need an entry; unknown keys and
    // out-of-range values are dropped/clamped on load, so old/new configs never crash a build.
    std::map<std::string, int> hostTogglePrefs;
};

// operator skins shared in LAN games (names for the menus, looks applied in models.cpp)
static const int SKIN_COUNT = 4;
inline const char* skinName(int skin) {
    static const char* names[SKIN_COUNT] = {"GHOST", "CAPTAIN PRICE", "SOAP", "FARAH"};
    return names[skin >= 0 && skin < SKIN_COUNT ? skin : 0];
}

// viewmodel framing presets: a hip-position delta and a size multiplier relative to the per-weapon base pose, and the viewmodel FOV the preset selects
static const int VMPRESET_COUNT = 3;
struct VmPresetDef { const char* name; float dx, dy, dz, scale, fov; };
inline const VmPresetDef& vmPresetDef(int i) {
    static const VmPresetDef t[VMPRESET_COUNT] = {
        {"CLASSIC", -0.070f, -0.015f, -0.085f, 1.00f, 62.0f},    // mid-size gun, clear of the ammo panel
        {"WIDE",   -0.050f, -0.030f, -0.170f, 1.00f, 72.0f},    // small gun, wide field of view
        {"CLOSE",  -0.060f,  0.000f,  0.000f, 1.04f, 58.0f},    // big, close, CoD-like
    };
    return t[i < 0 ? 0 : (i >= VMPRESET_COUNT ? VMPRESET_COUNT - 1 : i)];
}
void settingsSetVmPreset(int p);                  // selects the preset: sets vmPreset + vmFov and clears the X/Y/Z offsets

extern Settings g_set;
extern bool g_setDirty;             // true when something changed since the last save

std::string settingsPath();         // <exe folder>\breach.cfg
void settingsLoad();                // missing / bad file = defaults; values are clamped
bool settingsSave();                // writes breach.cfg, clears g_setDirty
void settingsLoadFrom(const std::string& path);   // same, explicit file (tests)
bool settingsSaveTo(const std::string& path);
void settingsDefaultKeys();         // reset the key bindings only
// Shelf / rejoin persistence helpers (compact cfg strings; garbage entries
// are dropped by the decoders, unresolvable maps by the menu layer).
std::string settingsEncodeMatches(const RecentMatch* list, int count);
int  settingsDecodeMatches(const std::string& text, RecentMatch* list, int cap);
void settingsRecordRecentMatch(int kind, int mode, const std::string& mapKey);   // dedupe, newest first, cap 5
bool settingsIsFavoriteMatch(int kind, int mode, const std::string& mapKey);
bool settingsToggleFavoriteMatch(int kind, int mode, const std::string& mapKey); // returns now-favourite; cap 6, oldest evicted
std::string settingsEncodeHosts(const RecentHost* list, int count);
int  settingsDecodeHosts(const std::string& text, RecentHost* list, int cap);
void settingsRecordRecentHost(const RecentHost& host);                            // dedupe by ip:port, newest first, cap 3
std::string settingsCleanHostText(const std::string& s, size_t maxLen);           // printable, no cfg separators, upper case
int  settingsDefaultKey(int act);
int  settingsAltKey(int act);       // legacy second key that still works while the primary binding is the default (crouch: C)
std::string keyName(int vk);        // "W", "SPACE", "MOUSE 1", ...
bool keyReserved(int vk);           // keys that cannot be bound (ESC, F11, TAB, digits, Q)
const char* actionName(int act);

// C9: rebinding with a conflict warning (never a silent swap)
int  settingsKeyConflict(int act, int vk);        // the OTHER action already using vk, or -1
// Binds vk to act. When another action owns vk: swap=false leaves everything untouched and returns that action (the menu warns first);
// swap=true gives the other action act's old key. Returns -1 when bound without conflict, -2 for a reserved key / bad args.
int  settingsBindKey(int act, int vk, bool swap);

// G15: quality presets bundle the existing settings (quality tier -> shadows / AO taps / bloom / vignette, dynamic resolution, base render scale)
static const int PRESET_COUNT = 5;                // LOW, MEDIUM, HIGH, ULTRA, VERY LOW (appended for compatibility)
inline bool graphicsVeryLow() { return g_set.veryLow; }
const char* presetName(int p);                    // "CUSTOM" for -1
void settingsApplyPreset(int p);
int  settingsPresetIndex();                       // matching preset or -1

// HUD settings accessors: the HUD drawing code asks these instead of reading the fields.
inline bool  hudMinimapOn()       { return g_set.hudMinimap; }
inline bool  hudCompassOn()       { return g_set.hudCompass; }
inline bool  hudKillFeedOn()      { return g_set.hudKillFeed; }
inline bool  hudNameplatesOn()    { return g_set.hudNameplates; }
inline bool  hudDamageNumbersOn() { return g_set.showDamageNumbers; }
inline bool  hudHitmarkersOn()    { return g_set.hudHitmarkers; }
inline bool  hudStreakListOn()    { return g_set.hudStreakList; }
inline bool  hudMinimapRound()    { return g_set.minimapShape == 1; }
inline bool  hudMinimapRotates()  { return g_set.minimapRotate; }
inline float hudTextSize()        { return g_set.hudTextSize; }
enum HudPreset { HUDPRESET_DEFAULT = 0, HUDPRESET_MINIMAL, HUDPRESET_HARDCORE, HUDPRESET_COUNT };
const char* hudPresetName(int p);                 // "CUSTOM" for -1
void settingsApplyHudPreset(int p);               // sets the element toggles only
int  settingsHudPresetIndex();                    // matching preset or -1

// C12: toggle-vs-hold. latch flips on every fresh press when toggle mode is on; in hold mode it just follows the key.
inline bool inputToggled(bool toggleMode, bool& latch, bool down, bool freshPress) {
    if (!toggleMode) { latch = down; return down; }
    if (freshPress) latch = !latch;
    return latch;
}
// C13: camera effects scale used by bob / shake / FOV kick
inline float fxMul() { return g_set.fxScale; }

// ---- menu UI model (menu.cpp) ----
struct MenuRow {
    int id = 0;                     // RowId (menu.cpp)
    std::string label, value;
    int kind = 0;                   // 0 button, 1 choice (< >), 2 slider, 3 toggle, 4 key binding, 5 text input, 6 gap, 7 section header
    float frac = 0;                 // slider fill 0..1
    bool enabled = true;
};

struct MenuUi {
    bool infectedChoosing = false;
    bool operatorChoosing = false;
    int operatorChoice = 0;
    int page = 0;                   // main-menu page: 0 MAIN, 1 PLAY, 2 MULTIPLAYER, 3 SETTINGS, 4 ARMORY, 7 PROFILE
    int pausePage = 0;              // pause menu: 0 MAIN, 1 SETTINGS, 2 ARMORY
    int row = 0;                    // pause menu: selected row (front-end focus lives in each screen)
    int tab = 0;                    // Controls, Audio, Video, Gameplay, Viewmodel, HUD
    int scroll = 0, wheel = 0;
    int modeReturn = 1, mapReturn = 1;   // setup page the mode / map picker returns to
    bool capturing = false;         // waiting for a key to bind
    int capRow = -1;
    float mx = 0, my = 0, pmx = -1, pmy = -1;
    float selY = -1;                // animated highlight position
    float repT = 0;                 // left/right hold-repeat timer
    float pageT = 0;                // time since the page changed (fade-in)
    int pendingVk = 0;              // C9: key waiting for a second press to confirm a swap (0 = none)
    int confirm = 0;                // I10: pending confirm dialog: 0 none, otherwise the RowId it will run (restart / return to menu / quit)
    float fpsAcc = 0; int fpsN = 0; float fpsShown = 0;
};
