#pragma once
// Player settings (breach.cfg next to the exe) + menu UI state. Read the live values anywhere through the global `g_set`:
//   g_set.showDamageNumbers, g_set.autoReload, g_set.sens, g_set.fov, g_set.key[ACT_*], volumes, crosshair, ...
#include <string>

enum Action {
    ACT_FORWARD = 0, ACT_BACK, ACT_LEFT, ACT_RIGHT, ACT_JUMP, ACT_CROUCH, ACT_SPRINT,
    ACT_RELOAD, ACT_GRENADE, ACT_KNIFE, ACT_FIRE, ACT_AIM,
    ACT_WEAPON_MENU, ACT_INSPECT, ACT_OPTIC, ACT_SUPPRESSOR, ACT_GRIP,   // weapon quick menu (X), inspect (I), optic cycle (B), suppressor (N), foregrip (H)
    ACT_COUNT
};

struct Settings {
    // controls
    float sens = 1.0f;              // mouse sensitivity multiplier (1.0 = the original 0.0022 rad / count); ADS scaling stays multiplicative
    bool invertY = false;
    int key[ACT_COUNT] = {'W', 'S', 'A', 'D', ' ', 0x11 /*VK_CONTROL*/, 0x10 /*VK_SHIFT*/, 'R', 'G', 'V', 0x01 /*VK_LBUTTON*/, 0x02 /*VK_RBUTTON*/,
                        'X', 'I', 'B', 'N', 'H'};
    // audio (0..1)
    float master = 1.0f, sfx = 1.0f, music = 1.0f, voice = 1.0f;
    // video
    float fov = 80.0f;              // hip field of view in degrees (60..110)
    int quality = 2;                // 0 LOW, 1 MEDIUM, 2 HIGH
    bool autoScale = true;          // automatic render-scale governor
    bool showFps = false;
    // gameplay / HUD
    int chStyle = 0;                // crosshair: 0 CROSS, 1 DOT, 2 CIRCLE, 3 T-SHAPE, 4 CROSS + DOT
    int chColor = 0;                // 0 WHITE, 1 GREEN, 2 CYAN, 3 YELLOW, 4 RED, 5 MAGENTA
    float chSize = 1.0f;            // crosshair size multiplier (0.5..2)
    bool showDamageNumbers = true;  // read by the hit-feedback code
    bool autoReload = true;         // start a reload automatically when the magazine runs dry
    int primary = -1;               // ARSENAL: weapon you deploy with (0..9), -1 = default; --weapon N overrides it for one run
    // character
    int skin = 0;                   // Ghost, Captain Price, Soap, Farah
};

// operator skins shared in LAN games (names for the menus, looks applied in models.cpp)
static const int SKIN_COUNT = 4;
inline const char* skinName(int skin) {
    static const char* names[SKIN_COUNT] = {"GHOST", "CAPTAIN PRICE", "SOAP", "FARAH"};
    return names[skin >= 0 && skin < SKIN_COUNT ? skin : 0];
}

extern Settings g_set;
extern bool g_setDirty;             // true when something changed since the last save

std::string settingsPath();         // <exe folder>\breach.cfg
void settingsLoad();                // missing / bad file = defaults; values are clamped
bool settingsSave();                // writes breach.cfg, clears g_setDirty
void settingsLoadFrom(const std::string& path);   // same, explicit file (tests)
bool settingsSaveTo(const std::string& path);
void settingsDefaultKeys();         // reset the key bindings only
int  settingsDefaultKey(int act);
int  settingsAltKey(int act);       // legacy second key that still works while the primary binding is the default (crouch: C)
std::string keyName(int vk);        // "W", "SPACE", "MOUSE 1", ...
bool keyReserved(int vk);           // keys that cannot be bound (ESC, F11, TAB, digits, Q)
const char* actionName(int act);

// ---- menu UI model (menu.cpp) ----
struct MenuRow {
    int id = 0;                     // RowId (menu.cpp)
    std::string label, value;
    int kind = 0;                   // 0 button, 1 choice (< >), 2 slider, 3 toggle, 4 key binding, 5 text input, 6 gap, 7 section header
    float frac = 0;                 // slider fill 0..1
    bool enabled = true;
};

struct MenuUi {
    bool operatorChoosing = false;
    int operatorChoice = 0;
    int page = 0;                   // main-menu page: 0 MAIN, 1 PLAY (solo setup), 2 MULTIPLAYER, 3 SETTINGS
    int pausePage = 0;              // pause menu: 0 MAIN, 1 SETTINGS
    int row = 0;                    // selected row (-1 = tab bar on the settings page)
    int tab = 0;                    // settings tab: 0 CONTROLS, 1 AUDIO, 2 VIDEO, 3 GAMEPLAY
    int arsSel = 0;                 // ARSENAL page: highlighted weapon
    int rowMem[5] = {0, 0, 0, 0, 0};   // remembered row per page when going back
    bool capturing = false;         // waiting for a key to bind
    int capRow = -1;
    int drag = -1;                  // slider row being dragged
    float mx = 0, my = 0, pmx = -1, pmy = -1;
    float selY = -1;                // animated highlight position
    float flash = 0;                // click flash timer
    float flashY = 0;
    float repT = 0;                 // left/right hold-repeat timer
    float pageT = 0;                // time since the page changed (fade-in)
    int lastPage = -1, lastTab = -1;
    float noticeT = 0;
    std::string notice;
    float fpsAcc = 0; int fpsN = 0; float fpsShown = 0;
};
