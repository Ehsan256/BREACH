// Menus: main menu (Play / Multiplayer / Settings / Quit), pause menu, settings pages, loading screen, crosshair + FPS overlay.
// One row model (MenuRow) drives input and drawing for every page so keyboard, mouse and drawing can never disagree.
#include "game.h"
#include "hud_layout.h"
#include "models.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

enum RowId {
    RID_NONE = 0,
    RID_PLAY, RID_MULTI, RID_SETTINGS, RID_QUIT, RID_ARSENAL,
    RID_MODE, RID_MAP, RID_WEAPON, RID_DIFF, RID_HOSTILES, RID_DEPLOY, RID_BACK,
    RID_ROLE, RID_ADDR, RID_LANMODE, RID_PVPMODE, RID_PERK, RID_LOBBYNAME, RID_BOTS,
    RID_SENS, RID_INVERT, RID_RESETKEYS,
    RID_MASTER, RID_SFX, RID_MUSIC, RID_VOICE,
    RID_QUALITY, RID_AUTOSCALE, RID_FOV, RID_VMFOV, RID_FPS,
    RID_CHSTYLE, RID_CHCOLOR, RID_CHSIZE, RID_DMGNUM, RID_AUTORELOAD, RID_AUTOUPGRADE, RID_SKIN,
    RID_RESUME, RID_RESTART, RID_TOMENU, RID_QUITDESK,
    RID_RAWINPUT, RID_SCOPESENS, RID_ADSTOG, RID_CROUCHTOG, RID_SPRINTTOG, RID_FX, RID_HUDSCALE, RID_HUDOPAC, RID_RSCALE, RID_PRESET, RID_VMPRESET, RID_VMOFFX, RID_VMOFFY, RID_VMOFFZ,   // C10 C12 C13 I6 G14 G15
    RID_CONFIRM_YES, RID_CONFIRM_NO,   // I10
    RID_EXTRACTION, RID_TEAM, RID_WW2,
    RID_PROFILE,                       // main menu PROFILE page (prog_ui.cpp)
    RID_KEY0 = 100
};
enum { PG_MAIN = 0, PG_PLAY = 1, PG_MULTI = 2, PG_SETTINGS = 3, PG_ARSENAL = 4, PG_LOBBY = 5, PG_PROFILE = 7 };   // PG_LOBBY: lobby browser (lobby.cpp)
enum { KIND_BUTTON = 0, KIND_CHOICE = 1, KIND_SLIDER = 2, KIND_TOGGLE = 3, KIND_KEY = 4, KIND_TEXT = 5 };

static const Vec4 C_DIM2(0.62f, 0.68f, 0.66f, 0.9f);
static const Vec4 AMBER(0.95f, 0.62f, 0.24f, 1.0f);
static const char* TAB_NAMES[4] = { "CONTROLS", "AUDIO", "VIDEO", "GAMEPLAY" };
static const char* CH_STYLES[5] = { "CROSS", "DOT", "CIRCLE", "T-SHAPE", "CROSS + DOT" };
static const char* CH_COLORS[6] = { "WHITE", "GREEN", "CYAN", "YELLOW", "RED", "MAGENTA" };
static const Vec3 CH_RGB[6] = {
    Vec3(0.90f, 0.93f, 0.92f), Vec3(0.30f, 1.00f, 0.38f), Vec3(0.25f, 0.95f, 1.00f),
    Vec3(1.00f, 0.92f, 0.20f), Vec3(1.00f, 0.22f, 0.18f), Vec3(1.00f, 0.30f, 0.90f)
};

static const char* TIPS[] = {
    "HEADSHOTS DEAL MORE THAN DOUBLE DAMAGE - AIM HIGH.",
    "RELOAD BEHIND COVER. A RELOAD IS CANCELLED WHEN YOU START SPRINTING.",
    "HOLD SHIFT WHILE SCOPED ON THE M24 TO HOLD YOUR BREATH.",
    "THE MOUSE WHEEL SWITCHES THE SNIPER SCOPE BETWEEN 4X AND 8X.",
    "FRAG GRENADES CLEAR ROOMS - COOK YOUR THROWS FROM COVER.",
    "STAMINA REFILLS WHEN YOU STOP SPRINTING - DON'T RUN DRY IN THE OPEN.",
    "CROUCH TO TIGHTEN YOUR SPREAD AND SHRINK YOUR SILHOUETTE.",
    "SUPPLY DROPS ARRIVE EVERY FEW SECONDS - WATCH THE FEED FOR AMMO AND MEDKITS.",
    "THE SPAS-12 IS DEVASTATING UP CLOSE AND USELESS AT RANGE.",
    "ENEMIES HEAR GUNFIRE. FIRE IN SHORT BURSTS TO STAY QUIET.",
    "PRESS V TO KNIFE - IT NEVER RUNS OUT OF AMMO.",
    "HOSTING A LAN GAME? ALLOW BREACH.EXE THROUGH THE WINDOWS FIREWALL (UDP 25900).",
    "ADS SLOWS YOUR MOVEMENT BUT MAKES THE FIRST SHOT COUNT.",
    "YOU CAN REBIND EVERY KEY IN SETTINGS - CONTROLS.",
};
static const int TIP_COUNT = (int)(sizeof(TIPS) / sizeof(TIPS[0]));

// ------------------------------------------------------------------ layout
struct MLayout { float px, py, pw, rh, cx, tabY, tabH, valX, trackX0, trackX1; int style; };

// style 0 = big centered buttons (main / pause), 1 = setup list (play / multiplayer), 2 = settings
static MLayout makeLayout(int style, float W, float H) {
    MLayout L;
    L.style = style;
    L.cx = W * 0.5f;
    float s = clampf(H / 900.0f, 0.7f, 1.5f);
    if (style == 0) { L.rh = 58.0f * s; L.pw = std::min(440.0f * s, W * 0.8f); L.py = H * 0.40f; }
    else if (style == 1) { L.rh = 44.0f * s; L.pw = std::min(760.0f * s, W * 0.7f); L.py = H * 0.285f; }
    else { L.rh = 28.0f * s; L.pw = std::min(840.0f * s, W * 0.86f); L.py = H * 0.225f; }   // (21 key rows now: tighter rows)
    L.px = L.cx - L.pw * 0.5f;
    L.tabY = H * 0.155f;
    L.tabH = 34.0f * s;
    L.valX = L.px + L.pw * 0.70f;
    L.trackX0 = L.px + L.pw * 0.46f;
    L.trackX1 = L.px + L.pw * 0.80f;
    return L;
}

static void fitSetupRows(MLayout& L,int rows,float H) {
    // Host setup gains a team row; keep every action inside the window at 720p.
    if(L.style==1 && rows>0)L.rh=std::min(L.rh,(H*.75f-L.py)/(float)rows);
    if(L.style==0 && rows>0)L.rh=std::min(L.rh,(H*.84f-L.py)/(float)rows);
}

static Texture& logoTexture() {
    static Texture logoTex;
    static bool tried = false;
    if (!tried) {
        tried = true;
        static const char* cands[] = { "assets/brand/breach_logo.png", "../assets/brand/breach_logo.png" };
        for (int i = 0; i < 2 && !logoTex.id; i++) logoTex = loadTextureFile(cands[i], false, true);
    }
    return logoTex;
}

// The reference portraits are selection artwork; in-match operators use sculpted meshes.
static Texture& operatorTexture() {
    static Texture tex;
    static bool tried = false;
    if (!tried) {
        tried = true;
        const char* paths[] = {"assets/operators/operators.png", "../assets/operators/operators.png"};
        for (auto path : paths) if (!tex.id) tex = loadTextureFile(path, false, true);
    }
    return tex;
}
struct OperatorLayout {
    float x, y, w, h, gap;
    OperatorLayout(float W, float H) : x(W*.04f), y(H*.21f), w(W*.22f), h(H*.53f), gap(W*.0133333f) {}
    int hit(float mx, float my) const {
        if (my < y || my > y+h) return -1;
        for(int i=0;i<SKIN_COUNT;i++) if(mx >= x+i*(w+gap) && mx < x+i*(w+gap)+w) return i;
        return -1;
    }
};

// slider helpers (pure settings access)
static void sliderRange(int id, float& lo, float& hi, float& step) {
    switch (id) {
        case RID_SENS: lo = 0.1f; hi = 3.0f; step = 0.05f; break;
        case RID_FOV: lo = 60.0f; hi = 110.0f; step = 1.0f; break;
        case RID_VMFOV: lo = 50.0f; hi = 90.0f; step = 1.0f; break;
        case RID_VMOFFX: case RID_VMOFFY: lo = -0.15f; hi = 0.15f; step = 0.01f; break;
        case RID_VMOFFZ: lo = -0.20f; hi = 0.20f; step = 0.01f; break;
        case RID_CHSIZE: lo = 0.5f; hi = 2.0f; step = 0.1f; break;
        case RID_SCOPESENS: lo = 0.25f; hi = 2.0f; step = 0.05f; break;
        case RID_HUDSCALE: lo = 0.7f; hi = 1.3f; step = 0.05f; break;
        case RID_HUDOPAC: lo = 0.3f; hi = 1.0f; step = 0.05f; break;
        case RID_RSCALE: lo = 0.5f; hi = 1.0f; step = 0.05f; break;
        default: lo = 0.0f; hi = 1.0f; step = 0.05f; break;   // volumes, camera effects
    }
}
static float* sliderPtr(int id) {
    switch (id) {
        case RID_SENS: return &g_set.sens;
        case RID_FOV: return &g_set.fov;
        case RID_VMFOV: return &g_set.vmFov;
        case RID_VMOFFX: return &g_set.vmOffX;
        case RID_VMOFFY: return &g_set.vmOffY;
        case RID_VMOFFZ: return &g_set.vmOffZ;
        case RID_CHSIZE: return &g_set.chSize;
        case RID_SCOPESENS: return &g_set.scopeSens;
        case RID_FX: return &g_set.fxScale;
        case RID_HUDSCALE: return &g_set.hudScale;
        case RID_HUDOPAC: return &g_set.hudOpacity;
        case RID_RSCALE: return &g_set.renderScale;
        case RID_MASTER: return &g_set.master;
        case RID_SFX: return &g_set.sfx;
        case RID_MUSIC: return &g_set.music;
        case RID_VOICE: return &g_set.voice;
        default: return nullptr;
    }
}
static void sliderSet(int id, float t) {
    float lo, hi, step;
    float* p = sliderPtr(id);
    if (!p) return;
    sliderRange(id, lo, hi, step);
    float v = lo + clampf(t, 0.0f, 1.0f) * (hi - lo);
    v = std::floor(v / step + 0.5f) * step;
    v = clampf(v, lo, hi);
    if (std::fabs(v - *p) > 1e-4f) { *p = v; g_setDirty = true; }
}

// ------------------------------------------------------------------ rows
void Game::menuBuildRows(std::vector<MenuRow>& rows) {
    rows.clear();
    auto add = [&](int id, const char* label, const std::string& value, int kind, float frac = 0.0f, bool en = true) {
        MenuRow r; r.id = id; r.label = label; r.value = value; r.kind = kind; r.frac = frac; r.enabled = en;
        rows.push_back(r);
    };
    auto pct = [](float v) { char b[16]; sprintf(b, "%d%%", (int)std::floor(v * 100.0f + 0.5f)); return std::string(b); };
    auto onoff = [](bool b) { return std::string(b ? "ON" : "OFF"); };
    auto frac = [](int id) { float lo, hi, st; sliderRange(id, lo, hi, st); float* p = sliderPtr(id); return p ? (*p - lo) / (hi - lo) : 0.0f; };
    const bool pauseCtx = (state == ST_PAUSE);

    if (pauseCtx && mu.confirm) {   // I10: confirm dialog (default selection is NO)
        const char* what = mu.confirm == RID_RESTART ? "RESTART THE MATCH" : (mu.confirm == RID_TOMENU ? "LEAVE TO THE MAIN MENU" : "QUIT TO DESKTOP");
        add(RID_CONFIRM_YES, (std::string("YES - ") + what).c_str(), "", KIND_BUTTON);
        add(RID_CONFIRM_NO, "NO - GO BACK", "", KIND_BUTTON);
        return;
    }
    bool settingsView = pauseCtx ? (mu.pausePage == 1 && !mu.confirm) : mu.page == PG_SETTINGS;
    if (settingsView) {
        char b[32];
        switch (mu.tab) {
            case 0:
                sprintf(b, "%.2f", g_set.sens);
                add(RID_SENS, "MOUSE SENSITIVITY", b, KIND_SLIDER, frac(RID_SENS));
                add(RID_INVERT, "INVERT Y AXIS", onoff(g_set.invertY), KIND_TOGGLE);
                for (int a = 0; a < ACT_COUNT; a++)
                    add(RID_KEY0 + a, actionName(a), (mu.capturing && mu.capRow == RID_KEY0 + a) ? "PRESS A KEY..." : keyName(g_set.key[a]), KIND_KEY);
                add(RID_RESETKEYS, "RESET KEY BINDINGS", "", KIND_BUTTON);
                break;
            case 1:
                add(RID_MASTER, "MASTER VOLUME", pct(g_set.master), KIND_SLIDER, frac(RID_MASTER));
                add(RID_SFX, "EFFECTS VOLUME", pct(g_set.sfx), KIND_SLIDER, frac(RID_SFX));
                add(RID_MUSIC, "MUSIC / AMBIENT VOLUME", pct(g_set.music), KIND_SLIDER, frac(RID_MUSIC));
                add(RID_VOICE, "VOICE VOLUME", pct(g_set.voice), KIND_SLIDER, frac(RID_VOICE));
                break;
            case 2:
                add(RID_PRESET, "QUALITY PRESET", presetName(settingsPresetIndex()), KIND_CHOICE);
                add(RID_QUALITY, "GRAPHICS QUALITY", g_set.quality >= 3 ? "ULTRA" : (g_set.quality == 2 ? "HIGH" : (g_set.quality == 1 ? "MEDIUM" : "LOW")), KIND_CHOICE);
                add(RID_AUTOSCALE, "DYNAMIC RESOLUTION", onoff(g_set.autoScale), KIND_TOGGLE);
                sprintf(b, "%d%%", (int)std::floor(g_set.renderScale * 100.0f + 0.5f));
                add(RID_RSCALE, "RESOLUTION SCALE", b, KIND_SLIDER, frac(RID_RSCALE));
                sprintf(b, "%d", (int)std::floor(g_set.fov + 0.5f));
                add(RID_FOV, "FIELD OF VIEW", b, KIND_SLIDER, frac(RID_FOV));
                sprintf(b, "%d", (int)std::floor(g_set.vmFov + 0.5f));
                add(RID_VMFOV, "VIEWMODEL FOV", b, KIND_SLIDER, frac(RID_VMFOV));
                add(RID_VMPRESET, "VIEWMODEL PRESET", vmPresetDef(g_set.vmPreset).name, KIND_CHOICE);
                sprintf(b, "%+.2f", g_set.vmOffX); add(RID_VMOFFX, "VIEWMODEL OFFSET X", b, KIND_SLIDER, frac(RID_VMOFFX));
                sprintf(b, "%+.2f", g_set.vmOffY); add(RID_VMOFFY, "VIEWMODEL OFFSET Y", b, KIND_SLIDER, frac(RID_VMOFFY));
                sprintf(b, "%+.2f", g_set.vmOffZ); add(RID_VMOFFZ, "VIEWMODEL OFFSET Z", b, KIND_SLIDER, frac(RID_VMOFFZ));
                add(RID_FPS, "SHOW FPS COUNTER", onoff(g_set.showFps), KIND_TOGGLE);
                break;
            default:
                add(RID_CHSTYLE, "CROSSHAIR STYLE", CH_STYLES[g_set.chStyle], KIND_CHOICE);
                add(RID_CHCOLOR, "CROSSHAIR COLOR", CH_COLORS[g_set.chColor], KIND_CHOICE);
                sprintf(b, "%.1fX", g_set.chSize);
                add(RID_CHSIZE, "CROSSHAIR SIZE", b, KIND_SLIDER, frac(RID_CHSIZE));
                add(RID_DMGNUM, "DAMAGE NUMBERS", onoff(g_set.showDamageNumbers), KIND_TOGGLE);
                add(RID_AUTORELOAD, "AUTO RELOAD", onoff(g_set.autoReload), KIND_TOGGLE);
                add(RID_AUTOUPGRADE, "AUTO-UPGRADE WEAPON", onoff(g_set.autoUpgrade), KIND_TOGGLE);
                { bool locked=gameMode==MODE_EXTRACTION&&state!=ST_MENU;
                  add(RID_SKIN, "MULTIPLAYER CHARACTER", locked?"LOCKED FOR THIS OPERATION":skinName(g_set.skin), KIND_BUTTON,0,!locked); }
                sprintf(b, "%.2fX", g_set.scopeSens);
                add(RID_SCOPESENS, "AIMED SENSITIVITY", b, KIND_SLIDER, frac(RID_SCOPESENS));
                add(RID_RAWINPUT, "RAW MOUSE INPUT", onoff(g_set.rawInput), KIND_TOGGLE);
                add(RID_ADSTOG, "AIM DOWN SIGHTS", g_set.adsToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_CROUCHTOG, "CROUCH", g_set.crouchToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_SPRINTTOG, "SPRINT", g_set.sprintToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_FX, "CAMERA EFFECTS", pct(g_set.fxScale), KIND_SLIDER, frac(RID_FX));
                add(RID_HUDSCALE, "HUD SCALE", pct(g_set.hudScale), KIND_SLIDER, frac(RID_HUDSCALE));
                add(RID_HUDOPAC, "HUD OPACITY", pct(g_set.hudOpacity), KIND_SLIDER, frac(RID_HUDOPAC));
                break;
        }
        add(RID_BACK, "BACK", "", KIND_BUTTON);
        return;
    }
    if (pauseCtx) {
        add(RID_RESUME, "RESUME", "", KIND_BUTTON);
        add(RID_RESTART, "RESTART MATCH", "", KIND_BUTTON, 0, !net.active());
        add(RID_SETTINGS, "SETTINGS", "", KIND_BUTTON);
        add(RID_TOMENU, "RETURN TO MAIN MENU", "", KIND_BUTTON);
        add(RID_QUITDESK, "QUIT TO DESKTOP", "", KIND_BUTTON);
        return;
    }
    switch (mu.page) {
        case PG_PLAY:
            add(RID_MODE, "MODE", MODE_NAMES[(int)gameMode], KIND_CHOICE);
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2)add(RID_TEAM,"YOUR FACTION",pvpTeamName(net.preferredTeam()==1?1:0,PVP_WW2),KIND_CHOICE);
            add(RID_MAP, "MAP", mapDisplayName((int)mapIndex), KIND_CHOICE,0,gameMode!=MODE_EXTRACTION);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex)) add(RID_PVPMODE, "PVP MODE", PVP_MODE_NAMES[clampInt(pvpSel, 0, PVP_COUNT - 1)], KIND_CHOICE);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && pvpSel!=PVP_EVOLUTION && pvpSel!=PVP_WW2) add(RID_PERK, "PERK", PERK_NAMES[clampInt(perk, 0, PERK_COUNT - 1)], KIND_CHOICE);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && !net.active() && netChoice==0) add(RID_BOTS,"OFFLINE BOTS",std::to_string(pvpBotCount),KIND_CHOICE);
            add(RID_WEAPON, "START WEAPON", gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"FACTION ARSENAL (1 / 2 / 3)":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION LADDER":(startWeapon >= 0 ? std::string(WEAPONS[startWeapon].name) : std::string("RANDOM")), KIND_CHOICE,0,!(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_EVOLUTION||pvpSel==PVP_WW2)));
            add(RID_DIFF, "DIFFICULTY", DIFF_NAMES[(int)difficulty], KIND_CHOICE);
            add(RID_HOSTILES, "HOSTILES", onoff(hostilesEnabled), KIND_TOGGLE,0,gameMode!=MODE_EXTRACTION);
            add(RID_DEPLOY, "", "", KIND_BUTTON);
            add(RID_BACK, "BACK", "", KIND_BUTTON);
            break;
        case PG_MULTI: {
            add(RID_ROLE, "ROLE", netChoice == 2 ? "JOIN" : "HOST", KIND_CHOICE);
            add(RID_SKIN, "CHARACTER",gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?(net.preferredTeam()==1?"AXIS FIELD UNIFORM":"ALLIED INFANTRY UNIFORM"):skinName(g_set.skin), KIND_BUTTON,0,!(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2));
            std::string av = "-";
            if (netChoice == 2) av = joinIp.empty() ? "AUTO - SEARCH THE LAN" : joinIp + (((int)(gameTime * 2.0f) % 2) && mu.row == 2 ? "_" : "");
            add(RID_ADDR, "HOST ADDRESS", av, KIND_TEXT, 0, netChoice == 2);
            add(RID_MODE, "MODE", MODE_NAMES[(int)gameMode], KIND_CHOICE);
            add(RID_MAP, "MAP", mapDisplayName((int)mapIndex), KIND_CHOICE,0,gameMode!=MODE_EXTRACTION);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex)) add(RID_PVPMODE, "PVP MODE", PVP_MODE_NAMES[clampInt(pvpSel, 0, PVP_COUNT - 1)], KIND_CHOICE);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && pvpSel!=PVP_EVOLUTION && pvpSel!=PVP_WW2) add(RID_PERK, "PERK", PERK_NAMES[clampInt(perk, 0, PERK_COUNT - 1)], KIND_CHOICE);
            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && !net.active() && netChoice==0) add(RID_BOTS,"OFFLINE BOTS",std::to_string(pvpBotCount),KIND_CHOICE);
            add(RID_WEAPON, "START WEAPON", gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"FACTION ARSENAL (1 / 2 / 3)":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION LADDER":(startWeapon >= 0 ? std::string(WEAPONS[startWeapon].name) : std::string("RANDOM")), KIND_CHOICE,0,!(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_EVOLUTION||pvpSel==PVP_WW2)));
            add(RID_DIFF, "DIFFICULTY", DIFF_NAMES[(int)difficulty], KIND_CHOICE);
            add(RID_LANMODE, "LAN MODE", netMode == 0 ? "CO-OP VS BOTS" : "PVP VS PLAYERS", KIND_CHOICE);
            if(netMode!=0 && gameMode!=MODE_ZOMBIE && gameMode!=MODE_EXTRACTION) {
                bool individual=gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_FFA||pvpSel==PVP_EVOLUTION);
                add(RID_TEAM,"YOUR TEAM",individual?"INDIVIDUAL MODE":pvpTeamName(net.preferredTeam()==1?1:0,pvpSel),KIND_CHOICE,0,!individual);
            }
            add(RID_LOBBYNAME, "LOBBY NAME", (lobbyName.empty() && !lobbyNameSel ? lobbyDefaultName(playerName) : lobbyName) + (lobbyNameSel && ((int)(gameTime * 2.0f) % 2) ? "_" : ""), KIND_TEXT, 0, netChoice == 1);
            add(RID_DEPLOY, "", "", KIND_BUTTON);
            add(RID_BACK, "BACK", "", KIND_BUTTON);
            break;
        }
        case PG_SETTINGS:
            break;   // handled above
        default:
            add(RID_PLAY, "PLAY", "", KIND_BUTTON);
            add(RID_EXTRACTION, "Extraction Mode", "", KIND_BUTTON);
            add(RID_WW2, "WORLD WAR 2", "", KIND_BUTTON);
            add(RID_ARSENAL, "ARSENAL", "", KIND_BUTTON);
            add(RID_PROFILE, "PROFILE", "", KIND_BUTTON);
            add(RID_MULTI, "MULTIPLAYER", "", KIND_BUTTON);
            add(RID_SETTINGS, "SETTINGS", "", KIND_BUTTON);
            add(RID_QUIT, "QUIT", "", KIND_BUTTON);
            break;
    }
}

void Game::menuGo(int page) {
    mu.rowMem[std::min(4, std::max(0, mu.page))] = mu.row;
    mu.page = page;
    mu.row = 0;
    mu.capturing = false;
    mu.drag = -1;
    mu.pageT = 0;
    mu.selY = -1;
}

void Game::menuSetRole(int role) {
    net.setLocalSkin(g_set.skin);
    netChoice = role;
    net.leave();
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    netAutoDeploy = false;
    if (role == 1) {
        net.host(25900, (gameMode == MODE_ZOMBIE || gameMode == MODE_EXTRACTION) || netMode == 0, mapIndex, playerName);   // live in the menu: friends can already find us
        net.setZombieMode(gameMode == MODE_EXTRACTION ? 2 : gameMode == MODE_ZOMBIE ? 1 : 0);
        menuNotice = "HOSTING ON UDP 25900 - PRESS ENTER OR DEPLOY WHEN READY";
        menuNoticeT = 6.0f;
    } else if (role == 2) {
        lobbyOpen();   // lobby.cpp: pick a host from the list; nothing is joined until the player selects one
    }
}

void Game::applyAudioSettings() {
    if (!audio.ready()) return;
    audio.setMasterVolume(g_set.master);
    audio.setSfxVolume(g_set.sfx);
    audio.setMusicVolume(g_set.music);
    audio.setVoiceVolume(g_set.voice);
}

void Game::applyVideoSettings() {
    gfxQuality = clampInt(g_set.quality, 0, 3);
    autoScale = g_set.autoScale;
    renderScale = g_set.renderScale;   // G14
    govFail = 1.1f;
    if (hdc && glrc) applyGfxQuality();
}

void Game::menuAdjust(int id, int dir) {
    if (dir == 0) return;
    auto rehost = [&]() {
        if (net.isHost()) {
            net.host(25900, (gameMode == MODE_ZOMBIE || gameMode == MODE_EXTRACTION) || netMode == 0, mapIndex, playerName);
            net.setZombieMode(gameMode == MODE_EXTRACTION ? 2 : gameMode == MODE_ZOMBIE ? 1 : 0);
        }
    };
    bool click = true;
    switch (id) {
        case RID_MODE: gameMode = (GameMode)(((int)gameMode + dir + MODE_COUNT) % MODE_COUNT);
            if(gameMode==MODE_EXTRACTION){extern int extractionMapId();mapIndex=extractionMapId();netMode=0;hostilesEnabled=true;}
            else {extern int extractionMapId();if(mapIndex==extractionMapId())mapIndex=0;} rehost(); break;
        case RID_MAP:
            if(gameMode==MODE_EXTRACTION)break;
            mapIndex = (MapId)mapMenuStep((int)mapIndex, dir);
            buildLevel();
            rehost();
            break;
        case RID_WEAPON:
            if (startWeapon >= 0 && !operatorCanUseWeapon(startWeapon,g_set.skin)) startWeapon=-1;
            if(dir>0) startWeapon=startWeapon<0 ? 0 : (startWeapon==signatureWeapon(g_set.skin)?-1:nextOperatorWeapon(startWeapon,1,g_set.skin));
            else startWeapon=startWeapon<0 ? signatureWeapon(g_set.skin) : (startWeapon==0?-1:nextOperatorWeapon(startWeapon,-1,g_set.skin));
            g_set.primary=startWeapon; g_setDirty=true; break;
        case RID_DIFF: difficulty = (Difficulty)(((int)difficulty + dir + DIFF_COUNT) % DIFF_COUNT); break;
        case RID_HOSTILES: if(gameMode==MODE_EXTRACTION)break;hostilesEnabled = !hostilesEnabled; break;
        case RID_ROLE: menuSetRole(netChoice == 1 ? 2 : 1); break;
        case RID_LANMODE: if(gameMode==MODE_EXTRACTION)break;netMode = 1 - netMode; rehost(); break;
        case RID_TEAM:
            if(net.setPreferredTeam(net.preferredTeam()==1?0:1)) { menuNotice="YOUR TEAM: "+std::string(pvpTeamName(net.preferredTeam()==1?1:0,pvpSel))+" - LOCKED WHEN THE MATCH STARTS";menuNoticeT=4; }
            break;
        case RID_PERK: perk = (perk + dir + PERK_COUNT) % PERK_COUNT; break;   // modes.h
        case RID_BOTS:pvpBotCount=(pvpBotCount+dir+8)%8;break;
        case RID_PVPMODE: {   // pvp.h: cycle the modes this map supports
            const PvpRules* pr = pvpRulesForMap(mapIndex);
            for (int i = 0; pr && i < PVP_COUNT; i++) { pvpSel = (pvpSel + dir + PVP_COUNT) % PVP_COUNT; if (pr->supports(pvpSel)) break; }
            if(pvpSel==PVP_WW2){mapIndex=worldWarMapId();buildLevel();rehost();}
            if(mu.page==PG_MULTI&&netMode==0){netMode=1;rehost();}
            break;
        }
        case RID_INVERT: g_set.invertY = !g_set.invertY; g_setDirty = true; break;
        case RID_QUALITY: g_set.quality = (g_set.quality + dir + 3) % 3; g_setDirty = true; applyVideoSettings(); break;
        case RID_VMPRESET: settingsSetVmPreset((g_set.vmPreset + dir + VMPRESET_COUNT) % VMPRESET_COUNT); break;
        case RID_AUTOSCALE: g_set.autoScale = !g_set.autoScale; g_setDirty = true; applyVideoSettings(); break;
        case RID_RAWINPUT: g_set.rawInput = !g_set.rawInput; g_setDirty = true; break;
        case RID_ADSTOG: g_set.adsToggle = !g_set.adsToggle; g_setDirty = true; adsLatch = false; break;
        case RID_CROUCHTOG: g_set.crouchToggle = !g_set.crouchToggle; g_setDirty = true; crouchLatch = false; break;
        case RID_SPRINTTOG: g_set.sprintToggle = !g_set.sprintToggle; g_setDirty = true; sprintLatch = false; break;
        case RID_PRESET: {   // G15: from CUSTOM, a step right starts at LOW / a step left at ULTRA
            int cur = settingsPresetIndex();
            int next = cur < 0 ? (dir > 0 ? 0 : PRESET_COUNT - 1) : (cur + dir + PRESET_COUNT) % PRESET_COUNT;
            settingsApplyPreset(next);
            applyVideoSettings();
            break;
        }
        case RID_FPS: g_set.showFps = !g_set.showFps; g_setDirty = true; break;
        case RID_CHSTYLE: g_set.chStyle = (g_set.chStyle + dir + 5) % 5; g_setDirty = true; break;
        case RID_CHCOLOR: g_set.chColor = (g_set.chColor + dir + 6) % 6; g_setDirty = true; break;
        case RID_DMGNUM: g_set.showDamageNumbers = !g_set.showDamageNumbers; g_setDirty = true; break;
        case RID_AUTORELOAD: g_set.autoReload = !g_set.autoReload; g_setDirty = true; break;
        case RID_AUTOUPGRADE: g_set.autoUpgrade = !g_set.autoUpgrade; g_setDirty = true; break;
        case RID_SKIN:
            if(gameMode==MODE_EXTRACTION&&state!=ST_MENU)break;
            g_set.skin = (g_set.skin + dir + SKIN_COUNT) % SKIN_COUNT;
            g_setDirty = true;
            menuNotice = "CHARACTER: " + std::string(skinName(g_set.skin)) + " - OTHER PLAYERS SEE THIS LOOK";
            menuNoticeT = 4.0f;
            break;
        default: {
            float* p = sliderPtr(id);
            if (p) {
                float lo, hi, st;
                sliderRange(id, lo, hi, st);
                sliderSet(id, (*p + dir * st - lo) / (hi - lo));
                if (id >= RID_MASTER && id <= RID_VOICE) applyAudioSettings();
                if (id == RID_RSCALE) { renderScale = g_set.renderScale; govFail = 1.1f; }   // cheap: no GPU resource rebuild
                click = false;
            } else click = false;
            break;
        }
    }
    if (click && !mute) audio.play(SND_UI_CLICK, 0.5f);
}

void Game::menuActivate(int id) {
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };
    if (id >= RID_KEY0 && id < RID_KEY0 + ACT_COUNT) {
        mu.capturing = true;
        mu.pendingVk = 0;
        mu.capRow = id;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    // I10: the pause menu asks before anything destructive
    static bool s_confirmed = false;   // set while the YES button re-runs the action
    if (state == ST_PAUSE && !mu.confirm && !s_confirmed && (id == RID_RESTART || id == RID_TOMENU || id == RID_QUITDESK)) {
        mu.confirm = id; mu.row = 1; mu.pageT = 0; mu.selY = -1;
        menuNotice = id == RID_RESTART ? "RESTART? THE CURRENT MATCH IS LOST" : (id == RID_TOMENU ? "LEAVE? THE CURRENT MATCH IS LOST" : "QUIT? THE CURRENT MATCH IS LOST");
        menuNoticeT = 6.0f;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    if (id == RID_CONFIRM_NO) {
        int c = mu.confirm; mu.confirm = 0; mu.row = c == RID_RESTART ? 1 : (c == RID_TOMENU ? 3 : 4); mu.pageT = 0; mu.selY = -1;
        menuNoticeT = 0.0f;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    if (id == RID_CONFIRM_YES) { int c = mu.confirm; mu.confirm = 0; s_confirmed = true; menuActivate(c); s_confirmed = false; return; }
    switch (id) {
        case RID_SKIN:
            if(gameMode==MODE_EXTRACTION&&state!=ST_MENU){menuNotice="CHOOSE YOUR OPERATOR BEFORE DEPLOYMENT";menuNoticeT=3;return;}
            mu.operatorChoosing = true; mu.operatorChoice = g_set.skin;
            snd(SND_UI_CLICK, .5f);
            return;
        case RID_EXTRACTION:
            netChoice=0;net.leave();netAutoDeploy=false;gameMode=MODE_EXTRACTION;netMode=0;hostilesEnabled=true;
            {extern int extractionMapId();mapIndex=extractionMapId();}
            menuGo(PG_PLAY);snd(SND_UI_CLICK,.6f);break;
        case RID_PLAY:
            netChoice = 0; net.leave(); netAutoDeploy = false;
            menuGo(PG_PLAY);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_ARSENAL:
            mu.arsSel = g_set.primary >= 0 ? g_set.primary : 0;
            menuGo(PG_ARSENAL);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_PROFILE:
            menuGo(PG_PROFILE);
            prt.uiTab = 0; prt.uiRow = 0; prt.editName = false;
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_MULTI:
            menuGo(PG_MULTI);
            if (netChoice == 0) menuSetRole(1);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_WW2:
            net.leave();netChoice=0;gameMode=MODE_DEATHMATCH;pvpSel=PVP_WW2;netMode=1;
            mapIndex=worldWarMapId();buildLevel();menuGo(PG_MULTI);menuSetRole(1);
            snd(SND_UI_CLICK,.6f);break;
        case RID_SETTINGS:
            if (state == ST_PAUSE) { mu.pausePage = 1; mu.row = 0; mu.pageT = 0; mu.selY = -1; }
            else menuGo(PG_SETTINGS);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_QUIT:
        case RID_QUITDESK:
            running = false;
            break;
        case RID_DEPLOY:
            if (mu.page == PG_MULTI && netChoice == 2 && net.status() != NET_READY) {
                if (joinIp.empty()) { lobbyOpen(); snd(SND_UI_CLICK, 0.6f); break; }   // no auto-join: choose a host in the lobby browser
                net.leave();
                if(net.preferredTeam()<0)net.setPreferredTeam(0);
                net.beginJoin(25900, joinIp.c_str(), playerName);   // a typed address (--ip) is an explicit choice
                netAutoDeploy = true;
                menuNotice = "CONNECTING TO " + joinIp + "...";
                menuNoticeT = 6.0f;
                snd(SND_UI_CLICK, 0.6f);
                break;
            }
            if (mu.page == PG_PLAY) { netChoice = 0; if (net.active()) net.leave(); }
            deploy();
            break;
        case RID_BACK:
            if (g_setDirty) settingsSave();
            if (state == ST_PAUSE) { mu.pausePage = 0; mu.row = 2; mu.pageT = 0; mu.selY = -1; mu.capturing = false; }
            else {
                if (mu.page == PG_MULTI) { net.leave(); netChoice = 0; netAutoDeploy = false; }
                int from = mu.page;
                menuGo(PG_MAIN);
                mu.row = from == PG_PLAY ? 0 : (from == PG_MULTI ? 2 : 3);
            }
            snd(SND_UI_CLICK, 0.5f);
            break;
        case RID_RESUME:
            state = ST_PLAY;
            captureMouse(true);
            snd(SND_UI_CLICK, 0.5f);
            break;
        case RID_RESTART:
            if (!net.active()) {
                state = ST_PLAY;
                deploy();       // rebuilds the level, runs resetGame() and the mode setup, then captures the mouse
            }
            break;
        case RID_TOMENU:
            net.leave();
            resetGame();
            state = ST_MENU;
            netChoice = 0;
            netAutoDeploy = false;
            mu.page = PG_MAIN; mu.pausePage = 0; mu.row = 0; mu.pageT = 0; mu.selY = -1;
            audio.setAmbientVolume(0.09f);
            snd(SND_UI_CLICK, 0.5f);
            break;
        case RID_RESETKEYS:
            settingsDefaultKeys();
            g_setDirty = true;
            menuNotice = "KEY BINDINGS RESET TO DEFAULTS";
            menuNoticeT = 3.0f;
            snd(SND_UI_CLICK, 0.5f);
            break;
        default:
            menuAdjust(id, 1);   // choices and toggles
            break;
    }
}

// ------------------------------------------------------------------ update
void Game::updateMenu(float dt) {
    static bool envDone = false;
    if (!envDone) {   // debug hooks for screenshots: MW4_MENUANG = background sweep angle, MW4_MENUPAGE = "page,tab,row"
        envDone = true;
        const char* a = getenv("MW4_MENUANG");
        if (a && *a) menuAngle = (float)atof(a);
        const char* p = getenv("MW4_MENUPAGE");
        if (p && *p) { int pg = 0, tb = 0, rw = 0; sscanf(p, "%d,%d,%d", &pg, &tb, &rw); mu.page = clampInt(pg, 0, 7); if (mu.page > 5) mu.page = PG_PROFILE; mu.tab = clampInt(tb, 0, 3); mu.row = rw; prt.uiTab = mu.tab; prt.uiRow = rw; if (const char* cm = getenv("MW4_CAMO")) prt.browse[0] = clampInt(atoi(cm), 0, prog::CAMO_COUNT - 1); }   // page 7 = PROFILE (prog_ui.cpp): tab, row
    }
    menuAngle += dt * 0.055f;

    // keep the LAN socket alive in the menu: hosting stays discoverable and a join finishes without freezing
    if (net.active()) net.update(gameTime);
    lobbyHostSync();   // lobby.cpp: keep the advertised lobby info current
    if (netAutoDeploy && net.status() == NET_READY && !mu.operatorChoosing) {
        netAutoDeploy = false;
        deploy();
        return;
    }
    if (net.active() && net.status() == NET_FAILED) {
        menuNotice = net.statusText();
        menuNoticeT = 6.0f;
        netAutoDeploy = false;
        net.leave();
        if (mu.page != PG_MULTI && mu.page != PG_LOBBY) netChoice = 0;
    }
    if (net.isHost() && net.peerCount() > 1 && !mu.operatorChoosing) {   // finish operator selection before deploying
        deploy();
        return;
    }
    menuFrame(dt, false);
}

void Game::updatePause(float dt) {
    menuFrame(dt, true);
}

void Game::menuFrame(float dt, bool pauseCtx) {
    if (!pauseCtx && mu.page == PG_ARSENAL) { arsenalFrame(dt); return; }
    if (!pauseCtx && mu.page == PG_PROFILE) { progProfileFrame(dt); return; }
    if (!pauseCtx && mu.page == PG_LOBBY) { lobbyFrame(dt); return; }
    const float W = (float)width, H = (float)height;
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };

    POINT pt;
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    bool moved = mu.pmx >= 0 && (std::fabs(mu.mx - mu.pmx) > 0.5f || std::fabs(mu.my - mu.pmy) > 0.5f);   // (first frame: no hover-select)
    mu.pmx = mu.mx; mu.pmy = mu.my;
    mu.pageT += dt;
    mu.flash = std::max(0.0f, mu.flash - dt);
    if (menuNoticeT > 0) menuNoticeT -= dt;

    if (mu.operatorChoosing && gameMode==MODE_EXTRACTION && state!=ST_MENU)mu.operatorChoosing=false;
    if (mu.operatorChoosing) {
        OperatorLayout cards(W,H);
        if (pressed[VK_LEFT] || pressed['A']) mu.operatorChoice = (mu.operatorChoice + SKIN_COUNT - 1) % SKIN_COUNT;
        if (pressed[VK_RIGHT] || pressed['D']) mu.operatorChoice = (mu.operatorChoice + 1) % SKIN_COUNT;
        for(int i=0;i<SKIN_COUNT;i++) if(pressed['1'+i]) mu.operatorChoice=i;
        int hit = cards.hit(mu.mx,mu.my);
        if (pressed[VK_LBUTTON] && hit >= 0) { mu.operatorChoice=hit; snd(SND_UI_CLICK,.5f); }
        bool buttons = pressed[VK_LBUTTON] && mu.my >= H*.84f && mu.my <= H*.91f &&
            ((mu.mx >= W*.20f && mu.mx <= W*.47f) || (mu.mx >= W*.53f && mu.mx <= W*.80f));
        if (pressed[VK_RETURN] || pressed[VK_SPACE] || (buttons && mu.mx >= W*.5f)) {
            g_set.skin = mu.operatorChoice; g_setDirty = true; settingsSave();
            net.setLocalSkin(g_set.skin);
            mu.operatorChoosing = false; snd(SND_UI_CLICK,.6f);
        } else if (pressed[VK_ESCAPE] || (buttons && mu.mx < W*.5f)) {
            mu.operatorChoosing = false; snd(SND_UI_CLICK,.4f);
        }
        return;
    }



    const bool settingsView = pauseCtx ? mu.pausePage == 1 : mu.page == PG_SETTINGS;
    const int style = settingsView ? 2 : ((!pauseCtx && (mu.page == PG_PLAY || mu.page == PG_MULTI)) ? 1 : 0);
    MLayout L = makeLayout(style, W, H);
    const int minRow = settingsView ? -1 : 0;

    std::vector<MenuRow> rows;
    menuBuildRows(rows);
    auto rebuild = [&]() { menuBuildRows(rows); L=makeLayout(style,W,H);fitSetupRows(L,(int)rows.size(),H); };
    int n = (int)rows.size();
    fitSetupRows(L,n,H);
    if (mu.row >= n) mu.row = n - 1;
    if (mu.row < minRow) mu.row = minRow;

    // ---- waiting for a key to bind (modal)
    if (mu.capturing) {
        int act = mu.capRow - RID_KEY0;
        if (pressed[VK_ESCAPE]) { mu.capturing = false; mu.pendingVk = 0; return; }
        for (int vk = 1; vk < 255; vk++) {
            if (!pressed[vk]) continue;
            if (vk == VK_LWIN || vk == VK_RWIN || vk == VK_APPS || vk == VK_SNAPSHOT || vk == VK_F10 || vk == VK_SCROLL || vk == VK_NUMLOCK) continue;
            if (act < 0 || act >= ACT_COUNT) { mu.capturing = false; return; }
            if (keyReserved(vk)) {
                menuNotice = keyName(vk) + " IS RESERVED - CHOOSE ANOTHER KEY";
                menuNoticeT = 3.0f;
                snd(SND_UI, 0.3f);
                return;
            }
            {   // C9: a key that another action already uses is never swapped silently: warn first, a second press of the same key confirms
                int other = settingsKeyConflict(act, vk);
                if (other >= 0 && mu.pendingVk != vk) {
                    mu.pendingVk = vk;
                    menuNotice = keyName(vk) + " IS USED BY " + actionName(other) + " - PRESS IT AGAIN TO SWAP, OR ANOTHER KEY";
                    menuNoticeT = 5.0f;
                    snd(SND_UI, 0.4f);
                    return;
                }
                settingsBindKey(act, vk, true);
                mu.pendingVk = 0;
                if (other >= 0) { menuNotice = std::string(actionName(other)) + " NOW USES " + keyName(g_set.key[other]); menuNoticeT = 4.0f; }
            }
            mu.capturing = false;
            snd(SND_UI_CLICK, 0.6f);
            settingsSave();
            return;
        }
        return;
    }

    // ---- mouse drag on a slider
    if (mu.drag >= 0) {
        if (keys[VK_LBUTTON] && mu.drag < n && rows[mu.drag].kind == KIND_SLIDER) {
            sliderSet(rows[mu.drag].id, (mu.mx - L.trackX0) / (L.trackX1 - L.trackX0));
            if (rows[mu.drag].id >= RID_MASTER && rows[mu.drag].id <= RID_VOICE) applyAudioSettings();
            if (rows[mu.drag].id == RID_RSCALE) { renderScale = g_set.renderScale; govFail = 1.1f; }
        } else { mu.drag = -1; snd(SND_UI_CLICK, 0.4f); }
    }

    MenuRow* cur = (mu.row >= 0 && mu.row < n) ? &rows[mu.row] : nullptr;
    const bool typing = cur && cur->kind == KIND_TEXT && cur->enabled;
    const bool nameEdit = typing && cur->id == RID_LOBBYNAME;
    lobbyNameSel = nameEdit;

    // ---- keyboard navigation
    auto moveSel = [&](int d) {
        int r = mu.row;
        for (int k = 0; k < n + 2; k++) {
            r += d;
            if (r > n - 1) r = minRow;
            if (r < minRow) r = n - 1;
            if (r == -1 || rows[r].enabled) break;
        }
        if (r != mu.row) { mu.row = r; snd(SND_UI_HOVER, 0.5f); }
    };
    auto setTab = [&](int t) {
        mu.tab = (t + 4) % 4;
        mu.capturing = false;
        rebuild(); n = (int)rows.size();
        if (mu.row >= n) mu.row = n - 1;
        mu.pageT = 0.1f;
        snd(SND_UI_HOVER, 0.6f);
    };
    if (pressed[VK_DOWN] || (!nameEdit && pressed['S'])) moveSel(1);
    if (pressed[VK_UP] || (!nameEdit && pressed['W'])) moveSel(-1);
    if (pressed[VK_HOME]) { mu.row = minRow; if (mu.row >= 0 && !rows[mu.row].enabled) moveSel(1); else snd(SND_UI_HOVER, 0.5f); }          // I2: Home / End jump to the first / last enabled row
    if (pressed[VK_END]) { mu.row = n - 1; if (!rows[mu.row].enabled) moveSel(-1); else snd(SND_UI_HOVER, 0.5f); }
    cur = (mu.row >= 0 && mu.row < n) ? &rows[mu.row] : nullptr;

    if (settingsView) {
        int td = (pressed['E'] || pressed[VK_NEXT] || pressed[VK_TAB]) ? 1 : ((pressed['Q'] || pressed[VK_PRIOR]) ? -1 : 0);
        if (td) { setTab(mu.tab + td); cur = (mu.row >= 0 && mu.row < n) ? &rows[mu.row] : nullptr; }
    }

    if (nameEdit) {   // lobby name entry (host): letters, digits, space and a few symbols
        for (int vk = 'A'; vk <= 'Z'; vk++) if (pressed[vk] && lobbyName.size() < 24) lobbyName += (char)vk;
        for (int vk = '0'; vk <= '9'; vk++) if (pressed[vk] && lobbyName.size() < 24) lobbyName += (char)vk;
        if (pressed[VK_SPACE] && lobbyName.size() < 24 && !lobbyName.empty() && lobbyName.back() != ' ') lobbyName += ' ';
        if (pressed[VK_OEM_MINUS] && lobbyName.size() < 24) lobbyName += '-';
        if (pressed[VK_BACK] && !lobbyName.empty()) lobbyName.pop_back();
    } else if (typing) {   // direct-join address entry
        for (int vk = '0'; vk <= '9'; vk++) if (pressed[vk] && joinIp.size() < 15) joinIp += (char)vk;
        for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; vk++) if (pressed[vk] && joinIp.size() < 15) joinIp += (char)('0' + (vk - VK_NUMPAD0));
        if ((pressed[VK_OEM_PERIOD] || pressed[VK_DECIMAL]) && joinIp.size() < 15) joinIp += '.';
        if (pressed[VK_BACK] && !joinIp.empty()) joinIp.pop_back();
    }

    // left / right: change values (sliders repeat while held), switch tabs when the tab bar is selected
    {
        int dp = 0;
        if (pressed[VK_LEFT] || pressed['A']) dp = -1;
        else if (pressed[VK_RIGHT] || pressed['D']) dp = 1;
        bool lh = keys[VK_LEFT] || keys['A'], rh = keys[VK_RIGHT] || keys['D'];
        if (settingsView && mu.row == -1) {
            if (dp) setTab(mu.tab + dp);
        } else if (cur && cur->enabled) {
            if (dp && (cur->kind == KIND_CHOICE || cur->kind == KIND_SLIDER || cur->kind == KIND_TOGGLE)) {
                menuAdjust(cur->id, dp);
                mu.repT = 0.35f;
            } else if (cur->kind == KIND_SLIDER && (lh != rh)) {
                mu.repT -= dt;
                if (mu.repT <= 0) { menuAdjust(cur->id, lh ? -1 : 1); mu.repT = 0.045f; }
            } else mu.repT = 0.35f;
        }
    }

    // enter / space
    {
        bool enter = pressed[VK_RETURN], space = pressed[VK_SPACE];
        cur = (mu.row >= 0 && mu.row < n) ? &rows[mu.row] : nullptr;
        if (cur && cur->enabled && (enter || space)) {
            int id = cur->id;
            mu.flash = 0.22f; mu.flashY = L.py + mu.row * L.rh;
            if (style == 1 && enter && id != RID_SKIN) menuActivate(id == RID_BACK ? RID_BACK : RID_DEPLOY);   // fast deploy like before
            else if (cur->kind == KIND_SLIDER || cur->kind == KIND_TEXT) {}
            else menuActivate(id);
            return;
        }
    }

    // escape: back one level (the pause menu's top level is handled by the window procedure)
    if (pauseCtx && mu.confirm && pressed[VK_ESCAPE]) { menuActivate(RID_CONFIRM_NO); return; }   // I10
    if (pressed[VK_ESCAPE]) {
        if (pauseCtx ? mu.pausePage == 1 : mu.page != PG_MAIN) { menuActivate(RID_BACK); return; }
    }

    // ---- mouse: hover selects, click activates
    {
        int hover = -2;
        if (settingsView && mu.my >= L.tabY && mu.my < L.tabY + L.tabH && mu.mx >= L.px && mu.mx < L.px + L.pw) hover = -1;
        for (int i = 0; i < n && hover == -2; i++) {
            float ry = L.py + i * L.rh;
            if (mu.mx >= L.px - 12 && mu.mx < L.px + L.pw + 12 && mu.my >= ry - 3 && mu.my < ry + L.rh - 3) hover = i;
        }
        if (moved && hover != -2 && hover != mu.row && (hover == -1 || rows[hover].enabled)) { mu.row = hover; snd(SND_UI_HOVER, 0.5f); }
        if (clicked && hover != -2) {
            if (hover == -1) {
                int t = (int)((mu.mx - L.px) / (L.pw / 4.0f));
                if (t != mu.tab) setTab(t);
                snd(SND_UI_CLICK, 0.5f);
            } else if (rows[hover].enabled) {
                mu.row = hover;
                MenuRow& r = rows[hover];
                mu.flash = 0.22f; mu.flashY = L.py + hover * L.rh;
                if (r.kind == KIND_SLIDER) {
                    if (mu.mx >= L.trackX0 - 14 && mu.mx <= L.trackX1 + 14) {
                        mu.drag = hover;
                        sliderSet(r.id, (mu.mx - L.trackX0) / (L.trackX1 - L.trackX0));
                        if (r.id >= RID_MASTER && r.id <= RID_VOICE) applyAudioSettings();
                    }
                } else if (r.kind == KIND_CHOICE) menuAdjust(r.id, mu.mx < L.valX ? -1 : 1);
                else if (r.kind == KIND_TEXT) {}
                else menuActivate(r.id);
            }
            return;
        }
        if (pressed[VK_RBUTTON] && hover >= 0 && rows[hover].enabled && rows[hover].kind == KIND_CHOICE) menuAdjust(rows[hover].id, -1);
    }

    // persist once the user stopped dragging / holding (so a held slider writes the file once)
    if (g_setDirty && mu.drag < 0 && !keys[VK_LBUTTON] && !keys[VK_LEFT] && !keys[VK_RIGHT] && !keys['A'] && !keys['D']) settingsSave();
}

// ------------------------------------------------------------------ draw
void Game::drawMenu() { menuDraw(false); }
void Game::drawPause() { menuDraw(true); }

void Game::menuDraw(bool pauseCtx) {
    if (!pauseCtx && mu.page == PG_ARSENAL) { arsenalDraw(); return; }
    if (!pauseCtx && mu.page == PG_PROFILE) { progProfileDraw(); return; }
    if (!pauseCtx && mu.page == PG_LOBBY) { lobbyDraw(); return; }
    const float W = (float)width, H = (float)height;
    if (mu.operatorChoosing) {
        OperatorLayout cards(W,H);
        hud.rect(0,0,W,H,Vec4(.012f,.018f,.025f,.97f));
        hud.centered(fontBig,W*.5f,H*.065f,.85f,Vec4(.93f,.96f,1,1),"CHOOSE YOUR OPERATOR");
        hud.centered(fontSmall,W*.5f,H*.145f,.48f,Vec4(.57f,.70f,.77f,1),"MULTIPLAYER  /  APPEARANCE ONLY");
        Texture& portraits = operatorTexture();
        const float left[] = {20,401,779,1156}, right[] = {382,760,1137,1515};
        const char* details[] = {"SIGNATURE: SPECTRE .300", "SIGNATURE: BASTION 7.62", "SIGNATURE: THUNDER-12", "SIGNATURE: SANDSTORM .50"};
        for(int i=0;i<SKIN_COUNT;i++) {
            float x=cards.x+i*(cards.w+cards.gap), y=cards.y;
            bool on=i==mu.operatorChoice;
            Vec4 line=on?Vec4(.25f,.78f,1,1):Vec4(.20f,.26f,.30f,1);
            hud.rect(x-3,y-3,cards.w+6,cards.h+6,line);
            hud.rect(x,y,cards.w,cards.h,Vec4(.025f,.035f,.045f,1));
            if(portraits.id) {
                hud.setTextureRGBA(portraits.id);
                hud.rectTex(x,y,cards.w,cards.h*.77f,left[i]/1536.f,135.f/1024.f,right[i]/1536.f,650.f/1024.f,Vec4(1,1,1,on?1.f:.76f));
                hud.setTexture(hud.whiteTex);
            }
            float scale=std::min(.62f, cards.w/(fontSmall.measure(skinName(i),1)+20));
            hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*.81f,scale,Vec4(.94f,.96f,1,1),skinName(i));
            float ds=std::min(.34f,cards.w/(fontSmall.measure(details[i],1)+16));
            hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*.91f,ds,Vec4(.58f,.71f,.78f,1),details[i]);
            if(on) hud.rect(x,y+cards.h-3,cards.w,3,line);
        }
        hud.centered(fontSmall,W*.5f,H*.78f,.42f,Vec4(.64f,.74f,.80f,1),"ARROWS OR 1-4 TO CHOOSE / ENTER TO CONFIRM / " + keyName(g_set.key[ACT_SIGNATURE]) + " EQUIPS YOUR SIGNATURE IN GAME");
        hud.rect(W*.20f,H*.84f,W*.27f,H*.07f,Vec4(.10f,.14f,.18f,1));
        hud.rect(W*.53f,H*.84f,W*.27f,H*.07f,Vec4(.08f,.33f,.45f,1));
        hud.centered(fontSmall,W*.335f,H*.857f,.52f,Vec4(.8f,.86f,.90f,1),"ESC  /  BACK");
        hud.centered(fontSmall,W*.665f,H*.857f,.52f,Vec4(.92f,.97f,1,1),"CONFIRM OPERATOR");
        return;
    }
    const float cx = W * 0.5f, t = gameTime;
    const bool settingsView = pauseCtx ? mu.pausePage == 1 : mu.page == PG_SETTINGS;
    const int style = settingsView ? 2 : ((!pauseCtx && (mu.page == PG_PLAY || mu.page == PG_MULTI)) ? 1 : 0);
    MLayout L = makeLayout(style, W, H);
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    std::vector<MenuRow> rows;
    menuBuildRows(rows);
    const int n = (int)rows.size();
    fitSetupRows(L,n,H);
    float fade = clampf(mu.pageT / 0.22f, 0.0f, 1.0f);
    fade = fade * fade * (3.0f - 2.0f * fade);
    auto F = [&](Vec4 c) { c.w *= fade; return c; };
    const Vec4 selTxt(0.98f, 0.94f, 0.86f, 1), idleTxt(0.72f, 0.75f, 0.72f, 1), selVal(1.0f, 0.82f, 0.42f, 1), idleVal(0.80f, 0.84f, 0.82f, 1);

    // ---- backdrop
    if (pauseCtx) hud.rect(0, 0, W, H, Vec4(0.01f, 0.015f, 0.015f, 0.62f));
    else {
        hud.rect(0, 0, W, H, Vec4(0.015f, 0.02f, 0.02f, 0.50f));
        hud.rect(0, 0, W, 96, Vec4(0.01f, 0.01f, 0.01f, 0.40f));
    }

    // ---- header
    if (!pauseCtx && !settingsView) {
        Texture& logo = logoTexture();
        float pulse = 0.5f + 0.5f * std::sin(t * 1.7f);
        float tw = fontBig.measure("BREACH", 1.75f);
        float ls = H * 0.125f * (1.0f + 0.025f * pulse);
        float lx = cx - tw * 0.5f - (H * 0.125f + 18.0f) * 0.5f - (ls - H * 0.125f) * 0.5f;
        float ly = H * 0.028f - (ls - H * 0.125f) * 0.5f;
        // soft amber glow behind the emblem and the word mark
        hud.setTextureRGBA(texSoft.id);
        float gs = ls * (2.1f + 0.25f * pulse);
        hud.rectTex(lx + ls * 0.5f - gs * 0.5f, ly + ls * 0.5f - gs * 0.5f, gs, gs, 0, 0, 1, 1, Vec4(0.95f, 0.55f, 0.18f, 0.20f + 0.14f * pulse));
        hud.rectTex(cx - tw * 0.62f, H * 0.075f - ls * 0.5f, tw * 1.24f, ls * 1.0f, 0, 0, 1, 1, Vec4(0.95f, 0.50f, 0.16f, 0.07f + 0.05f * pulse));
        hud.setTexture(hud.whiteTex);
        if (logo.id) {
            hud.setTextureRGBA(logo.id);
            hud.rectTex(lx, ly, ls, ls, 0, 0, 1, 1, Vec4(1, 1, 1, 1));
            hud.setTexture(hud.whiteTex);
        }
        float bright = 0.90f + 0.10f * pulse;
        hud.centered(fontBig, cx + (logo.id ? (H * 0.125f + 18.0f) * 0.5f : 0.0f), H * 0.040f, 1.75f, Vec4(0.96f * bright, 0.94f * bright, 0.88f * bright, 1), "BREACH");
        hud.centered(fontSmall, cx, H * 0.186f, 0.80f, Vec4(0.86f, 0.12f, 0.20f, 1), "TACTICAL SHOOTER");
        hud.centered(fontSmall, cx, H * 0.226f, 0.42f, C_DIM2, "NATIVE ENGINE  //  LAN CO-OP & SOLO");
    } else if (settingsView) {
        hud.centered(fontBig, cx, H * 0.045f, 0.95f, Vec4(0.96f, 0.94f, 0.88f, 1), "SETTINGS");
        hud.rect(cx - 60, H * 0.125f, 120, 2, Vec4(0.95f, 0.62f, 0.24f, 0.8f));
    } else {
        hud.centered(fontBig, cx, H * 0.17f, 1.15f, Vec4(0.96f, 0.94f, 0.88f, 1), "PAUSED");
        if (net.active()) {
            std::string s = net.isHost() ? "LAN HOST  " : "LAN CLIENT  ";
            s += (net.coop() ? "CO-OP" : "TEAM DEATHMATCH");
            char b[64];
            sprintf(b, "  %d PLAYERS", net.peerCount());
            s += b;
            hud.centered(fontSmall, cx, H * 0.17f + 74, 0.52f, Vec4(0.55f, 0.85f, 1.0f, 1), s);
        }
    }

    // ---- tabs (settings)
    if (settingsView) {
        float tabW = L.pw / 4.0f;
        hud.rect(L.px - 12, L.tabY - 6, L.pw + 24, L.tabH + 12, F(Vec4(0.02f, 0.025f, 0.025f, 0.62f)));
        if (mu.row == -1) hud.rect(L.px - 12, L.tabY - 6, L.pw + 24, L.tabH + 12, F(Vec4(0.95f, 0.62f, 0.24f, 0.10f)));
        for (int i = 0; i < 4; i++) {
            bool on = (i == mu.tab);
            float x = L.px + i * tabW;
            if (on) {
                hud.rect(x + 4, L.tabY, tabW - 8, L.tabH, F(Vec4(0.95f, 0.62f, 0.24f, 0.20f)));
                hud.rect(x + 4, L.tabY + L.tabH - 3, tabW - 8, 3, F(AMBER));
            }
            hud.centered(fontSmall, x + tabW * 0.5f, L.tabY + L.tabH * 0.5f - 11.0f * 0.6f * us, 0.60f * us, F(on ? Vec4(1.0f, 0.88f, 0.55f, 1) : Vec4(0.66f, 0.70f, 0.68f, 1)), TAB_NAMES[i]);
        }
        hud.text(fontSmall, L.px - 12 - 34, L.tabY + 4, 0.5f, F(C_DIM2), "Q");
        hud.text(fontSmall, L.px + L.pw + 12 + 14, L.tabY + 4, 0.5f, F(C_DIM2), "E");
    }

    // ---- panel
    float panelH = n * L.rh;
    hud.rect(L.px - 18, L.py - 14, L.pw + 36, panelH + 24, F(Vec4(0.02f, 0.025f, 0.025f, 0.64f)));
    hud.rect(L.px - 18, L.py - 14, 3, panelH + 24, F(Vec4(0.95f, 0.62f, 0.24f, 0.85f)));
    hud.rect(L.px - 18, L.py - 14, L.pw + 36, 1, F(Vec4(0.95f, 0.62f, 0.24f, 0.35f)));

    // animated selection bar
    if (mu.row >= 0) {
        float target = L.py + mu.row * L.rh;
        if (mu.selY < 0) mu.selY = target;
        mu.selY += (target - mu.selY) * std::min(1.0f, frameTime * 20.0f);
        hud.rect(L.px - 12, mu.selY - 3, L.pw + 24, L.rh - 4, F(Vec4(0.95f, 0.62f, 0.24f, 0.16f)));
        hud.rect(L.px - 12, mu.selY - 3, 3, L.rh - 4, F(Vec4(0.98f, 0.72f, 0.28f, 0.95f)));
    }
    if (mu.flash > 0) hud.rect(L.px - 12, mu.flashY - 3, L.pw + 24, L.rh - 4, Vec4(1.0f, 0.95f, 0.8f, mu.flash / 0.22f * 0.28f));

    const float ts = style == 0 ? 0.84f : (style == 1 ? 0.55f : 0.50f * us);
    const float vs = style == 1 ? 0.62f : 0.55f * us;
    for (int i = 0; i < n; i++) {
        const MenuRow& r = rows[i];
        float ry = L.py + i * L.rh;
        bool sel = (mu.row == i);
        float ty = ry + (L.rh - 4.0f - 30.0f * ts) * 0.5f - 1.0f;
        Vec4 lc = !r.enabled ? Vec4(0.38f, 0.40f, 0.40f, 0.8f) : (sel ? selTxt : idleTxt);
        if (style == 0) {
            float sc = ts * (sel ? 1.06f : 1.0f);
            float ty0 = ry + (L.rh - 4.0f - 30.0f * sc) * 0.5f - 1.0f;
            hud.centered(fontSmall, cx, ty0, sc, F(lc), r.label);
            if (sel) {
                float fr = 0.5f + 0.5f * std::sin(t * 5.0f);
                float hw = fontSmall.measure(r.label, sc) * 0.5f + 26.0f;
                hud.centered(fontSmall, cx - hw, ty0, sc, F(Vec4(0.95f, 0.62f, 0.24f, fr)), ">");
                hud.centered(fontSmall, cx + hw, ty0, sc, F(Vec4(0.95f, 0.62f, 0.24f, fr)), "<");
            }
            continue;
        }
        if (r.id == RID_DEPLOY) {
            float a = 0.55f + 0.45f * std::sin(t * 3.0f);
            const char* dl = (mu.page == PG_MULTI && netChoice == 2) ? (net.status() == NET_READY ? ">>>  DEPLOY  <<<" : ">>>  CONNECT  <<<") : ">>>  DEPLOY  <<<";
            hud.centered(fontSmall, cx, ty - 2, 0.78f, F(Vec4(1.0f, 0.86f, 0.52f, sel ? 1.0f : a)), dl);
            continue;
        }
        if (r.id == RID_BACK || (r.kind == KIND_BUTTON && r.value.empty() && r.id != RID_NONE)) {
            hud.centered(fontSmall, cx, ty, ts * 1.05f, F(r.id == RID_BACK ? (sel ? selTxt : Vec4(0.62f, 0.66f, 0.64f, 1)) : lc), r.label);
            continue;
        }
        hud.text(fontSmall, L.px + 10, ty, ts, F(lc), r.label);
        Vec4 vc = !r.enabled ? Vec4(0.38f, 0.40f, 0.40f, 0.8f) : (sel ? selVal : idleVal);
        if(r.id==RID_TEAM&&r.enabled)vc=net.preferredTeam()==1?Vec4(1,.30f,.26f,1):Vec4(.30f,.68f,1,1);
        switch (r.kind) {
            case KIND_SLIDER: {
                float ty2 = ry + L.rh * 0.5f - 5.0f;
                float tw = L.trackX1 - L.trackX0;
                hud.rect(L.trackX0, ty2, tw, 6, F(Vec4(0.10f, 0.12f, 0.12f, 0.95f)));
                hud.rect(L.trackX0, ty2, tw * clampf(r.frac, 0, 1), 6, F(sel ? Vec4(0.98f, 0.70f, 0.26f, 1) : Vec4(0.72f, 0.50f, 0.22f, 1)));
                float kx = L.trackX0 + tw * clampf(r.frac, 0, 1);
                hud.rect(kx - 4, ty2 - 5, 8, 16, F(sel ? Vec4(1.0f, 0.90f, 0.62f, 1) : Vec4(0.86f, 0.84f, 0.78f, 1)));
                hud.text(fontSmall, L.trackX1 + 18, ty, vs, F(vc), r.value);
                break;
            }
            case KIND_TOGGLE: {
                bool on = r.value == "ON";
                Vec4 tc = on ? Vec4(0.55f, 0.95f, 0.55f, 1) : Vec4(0.70f, 0.40f, 0.36f, 1);
                if (!sel) tc.w = 0.85f;
                float bw = 74.0f * us;
                hud.rect(L.valX - bw * 0.5f, ry + 2, bw, L.rh - 10, F(Vec4(0.07f, 0.08f, 0.08f, 0.9f)));
                hud.rect(L.valX - bw * 0.5f, ry + 2, 3, L.rh - 10, F(tc));
                hud.centered(fontSmall, L.valX, ty, vs, F(tc), r.value);
                break;
            }
            case KIND_KEY: {
                bool cap = mu.capturing && mu.capRow == r.id;
                float kw = std::max(110.0f * us, fontSmall.measure(r.value, vs) + 28.0f);
                float a = cap ? (0.5f + 0.5f * std::sin(t * 9.0f)) : 1.0f;
                hud.rect(L.valX - kw * 0.5f, ry + 1, kw, L.rh - 8, F(Vec4(0.07f, 0.08f, 0.08f, 0.95f)));
                Vec4 bc = (sel || cap) ? Vec4(0.95f, 0.62f, 0.24f, 0.9f) : Vec4(0.35f, 0.38f, 0.37f, 0.8f);
                hud.rect(L.valX - kw * 0.5f, ry + 1, kw, 1.5f, F(bc));
                hud.rect(L.valX - kw * 0.5f, ry + L.rh - 9.5f, kw, 1.5f, F(bc));
                hud.rect(L.valX - kw * 0.5f, ry + 1, 1.5f, L.rh - 8, F(bc));
                hud.rect(L.valX + kw * 0.5f - 1.5f, ry + 1, 1.5f, L.rh - 8, F(bc));
                hud.centered(fontSmall, L.valX, ty, vs, F(cap ? Vec4(1.0f, 0.78f, 0.30f, a) : vc), r.value);
                break;
            }
            default: {   // choice / text
                hud.centered(fontSmall, L.valX, ty, vs, F(vc), r.value);
                if (sel && r.enabled && r.kind == KIND_CHOICE) {
                    float fr = 0.5f + 0.5f * std::sin(t * 5.0f);
                    float hw = fontSmall.measure(r.value, vs) * 0.5f;
                    hud.centered(fontSmall, L.valX - hw - 26, ty, vs, F(Vec4(0.95f, 0.62f, 0.24f, fr)), "<");
                    hud.centered(fontSmall, L.valX + hw + 26, ty, vs, F(Vec4(0.95f, 0.62f, 0.24f, fr)), ">");
                }
                break;
            }
        }
    }

    // ---- crosshair preview (settings, gameplay tab)
    if (settingsView && mu.tab == 3) {
        float bw = std::min(240.0f * us, std::max(120.0f, W - (L.px + L.pw + 56.0f) - 20.0f));
        float bh = bw * 0.75f;
        float bx = L.px + L.pw + 44.0f;
        float by = L.py;
        if (bx + bw > W - 10.0f) { bx = cx - bw * 0.5f; by = L.py + panelH + 70.0f; }   // narrow window: below the panel
        hud.rect(bx, by, bw, bh, F(Vec4(0.10f, 0.13f, 0.12f, 0.9f)));
        hud.rect(bx, by, bw, 1.5f, F(Vec4(0.95f, 0.62f, 0.24f, 0.6f)));
        hud.text(fontSmall, bx + 8, by + 6, 0.4f * us, F(C_DIM2), "PREVIEW");
        drawCrosshair(bx + bw * 0.5f, by + bh * 0.58f, 6.0f, 9.0f, fade, fade * 0.9f);
    }

    // ---- description + notices
    float by0 = L.py + panelH + 24.0f;
    const MenuRow* sr = (mu.row >= 0 && mu.row < n) ? &rows[mu.row] : nullptr;
    int sid = sr ? sr->id : RID_NONE;
    const char* desc = "";
    if (settingsView && mu.row == -1) desc = "LEFT / RIGHT OR Q / E SWITCHES THE SECTION";
    switch (sid) {
        case RID_PLAY: desc = "SOLO MATCH AGAINST BOTS - CHOOSE MODE, MAP AND LOADOUT"; break;
        case RID_MULTI: desc = "HOST OR JOIN A LAN MATCH"; break;
        case RID_SETTINGS: desc = "CONTROLS, AUDIO, VIDEO AND GAMEPLAY OPTIONS"; break;
        case RID_PROFILE: desc = "LEVEL, STATS, CHALLENGES, CUSTOM CLASSES AND COSMETICS"; break;
        case RID_ARSENAL: desc = "BROWSE THE TEN WEAPONS AND CHOOSE WHAT YOU DEPLOY WITH"; break;
        case RID_WW2: desc = "ALLIES VS AXIS - SIX PERIOD WEAPONS - SAINT-MARTIN 1944"; break;
        case RID_EXTRACTION: desc = "BLACKWATER QUARANTINE - SOLO OR LAN CO-OP HORROR CAMPAIGN"; break;
        case RID_QUIT: desc = "EXIT TO DESKTOP"; break;
        case RID_MODE: desc = MODE_DESC[(int)gameMode]; break;
        case RID_MAP: desc = "SELECT THE BATTLEFIELD - CLIMATE AND COVER CHANGE"; break;
        case RID_WEAPON: desc = "YOUR PRIMARY WEAPON ON DEPLOY (KEYS 1-9 AND 0 IN MATCH, Q / WHEEL CYCLES)"; break;
        case RID_DIFF: desc = "HIGHER DIFFICULTY MEANS TOUGHER, FASTER, DEADLIER HOSTILES"; break;
        case RID_HOSTILES: desc = hostilesEnabled ? "HOSTILE FORCES ACTIVE" : "EMPTY COMPOUND - SHOOT RANGE ONLY"; break;
        case RID_ROLE: desc = "HOST A LAN MATCH OR JOIN ONE FOUND ON YOUR NETWORK"; break;
        case RID_ADDR: desc = "TYPE THE HOST'S IP ADDRESS TO JOIN DIRECTLY - OR LEAVE EMPTY AND PICK A HOST FROM THE LOBBY LIST"; break;
        case RID_LOBBYNAME: desc = "THE NAME PLAYERS SEE IN THE LOBBY BROWSER - TYPE TO CHANGE IT"; break;
        case RID_PVPMODE: desc = PVP_MODE_DESC[clampInt(pvpSel, 0, PVP_COUNT - 1)]; break;
        case RID_PERK: desc = "ONE PERK FOR PVP MATCHES: QUICK RELOAD, FAST SPRINT, EXTRA HEALTH REGEN, SILENT STEPS OR SCAVENGER (AMMO ON KILLS)"; break;
        case RID_BOTS:desc="OFFLINE PVP BOTS: FIGHT, RESPAWN AND PLAY THE SELECTED OBJECTIVE. ZERO FOR AN EMPTY ARENA.";break;
        case RID_LANMODE: desc = netMode == 0 ? "EVERYONE FIGHTS THE BOT WAVES TOGETHER" : (pvpSel==PVP_WW2?"CHOOSE ALLIES OR AXIS - FRIENDLY FIRE OFF":"CHOOSE BLUE OR RED IN TEAM MODES - FRIENDLY FIRE OFF"); break;
        case RID_TEAM: desc = "CHOOSE YOUR SIDE BEFORE DEPLOYING. FRIENDS CAN PICK THE SAME TEAM; NO FORCED BALANCING."; break;
        case RID_DEPLOY: desc = (mu.page == PG_MULTI && netChoice == 2) ? "CONNECT TO THE HOST AND DEPLOY" : (netChoice == 1 ? "START THE LAN MATCH" : "ENTER TO DEPLOY"); break;
        case RID_SENS: desc = "MOUSE LOOK SPEED - AIMING DOWN SIGHTS SCALES IT AUTOMATICALLY"; break;
        case RID_INVERT: desc = "PUSH THE MOUSE FORWARD TO LOOK DOWN"; break;
        case RID_RESETKEYS: desc = "RESTORE THE DEFAULT KEYS (WASD, SPACE, CTRL, SHIFT, R, G, V, MOUSE)"; break;
        case RID_MASTER: desc = "OVERALL VOLUME"; break;
        case RID_SFX: desc = "GUNSHOTS, FOOTSTEPS, IMPACTS AND INTERFACE SOUNDS"; break;
        case RID_MUSIC: desc = "AMBIENT BED AND MUSIC"; break;
        case RID_VOICE: desc = "ENEMY AND ZOMBIE VOICES"; break;
        case RID_QUALITY: desc = "SHADOW RESOLUTION, BLOOM AND ANTI-ALIASING COST FRAMERATE"; break;
        case RID_AUTOSCALE: desc = "LOWERS THE INTERNAL RESOLUTION AUTOMATICALLY WHEN THE FRAMERATE DROPS"; break;
        case RID_FOV: desc = "HIP-FIRE FIELD OF VIEW (60 - 110). ZOOM LEVELS WHILE AIMING STAY THE SAME"; break;
        case RID_VMFOV: desc = "FIELD OF VIEW OF THE GUN AND HANDS ONLY (50 - 90). LOWER = BIGGER, CLOSER GUN"; break;
        case RID_VMPRESET: desc = "GUN FRAMING: CLASSIC (MID-SIZE), WIDE (SMALL, WIDE FOV) OR CLOSE (BIG, CALL-OF-DUTY STYLE). RESETS THE OFFSETS AND THE VIEWMODEL FOV"; break;
        case RID_VMOFFX: desc = "MOVE THE GUN LEFT / RIGHT ON TOP OF THE PRESET"; break;
        case RID_VMOFFY: desc = "MOVE THE GUN DOWN / UP ON TOP OF THE PRESET"; break;
        case RID_VMOFFZ: desc = "MOVE THE GUN AWAY FROM / TOWARD THE CAMERA ON TOP OF THE PRESET"; break;
        case RID_FPS: desc = "SHOW A FRAMES-PER-SECOND COUNTER IN THE CORNER"; break;
        case RID_CHSTYLE: desc = "SHAPE OF THE HIP-FIRE CROSSHAIR"; break;
        case RID_CHCOLOR: desc = "CROSSHAIR COLOR"; break;
        case RID_CHSIZE: desc = "CROSSHAIR SIZE"; break;
        case RID_DMGNUM: desc = "FLOATING DAMAGE NUMBERS WHEN YOU HIT AN ENEMY"; break;
        case RID_AUTORELOAD: desc = "RELOAD AUTOMATICALLY WHEN THE MAGAZINE RUNS DRY"; break;
        case RID_AUTOUPGRADE: desc = "WAVE MODES: LEVEL UP THE WEAPON YOU HOLD AS SOON AS YOU HAVE THE POINTS (MENU: U)"; break;
        case RID_RESTART: desc = net.active() ? "NOT AVAILABLE IN A LAN MATCH" : "START THE MATCH OVER ON THE SAME MAP"; break;
        case RID_TOMENU: desc = "LEAVE THE MATCH"; break;
        case RID_BACK: desc = settingsView ? "SAVED AUTOMATICALLY" : ""; break;
        default: break;
    }
    if (sid >= RID_KEY0 && sid < RID_KEY0 + ACT_COUNT) desc = mu.capturing ? "PRESS THE NEW KEY OR MOUSE BUTTON - ESC CANCELS" : "ENTER OR CLICK, THEN PRESS A KEY. A KEY ALREADY IN USE ASKS BEFORE SWAPPING";
    hud.centered(fontSmall, cx, by0 + 4, 0.44f * us, F(Vec4(0.86f, 0.88f, 0.86f, 0.9f)), desc);
    if (menuNoticeT > 0 && !menuNotice.empty())
        hud.centered(fontSmall, cx, by0 + 4 + 26 * us, 0.46f * us, Vec4(1.0f, 0.42f, 0.30f, 1), menuNotice);
    if (!pauseCtx && mu.page == PG_MULTI && netChoice != 0) {
        std::string st;
        if (netChoice == 1) {
            st = net.isHost() ? "HOSTING ON UDP 25900" : "HOST FAILED - PORT 25900 BUSY";
            if (net.isHost()) {
                int peers = net.peerCount() - 1;
                st += peers > 0 ? (" - " + std::to_string(peers) + " CONNECTED") : " - WAITING FOR PLAYERS";
            }
        } else if (net.status() == NET_SEARCHING) {
            st = "SEARCHING LAN FOR A HOST...  (TYPE THE HOST IP TO JOIN DIRECTLY)";
        } else if (net.status() == NET_READY) {
            st = "CONNECTED - DEPLOYING";
        } else {
            st = "SELECT JOIN, TYPE THE HOST IP, THEN PRESS ENTER";
        }
        hud.centered(fontSmall, cx, by0 + 4 + 52 * us, 0.40f * us, Vec4(0.52f, 0.84f, 1.0f, 0.92f), st);
        hud.centered(fontSmall, cx, by0 + 4 + 74 * us, 0.35f * us, Vec4(0.55f, 0.60f, 0.62f, 0.9f),
                     "NO CONNECTION? ALLOW BREACH.EXE THROUGH WINDOWS FIREWALL ON BOTH PCS");
    }

    // ---- footer
    const char* foot = "UP/DOWN SELECT     ENTER OR CLICK CONFIRM";
    if (style == 1) foot = "UP/DOWN SELECT     LEFT/RIGHT CHANGE     ENTER DEPLOY     ESC BACK";
    else if (style == 2) foot = "UP/DOWN SELECT     LEFT/RIGHT CHANGE     Q / E SECTION     ENTER REBIND     ESC BACK";
    else if (pauseCtx) foot = "UP/DOWN SELECT     ENTER CONFIRM     ESC RESUME";
    hud.centered(fontSmall, cx, style == 2 ? std::max(H * 0.945f, by0 + 4 + 26.0f * us) : H * 0.915f, 0.40f * us, C_DIM2, foot);   // settings: never under the row description
    if (!pauseCtx && !settingsView) {
        char kb[200];
        sprintf(kb, "%s MOVE   %s SPRINT   %s CROUCH   AIM %s   FIRE %s   %s RELOAD   %s FRAG   F11 FULLSCREEN",
                (keyName(g_set.key[ACT_FORWARD]) + keyName(g_set.key[ACT_LEFT]) + keyName(g_set.key[ACT_BACK]) + keyName(g_set.key[ACT_RIGHT])).c_str(),
                keyName(g_set.key[ACT_SPRINT]).c_str(), keyName(g_set.key[ACT_CROUCH]).c_str(),
                keyName(g_set.key[ACT_AIM]).c_str(), keyName(g_set.key[ACT_FIRE]).c_str(),
                keyName(g_set.key[ACT_RELOAD]).c_str(), keyName(g_set.key[ACT_GRENADE]).c_str());
        hud.centered(fontSmall, cx, H * 0.945f, 0.34f * us, Vec4(0.5f, 0.53f, 0.5f, 0.75f), kb);
        hud.centered(fontSmall, cx, H * 0.972f, 0.30f * us, Vec4(0.45f, 0.48f, 0.46f, 0.7f),
                     "ENEMY EMOTIONS TAKEN FROM THE RAYAN NPC REFERENCE SHEET - 20 FACES");
    }
}

// ------------------------------------------------------------------ loading screen
void Game::showLoading(const char* what) {
    if (!hdc || !glrc || !hud.initialized || !fontBig.tex) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.018f, 0.022f, 0.026f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const float W = (float)width, H = (float)height, cx = W * 0.5f;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    hud.begin(width, height);
    hud.rect(0, H * 0.34f, W, H * 0.30f, Vec4(0.03f, 0.04f, 0.04f, 1.0f));
    hud.rect(0, H * 0.34f, W, 2, Vec4(0.95f, 0.62f, 0.24f, 0.8f));
    hud.rect(0, H * 0.64f - 2, W, 2, Vec4(0.95f, 0.62f, 0.24f, 0.35f));
    Texture& logo = logoTexture();
    if (logo.id) {
        float ls = H * 0.12f;
        hud.setTextureRGBA(logo.id);
        hud.rectTex(cx - ls * 0.5f, H * 0.14f, ls, ls, 0, 0, 1, 1, Vec4(1, 1, 1, 1));
        hud.setTexture(hud.whiteTex);
    }
    hud.centered(fontBig, cx, H * 0.375f, 1.1f * us, Vec4(0.96f, 0.94f, 0.88f, 1), "LOADING");
    if (what && *what) hud.centered(fontSmall, cx, H * 0.375f + 86 * us, 0.62f * us, Vec4(0.95f, 0.62f, 0.24f, 1), what);
    int tip = (int)((GetTickCount() / 3 + (unsigned)frameNo * 7u) % (unsigned)TIP_COUNT);
    hud.centered(fontSmall, cx, H * 0.375f + 142 * us, 0.38f * us, C_DIM2, "TIP");
    static const char* extractionTips[]={
        "KEEP A MEDICAL PACK FOR THE FINAL APPROACH. HOLD H TO TREAT WOUNDS.",
        "A VALID RESCUE PAUSES BLEED-OUT. HOLD F CLOSE TO A DOWNED TEAMMATE.",
        "STEP OUTSIDE THE MARKED CHARGE PATH. ATTACK WHEN THE CORE OPENS.",
        "THE TEAL DIAMOND MARKS YOUR OBJECTIVE. SEARCH SIDE ROOMS FOR SUPPLIES.",
        "AFTER TOUCHDOWN, ALL SURVIVORS MUST HOLD INSIDE THE GREEN RING."
    };
    const char* text=gameMode==MODE_EXTRACTION?extractionTips[tip%5]:TIPS[tip];
    float ts=hudFit(.50f*us,fontSmall.measure(text,.50f*us),W-64*us);
    hud.centered(fontSmall, cx, H * 0.375f + 170 * us, ts, Vec4(0.86f, 0.88f, 0.86f, 1), text);
    float bw = std::min(520.0f * us, W * 0.5f);
    hud.rect(cx - bw * 0.5f, H * 0.64f + 30, bw, 4, Vec4(0.10f, 0.12f, 0.12f, 1));
    hud.centered(fontSmall,cx,H*.64f+45*us,.38f*us,C_DIM2,"PREPARING THE AREA");
    hud.end();
    static int shotN = 0;
    if (getenv("MW4_SHOTLOAD") && !shotPath.empty()) saveScreenshot((shotPath + ".load" + std::to_string(shotN++) + ".png").c_str());   // screenshot hook for the loading card
    SwapBuffers(hdc);
}

// ------------------------------------------------------------------ HUD pieces driven by settings
void Game::drawCrosshair(float cx, float cy, float gap, float len, float lineA, float dotA) {
    Vec3 rgb = CH_RGB[clampInt(g_set.chColor, 0, 5)];
    float sz = g_set.chSize;
    float l = len * sz;
    float th = 1.6f * (0.7f + 0.3f * sz);
    Vec4 c(rgb.x, rgb.y, rgb.z, lineA);
    Vec4 d(rgb.x, rgb.y, rgb.z, dotA);
    switch (g_set.chStyle) {
        case 1:    // DOT
            if (std::max(lineA, dotA) > 0.03f) { float r = 2.0f * sz; hud.rect(cx - r, cy - r, r * 2, r * 2, Vec4(rgb.x, rgb.y, rgb.z, std::max(lineA, dotA))); }
            return;
        case 2: {  // CIRCLE
            if (lineA > 0.03f) {
                float r = std::max(7.0f, gap * 0.55f) + 3.0f * sz;   // the ring breathes with the spread, but stays tighter than the 4-bar cross
                const int SEG = 28;
                for (int i = 0; i < SEG; i++) {
                    float a0 = i * 6.2831853f / SEG, a1 = (i + 1) * 6.2831853f / SEG;
                    hud.line(cx + std::cos(a0) * r, cy + std::sin(a0) * r, cx + std::cos(a1) * r, cy + std::sin(a1) * r, th, c);
                }
            }
            break;
        }
        case 3:    // T-SHAPE (no top bar)
            if (lineA > 0.03f) {
                hud.line(cx, cy + gap, cx, cy + gap + l, th, c);
                hud.line(cx - gap - l, cy, cx - gap, cy, th, c);
                hud.line(cx + gap, cy, cx + gap + l, cy, th, c);
            }
            break;
        default:   // CROSS / CROSS + DOT
            if (lineA > 0.03f) {
                hud.line(cx, cy - gap - l, cx, cy - gap, th, c);
                hud.line(cx, cy + gap, cx, cy + gap + l, th, c);
                hud.line(cx - gap - l, cy, cx - gap, cy, th, c);
                hud.line(cx + gap, cy, cx + gap + l, cy, th, c);
            }
            break;
    }
    if (dotA > 0.02f) {
        float r = (g_set.chStyle == 4 ? 1.6f : 1.0f) * std::max(1.0f, sz);
        hud.rect(cx - r, cy - r, r * 2, r * 2, d);
    }
}

void Game::drawFps() {
    mu.fpsAcc += frameTime; mu.fpsN++;
    if (mu.fpsAcc >= 0.5f) { mu.fpsShown = mu.fpsN / mu.fpsAcc; mu.fpsAcc = 0; mu.fpsN = 0; }
    if (!g_set.showFps) return;
    char b[48];
    sprintf(b, "%d FPS  %.1f MS", (int)(mu.fpsShown + 0.5f), mu.fpsShown > 0 ? 1000.0f / mu.fpsShown : 0.0f);
    if (state == ST_MENU) { hud.text(fontSmall, 14.0f, (float)height - 28.0f, 0.42f, Vec4(0.75f, 0.95f, 0.75f, 0.9f), b); return; }
    // in game: top-right stats zone (under the notices), together with the LAN ping
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& ST = HL[HE_STATS];
    std::string line = b;
    if (net.active()) for (auto& p : net.players()) if (p.local) { line += p.ping >= 0 ? "   PING " + std::to_string(p.ping) : std::string("   PING --"); break; }
    float s = hudFit(0.38f * HL.ui, fontSmall.measure(line, 0.38f * HL.ui), ST.w);
    hud.text(fontSmall, ST.r() - fontSmall.measure(line, s), ST.y + 1.0f * HL.ui, s, Vec4(0.75f, 0.95f, 0.75f, 0.9f), line);
}

// ------------------------------------------------------------------ input routing (window procedure)
void Game::inputKey(int vk, bool down, bool repeat) {
    if (vk <= 0 || vk >= 256) return;
    keys[vk] = down;
    if (down && !repeat) pressed[vk] = true;
    if (vk == g_set.key[ACT_FIRE]) { mouseDown[0] = down; if (down && !repeat) mousePressed[0] = true; }
    if (vk == g_set.key[ACT_AIM]) { mouseDown[1] = down; if (down && !repeat) mousePressed[1] = true; }
}


// ====================================================================================================
//  Weapon thumbnails + panel (plan 1.6): shared by the main-menu ARSENAL page and the in-match X quick menu
// ====================================================================================================
static const char* WEAPON_DESC[WEAPON_COUNT] = {
    "ALL-ROUNDER CARBINE. CONTROLLABLE CLIMB, ACOG AS STANDARD. A SAFE CHOICE ON EVERY MAP.",
    "LIGHT 9MM SIDEARM. QUICK TO RAISE, TIGHT WHEN AIMED, WEAK BEYOND MID RANGE.",
    "ROTARY HEAVY. 1400 RPM AND A HUGE BELT, BUT SLOW TO TURN AND WIDE AT THE HIP.",
    "BOLT-ACTION SNIPER. ONE SHOT TO THE HEAD ENDS ANYTHING. 4X / 8X SCOPE, NO FALLOFF.",
    "BLADE. THREE-HIT COMBO, THE THIRD SWING CLEAVES. THE ANSWER TO BRUTES AND BOSSES.",
    "PUMP SHOTGUN. NINE PELLETS, DEVASTATING UP CLOSE, FALLS OFF HARD PAST 12 M.",
    "40MM LAUNCHER. EXPLODES ON IMPACT, ARMS AFTER 3 M - NOT FOR YOUR FEET.",
    "COMPACT PDW. VERY FAST AND SMOOTH, RED DOT, LOSES PUNCH AT RANGE.",
    "7.62 RIFLE. HEAVY HITTER WITH A HEAVY CLIMB - LEARN THE PATTERN. IRON SIGHTS.",
    "HAND CANNON. ONE BODY SHOT IS BRUTAL, SEMI-AUTO, STRONG KICK.",
    "GHOST SIGNATURE. INTEGRALLY SUPPRESSED .300 RIFLE. HIGH PRECISION DAMAGE WITH A SMALL SOUND FOOTPRINT. 30 ROUNDS.",
    "PRICE SIGNATURE. BELT-FED 7.62 SUPPORT GUN. SUSTAINED HEAVY FIRE, 100-ROUND BOX, SLOW COVER-AND-BELT RELOAD.",
    "SOAP SIGNATURE. AUTOMATIC 12-GAUGE SHOTGUN. TEN PELLETS PER SHOT, 20-ROUND DRUM. DEVASTATING AT CLOSE RANGE.",
    "FARAH SIGNATURE. SEMI-AUTO .50 PRECISION RIFLE. EXTREME DAMAGE, LONG RANGE AND MAGNIFIED OPTIC. EIGHT ROUNDS, HEAVY RECOIL.",
    "ALLIES / SEMI-AUTOMATIC RIFLE. EIGHT-ROUND EN-BLOC CLIP, WALNUT STOCK AND APERTURE SIGHTS.",
    "ALLIES / .45 SUBMACHINE GUN. FAST CLOSE-RANGE FIRE, THIRTY-ROUND BOX MAGAZINE.",
    "ALLIES / .45 SIDEARM. SEVEN ROUNDS, STRONG SHORT-RANGE IMPACT.",
    "AXIS / BOLT-ACTION RIFLE. FIVE-ROUND STRIPPER CLIP. POWERFUL, DELIBERATE IRON-SIGHT FIRE.",
    "AXIS / 9MM SUBMACHINE GUN. THIRTY-TWO ROUNDS, CONTROLLED RATE OF FIRE, FOLDING STEEL STOCK.",
    "AXIS / 9MM SIDEARM. EIGHT-ROUND MAGAZINE, QUICK FOLLOW-UP SHOTS."
};

void Game::bakeWeaponIcons() {
    if (texWeaponIcon || weaponIconsTried) return;
    weaponIconsTried = true;
    const int CW = 192, CH = 96, COLS = 5, ROWS = (WEAPON_COUNT + COLS - 1) / COLS, AW = CW * COLS, AH = CH * ROWS;
    std::vector<unsigned char> atlas((size_t)AW * AH * 4, 0), cell((size_t)CW * CH * 4);
    int ok = 0;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        int cx = (i % COLS) * CW, cy = (i / COLS) * CH;
        if (renderWeaponIcon(i, CW, CH, cell.data()) > 0) ok++;
        for (int y = 0; y < CH; y++) memcpy(&atlas[((size_t)(cy + y) * AW + cx) * 4], &cell[(size_t)y * CW * 4], (size_t)CW * 4);
        weaponIconUV[i][0] = (float)cx / AW; weaponIconUV[i][1] = (float)cy / AH;
        weaponIconUV[i][2] = (float)(cx + CW) / AW; weaponIconUV[i][3] = (float)(cy + CH) / AH;
    }
    if (hdc && glrc) texWeaponIcon = createTextureRGBA(AW, AH, atlas.data(), false, false);
    logLine("weapon icon atlas: %d/%d icons, texture %u", ok, WEAPON_COUNT, texWeaponIcon);
}

namespace {
struct WpLay { float x, y, w, h, listW, rowH, hdr, rx, rw; };
WpLay wpLayout(float x, float y, float w, float h, bool compact) {
    WpLay L;
    L.x = x; L.y = y; L.w = w; L.h = h;
    L.hdr = compact ? 30.0f : 0.0f;
    L.listW = w * (compact ? 0.46f : 0.40f);
    L.rowH = (h - L.hdr) / (float)(STANDARD_WEAPON_COUNT + 1);
    L.rx = x + L.listW + 16.0f;
    L.rw = w - L.listW - 16.0f - 12.0f;
    return L;
}
struct WStat { const char* label; float frac; char val[40]; };
int weaponStats(int i, WStat* out) {
    const WeaponDef& d = WEAPONS[i];
    int n = 0;
    auto add = [&](const char* label, float frac, const char* fmt, float a = 0, float b = 0) {
        WStat& s = out[n++]; s.label = label; s.frac = clampf(frac, 0.0f, 1.0f); snprintf(s.val, sizeof(s.val), fmt, a, b);
    };
    if (d.kind == 1) {
        add("DAMAGE", 0.62f, "240 / 320 / 480");
        add("REACH", 0.35f, "%.1f M", 3.3f);
        add("SWING", 0.55f, "0.34 - 0.50 S");
        add("ARMOR", 0.90f, "IGNORED");
        return n;
    }
    float dmg = d.kind == 2 ? 252.0f : d.damage;
    if (d.kind == 2) add("DAMAGE", std::sqrt(dmg / 650.0f), "%.0f BLAST", dmg);
    else if (d.pellets > 1) add("DAMAGE", std::sqrt(dmg * d.pellets / 650.0f), "%.0f X%.0f", dmg, (float)d.pellets);
    else add("DAMAGE", std::sqrt(dmg / 650.0f), "%.0f", dmg);
    add("FIRE RATE", d.rpm / 1400.0f, "%.0f RPM", d.rpm);
    add("MAGAZINE", std::sqrt((float)d.magSize / 200.0f), "%.0f", (float)d.magSize);
    add("HIP SPREAD", 1.0f - d.spreadHip / deg2rad(7.0f), "%.1f DEG", rad2deg(d.spreadHip));
    add("ADS SPREAD", 1.0f - d.spreadAds / deg2rad(4.5f), "%.2f DEG", rad2deg(d.spreadAds));
    add("HIP BLOOM", 1.0f - weaponBloomMax(i) / deg2rad(2.6f), "+%.1f DEG MAX", rad2deg(weaponBloomMax(i)));            // B7: grows per shot while hip-firing
    add("ADS TIME", 1.0f - weaponAdsSettleTime(i) / 0.40f, "%.2f S", weaponAdsSettleTime(i));
    add("RANGE", d.range / 400.0f, "%.0f M", d.range);
    add("RECOIL", 1.0f - d.recoil / 2.6f, "%.2f", d.recoil);
    if (d.minMul < 0.999f) add("FALLOFF", d.minMul, "X%.2f AT %.0f M", d.minMul, d.falloffEnd);
    else add("FALLOFF", 1.0f, "NONE");
    add("HEAD / LIMB", clampf(d.headMul / 3.4f, 0, 1), "X%.1f / X%.2f", d.headMul, d.limbMul);
    return n;
}
}

// thumbnail strip on the left (slot chip, picture, name), details on the right (big picture, stat bars)
void Game::drawWeaponPanel(float x, float y, float w, float h, int sel, int equipped, float alpha, bool compact) {
    bakeWeaponIcons();
    const float us = clampf((float)height / 900.0f, 0.7f, 1.5f);
    WpLay L = wpLayout(x, y, w, h, compact);
    if(worldWarOn())L.rowH=(h-L.hdr)/weaponRows();
    auto A = [&](Vec4 c) { c.w *= alpha; return c; };
    hud.rect(x, y, w, h, A(Vec4(0.02f, 0.025f, 0.025f, 0.80f)));
    hud.rect(x, y, w, 2, A(Vec4(0.95f, 0.62f, 0.24f, 0.9f)));
    hud.rect(x, y, 3, h, A(Vec4(0.95f, 0.62f, 0.24f, 0.8f)));
    if (compact) hud.text(fontSmall, x + 14, y + 6, 0.42f * us, A(Vec4(0.95f, 0.62f, 0.24f, 1)), "WEAPONS");
    auto icon = [&](int i, float ix, float iy, float iw, float ih, float a) {
        if (texWeaponIcon) {
            hud.setTextureRGBA(texWeaponIcon);
            hud.rectTex(ix, iy, iw, ih, weaponIconUV[i][0], weaponIconUV[i][1], weaponIconUV[i][2], weaponIconUV[i][3], Vec4(1, 1, 1, a));
            hud.setTexture(hud.whiteTex);
        } else {
            hud.rect(ix + iw * 0.1f, iy + ih * 0.4f, iw * 0.8f, ih * 0.2f, Vec4(0.5f, 0.52f, 0.55f, a));
        }
    };
    for (int row = 0; row < weaponRows(); row++) {
        int i=weaponSlot(row);
        float ry = L.y + L.hdr + row * L.rowH;
        bool s = i == sel, e = i == equipped;
        if (s) {
            hud.rect(x + 6, ry + 1, L.listW, L.rowH - 2, A(Vec4(0.95f, 0.62f, 0.24f, 0.20f)));
            hud.rect(x + 6, ry + 1, 3, L.rowH - 2, A(Vec4(0.98f, 0.72f, 0.28f, 1.0f)));
        }
        std::string chip = worldWarOn()?std::to_string(row+1):isSignatureWeapon(i) ? keyName(g_set.key[ACT_SIGNATURE]) : std::string(1,(char)(i<9?'1'+i:'0'));
        hud.text(fontSmall, x + 16, ry + (L.rowH - 30.0f * 0.40f * us) * 0.5f - 1, 0.40f * us, A(Vec4(0.62f, 0.66f, 0.64f, 1)), chip);
        float th = std::min(L.rowH - 4.0f,56.f*us), tw = th * 2.0f;
        icon(i, x + 34, ry + 2, tw, th, alpha * (s ? 1.0f : 0.80f));
        hud.text(fontSmall, x + 34 + tw + 8, ry + (L.rowH - 30.0f * 0.46f * us) * 0.5f - 1, 0.46f * us,
                 A(s ? Vec4(1.0f, 0.92f, 0.76f, 1) : Vec4(0.72f, 0.75f, 0.72f, 1)), WEAPONS[i].name);
        if (e) hud.rect(x + L.listW - 2, ry + L.rowH * 0.5f - 4, 6, 8, A(Vec4(0.45f, 0.95f, 0.5f, 1)));
    }
    sel = clampInt(sel, 0, WEAPON_COUNT - 1);
    float py0 = y + 12;
    float ph = std::min(L.rw * 0.5f, h * (compact ? 0.30f : 0.36f));
    float pw = ph * 2.0f;
    hud.rect(L.rx, py0, L.rw, ph + 6, A(Vec4(0.07f, 0.085f, 0.09f, 0.9f)));
    if(isSignatureWeapon(sel)) {
        int op=sel-W_SPECTRE;
        if(!signatureArtTried[op]) {
            signatureArtTried[op]=true;
            static const char* names[]={"ghost","price","soap","farah"};
            std::string path=std::string("assets/operators/weapons/")+names[op]+".png";
            signatureArt[op]=loadTextureFile(path.c_str(),false,true);
            if(!signatureArt[op].id) signatureArt[op]=loadTextureFile(("../"+path).c_str(),false,true);
        }
        const Texture& t=signatureArt[op];
        if(t.id) {
            float iw=std::min(L.rw,ph*(float)t.w/std::max(t.h,1)), ih=iw*t.h/std::max(t.w,1);
            hud.setTextureRGBA(t.id); hud.rectTex(L.rx+(L.rw-iw)*.5f,py0+3+(ph-ih)*.5f,iw,ih,0,0,1,1,Vec4(1,1,1,alpha)); hud.setTexture(hud.whiteTex);
        } else icon(sel,L.rx+(L.rw-pw)*.5f,py0+3,pw,ph,alpha);
    } else icon(sel, L.rx + (L.rw - pw) * 0.5f, py0 + 3, pw, ph, alpha);
    float ty = py0 + ph + 14;
    hud.text(fontBig, L.rx, ty, 0.50f * us, A(Vec4(0.96f, 0.94f, 0.88f, 1)), WEAPONS[sel].name);
    ty += 42.0f * us;
    if (!compact) {
        std::string d = WEAPON_DESC[sel], line;
        size_t p = 0;
        while (p < d.size()) {
            size_t sp = d.find(' ', p);
            if (sp == std::string::npos) sp = d.size();
            std::string word = d.substr(p, sp - p);
            std::string test = line.empty() ? word : line + " " + word;
            if (fontSmall.measure(test, 0.40f * us) > L.rw && !line.empty()) {
                hud.text(fontSmall, L.rx, ty, 0.40f * us, A(Vec4(0.80f, 0.84f, 0.82f, 1)), line);
                ty += 18.0f * us; line = word;
            } else line = test;
            p = sp + 1;
        }
        if (!line.empty()) { hud.text(fontSmall, L.rx, ty, 0.40f * us, A(Vec4(0.80f, 0.84f, 0.82f, 1)), line); ty += 18.0f * us; }
        ty += 8.0f * us;
    }
    WStat st[12];
    int n = weaponStats(sel, st);
    float rowH = std::min(26.0f * us, (y + h - 60.0f * us - ty) / (float)std::max(1, n));
    for (int k = 0; k < n; k++) {
        float yy = ty + k * rowH;
        hud.text(fontSmall, L.rx, yy, 0.38f * us, A(Vec4(0.62f, 0.67f, 0.65f, 1)), st[k].label);
        float bx = L.rx + L.rw * 0.30f, bw = L.rw * 0.34f;
        hud.rect(bx, yy + 5 * us, bw, 6 * us, A(Vec4(0.10f, 0.12f, 0.12f, 0.95f)));
        hud.rect(bx, yy + 5 * us, bw * st[k].frac, 6 * us, A(Vec4(0.95f, 0.64f, 0.26f, 1)));
        hud.text(fontSmall, bx + bw + 10, yy, 0.38f * us, A(Vec4(0.90f, 0.92f, 0.90f, 1)), st[k].val);
    }
}

// in-match X menu: the panel on the left of the screen, hints underneath
void Game::drawWeaponMenu() {
    const float W = (float)width, H = (float)height;
    const HudLayout HL = hudLayout(W, H);                      // X menu zone: left of the ammo stack, below the top-centre stack, above the vitals
    const float us = std::min(HL.ui, 1.5f);
    float pw = HL.weaponMenu.w, ph = HL.weaponMenu.h;
    float px = HL.weaponMenu.x, py = HL.weaponMenu.y;
    hud.rect(0, 0, W, H, Vec4(0.0f, 0.0f, 0.0f, 0.28f));
    drawWeaponPanel(px, py, pw, ph, wpnMenuSel, curWeapon, 1.0f, true);
    hud.text(fontSmall, px, py + ph + 10, 0.38f * us, Vec4(0.78f, 0.82f, 0.80f, 0.95f),
             "WHEEL / W S MOVE   CLICK OR ENTER EQUIP   RELEASE " + keyName(g_set.key[ACT_WEAPON_MENU]) + " EQUIPS   ESC CLOSES");
}

// ====================================================================================================
//  Main-menu ARSENAL page
// ====================================================================================================
void Game::arsenalFrame(float dt) {
    POINT pt;
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    mu.pageT += dt;
    mu.flash = std::max(0.0f, mu.flash - dt);
    if (menuNoticeT > 0) menuNoticeT -= dt;
    const float W = (float)width, H = (float)height;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };
    float pw = std::min(W * 0.86f, 1100.0f * us), ph = std::min(H * 0.64f, 560.0f * us);
    float px = (W - pw) * 0.5f, py = H * 0.20f;
    WpLay L = wpLayout(px, py, pw, ph, false);
    if(!operatorCanUseWeapon(mu.arsSel,g_set.skin)) mu.arsSel=signatureWeapon(g_set.skin);

    int d = 0;
    if (pressed[VK_DOWN] || pressed['S']) d = 1;
    if (pressed[VK_UP] || pressed['W']) d = -1;
    if (d) { mu.arsSel = nextOperatorWeapon(mu.arsSel,d,g_set.skin); snd(SND_UI_HOVER, 0.5f); }
    for (int i = 0; i < STANDARD_WEAPON_COUNT; i++) if (pressed[i < 9 ? '1' + i : '0']) { mu.arsSel = i; snd(SND_UI_HOVER, 0.5f); }

    if(actPressed(ACT_SIGNATURE)) mu.arsSel=signatureWeapon(g_set.skin);
    bool equip = pressed[VK_RETURN] || pressed[VK_SPACE];
    float btnW = 260.0f * us, btnH = 44.0f * us, btnX = L.rx + (L.rw - btnW) * 0.5f, btnY = py + ph - btnH - 10.0f;
    float rstW = 200.0f * us, rstX = px + L.listW - rstW, rstY = py + ph + 14.0f;
    if (clicked) {
        for (int row = 0; row <= STANDARD_WEAPON_COUNT; row++) {
            int i=operatorWeaponRow(row,g_set.skin);
            float ry = py + row * L.rowH;
            if (mu.mx >= px && mu.mx < px + L.listW && mu.my >= ry && mu.my < ry + L.rowH) { mu.arsSel = i; snd(SND_UI_CLICK, 0.5f); }
        }
        if (mu.mx >= btnX && mu.mx < btnX + btnW && mu.my >= btnY && mu.my < btnY + btnH) equip = true;
        if (mu.mx >= rstX && mu.mx < rstX + rstW && mu.my >= rstY && mu.my < rstY + 30.0f * us) pressed['R'] = true;
    }
    if (equip && operatorCanUseWeapon(mu.arsSel,g_set.skin)) {
        g_set.primary = mu.arsSel; startWeapon = mu.arsSel; g_setDirty = true; settingsSave();
        menuNotice = std::string("EQUIPPED: ") + WEAPONS[mu.arsSel].name + " - YOU DEPLOY WITH IT";
        menuNoticeT = 3.0f; mu.flash = 0.22f;
        snd(SND_UI_CLICK, 0.7f);
    }
    if (pressed['R']) {
        g_set.primary = -1; startWeapon = -1; g_setDirty = true; settingsSave();
        menuNotice = "DEPLOY WEAPON RESET TO THE DEFAULT"; menuNoticeT = 3.0f;
        snd(SND_UI_CLICK, 0.5f);
    }
    if (pressed[VK_ESCAPE] || pressed[VK_BACK]) {
        if (g_setDirty) settingsSave();
        menuGo(PG_MAIN);
        mu.row = 1;
        snd(SND_UI_CLICK, 0.5f);
    }
}

void Game::arsenalDraw() {
    const float W = (float)width, H = (float)height, cx = W * 0.5f;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    float fade = clampf(mu.pageT / 0.22f, 0.0f, 1.0f);
    fade = fade * fade * (3.0f - 2.0f * fade);
    hud.rect(0, 0, W, H, Vec4(0.015f, 0.02f, 0.02f, 0.58f));
    hud.rect(0, 0, W, 96, Vec4(0.01f, 0.01f, 0.01f, 0.40f));
    hud.centered(fontBig, cx, H * 0.045f, 0.95f, Vec4(0.96f, 0.94f, 0.88f, fade), "ARSENAL");
    hud.rect(cx - 60, std::max(H * 0.125f, H * 0.045f + 80.0f), 120, 2, Vec4(0.95f, 0.62f, 0.24f, 0.8f * fade));
    float pw = std::min(W * 0.86f, 1100.0f * us), ph = std::min(H * 0.64f, 560.0f * us);
    float px = (W - pw) * 0.5f, py = H * 0.20f;
    WpLay L = wpLayout(px, py, pw, ph, false);
    if(!operatorCanUseWeapon(mu.arsSel,g_set.skin)) mu.arsSel=signatureWeapon(g_set.skin);
    drawWeaponPanel(px, py, pw, ph, mu.arsSel, g_set.primary, fade, false);
    float btnW = 260.0f * us, btnH = 44.0f * us, btnX = L.rx + (L.rw - btnW) * 0.5f, btnY = py + ph - btnH - 10.0f;
    bool isEq = g_set.primary == mu.arsSel;
    bool hov = mu.mx >= btnX && mu.mx < btnX + btnW && mu.my >= btnY && mu.my < btnY + btnH;
    Vec4 bc = isEq ? Vec4(0.30f, 0.62f, 0.34f, 0.9f) : (hov ? Vec4(0.98f, 0.70f, 0.26f, 0.95f) : Vec4(0.80f, 0.52f, 0.20f, 0.90f));
    hud.rect(btnX, btnY, btnW, btnH, Vec4(bc.x, bc.y, bc.z, bc.w * fade));
    hud.centered(fontSmall, btnX + btnW * 0.5f, btnY + (btnH - 30.0f * 0.62f * us) * 0.5f - 1, 0.62f * us, Vec4(0.06f, 0.05f, 0.04f, fade),
                 isEq ? "EQUIPPED" : "EQUIP");
    hud.text(fontSmall, px + L.listW - 200.0f * us, py + ph + 14.0f, 0.40f * us, Vec4(0.62f, 0.68f, 0.66f, fade),
             std::string("R - DEFAULT") + (g_set.primary < 0 ? "  (ACTIVE)" : ""));
    if (menuNoticeT > 0 && !menuNotice.empty())
        hud.centered(fontSmall, cx, py + ph + 46.0f * us, 0.48f * us, Vec4(1.0f, 0.82f, 0.40f, 1), menuNotice);
    hud.centered(fontSmall, cx, H * 0.915f, 0.40f * us, C_DIM2, "UP/DOWN OR CLICK SELECT     ENTER OR EQUIP BUTTON TAKES IT TO THE FIELD     R DEFAULT     ESC BACK");
}
