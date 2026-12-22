// Menus: main menu (Play / Multiplayer / Settings / Quit), pause menu, settings pages, loading screen, crosshair + FPS overlay.
// One row model (MenuRow) drives input and drawing for every page so keyboard, mouse and drawing can never disagree.
#include "game.h"
#include "ui/ui_widgets.h"
#include "hud_layout.h"
#include "models.h"
#include "menu_layout.h"
#include "menu_navigation.h"
#include "menu_internal.h"
#include "pad.h"
#include "ui/ui_theme.h"
#include "mapdef.h"
#include "level_pool.h"
#include "level_rocket_riot.h"
#include "host_config.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

int menuJuggernautMap() {
    if(poolAssetsAvailable())return poolMapId();
    if(const auto* map=mapDefByKey("shipment"))return map->id;
    return 0;
}
int menuFixedArenaMap(int pvp,int current) {
    // Death Race has two circuits, so an already chosen one stays chosen.
    return pvp==PVP_DEATH_RACE?(isDeathRaceMap(current)?current:deathRaceMapId()):pvp==PVP_CHRISTMAS?christmasMapId():pvp==PVP_KNOCKOUT||pvp==PVP_DERBY?knockoutMapId():pvp==PVP_SKYFALL?skyfallMapId():pvp==PVP_CONVOY?convoyMapId():rocketRiotMapId();
}
// The one rule for which battlefields a mode may use (browser, setup, Quick Play).
bool menuMapAllowed(int map,int mode,int pvp) {
    if(map<0||map>=mapDefCount())return false;
    const bool dm=mode==MODE_DEATHMATCH;
    if(dm&&pvp==PVP_INFECTION)return infectionMapSupported(map); // Infection plays on every visible map
    if(isDeathRaceMap(map)&&mode!=MODE_PRACTICE&&!(dm&&pvp==PVP_DEATH_RACE))return false;
    if(map==cookieLandMapId()&&mode!=MODE_PRACTICE&&!(dm&&(pvp==PVP_EVOLUTION||pvp==PVP_INFECTION)))return false;
    if(!(dm&&pvp==PVP_INFECTION)&&mode!=MODE_PRACTICE) {
        if(map==christmasMapId()&&!(dm&&pvp==PVP_CHRISTMAS))return false;
        if(map==rocketRiotMapId()&&!(dm&&pvp==PVP_ROCKET_RIOT))return false;
        if(map==knockoutMapId()&&!(dm&&(pvp==PVP_KNOCKOUT||pvp==PVP_DERBY)))return false;
        if(map==skyfallMapId()&&!(dm&&pvp==PVP_SKYFALL))return false;
        if(map==convoyMapId()&&!(dm&&pvp==PVP_CONVOY))return false;
    }
    if(dm&&(pvp==PVP_HUNT||pvp==PVP_PROP))return huntMapFor(map)!=nullptr;
    if(mapDef(map).hidden)return false;
    if(dm) {
        const auto* rules=pvpRulesForMap(map);
        if(!rules||!rules->supports(pvp))return false;
        if(pvp==PVP_INFECTION)return infectionMapSupported(map);
        if(pvpFixedArenaMode(pvp))return map==menuFixedArenaMap(pvp,map);
        if(pvp==PVP_WW2)return map==worldWarMapId()||map==woodenPalaceMapId();
        if(pvp==PVP_TRAIN)return map==trainMapId();
        return true;
    }
    return map!=trainMapId()||mode==MODE_PRACTICE;
}
bool menuQuickMode(int pvp) { const auto it=g_set.hostTogglePrefs.find("hunt_race_bots"); const bool botFill=it==g_set.hostTogglePrefs.end()||it->second!=0; return pvpModeSelectable(pvp)&&pvp!=PVP_HVT&&pvp<PVP_SKYFALL&&(botFill||(pvp!=PVP_HUNT&&pvp!=PVP_DEATH_RACE)); }   // stop-bleeding: new modes (19-25) out of Quick Play until each passes the solo+LAN gate; still manually selectable

static bool shelfResolves(const RecentMatch& m,int& map) {
    if(m.kind==0&&m.mode>=MODE_COUNT)return false;
    if(m.kind==0&&m.mode==MODE_PRACTICE)return false;
    if(m.kind==1&&m.mode>=PVP_COUNT)return false;
    const MapDef* d=mapDefByKey(m.mapKey.c_str());
    if(!d||d->hidden)return false;
    map=d->id;
    return menuMapAllowed(map,m.kind?MODE_DEATHMATCH:m.mode,m.kind?m.mode:0);
}
std::vector<MenuShelfEntry> menuShelfEntries() {
    auto prune=[](RecentMatch* list,int& count){
        int n=0;
        for(int i=0;i<count;i++){int map;if(shelfResolves(list[i],map))list[n++]=list[i];}
        if(n!=count){count=n;g_setDirty=true;}
    };
    prune(g_set.favoriteMatches,g_set.favoriteMatchCount);
    prune(g_set.recentMatches,g_set.recentMatchCount);
    std::vector<MenuShelfEntry> out;
    for(int i=0;i<g_set.favoriteMatchCount;i++){int map;shelfResolves(g_set.favoriteMatches[i],map);out.push_back({g_set.favoriteMatches[i],true,map});}
    for(int i=0;i<g_set.recentMatchCount;i++){
        const auto& m=g_set.recentMatches[i];
        if(settingsIsFavoriteMatch(m.kind,m.mode,m.mapKey))continue;
        int map;shelfResolves(m,map);out.push_back({m,false,map});
    }
    return out;
}
static std::string shelfModeName(const RecentMatch& m) {
    return m.kind?PVP_MODE_NAMES[m.mode]:MODE_NAMES[m.mode];
}

// controller button bindings (SETTINGS > CONTROLS)
static unsigned short* padSlot(int i) {
    unsigned short* slots[MENU_PAD_SLOTS]={&g_pad.bJump,&g_pad.bCrouch,&g_pad.bReload,&g_pad.bSwitch,&g_pad.bGrenade,&g_pad.bMelee,&g_pad.bSprint};
    return slots[i];
}
static const char* const PAD_SLOT_NAMES[MENU_PAD_SLOTS]={"PAD: JUMP","PAD: CROUCH","PAD: RELOAD","PAD: SWITCH WEAPON","PAD: GRENADE","PAD: MELEE","PAD: SPRINT"};
static const unsigned short PAD_MASKS[]={0x1000,0x2000,0x4000,0x8000,0x0100,0x0200,0x0040,0x0080,0x0020};
static const char* const PAD_MASK_NAMES[]={"A","B","X","Y","LB","RB","LEFT STICK","RIGHT STICK","BACK"};
static const int PAD_MASK_COUNT=9;
static int padMaskIndex(unsigned short mask) { for(int i=0;i<PAD_MASK_COUNT;i++)if(PAD_MASKS[i]==mask)return i; return 0; }
static bool s_padDirty=false;
// TRAINING deploys the hidden tutorial map: the previous mode and battlefield come back on leaving.
static int s_beforeTrainingMode=-1,s_beforeTrainingMap=0;
void menuSaveSettings() {
    if(g_setDirty)settingsSave();
    if(s_padDirty){padConfigSave();s_padDirty=false;}
}

static const Vec4 C_DIM2(0.62f, 0.68f, 0.66f, 0.9f);
static const Vec4 AMBER(0.95f, 0.62f, 0.24f, 1.0f);
static const char* CH_STYLES[5] = { "CROSS", "DOT", "CIRCLE", "T-SHAPE", "CROSS + DOT" };
static const char* CH_COLORS[6] = { "WHITE", "GREEN", "CYAN", "YELLOW", "RED", "MAGENTA" };
static const Vec3 CH_RGB[6] = {
    Vec3(0.90f, 0.93f, 0.92f), Vec3(0.30f, 1.00f, 0.38f), Vec3(0.25f, 0.95f, 1.00f),
    Vec3(1.00f, 0.92f, 0.20f), Vec3(1.00f, 0.22f, 0.18f), Vec3(1.00f, 0.30f, 0.90f)
};

static const char* TIPS[] = {
    "HEADSHOTS DEAL MORE THAN DOUBLE DAMAGE - AIM HIGH.",
    "RELOAD WHILE SPRINTING TO KEEP MOVING BETWEEN PIECES OF COVER.",
    "HOLD SHIFT WHILE SCOPED ON THE M24 TO HOLD YOUR BREATH.",
    "THE MOUSE WHEEL SWITCHES THE SNIPER SCOPE BETWEEN 4X AND 8X.",
    "FRAG GRENADES CLEAR ROOMS - COOK YOUR THROWS FROM COVER.",
    "STAMINA REFILLS WHEN YOU STOP SPRINTING - DON'T RUN DRY IN THE OPEN.",
    "CROUCH TO TIGHTEN YOUR SPREAD AND SHRINK YOUR SILHOUETTE.",
    "SUPPLY DROPS ARRIVE EVERY FEW SECONDS - WATCH THE FEED FOR AMMO AND MEDKITS.",
    "THE SPAS-12 IS DEVASTATING UP CLOSE AND USELESS AT RANGE.",
    "ENEMIES HEAR GUNFIRE. FIRE IN SHORT BURSTS TO STAY QUIET.",
    "PRESS V TO GUN BASH - IT NEVER RUNS OUT OF AMMO.",
    "HOSTING A LAN GAME? ALLOW BREACH.EXE THROUGH THE WINDOWS FIREWALL (UDP 25900).",
    "ADS SLOWS YOUR MOVEMENT BUT MAKES THE FIRST SHOT COUNT.",
    "YOU CAN REBIND EVERY KEY IN SETTINGS - CONTROLS.",
};
static const int TIP_COUNT = (int)(sizeof(TIPS) / sizeof(TIPS[0]));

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
    float x, y, w, h, gap,rowGap; int count,columns;
    OperatorLayout(float W, float H, int n=SKIN_COUNT) : x(W*.04f), y(H*.21f), w((W*.92f-W*.0133333f*((n>8?5:n>6?4:n)-1))/(n>8?5:n>6?4:n)), h(H*(n>6?.25f:.53f)), gap(W*.0133333f),rowGap(H*.02f),count(n),columns(n>8?5:n>6?4:n) {}
    float left(int i) const {return x+(i%columns)*(w+gap);}
    float top(int i) const {return y+(i/columns)*(h+rowGap);}
    int hit(float mx, float my) const {
        for(int i=0;i<count;i++)if(mx>=left(i)&&mx<left(i)+w&&my>=top(i)&&my<top(i)+h)return i;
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
        case RID_TEXTSIZE: lo = 0.8f; hi = 1.4f; step = 0.05f; break;
        case RID_PADSENS: lo = 0.25f; hi = 3.0f; step = 0.05f; break;
        case RID_PADDEAD: case RID_PADTRIG: lo = 0.0f; hi = 0.5f; step = 0.01f; break;
        case RID_PADCURVE: lo = 1.0f; hi = 3.0f; step = 0.1f; break;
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
        case RID_TEXTSIZE: return &g_set.hudTextSize;
        case RID_PADSENS: return &g_pad.lookSens;
        case RID_PADDEAD: return &g_pad.stickDead;
        case RID_PADTRIG: return &g_pad.triggerDead;
        case RID_PADCURVE: return &g_pad.curve;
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
    if (std::fabs(v - *p) > 1e-4f) { *p = v; g_setDirty = true; if (id >= RID_PADSENS && id <= RID_PADCURVE) s_padDirty = true; }
}
void menuSliderSet(int id, float t) { sliderSet(id, t); }
float menuSliderStep(int id) { float lo, hi, step; sliderRange(id, lo, hi, step); return step / (hi - lo); }

// ------------------------------------------------------------------ rows
void Game::menuBuildRows(std::vector<MenuRow>& rows) {
    rows.clear();
    auto add = [&](int id, const char* label, const std::string& value, int kind, float frac = 0.0f, bool en = true) {
        if(net.active()&&!net.isHost()&&(id==RID_MODE||id==RID_MAP||id==RID_DIFF||id==RID_LANMODE||id==RID_BOTS||id==RID_DEPLOY||id==RID_LOBBYNAME))en=false;
        MenuRow r; r.id = id; r.label = label; r.value = value; r.kind = kind; r.frac = frac; r.enabled = en;
        rows.push_back(r);
    };
    auto pct = [](float v) { char b[16]; sprintf(b, "%d%%", (int)std::floor(v * 100.0f + 0.5f)); return std::string(b); };
    auto onoff = [](bool b) { return std::string(b ? "ON" : "OFF"); };
    auto frac = [](int id) { float lo, hi, st; sliderRange(id, lo, hi, st); float* p = sliderPtr(id); return p ? (*p - lo) / (hi - lo) : 0.0f; };
    const bool pauseCtx = pauseMenuOpen();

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
                sprintf(b, "%.2fX", g_set.scopeSens);
                add(RID_SCOPESENS, "AIMED SENSITIVITY", b, KIND_SLIDER, frac(RID_SCOPESENS));
                add(RID_RAWINPUT, "RAW MOUSE INPUT", onoff(g_set.rawInput), KIND_TOGGLE);
                add(RID_INVERT, "INVERT Y AXIS", onoff(g_set.invertY), KIND_TOGGLE);
                add(RID_ADSTOG, "AIM DOWN SIGHTS", g_set.adsToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_CROUCHTOG, "CROUCH", g_set.crouchToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_SPRINTTOG, "SPRINT", g_set.sprintToggle ? "TOGGLE" : "HOLD", KIND_CHOICE);
                add(RID_AUTOTAC, "AUTO TACTICAL SPRINT", g_set.autoTacSprint ? "ON" : "OFF", KIND_CHOICE);
                for (int a = 0; a < ACT_COUNT; a++)
                    add(RID_KEY0 + a, actionName(a), (mu.capturing && mu.capRow == RID_KEY0 + a) ? "PRESS A KEY..." : keyName(g_set.key[a]), KIND_KEY);
                add(RID_RESETKEYS, "RESET KEY BINDINGS", "", KIND_BUTTON);
                sprintf(b, "%.2f", g_pad.lookSens); add(RID_PADSENS, "CONTROLLER LOOK SPEED", b, KIND_SLIDER, frac(RID_PADSENS));
                add(RID_PADDEAD, "STICK DEAD ZONE", pct(g_pad.stickDead), KIND_SLIDER, frac(RID_PADDEAD));
                add(RID_PADTRIG, "TRIGGER DEAD ZONE", pct(g_pad.triggerDead), KIND_SLIDER, frac(RID_PADTRIG));
                sprintf(b, "%.1f", g_pad.curve); add(RID_PADCURVE, "AIM RESPONSE CURVE", b, KIND_SLIDER, frac(RID_PADCURVE));
                add(RID_PADVIBE, "VIBRATION", onoff(g_pad.vibration), KIND_TOGGLE);
                add(RID_PADINVERT, "CONTROLLER INVERT Y", onoff(g_pad.invertY), KIND_TOGGLE);
                for (int i = 0; i < MENU_PAD_SLOTS; i++) add(RID_PADBTN0 + i, PAD_SLOT_NAMES[i], PAD_MASK_NAMES[padMaskIndex(*padSlot(i))], KIND_CHOICE);
                break;
            case 1:
                add(RID_MASTER, "MASTER VOLUME", pct(g_set.master), KIND_SLIDER, frac(RID_MASTER));
                add(RID_SFX, "EFFECTS VOLUME", pct(g_set.sfx), KIND_SLIDER, frac(RID_SFX));
                add(RID_MUSIC, "MUSIC / AMBIENT VOLUME", pct(g_set.music), KIND_SLIDER, frac(RID_MUSIC));
                add(RID_VOICE, "VOICE VOLUME", pct(g_set.voice), KIND_SLIDER, frac(RID_VOICE));
                break;
            case 2:
                add(RID_DISPLAYMODE, "DISPLAY MODE", (hwnd?fullscreen:g_set.fullscreen) ? "FULLSCREEN" : "WINDOWED", KIND_CHOICE);
                add(RID_PRESET, "QUALITY PRESET", presetName(settingsPresetIndex()), KIND_CHOICE);
                add(RID_QUALITY, "GRAPHICS QUALITY", g_set.veryLow ? "VERY LOW" : g_set.quality >= 3 ? "ULTRA" : (g_set.quality == 2 ? "HIGH" : (g_set.quality == 1 ? "MEDIUM" : "LOW")), KIND_CHOICE);
                add(RID_AUTOSCALE, "DYNAMIC RESOLUTION", onoff(g_set.autoScale), KIND_TOGGLE);
                sprintf(b, "%d%%", (int)std::floor(g_set.renderScale * 100.0f + 0.5f));
                add(RID_RSCALE, "RESOLUTION SCALE", b, KIND_SLIDER, frac(RID_RSCALE));
                sprintf(b, "%d", (int)std::floor(g_set.fov + 0.5f));
                add(RID_FOV, "FIELD OF VIEW", b, KIND_SLIDER, frac(RID_FOV));
                add(RID_FPS, "SHOW FPS COUNTER", onoff(g_set.showFps), KIND_TOGGLE);
                break;
            case 4:
                sprintf(b, "%d", (int)std::floor(g_set.vmFov + 0.5f));
                add(RID_VMFOV, "VIEWMODEL FOV", b, KIND_SLIDER, frac(RID_VMFOV));
                add(RID_VMPRESET, "VIEWMODEL PRESET", vmPresetDef(g_set.vmPreset).name, KIND_CHOICE);
                sprintf(b, "%+.2f", g_set.vmOffX); add(RID_VMOFFX, "VIEWMODEL OFFSET X", b, KIND_SLIDER, frac(RID_VMOFFX));
                sprintf(b, "%+.2f", g_set.vmOffY); add(RID_VMOFFY, "VIEWMODEL OFFSET Y", b, KIND_SLIDER, frac(RID_VMOFFY));
                sprintf(b, "%+.2f", g_set.vmOffZ); add(RID_VMOFFZ, "VIEWMODEL OFFSET Z", b, KIND_SLIDER, frac(RID_VMOFFZ));
                break;
            case 5:
                add(RID_CHSTYLE, "CROSSHAIR STYLE", CH_STYLES[g_set.chStyle], KIND_CHOICE);
                add(RID_CHCOLOR, "CROSSHAIR COLOR", CH_COLORS[g_set.chColor], KIND_CHOICE);
                sprintf(b, "%.1fX", g_set.chSize);
                add(RID_CHSIZE, "CROSSHAIR SIZE", b, KIND_SLIDER, frac(RID_CHSIZE));
                add(RID_HUDPRESET, "HUD PRESET", hudPresetName(settingsHudPresetIndex()), KIND_CHOICE);
                add(RID_HUDMINIMAP, "MINIMAP", onoff(g_set.hudMinimap), KIND_TOGGLE);
                add(RID_MINISHAPE, "MINIMAP SHAPE", g_set.minimapShape ? "ROUND" : "SQUARE", KIND_CHOICE);
                add(RID_MINIROTATE, "MINIMAP ROTATION", g_set.minimapRotate ? "PLAYER UP" : "NORTH UP", KIND_CHOICE);
                add(RID_HUDCOMPASS, "COMPASS", onoff(g_set.hudCompass), KIND_TOGGLE);
                add(RID_HUDFEED, "KILL FEED", onoff(g_set.hudKillFeed), KIND_TOGGLE);
                add(RID_HUDNAMES, "NAMEPLATES", onoff(g_set.hudNameplates), KIND_TOGGLE);
                add(RID_DMGNUM, "DAMAGE NUMBERS", onoff(g_set.showDamageNumbers), KIND_TOGGLE);
                add(RID_HUDHITS, "HITMARKERS", onoff(g_set.hudHitmarkers), KIND_TOGGLE);
                add(RID_HUDSTREAKS, "SCORESTREAK LIST", onoff(g_set.hudStreakList), KIND_TOGGLE);
                add(RID_HUDSCALE, "HUD SCALE", pct(g_set.hudScale), KIND_SLIDER, frac(RID_HUDSCALE));
                add(RID_HUDOPAC, "HUD OPACITY", pct(g_set.hudOpacity), KIND_SLIDER, frac(RID_HUDOPAC));
                add(RID_TEXTSIZE, "HUD TEXT SIZE", pct(g_set.hudTextSize), KIND_SLIDER, frac(RID_TEXTSIZE));
                add(RID_COLORBLIND, "COLORBLIND PRESET", uitheme::colorblindName(g_set.colorblind), KIND_CHOICE);
                break;
            case 6:
                add(RID_REDUCEMOTION, "REDUCE MOTION", onoff(g_set.reduceMotion), KIND_TOGGLE);
                add(RID_FX, "CAMERA EFFECTS", pct(g_set.fxScale), KIND_SLIDER, frac(RID_FX));
                break;
            default:
                add(RID_AUTORELOAD, "AUTO RELOAD", onoff(g_set.autoReload), KIND_TOGGLE);
                add(RID_AUTOUPGRADE, "AUTO-UPGRADE WEAPON", onoff(g_set.autoUpgrade), KIND_TOGGLE);
                { bool locked=gameMode==MODE_EXTRACTION&&state!=ST_MENU;
                  add(RID_SKIN, "MULTIPLAYER CHARACTER", locked?"LOCKED FOR THIS OPERATION":skinName(g_set.skin), KIND_BUTTON,0,!locked); }
                add(RID_INFECTION_CLASS,"CHOOSE YOUR INFECTED",infectionClassDef(infectionPreference).name,KIND_BUTTON);
                break;
        }
        add(RID_BACK, "BACK", "", KIND_BUTTON);
        return;
    }
    if (pauseCtx) {
        add(RID_RESUME, deadPause ? "RETURN TO SPECTATING" : "RESUME", "", KIND_BUTTON);
        add(RID_ARSENAL, "CHANGE CLASS", !loadoutPolicyNow().anyEditable() ? "MODE ASSIGNED" : state != ST_DEAD && classGraceOpen() ? "APPLIES NOW" : "APPLIES AT NEXT SPAWN", KIND_BUTTON);
        add(RID_SCOREBOARD, "SCOREBOARD", "", KIND_BUTTON);
        add(RID_SETTINGS, "SETTINGS", "", KIND_BUTTON);
        if(!net.active()||net.isHost())add(RID_MATCHSET, "MATCH SETTINGS", net.active() ? "HOST RULES / BOTS / TEAMS / ACTIONS" : "BOTS / RULES / TEAMS / ACTIONS   [F8]", KIND_BUTTON);
        if(!net.active())add(RID_RESTART, "RESTART MATCH", "", KIND_BUTTON);
        if(gameMode==MODE_ZOMBIE||gameMode==MODE_SURVIVAL)add(RID_CHECKPOINT_SAVE,"SAVE RUN CHECKPOINT",runCheckpointSafe()?"PRESERVE THIS INTERMISSION":"AVAILABLE AFTER CLEARING THE WAVE",KIND_BUTTON,0,runCheckpointSafe());
        if(net.isHost()&&net.coop())add(RID_TRANSFER_HOST,"TRANSFER HOST AND LEAVE",hostHandoffSafe()?"PASS THIS RUN TO THE NEXT CONNECTED PLAYER":"AVAILABLE AT A SAFE INTERMISSION",KIND_BUTTON,0,hostHandoffSafe());
        add(RID_TOMENU, "LEAVE MATCH", "", KIND_BUTTON);
        add(RID_QUITDESK, "QUIT TO DESKTOP", "", KIND_BUTTON);
        return;
    }
    switch (mu.page) {
        case PG_MODES:
            for(int mode=0;mode<MODE_COUNT;mode++)if(mode!=MODE_DEATHMATCH) {
                std::string desc=mode==MODE_PRACTICE?"Targets, weapons & unlimited reserve ammo":
                    mode==MODE_SURVIVAL?"Enemy waves & field contracts":
                    mode==MODE_ZOMBIE?"Infected, upgrades & boss rounds":mode==MODE_EXTRACTION?"Blackwater Quarantine campaign":
                    "Boss rush - defeat escalating boss waves";
                for(int i=0;i<g_set.favoriteMatchCount;i++)
                    if(g_set.favoriteMatches[i].kind==0&&g_set.favoriteMatches[i].mode==mode)desc+="  /  FAV";
                add(RID_MODE0+mode,MODE_NAMES[mode],desc,KIND_BUTTON);
            }
            for(int mode=0;mode<PVP_COUNT;mode++)if(pvpModeSelectable(mode)) {
                std::string desc=PVP_MODE_DESC[mode];
                for(int i=0;i<g_set.favoriteMatchCount;i++)
                    if(g_set.favoriteMatches[i].kind==1&&g_set.favoriteMatches[i].mode==mode)desc+="  /  FAV";
                add(500+mode,PVP_MODE_NAMES[mode],desc,KIND_BUTTON);
            }
            add(RID_BACK,"BACK","",KIND_BUTTON);
            break;
        case PG_NETWORK:
            add(RID_HOST,"HOST MATCH","Create a lobby for your friends",KIND_BUTTON);
            add(RID_JOIN,"SERVER BROWSER","Find lobbies on your network",KIND_BUTTON);
            add(RID_DIRECTIP,"DIRECT IP","Connect to a host address",KIND_BUTTON);
            for(int i=0;i<g_set.lastHostCount&&i<3;i++) {
                const auto& h=g_set.lastHosts[i];
                add(RID_REJOIN0+i,("REJOIN "+(h.name.empty()?h.ip:h.name)).c_str(),
                    h.mode+" / "+h.map+" / "+h.ip+":"+std::to_string(h.port)+(h.locked?" / LOCKED":""),KIND_BUTTON);
            }
            add(RID_BACK,"BACK","",KIND_BUTTON);
            break;
        case PG_MAPS:
            for(int map=0;map<mapDefCount();map++)if(menuMapAllowed(map,gameMode,pvpSel))
                add(RID_MAP0+map,mapDisplayName(map),map==mapIndex?"SELECTED":"",KIND_BUTTON);
            add(RID_BACK,"BACK","",KIND_BUTTON);
            break;
        case PG_PLAY:
            add(RID_MODE, "GAME MODE", gameMode==MODE_DEATHMATCH?PVP_MODE_NAMES[clampInt(pvpSel,0,PVP_COUNT-1)]:MODE_NAMES[(int)gameMode], KIND_BUTTON);
            if(gameMode==MODE_DEATHMATCH&&!pvpIndividualMode(pvpSel)&&pvpSel!=PVP_HUNT&&pvpSel!=PVP_INFECTION)add(RID_TEAM,pvpSel==PVP_WW2?"YOUR FACTION":"YOUR TEAM",pvpTeamName(net.preferredTeam()==1?1:0,pvpSel),KIND_CHOICE);
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)add(RID_HUNTCLASS,"SURVIVOR CLASS",huntClassName(hunt.localClass),KIND_CHOICE);
            add(RID_MAP, "MAP", mapDisplayName((int)mapIndex), KIND_BUTTON,0,gameMode!=MODE_EXTRACTION && !(gameMode==MODE_DEATHMATCH && (pvpSel==PVP_CASTEL||pvpSel==PVP_TRAIN||(pvpFixedArenaMode(pvpSel)&&pvpSel!=PVP_DEATH_RACE))));
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_INFECTION)add(RID_INFECTION_CLASS,"CHOOSE YOUR INFECTED",infectionClassDef(infectionPreference).name,KIND_BUTTON);
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_INFECTION)add(RID_INFECTION_RESPAWNS,"ZOMBIE RESPAWNS",std::to_string(matchApplied.infectionRespawns)+" PER ZOMBIE",KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION)add(RID_EVO_RECON,"RECON GADGET",matchApplied.evolutionDogs?"DOGS - 3 PER LIFE / REACH TO REVEAL":"DRONES - CLASSIC SCAN",KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION)add(RID_EVO_CHAOS,"ARENA CHAOS",matchApplied.evolutionChaos?"ON - GRAVITY / LAUNCH PADS / OVERCLOCK":"OFF - CLASSIC EVOLUTION",KIND_TOGGLE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CHRISTMAS)add(RID_CHRISTMAS_STAGES,"CHRISTMAS STAGES",christmasStageSelectionName(matchApplied.christmasStageSelection),KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH)for(int i=0;i<hostcfg::toggleCount();i++){const auto& def=hostcfg::toggles()[i];if(def.teamModesOnly&&pvpIndividualMode(pvpSel))continue;if(!strncmp(def.key,"inf_",4)&&pvpSel!=PVP_INFECTION)continue;add(RID_HOSTCFG0+i,def.label,hostcfg::valueName(def,hostcfg::get(def,matchApplied)),KIND_CHOICE,0,!net.active()||net.isHost());}   // host-config registry rows (host_config.h)
            if(gameMode==MODE_DEATHMATCH)for(int b=0;b<mutators::COUNT;b++){const bool on=(matchApplied.mutatorMask&(1<<b))!=0;const char* why=mutators::blockedReason(pvpSel,b,matchApplied.mutatorMask);add(RID_MUT0+b,mutators::label(b),!matchApplied.mutatorsEnabled?"MUTATORS OFF":why[0]?why:on?"ON":"OFF",KIND_TOGGLE,0,(!net.active()||net.isHost())&&matchApplied.mutatorsEnabled&&!why[0]);}   // mutator rows, host-selected (docs/MUTATORS.md)
            if(gameMode==MODE_DEATHMATCH)add(RID_CHAOSROLL,"ROLL CHAOS MUTATORS",mutators::maskLabel(mutators::activeMask(matchApplied,pvpSel)).empty()?"NONE":mutators::maskLabel(mutators::activeMask(matchApplied,pvpSel)),KIND_BUTTON,0,(!net.active()||net.isHost())&&matchApplied.mutatorsEnabled);

            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && pvpSel!=PVP_HUNT&&pvpSel!=PVP_DEATH_RACE&&!net.active() && netChoice==0) add(RID_BOTS,"OFFLINE BOTS",std::to_string(pvpBotCount),KIND_CHOICE);
            if(gameMode==MODE_DEATHMATCH&&pvpFixedArenaMode(pvpSel)&&pvpSel!=PVP_DEATH_RACE)add(RID_WEAPON,"LOADOUT",pvpSel==PVP_CHRISTMAS?"SANTA: ALL GUNS / COOKIES: SNOWBALLS":pvpSel==PVP_SKYFALL?"FLINT-KNOCK + DROPKICK / SHRINKING DECK":pvpSel==PVP_DERBY?"N-CAR FFA / LAUNCHER CAP 2":"RPG-7 ONLY / UNLIMITED RESERVE",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)add(RID_WEAPON,"LOADOUT","FIXED BY HUNTER / SURVIVOR CLASS",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_PROP)add(RID_WEAPON,"LOADOUT","HUNTERS ARMED / PROPS: DECOY + 1 CHANGE",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLVE)add(RID_WEAPON,"LOADOUT","CLAWS + FORM ABILITY (G)",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_BLACKBOX)add(RID_WEAPON,"LOADOUT","NORMAL KIT / CARRIER: PISTOL ONLY",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CONVOY)add(RID_WEAPON,"LOADOUT","ESCORT: GUNS + CARS / AMBUSH: INFECTED CLAWS",KIND_CHOICE,0,false);
            else if (const auto* loadout=armory::activeLoadout(prog::g_prof.inventory))
                add(RID_ARSENAL,"LOADOUT",gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"WWII USES FACTION ARSENAL":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION USES LADDER":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_KNIVES?"KNIVES ONLY - NO FIREARMS":loadout->name,KIND_BUTTON);
            else add(RID_WEAPON, "START WEAPON", gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"FACTION ARSENAL (1 / 2 / 3)":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION LADDER":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_KNIVES?"THROWING KNIVES ONLY":(startWeapon >= 0 ? std::string(WEAPONS[startWeapon].name) : std::string("RANDOM")), KIND_CHOICE,0,!(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_EVOLUTION||pvpSel==PVP_WW2||pvpSel==PVP_KNIVES)));
            if(gameMode==MODE_PRACTICE)add(RID_ALLWEAPONS,"ALL WEAPONS",g_set.practiceAllWeapons?"ON - WHOLE ARSENAL":"OFF - LOADOUT ONLY",KIND_TOGGLE);
            add(RID_DIFF, "DIFFICULTY", DIFF_NAMES[(int)difficulty], KIND_CHOICE);
            add(RID_HOSTILES, "HOSTILES", onoff(hostilesEnabled), KIND_TOGGLE,0,gameMode!=MODE_EXTRACTION);
            add(RID_DEPLOY, "DEPLOY", "", KIND_BUTTON);
            if(net.isHost()&&net.coop())add(RID_TRANSFER_HOST,"TRANSFER HOST AND LEAVE","NEXT CONNECTED PLAYER KEEPS THE LOBBY",KIND_BUTTON,0,hostHandoffSafe());
            add(RID_BACK, "BACK", "", KIND_BUTTON);
            break;
        case PG_MULTI: {
            add(RID_SKIN, "CHARACTER",gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?(net.preferredTeam()==1?"AXIS FIELD UNIFORM":"ALLIED INFANTRY UNIFORM"):skinName(g_set.skin), KIND_BUTTON,0,!(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2));
            add(RID_MODE, "GAME MODE", gameMode==MODE_DEATHMATCH?PVP_MODE_NAMES[clampInt(pvpSel,0,PVP_COUNT-1)]:MODE_NAMES[(int)gameMode], KIND_BUTTON);
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)add(RID_HUNTCLASS,"SURVIVOR CLASS",huntClassName(hunt.localClass),KIND_CHOICE);
            add(RID_MAP, "MAP", mapDisplayName((int)mapIndex), KIND_BUTTON,0,gameMode!=MODE_EXTRACTION && !(gameMode==MODE_DEATHMATCH && (pvpSel==PVP_CASTEL||pvpSel==PVP_TRAIN||(pvpFixedArenaMode(pvpSel)&&pvpSel!=PVP_DEATH_RACE))));

            if (gameMode==MODE_DEATHMATCH && pvpRulesForMap(mapIndex) && pvpSel!=PVP_HUNT&&pvpSel!=PVP_DEATH_RACE&&!net.active() && netChoice==0) add(RID_BOTS,"OFFLINE BOTS",std::to_string(pvpBotCount),KIND_CHOICE);
            if(gameMode==MODE_DEATHMATCH&&pvpFixedArenaMode(pvpSel)&&pvpSel!=PVP_DEATH_RACE)add(RID_WEAPON,"LOADOUT",pvpSel==PVP_CHRISTMAS?"SANTA: ALL GUNS / COOKIES: SNOWBALLS":pvpSel==PVP_SKYFALL?"FLINT-KNOCK + DROPKICK / SHRINKING DECK":pvpSel==PVP_DERBY?"N-CAR FFA / LAUNCHER CAP 2":"RPG-7 ONLY / UNLIMITED RESERVE",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)add(RID_WEAPON,"LOADOUT","FIXED BY HUNTER / SURVIVOR CLASS",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_PROP)add(RID_WEAPON,"LOADOUT","HUNTERS ARMED / PROPS: DECOY + 1 CHANGE",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLVE)add(RID_WEAPON,"LOADOUT","CLAWS + FORM ABILITY (G)",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_BLACKBOX)add(RID_WEAPON,"LOADOUT","NORMAL KIT / CARRIER: PISTOL ONLY",KIND_CHOICE,0,false);else if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CONVOY)add(RID_WEAPON,"LOADOUT","ESCORT: GUNS + CARS / AMBUSH: INFECTED CLAWS",KIND_CHOICE,0,false);
            else if (const auto* loadout=armory::activeLoadout(prog::g_prof.inventory))
                add(RID_ARSENAL,"LOADOUT",gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"WWII USES FACTION ARSENAL":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION USES LADDER":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_KNIVES?"KNIVES ONLY - NO FIREARMS":loadout->name,KIND_BUTTON);
            else add(RID_WEAPON, "START WEAPON", gameMode==MODE_DEATHMATCH&&pvpSel==PVP_WW2?"FACTION ARSENAL (1 / 2 / 3)":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION?"EVOLUTION LADDER":gameMode==MODE_DEATHMATCH&&pvpSel==PVP_KNIVES?"THROWING KNIVES ONLY":(startWeapon >= 0 ? std::string(WEAPONS[startWeapon].name) : std::string("RANDOM")), KIND_CHOICE,0,!(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_EVOLUTION||pvpSel==PVP_WW2||pvpSel==PVP_KNIVES)));
            if(gameMode==MODE_PRACTICE)add(RID_ALLWEAPONS,"ALL WEAPONS",g_set.practiceAllWeapons?"ON - WHOLE ARSENAL":"OFF - LOADOUT ONLY",KIND_TOGGLE);
            add(RID_DIFF, "DIFFICULTY", DIFF_NAMES[(int)difficulty], KIND_CHOICE);
            const bool castelSetup=gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_CASTEL||pvpSel==PVP_HUNT||pvpSel==PVP_TRAIN||pvpSel==PVP_JUGGERNAUT||pvpFixedArenaMode(pvpSel));
            add(RID_LANMODE, "LAN MODE", castelSetup||netMode!=0?"PVP VS PLAYERS":"CO-OP VS BOTS", KIND_CHOICE,0,gameMode!=MODE_EXTRACTION&&!castelSetup);
            if(netMode!=0 && gameMode!=MODE_ZOMBIE && gameMode!=MODE_EXTRACTION&&!(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)) {
                bool individual=gameMode==MODE_DEATHMATCH&&pvpIndividualMode(pvpSel);
                if(!individual)add(RID_TEAM,"YOUR TEAM",pvpTeamName(net.preferredTeam()==1?1:0,pvpSel),KIND_CHOICE);
            }
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_INFECTION)add(RID_INFECTION_CLASS,"CHOOSE YOUR INFECTED",infectionClassDef(infectionPreference).name,KIND_BUTTON);
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_INFECTION)add(RID_INFECTION_RESPAWNS,"ZOMBIE RESPAWNS",std::to_string(matchApplied.infectionRespawns)+" PER ZOMBIE",KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION)add(RID_EVO_RECON,"RECON GADGET",matchApplied.evolutionDogs?"DOGS - 3 PER LIFE / REACH TO REVEAL":"DRONES - CLASSIC SCAN",KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION)add(RID_EVO_CHAOS,"ARENA CHAOS",matchApplied.evolutionChaos?"ON - GRAVITY / LAUNCH PADS / OVERCLOCK":"OFF - CLASSIC EVOLUTION",KIND_TOGGLE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CHRISTMAS)add(RID_CHRISTMAS_STAGES,"CHRISTMAS STAGES",christmasStageSelectionName(matchApplied.christmasStageSelection),KIND_CHOICE,0,!net.active()||net.isHost());
            if(gameMode==MODE_DEATHMATCH)for(int i=0;i<hostcfg::toggleCount();i++){const auto& def=hostcfg::toggles()[i];if(def.teamModesOnly&&pvpIndividualMode(pvpSel))continue;if(!strncmp(def.key,"inf_",4)&&pvpSel!=PVP_INFECTION)continue;add(RID_HOSTCFG0+i,def.label,hostcfg::valueName(def,hostcfg::get(def,matchApplied)),KIND_CHOICE,0,!net.active()||net.isHost());}   // host-config registry rows (host_config.h)
            if(gameMode==MODE_DEATHMATCH)for(int b=0;b<mutators::COUNT;b++){const bool on=(matchApplied.mutatorMask&(1<<b))!=0;const char* why=mutators::blockedReason(pvpSel,b,matchApplied.mutatorMask);add(RID_MUT0+b,mutators::label(b),!matchApplied.mutatorsEnabled?"MUTATORS OFF":why[0]?why:on?"ON":"OFF",KIND_TOGGLE,0,(!net.active()||net.isHost())&&matchApplied.mutatorsEnabled&&!why[0]);}   // mutator rows, host-selected (docs/MUTATORS.md)
            if(gameMode==MODE_DEATHMATCH)add(RID_CHAOSROLL,"ROLL CHAOS MUTATORS",mutators::maskLabel(mutators::activeMask(matchApplied,pvpSel)).empty()?"NONE":mutators::maskLabel(mutators::activeMask(matchApplied,pvpSel)),KIND_BUTTON,0,(!net.active()||net.isHost())&&matchApplied.mutatorsEnabled);
            add(RID_MATCHSET,"MATCH RULES",net.isHost()?"HOST CONTROLS":"VIEW HOST SETTINGS",KIND_BUTTON);
            if(gameMode==MODE_DEATHMATCH&&pvpSel!=PVP_HUNT)add(RID_BOTS,"BOTS",std::to_string(pvpBotCount),KIND_CHOICE,0,net.isHost());
            add(RID_LOBBYNAME, "LOBBY NAME", lobbyName.empty() ? lobbyDefaultName(playerName) : lobbyName, KIND_TEXT, 0, netChoice == 1);
            const auto hostAddress=net.lanAddress();
            add(RID_DEPLOY, "DEPLOY",hostAddress.empty()?"":"LAN "+hostAddress,KIND_BUTTON);
            add(RID_BACK, "BACK", "", KIND_BUTTON);
            break;
        }
        case PG_QUICK:
            for(int m=0;m<PVP_COUNT;m++)if(menuQuickMode(m))add(RID_QMODE0+m,PVP_MODE_NAMES[m],onoff((g_set.quickModes>>m&1)!=0),KIND_TOGGLE);
            for(int map=0;map<mapDefCount()&&map<64;map++)if(!mapDef(map).hidden)add(RID_QMAP0+map,mapDisplayName(map),onoff((g_set.quickMaps>>map&1)!=0),KIND_TOGGLE);
            add(RID_DIFF,"DIFFICULTY",DIFF_NAMES[(int)difficulty],KIND_CHOICE);
            add(RID_QBOTS,"BOTS",std::to_string(clampInt(pvpBotCount?pvpBotCount:5,1,7)),KIND_CHOICE);
            add(RID_QCHAOS,"CHAOS PLAYLIST",matchApplied.chaosPlaylist?"ON - ROLLS 1-2 MUTATORS":"OFF",KIND_TOGGLE);
            add(RID_QSTART,"START MATCH","",KIND_BUTTON);
            add(RID_BACK,"BACK","",KIND_BUTTON);
            break;
        case PG_OPERATORS:
            for(int i=0;i<SKIN_COUNT;i++)add(RID_OPERATOR0+i,skinName(i),g_set.skin==i?"EQUIPPED":"",KIND_BUTTON);
            break;
        case PG_MAIN:
            add(RID_QUICK,"QUICK PLAY","Tick modes and maps, then start with bots",KIND_BUTTON);
            add(RID_PLAY,"CUSTOM MATCH","Every mode, map and rule",KIND_BUTTON);
            { const auto shelf=menuShelfEntries();
              for(int i=0;i<(int)shelf.size()&&i<11;i++)
                  add(RID_SHELF0+i,((shelf[i].favorite?"FAV ":"")+shelfModeName(shelf[i].match)).c_str(),
                      mapDisplayName(shelf[i].map),KIND_BUTTON); }
            add(RID_CAMPAIGN,"CAMPAIGN / EXTRACTION","Blackwater Quarantine, solo or co-op",KIND_BUTTON);
            add(RID_SURVIVAL,"SURVIVAL","Enemy waves and field contracts",KIND_BUTTON);
            add(RID_ZOMBIE,"ZOMBIE","Infected, upgrades and boss rounds",KIND_BUTTON);
            add(RID_TRAINING,"TRAINING","Guided course: movement, shooting and loadouts",KIND_BUTTON);
            if(runCheckpointAvailable())add(RID_CHECKPOINT_LOAD,"RESUME SAVED RUN","Restore the last saved wave intermission",KIND_BUTTON);
            add(RID_QUIT,"QUIT","Return to desktop",KIND_BUTTON);
            break;
        default:
            break;   // settings handled above; PROFILE and the server browser are built in menu_screens.cpp
    }
}

void Game::menuGo(int page) {
    mu.page = page;
    mu.scroll=0; mu.wheel=0;
    mu.capturing = false;
    if (state == ST_MENU && page != PG_ARSENAL) menuSync(false);
}

void Game::menuSetRole(int role) {
    if (gameMode == MODE_DEATHMATCH && pvpSel == PVP_INFECTION) {
        netMode = 1; pvpBotCount = 0;
        if (!infectionMapSupported(mapIndex)) mapIndex = MAP_NIGHT;
    }
    if(gameMode==MODE_DEATHMATCH&&pvpFixedArenaMode(pvpSel)){netMode=1;if(mapIndex!=(menuFixedArenaMap(pvpSel,mapIndex))){mapIndex=menuFixedArenaMap(pvpSel,mapIndex);buildLevel();}}
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_JUGGERNAUT){netMode=1;const auto* rules=pvpRulesForMap(mapIndex);if(!rules||!rules->supports(pvpSel))mapIndex=(MapId)menuJuggernautMap();}
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT){netMode=1;if(!huntMapFor(mapIndex))mapIndex=(MapId)huntDefaultMap();}
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CASTEL){netMode=1;mapIndex=woodenPalaceMapId();}
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_TRAIN){netMode=1;mapIndex=trainMapId();}
    net.setLocalSkin(g_set.skin);
    netChoice = role;
    if(role==1&&net.isHost()) {
        // keep the open session, but apply the current choice: lobbyHostSync alone keeps the old co-op flag
        net.configureSession(mapIndex,(gameMode==MODE_ZOMBIE||gameMode==MODE_EXTRACTION)||netMode==0,gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,state!=ST_MENU,matchApplied);
        lobbyHostSync(true);
        return;
    }
    net.leave();
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    netAutoDeploy = false;
    if (role == 1) {
        const bool hosted=net.host(LOBBY_PORT,(gameMode==MODE_ZOMBIE || gameMode==MODE_EXTRACTION) || netMode==0,mapIndex,playerName);
        if (hosted) {
            lobbyHostSync(true);
            const auto address=net.lanAddress();
            menuNotice=address.empty()?"LAN LOBBY OPEN":"LAN LOBBY OPEN / JOIN AT "+address;
        } else menuNotice=net.statusText();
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
    gfxQuality = graphicsVeryLow() ? 0 : clampInt(g_set.quality, 0, 3);
    autoScale = g_set.autoScale;
    renderScale = g_set.renderScale;   // G14
    govFail = 1.1f;
    if (hdc && glrc) {
        if(gfxVeryLowApplied != graphicsVeryLow()) reloadBaseMaterials();
        applyGfxQuality();
    }
}

void Game::menuAdjust(int id, int dir) {
    if (dir == 0) return;
    if(net.active()&&!net.isHost()&&(id==RID_MODE||id==RID_DIFF||id==RID_LANMODE||id==RID_BOTS))return;
    auto rehost = [&]() {
        if(gameMode==MODE_DEATHMATCH&&pvpFixedArenaMode(pvpSel)){netMode=1;mapIndex=menuFixedArenaMap(pvpSel,mapIndex);}
        if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_JUGGERNAUT)netMode=1;
        if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT){netMode=1;if(!huntMapFor(mapIndex))mapIndex=(MapId)huntDefaultMap();}
        if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CASTEL){netMode=1;mapIndex=woodenPalaceMapId();}
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_TRAIN){netMode=1;mapIndex=trainMapId();}
        if(net.isHost())net.configureSession(mapIndex,(gameMode==MODE_ZOMBIE||gameMode==MODE_EXTRACTION)||netMode==0,gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,false,matchApplied);
    };
    if(id>=RID_MUT0&&id<RID_MUT0+mutators::COUNT){
        // Host-selected mutator: blocked combos refuse with the reason, the
        // selection persists and rehost() syncs the mask to clients (HC1).
        const int bit=id-RID_MUT0;
        if(state==ST_MENU&&gameMode==MODE_DEATHMATCH&&(!net.active()||net.isHost())&&matchApplied.mutatorsEnabled){
            const bool turningOn=!(matchApplied.mutatorMask&(1<<bit));
            const char* why=turningOn?mutators::blockedReason(pvpSel,bit,matchApplied.mutatorMask):"";
            if(why[0]){menuNotice=why;menuNoticeT=3.5f;}
            else{
                matchApplied.mutatorMask^=(1<<bit);
                matchApplied.mutatorMask=mutators::sanitizeMask(pvpSel,matchApplied.mutatorMask);
                mutators::applyDerived(matchApplied,pvpSel);
                matchDraft=matchApplied;
                hostcfg::capturePrefs(matchApplied,g_set.hostTogglePrefs);g_setDirty=true;menuSaveSettings();
                rehost();
            }
        }
        if(!mute)audio.play(SND_UI_CLICK,.5f);return;
    }
    if(id==RID_QCHAOS){
        matchApplied.chaosPlaylist=!matchApplied.chaosPlaylist;
        if(!matchApplied.chaosPlaylist){matchApplied.mutatorMask=0;chaosMatch=false;mutators::applyDerived(matchApplied,pvpSel);}   // Chaos OFF clears the rolled mask + derived rules
        matchDraft=matchApplied;
        hostcfg::capturePrefs(matchApplied,g_set.hostTogglePrefs);g_setDirty=true;menuSaveSettings();
        if(!mute)audio.play(SND_UI_CLICK,.5f);return;
    }
    if(id>=RID_HOSTCFG0&&id<RID_HOSTCFG0+hostcfg::toggleCount()){
        // Host-config toggle (host_config.h): host/offline cycles it, the choice persists as
        // the host preference and rehost() syncs it to clients in the LCFG HC1 token.
        if(state==ST_MENU&&gameMode==MODE_DEATHMATCH&&(!net.active()||net.isHost())){
            hostcfg::cycle(hostcfg::toggles()[id-RID_HOSTCFG0],matchApplied,dir);
            if(!strcmp(hostcfg::toggles()[id-RID_HOSTCFG0].key,"chaos_playlist")&&!matchApplied.chaosPlaylist){matchApplied.mutatorMask=0;chaosMatch=false;mutators::applyDerived(matchApplied,pvpSel);}   // Chaos OFF clears the rolled mask + derived rules (manual mask untouched by other toggles)
            matchDraft=matchApplied;
            hostcfg::capturePrefs(matchApplied,g_set.hostTogglePrefs);g_setDirty=true;menuSaveSettings();
            rehost();
        }
        if(!mute)audio.play(SND_UI_CLICK,.5f);return;
    }
    bool click = true;
    switch (id) {
        case RID_MODE: { int oldMap=mapIndex; gameMode = (GameMode)(((int)gameMode + dir + MODE_COUNT) % MODE_COUNT);
            if(gameMode==MODE_EXTRACTION){extern int extractionMapId();mapIndex=extractionMapId();netMode=0;hostilesEnabled=true;}
            else {extern int extractionMapId();if(mapIndex==extractionMapId())mapIndex=0;}
            if(gameMode==MODE_DEATHMATCH && pvpSel==PVP_WW2 && mapIndex!=woodenPalaceMapId())mapIndex=worldWarMapId();
            if(gameMode==MODE_DEATHMATCH && pvpSel==PVP_CASTEL)mapIndex=woodenPalaceMapId();
            if(gameMode==MODE_DEATHMATCH && pvpSel==PVP_TRAIN)mapIndex=trainMapId();
            if(gameMode==MODE_DEATHMATCH && pvpFixedArenaMode(pvpSel))mapIndex=(MapId)menuFixedArenaMap(pvpSel,mapIndex);
            if(gameMode!=MODE_EXTRACTION&&!menuMapAllowed(mapIndex,gameMode,pvpSel)) {
                mapIndex=0;
                for(int m=0;m<mapDefCount();m++)if(menuMapAllowed(m,gameMode,pvpSel)){mapIndex=(MapId)m;break;}
            }
            if(mapIndex!=oldMap)buildLevel(); rehost(); break; }
        case RID_WEAPON:
            if(gameMode==MODE_DEATHMATCH&&pvpFixedArenaMode(pvpSel))break;
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT)break;
            if (armory::activeLoadout(prog::g_prof.inventory)) { menuNotice="ACTIVE LOADOUT CONTROLS YOUR WEAPONS - OPEN LOADOUTS"; menuNoticeT=4; break; }
            if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_JUGGERNAUT){startWeapon=(startWeapon+1+dir+WEAPON_COUNT+1)%(WEAPON_COUNT+1)-1;break;}
            if (startWeapon >= 0 && !operatorCanUseWeapon(startWeapon,g_set.skin)) startWeapon=-1;
            if(dir>0) startWeapon=startWeapon<0 ? W_M4 : (startWeapon==signatureWeapon(g_set.skin)?-1:nextOperatorWeapon(startWeapon,1,g_set.skin));
            else startWeapon=startWeapon<0 ? signatureWeapon(g_set.skin) : (startWeapon==W_M4?-1:nextOperatorWeapon(startWeapon,-1,g_set.skin));
            g_set.primary=startWeapon; g_setDirty=true; break;
        case RID_DIFF: difficulty = (Difficulty)(((int)difficulty + dir + DIFF_COUNT) % DIFF_COUNT); break;
        case RID_HOSTILES: if(gameMode==MODE_EXTRACTION)break;hostilesEnabled = !hostilesEnabled; break;
        case RID_LANMODE:
            if(gameMode==MODE_EXTRACTION)break;
            if(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_HUNT||pvpSel==PVP_INFECTION)){netMode=1;if(net.isHost()&&(net.coop()||net.netMap()!=mapIndex))rehost();break;}
            if(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_CASTEL||pvpSel==PVP_TRAIN||pvpSel==PVP_JUGGERNAUT||pvpFixedArenaMode(pvpSel))){if(netMode!=1||(net.isHost()&&net.coop())){netMode=1;rehost();}break;}
            netMode = 1 - netMode; rehost(); break;
        case RID_TEAM:
            if(gameMode==MODE_DEATHMATCH&&(pvpSel==PVP_HUNT||pvpIndividualMode(pvpSel)))break;
            if(net.setPreferredTeam(net.preferredTeam()==1?0:1)) { menuNotice="YOUR TEAM: "+std::string(pvpTeamName(net.preferredTeam()==1?1:0,pvpSel))+" - LOCKED WHEN THE MATCH STARTS";menuNoticeT=4; }
            break;
        case RID_HUNTCLASS:hunt.localClass=(hunt.localClass+dir+HUNT_CLASS_COUNT)%HUNT_CLASS_COUNT;break;
        case RID_INFECTION_CLASS: break; // Selection is confirmed in the portrait picker.
        case RID_EVO_RECON:
            if(state==ST_MENU&&gameMode==MODE_DEATHMATCH&&pvpSel==PVP_EVOLUTION&&(!net.active()||net.isHost())){
                matchApplied.evolutionDogs=!matchApplied.evolutionDogs;matchDraft=matchApplied;rehost();
            }break;
        case RID_EVO_CHAOS:
            if((!net.active()||net.isHost())&&state==ST_MENU){
                matchApplied.evolutionChaos=!matchApplied.evolutionChaos;matchDraft=matchApplied;rehost();
            }
            break;
        case RID_CHRISTMAS_STAGES:
            if(state==ST_MENU&&gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CHRISTMAS&&(!net.active()||net.isHost())){
                matchApplied.christmasStageSelection=(matchApplied.christmasStageSelection+1+dir+4)%4-1;
                matchDraft=matchApplied;rehost();
            }
            break;
        case RID_INFECTION_RESPAWNS:
            if(state==ST_MENU&&gameMode==MODE_DEATHMATCH&&pvpSel==PVP_INFECTION&&(!net.active()||net.isHost())){
                const int choices=INFECTION_MAX_RESPAWNS+1;
                matchApplied.infectionRespawns=(matchApplied.infectionRespawns+dir+choices)%choices;
                matchDraft=matchApplied;rehost();
            }
            break;
        case RID_DROPKICK: break;   // retired row id; host-config rows are RID_HOSTCFG0+i (handled above the switch)
        case RID_ALLWEAPONS: g_set.practiceAllWeapons = !g_set.practiceAllWeapons; g_setDirty = true; break;
        case RID_BOTS:{const int cap=std::min(7,matchset::botCap(matchApplied.maxPlayers,msHumanCount()));pvpBotCount=(std::min(pvpBotCount,cap)+dir+cap+1)%(cap+1);botRosterCustom=false;break;}
        case RID_INVERT: g_set.invertY = !g_set.invertY; g_setDirty = true; break;
        case RID_DISPLAYMODE:
            if(hwnd)toggleFullscreen();else g_set.fullscreen=!g_set.fullscreen;
            g_setDirty=true;
            break;
        case RID_QUALITY: {
            const int level=g_set.veryLow?0:g_set.quality+1;
            const int next=(level+dir+5)%5;
            g_set.veryLow=next==0;g_set.quality=std::max(0,next-1);
            if(g_set.veryLow)settingsApplyPreset(4);
            g_setDirty=true;applyVideoSettings();break;
        }
        case RID_VMPRESET: settingsSetVmPreset((g_set.vmPreset + dir + VMPRESET_COUNT) % VMPRESET_COUNT); break;
        case RID_AUTOSCALE: g_set.autoScale = !g_set.autoScale; g_setDirty = true; applyVideoSettings(); break;
        case RID_RAWINPUT: g_set.rawInput = !g_set.rawInput; g_setDirty = true; break;
        case RID_ADSTOG: g_set.adsToggle = !g_set.adsToggle; g_setDirty = true; adsLatch = false; break;
        case RID_CROUCHTOG: g_set.crouchToggle = !g_set.crouchToggle; g_setDirty = true; crouchLatch = false; break;
        case RID_SPRINTTOG: g_set.sprintToggle = !g_set.sprintToggle; g_setDirty = true; sprintLatch = false; break;
        case RID_AUTOTAC: g_set.autoTacSprint = !g_set.autoTacSprint; g_setDirty = true; break;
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
        case RID_REDUCEMOTION: g_set.reduceMotion = !g_set.reduceMotion; g_setDirty = true; break;
        case RID_HUDPRESET: { int cur=settingsHudPresetIndex(); settingsApplyHudPreset(cur<0?(dir>0?0:HUDPRESET_COUNT-1):(cur+dir+HUDPRESET_COUNT)%HUDPRESET_COUNT); break; }
        case RID_HUDMINIMAP: g_set.hudMinimap = !g_set.hudMinimap; g_setDirty = true; break;
        case RID_MINISHAPE: g_set.minimapShape = 1 - g_set.minimapShape; g_setDirty = true; break;
        case RID_MINIROTATE: g_set.minimapRotate = !g_set.minimapRotate; g_setDirty = true; break;
        case RID_HUDCOMPASS: g_set.hudCompass = !g_set.hudCompass; g_setDirty = true; break;
        case RID_HUDFEED: g_set.hudKillFeed = !g_set.hudKillFeed; g_setDirty = true; break;
        case RID_HUDNAMES: g_set.hudNameplates = !g_set.hudNameplates; g_setDirty = true; break;
        case RID_HUDHITS: g_set.hudHitmarkers = !g_set.hudHitmarkers; g_setDirty = true; break;
        case RID_HUDSTREAKS: g_set.hudStreakList = !g_set.hudStreakList; g_setDirty = true; break;
        case RID_COLORBLIND: g_set.colorblind = (g_set.colorblind + dir + uitheme::CB_COUNT) % uitheme::CB_COUNT; g_setDirty = true; break;
        case RID_PADVIBE: g_pad.vibration = !g_pad.vibration; g_setDirty = s_padDirty = true; break;
        case RID_PADINVERT: g_pad.invertY = !g_pad.invertY; g_setDirty = s_padDirty = true; break;
        case RID_QBOTS: pvpBotCount = (clampInt(pvpBotCount?pvpBotCount:5,1,7) - 1 + dir + 7) % 7 + 1; botRosterCustom = false; break;
        case RID_AUTORELOAD: g_set.autoReload = !g_set.autoReload; g_setDirty = true; break;
        case RID_AUTOUPGRADE: g_set.autoUpgrade = !g_set.autoUpgrade; g_setDirty = true; break;
        case RID_SKIN:
            mu.infectedChoosing=false;
            if(gameMode==MODE_EXTRACTION&&state!=ST_MENU)break;
            g_set.skin = (g_set.skin + dir + SKIN_COUNT) % SKIN_COUNT;
            g_setDirty = true;
            menuNotice = "CHARACTER: " + std::string(skinName(g_set.skin)) + " - OTHER PLAYERS SEE THIS LOOK";
            menuNoticeT = 4.0f;
            break;
        default: {
            // Left/right on a mode card or shelf row stars/unstars that match
            // (current map for cards, the row's own map for shelf rows).
            if (id >= RID_SHELF0 && id < RID_SHELF0 + 11) {
                const auto shelf = menuShelfEntries();
                const int i = id - RID_SHELF0;
                if (i < (int)shelf.size()) {
                    const bool fav = settingsToggleFavoriteMatch(shelf[i].match.kind, shelf[i].match.mode, shelf[i].match.mapKey);
                    menuNotice = std::string(fav ? "FAVOURITE: " : "UNSTARRED: ") + shelfModeName(shelf[i].match);
                    menuNoticeT = 3; menuSaveSettings();
                }
                break;
            }
            if ((id >= 500 && id < 500 + PVP_COUNT) || (id >= RID_MODE0 && id < RID_MODE0 + MODE_COUNT)) {
                const int kind = id >= 500 ? 1 : 0;
                const int mode = kind ? id - 500 : id - RID_MODE0;
                if (kind == 0 && mode == MODE_DEATHMATCH) break;
                int map = mapIndex;
                if (!menuMapAllowed(map, kind ? MODE_DEATHMATCH : mode, kind ? mode : 0)) {
                    map = -1;
                    for (int m = 0; m < mapDefCount(); m++)
                        if (!mapDef(m).hidden && menuMapAllowed(m, kind ? MODE_DEATHMATCH : mode, kind ? mode : 0)) { map = m; break; }
                }
                if (map >= 0) {
                    const bool fav = settingsToggleFavoriteMatch(kind, mode, mapDef(map).key);
                    menuNotice = std::string(fav ? "FAVOURITE: " : "UNSTARRED: ") +
                                 (kind ? PVP_MODE_NAMES[mode] : MODE_NAMES[mode]) + " / " + mapDisplayName(map);
                    menuNoticeT = 3; menuSaveSettings();
                }
                break;
            }
            if (id >= RID_QMODE0 && id < RID_QMODE0 + PVP_COUNT) { g_set.quickModes ^= 1u << (id - RID_QMODE0); g_setDirty = true; break; }
            if (id >= RID_QMAP0 && id < RID_QMAP0 + 64) { g_set.quickMaps ^= 1ull << (id - RID_QMAP0); g_setDirty = true; break; }
            if (id >= RID_PADBTN0 && id < RID_PADBTN0 + MENU_PAD_SLOTS) {
                unsigned short* slot = padSlot(id - RID_PADBTN0);
                const unsigned short next = PAD_MASKS[(padMaskIndex(*slot) + dir + PAD_MASK_COUNT) % PAD_MASK_COUNT];
                for (int i = 0; i < MENU_PAD_SLOTS; i++) if (padSlot(i) != slot && *padSlot(i) == next) *padSlot(i) = *slot;   // swap, never double bind
                *slot = next; g_setDirty = s_padDirty = true; break;
            }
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
    if(net.active()&&!net.isHost()&&(id==RID_MODE||id==RID_MAP||id==RID_LANMODE||(id>=500&&id<500+PVP_COUNT)||(id>=RID_MODE0&&id<RID_MODE0+MODE_COUNT)||(id>=RID_MAP0&&id<RID_MAP0+mapDefCount())))return;
    if(id>=500&&id<500+PVP_COUNT) {
        if(pvpModeRemoved(id-500))return;   // tombstoned modes have no card and cannot be activated
        if(!newmodes::enabled(matchApplied,id-500)){menuNotice="HOST DISABLED THIS MODE (HOST CONFIG)";menuNoticeT=4;snd(SND_UI,.4f);return;}
        const bool newRiot=pvpFixedArenaMode(id-500)&&(gameMode!=MODE_DEATHMATCH||pvpSel!=id-500);
        pvpSel=id-500;gameMode=MODE_DEATHMATCH;netMode=1;
        if (pvpSel == PVP_INFECTION) { mapIndex = MAP_NIGHT; if(pvpBotCount==0)pvpBotCount=3; } // bot fill pads a small lobby; host can set BOTS to 0
        else if(pvpSel==PVP_HUNT){mapIndex=(MapId)huntDefaultMap();pvpBotCount=0;}
        else if(pvpSel==PVP_PROP){mapIndex=(MapId)huntDefaultMap();if(pvpBotCount==0)pvpBotCount=4;}
        else if(pvpSel==PVP_JUGGERNAUT)mapIndex=(MapId)menuJuggernautMap();
        else if(pvpFixedArenaMode(pvpSel)){mapIndex=(MapId)menuFixedArenaMap(pvpSel,mapIndex);if(newRiot&&pvpSel!=PVP_DEATH_RACE&&!net.active()&&netChoice==0)pvpBotCount=std::max(3,pvpBotCount);}
        else if(pvpSel==PVP_CASTEL)mapIndex=woodenPalaceMapId();
        else if(pvpSel==PVP_TRAIN)mapIndex=trainMapId();
        else if(pvpSel==PVP_WW2)mapIndex=worldWarMapId();
        else { const auto* r=pvpRulesForMap(mapIndex);if(!r||!r->supports(pvpSel))for(int m=0;m<mapDefCount();m++){const auto* c=pvpRulesForMap(m);if(!mapDef(m).hidden&&c&&c->supports(pvpSel)){mapIndex=m;break;}} }
        buildLevel();if(net.isHost())menuSetRole(1);menuPicked(mu.modeReturn);snd(SND_UI_CLICK,.6f);return;
    }
    if(id>=RID_MODE0 && id<RID_MODE0+MODE_COUNT) {
        int mode=id-RID_MODE0;
        menuAdjust(RID_MODE,(mode-(int)gameMode+MODE_COUNT)%MODE_COUNT);
        menuPicked(mu.modeReturn); snd(SND_UI_CLICK,.6f); return;
    }
    if(id>=RID_MAP0 && id<RID_MAP0+mapDefCount()) {
        int map=id-RID_MAP0;
        if(!menuMapAllowed(map,gameMode,pvpSel))return;
        mapIndex=map; buildLevel();
        if(net.isHost())menuSetRole(1);
        menuPicked(mu.mapReturn); snd(SND_UI_CLICK,.6f); return;
    }
    if (id >= RID_KEY0 && id < RID_KEY0 + ACT_COUNT) {
        mu.capturing = true;
        mu.pendingVk = 0;
        mu.capRow = id;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    if (id >= RID_SHELF0 && id < RID_SHELF0 + 11) {
        const auto shelf = menuShelfEntries();
        const int i = id - RID_SHELF0;
        if (i >= (int)shelf.size()) return;
        const auto entry = shelf[i];
        netChoice = 0; net.leave(); netAutoDeploy = false;
        if (entry.match.kind == 1) {
            pvpSel = pvpSanitizeMode(entry.match.mode); gameMode = MODE_DEATHMATCH; netMode = 1;
            if (pvpSel == PVP_INFECTION && pvpBotCount == 0) pvpBotCount = 3;
            if (pvpSel == PVP_HUNT) pvpBotCount = 0;
        } else if (entry.match.mode != (int)gameMode) {
            menuAdjust(RID_MODE, (entry.match.mode - (int)gameMode + MODE_COUNT) % MODE_COUNT);
        }
        mapIndex = (MapId)entry.map; buildLevel();
        mu.modeReturn = PG_PLAY;
        menuGo(PG_PLAY); menuFocus(RID_DEPLOY); snd(SND_UI_CLICK, .6f);
        return;
    }
    if (id >= RID_REJOIN0 && id < RID_REJOIN0 + 3) {
        const int i = id - RID_REJOIN0;
        if (i >= g_set.lastHostCount) return;
        const RecentHost host = g_set.lastHosts[i];
        const std::string addr = host.ip + (host.port != LOBBY_PORT ? ":" + std::to_string(host.port) : std::string());
        if (host.locked) {
            lobbyOpen();                 // browser + password prompt; no password is ever stored
            lobbyAddr = addr;            // prefill Direct IP too
            lobbyPwOpen = true; lobbyPwText.clear(); lobbyPwIp = host.ip; lobbyPwPort = host.port;
            menuFocus(RID_SCREEN0 + 8);  // SC_PASSWORD in menu_screens.cpp
        } else {
            lobbyAddr = addr;
            lobbyJoin(host.ip, host.port);
        }
        snd(SND_UI_CLICK, .6f);
        return;
    }
    // I10: the pause menu asks before anything destructive
    static bool s_confirmed = false;   // set while the YES button re-runs the action
    if (pauseMenuOpen() && !mu.confirm && !s_confirmed && (id == RID_RESTART || id == RID_TOMENU || id == RID_QUITDESK)) {
        mu.confirm = id; mu.row = 1; mu.pageT = 0; mu.selY = -1;
        menuNotice = id == RID_RESTART ? "RESTART? THE CURRENT MATCH IS LOST" : (id == RID_TOMENU ? "LEAVE? THE CURRENT MATCH IS LOST" : "QUIT? THE CURRENT MATCH IS LOST");
        menuNoticeT = 6.0f;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    if (id == RID_CONFIRM_NO) {
        int c = mu.confirm; mu.confirm = 0; mu.row = 0; mu.pageT = 0; mu.selY = -1;
        std::vector<MenuRow> choices; menuBuildRows(choices);
        for(int i=0;i<(int)choices.size();i++)if(choices[i].id==c){mu.row=i;break;}
        menuNoticeT = 0.0f;
        snd(SND_UI_CLICK, 0.5f);
        return;
    }
    if (id == RID_CONFIRM_YES) { int c = mu.confirm; mu.confirm = 0; s_confirmed = true; menuActivate(c); s_confirmed = false; return; }
    switch (id) {
        case RID_MODE:
            mu.modeReturn=mu.page; menuOpenPicker(PG_MODES); menuFocus(gameMode==MODE_DEATHMATCH?500+pvpSel:RID_MODE0+(int)gameMode);
            snd(SND_UI_CLICK,.5f); break;
        case RID_MAP:
            if(gameMode==MODE_EXTRACTION || (gameMode==MODE_DEATHMATCH && (pvpSel==PVP_CASTEL||pvpSel==PVP_TRAIN||(pvpFixedArenaMode(pvpSel)&&pvpSel!=PVP_DEATH_RACE))))break;
            mu.mapReturn=mu.page; menuOpenPicker(PG_MAPS); menuFocus(RID_MAP0+mapIndex);
            snd(SND_UI_CLICK,.5f); break;
        case RID_INFECTION_CLASS:
            mu.operatorChoosing=true;mu.infectedChoosing=true;mu.operatorChoice=infectionPreference;
            snd(SND_UI_CLICK,.5f);return;
        case RID_SKIN:
            mu.infectedChoosing=false;
            if(gameMode==MODE_EXTRACTION&&state!=ST_MENU){menuNotice="CHOOSE YOUR OPERATOR BEFORE DEPLOYMENT";menuNoticeT=3;return;}
            mu.operatorChoosing = true; mu.operatorChoice = g_set.skin;
            snd(SND_UI_CLICK, .5f);
            return;
        case RID_QUICK:
            netChoice = 0; net.leave(); netAutoDeploy = false;
            menuGo(PG_QUICK); menuFocus(RID_QSTART); snd(SND_UI_CLICK, 0.6f); break;
        case RID_CHAOSROLL: {
            // Host rolls 1-2 curated mutators for the chosen mode; clients
            // receive the mask via configureSession (HC1) before deploy.
            if((!net.active()||net.isHost())&&matchApplied.mutatorsEnabled){
                matchApplied.mutatorMask=mutators::rollChaosMask((unsigned)GetTickCount()^0xC0FFEEu,pvpSel,true);
                mutators::applyDerived(matchApplied,pvpSel);
                matchDraft=matchApplied;chaosMatch=true;
                {const auto prevMask=g_set.hostTogglePrefs.find("mutator_mask");const int keep=prevMask==g_set.hostTogglePrefs.end()?0:prevMask->second;
                 hostcfg::capturePrefs(matchApplied,g_set.hostTogglePrefs);g_set.hostTogglePrefs["mutator_mask"]=keep;}   // rolled mask is match-only, never the persisted host pref
                g_setDirty=true;menuSaveSettings();
                if(net.isHost())net.configureSession(mapIndex,net.coop(),0,gameMode,pvpSel,difficulty,pvpBotCount,false,matchApplied);
                menuNotice=matchApplied.mutatorMask?("CHAOS: "+mutators::maskLabel(matchApplied.mutatorMask)):"CHAOS: NO MUTATORS FOR THIS MODE";
                menuNoticeT=4;
            }
            snd(SND_UI_CLICK,.5f);break;
        }
        case RID_QSTART: {
            int mode = 0, map = 0;
            if (!menuQuickPick((unsigned)GetTickCount(), mode, map)) { menuNotice = "TICK A MODE THAT CAN PLAY ON ONE OF THE TICKED MAPS"; menuNoticeT = 4; snd(SND_UI, .4f); break; }
            net.leave(); netChoice = 0; netAutoDeploy = false;
            gameMode = MODE_DEATHMATCH; pvpSel = mode; netMode = 1; mapIndex = (MapId)map;
            // Chaos Playlist (default OFF): roll 1-2 curated mutators for
            // the rolled mode. Removed modes are never picked (menuQuickMode).
            const bool staleChaos=chaosMatch;
            chaosMatch=matchApplied.chaosPlaylist&&matchApplied.mutatorsEnabled;
            if(chaosMatch){matchApplied.mutatorMask=mutators::rollChaosMask((unsigned)GetTickCount()^0xBEEFu,mode,true);
                menuNotice=matchApplied.mutatorMask?("CHAOS: "+mutators::maskLabel(matchApplied.mutatorMask)):"CHAOS: NO MUTATORS FOR THIS MODE";menuNoticeT=4;}
            else { if(staleChaos)matchApplied.mutatorMask=0; chaosMatch=false; mutators::applyDerived(matchApplied,mode); }   // no chaos: a stale rolled mask never leaks into a manual match (host-picked mask stands)
            pvpBotCount = clampInt(pvpBotCount ? pvpBotCount : 5, 1, 7);
            menuSaveSettings();
            deploy();
            break;
        }
        case RID_CAMPAIGN: case RID_SURVIVAL: case RID_ZOMBIE: {
            netChoice = 0; net.leave(); netAutoDeploy = false;
            const int mode = id == RID_CAMPAIGN ? MODE_EXTRACTION : id == RID_SURVIVAL ? MODE_SURVIVAL : MODE_ZOMBIE;
            if (mode != (int)gameMode) menuAdjust(RID_MODE, (mode - (int)gameMode + MODE_COUNT) % MODE_COUNT);
            menuGo(PG_PLAY); menuFocus(RID_DEPLOY); snd(SND_UI_CLICK, 0.6f);
            break;
        }
        case RID_TRAINING: {
            const MapDef* course = mapDefByKey("tutorial");
            if (!course) break;
            netChoice = 0; net.leave(); netAutoDeploy = false;
            s_beforeTrainingMode = (int)gameMode; s_beforeTrainingMap = (int)mapIndex;
            gameMode = MODE_PRACTICE; mapIndex = (MapId)course->id;
            menuSaveSettings();
            snd(SND_UI_CLICK, 0.6f);
            deploy();
            break;
        }
        case RID_PLAY:
            netChoice = 0; net.leave(); netAutoDeploy = false;
            mu.modeReturn=PG_PLAY;
            menuGo(PG_MODES); menuFocus(gameMode==MODE_DEATHMATCH?500+pvpSel:RID_MODE0+(int)gameMode);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_SCOREBOARD:
            mu.pausePage=3;snd(SND_UI_CLICK,.5f);break;
        case RID_ARSENAL:
            armoryOpen(mu.page);
            snd(SND_UI_CLICK, 0.6f);
            break;
        case RID_HOST:
            menuGo(PG_MULTI); menuSetRole(1); snd(SND_UI_CLICK,.6f); break;
        case RID_JOIN:
            menuSetRole(2); snd(SND_UI_CLICK,.6f); break;
        case RID_DIRECTIP:
            menuSetRole(2); menuFocus(RID_SCREEN0); snd(SND_UI_CLICK,.6f); break;
        case RID_SETTINGS:
            if (pauseMenuOpen()) { mu.pausePage = 1; mu.row = 0; mu.scroll=0; mu.pageT = 0; mu.selY = -1; screens.reset(); }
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
            if(net.active()&&!net.isHost()){menuNotice="WAITING FOR HOST TO START THE MATCH";menuNoticeT=4;break;}
            if (gameMode == MODE_DEATHMATCH && (pvpSel == PVP_INFECTION||pvpSel==PVP_DEATH_RACE) && !net.active() && netChoice == 0) {
                menuNotice = "THIS MODE REQUIRES A MULTIPLAYER LOBBY"; menuNoticeT = 4;
                menuGo(PG_MULTI); menuSetRole(1); break;
            }
            if (mu.page == PG_PLAY && pvpSel != PVP_INFECTION && pvpSel != PVP_DEATH_RACE) { netChoice = 0; if (net.active()) net.leave(); }
            if(pvpSel==PVP_DEATH_RACE&&net.peerCount()>4){menuNotice="DEATH RACE HAS FOUR SEATS / USE A 3-4 PLAYER LOBBY";menuNoticeT=5;break;}
            if(net.isHost())net.configureSession(mapIndex,net.coop(),gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,true,matchApplied);
            deploy();
            break;
        case RID_BACK:
            menuSaveSettings();
            if (pauseMenuOpen()) { mu.pausePage = 0; mu.row = 0; mu.pageT = 0; mu.selY = -1; mu.capturing = false; std::vector<MenuRow> choices; menuBuildRows(choices); for(int i=0;i<(int)choices.size();i++)if(choices[i].id==RID_SETTINGS){mu.row=i;break;} }
            else menuBack();
            snd(SND_UI_CLICK, 0.5f);
            break;
        case RID_RESUME:
            resumeFromPause();
            snd(SND_UI_CLICK, 0.5f);
            break;
        case RID_CHECKPOINT_SAVE:
            runCheckpointSave();menuNotice=runProgress.message;menuNoticeT=4;break;
        case RID_TRANSFER_HOST:
            hostHandoffBegin();menuNotice=net.handoffStatus;menuNoticeT=5;break;
        case RID_CHECKPOINT_LOAD:
            if(!runCheckpointLoad()){menuNotice=runProgress.message;menuNoticeT=4;}break;
        case RID_MATCHSET:
            matchModalOpen(false); snd(SND_UI_CLICK, 0.5f); break;
        case RID_RESTART:
            if (!net.active() && pvpOn()) { msRestartMatch(); }
            else if (!net.active()) {
                state = ST_PLAY;
                deploy();       // rebuilds the level, runs resetGame() and the mode setup, then captures the mouse
            }
            break;
        case RID_TOMENU:
            pvpStop();
            msScopeReset();
            net.leave();
            if (s_beforeTrainingMode >= 0) { gameMode = (GameMode)s_beforeTrainingMode; mapIndex = (MapId)s_beforeTrainingMap; s_beforeTrainingMode = -1; buildLevel(); }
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
            if (id >= RID_OPERATOR0 && id < RID_OPERATOR0 + SKIN_COUNT) {
                g_set.skin = id - RID_OPERATOR0; net.setLocalSkin(g_set.skin); g_setDirty = true; menuSaveSettings();
                menuNotice = std::string("OPERATOR EQUIPPED: ") + skinName(g_set.skin); menuNoticeT = 3.0f;
                snd(SND_UI_CLICK, 0.6f); break;
            }
            menuAdjust(id, 1);   // choices and toggles
            break;
    }
}

bool Game::menuQuickPick(unsigned roll, int& mode, int& map) const {
    std::vector<std::pair<int,int>> found;
    for(int m=0;m<PVP_COUNT;m++)if(menuQuickMode(m)&&newmodes::enabled(matchApplied,m)&&(g_set.quickModes>>m&1))
        for(int i=0;i<mapDefCount()&&i<64;i++)if((!g_set.quickMaps||(g_set.quickMaps>>i&1))&&menuMapAllowed(i,MODE_DEATHMATCH,m))found.push_back({m,i});
    if(found.empty())return false;
    // pick the mode first so a mode with many maps is not favoured
    std::vector<int> modes; for(auto& f:found)if(modes.empty()||modes.back()!=f.first)modes.push_back(f.first);
    mode=modes[roll%modes.size()];
    std::vector<int> maps; for(auto& f:found)if(f.first==mode)maps.push_back(f.second);
    map=maps[(roll/(unsigned)modes.size())%maps.size()];
    return true;
}

// ------------------------------------------------------------------ update
void Game::updateMenu(float dt) {
    static bool envDone = false;
    if (!envDone) {   // debug hooks for screenshots: MW4_MENUANG = background sweep angle, MW4_MENUPAGE = "page,tab,row"
        envDone = true;
        const char* a = getenv("MW4_MENUANG");
        if (a && *a) menuAngle = (float)atof(a);
        const char* p = getenv("MW4_MENUPAGE");
        if (p && *p) { int pg = 0, tb = 0, rw = 0; sscanf(p, "%d,%d,%d", &pg, &tb, &rw); mu.page = clampInt(pg, 0, MENU_PAGE_COUNT-1); mu.tab = clampInt(tb, 0, MENU_TAB_COUNT-1); mu.row = rw; prt.uiTab = std::min(mu.tab,2); prt.uiRow = rw; if (const char* cm = getenv("MW4_CAMO")) prt.browse[0] = clampInt(atoi(cm), 0, prog::CAMO_COUNT - 1); }
    }
    menuAngle += dt * 0.055f;

    // keep the LAN socket alive in the menu: hosting stays discoverable and a join finishes without freezing
    if (net.active()) net.update(gameTime);
    if(net.handoffBusy()){clearGameplayInput();return;}
    lobbyHostSync();   // lobby.cpp: keep the advertised lobby info current
    if(net.active()&&!net.isHost()&&net.status()==NET_READY) {
        if(net.sessionFresh){
            gameMode=(GameMode)net.sessionMode;pvpSel=pvpSanitizeMode(net.sessionPvp);difficulty=(Difficulty)net.sessionDifficulty;pvpBotCount=net.sessionBots;netMode=net.coop()?0:1;
            if(net.netMap()>=0&&net.netMap()<mapDefCount()&&mapIndex!=net.netMap()){mapIndex=net.netMap();buildLevel();}
            matchApplied=matchDraft=net.sessionRules;net.sessionFresh=false;
            {   // Successful join: remember the host for one-press rejoin.
                // Name/locked come from the browser listing when we have it;
                // the password itself is never recorded.
                RecentHost rh;
                rh.ip=net.hostAddrText();
                rh.port=lobbyPwIp==rh.ip?lobbyPwPort:LOBBY_PORT;
                rh.name="LAN HOST";
                rh.mode=gameMode==MODE_DEATHMATCH?PVP_MODE_NAMES[clampInt(pvpSel,0,PVP_COUNT-1)]:MODE_NAMES[(int)gameMode];
                rh.map=mapDisplayName((int)mapIndex);
                for(const auto& h:lobby.list.hosts)
                    if(h.ip==rh.ip&&h.port==rh.port){if(!h.info.name.empty())rh.name=h.info.name;rh.locked=(h.info.flags&LF_LOCKED)!=0;break;}
                if(!rh.ip.empty()){settingsRecordRecentHost(rh);menuSaveSettings();}
            }
        }
        if(netAutoDeploy&&!net.sessionStarted){menuGo(PG_MULTI);netAutoDeploy=false;menuNotice="CONNECTED - WAITING FOR HOST";menuNoticeT=6;}
        // the match never waits for the Loadouts editor: what was auto-saved is what spawns
        if(net.sessionStarted&&!mu.operatorChoosing){netAutoDeploy=false;if(armoryVisible())armoryClose();deploy();return;}
    }
    if (net.status() == NET_FAILED) {
        menuNotice = net.statusText();
        menuNoticeT = 6.0f;
        netAutoDeploy = false;
        net.leave();
        const int page = mu.page == PG_ARSENAL ? armoryUi.returnPage : mu.page;
        if (page != PG_MULTI && page != PG_LOBBY) netChoice = 0;
    }
    menuFrame(dt, false);
}

void Game::updatePause(float dt) {
    menuFrame(dt, true);
}

// The top bar of the Loadouts screen (menu_screens.cpp draws and handles it everywhere else).
bool Game::menuNavigationInput() {
    if(state!=ST_MENU||!armoryVisible()||matchModalVisible())return false;
    POINT cursor;
    if(hwnd&&GetCursorPos(&cursor)&&ScreenToClient(hwnd,&cursor)){mu.mx=float(cursor.x);mu.my=float(cursor.y);}
    if(!clicked&&!pressed[VK_LBUTTON])return false;
    for(int i=0;i<MENU_SECTION_COUNT;i++)if(menuSectionRect(float(width),float(height),i).contains(mu.mx,mu.my)) {
        if(classStack.top()&&classStack.top()->dirty()) {
            armoryUi.note("SAVE OR DISCARD YOUR EDIT BEFORE CHANGING SECTION");return true;
        }
        // changing section drops the connection; from a live lobby only Back leaves this page (and returns to it)
        if(i!=2&&net.active()){armoryUi.note("YOU ARE IN A LOBBY - PRESS BACK TO RETURN TO IT");clearGameplayInput();return true;}
        if(i!=2) { armoryFocusLost(); menuSection(i); }
        clearGameplayInput();return true;
    }
    return false;
}
void Game::menuNavigationDraw() {
    drawMenuSections(hud,fontSmall,float(width),float(height),PG_ARSENAL,state!=ST_MENU,mu.mx,mu.my);
}
void Game::menuFrame(float dt, bool pauseCtx) {
    if(!pauseCtx&&welcomeFrame(dt))return;
    if(pauseCtx&&mu.pausePage==3) {   // scoreboard: any confirm / back returns to the pause list
        if(pressed[VK_ESCAPE]||pressed[VK_RETURN]||pressed[VK_LBUTTON]){mu.pausePage=0;mu.row=0;mu.selY=-1;clearGameplayInput();}
        return;
    }
    if(menuNavigationInput())return;
    if (msUi.open && (pauseCtx||state==ST_MENU)) { matchModalFrame(dt); return; }
    if (armoryVisible()) { arsenalFrame(dt); return; }
    const float W = (float)width, H = (float)height;
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };

    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    mu.pageT += dt;
    if (menuNoticeT > 0) menuNoticeT -= dt;

    if (mu.operatorChoosing && !mu.infectedChoosing && gameMode==MODE_EXTRACTION && state!=ST_MENU)mu.operatorChoosing=false;
    if (mu.operatorChoosing) {
        mu.wheel=0;
        const bool inf=mu.infectedChoosing;
        const int count=inf?INFECTION_CLASS_COUNT:SKIN_COUNT;
        OperatorLayout cards(W,H,count);
        if (pressed[VK_LEFT] || pressed['A']) mu.operatorChoice = (mu.operatorChoice + count - 1) % count;
        if (pressed[VK_RIGHT] || pressed['D']) mu.operatorChoice = (mu.operatorChoice + 1) % count;
        if(count>cards.columns&&(pressed[VK_UP]||pressed[VK_DOWN])) {
            const int rows=(count+cards.columns-1)/cards.columns;
            const int row=(mu.operatorChoice/cards.columns+(pressed[VK_UP]?-1:1)+rows)%rows;
            mu.operatorChoice=std::min(count-1,row*cards.columns+mu.operatorChoice%cards.columns);
        }
        for(int i=0;i<count&&i<10;i++) if(pressed[i==9?'0':'1'+i]) mu.operatorChoice=i;
        int hit = cards.hit(mu.mx,mu.my);
        if (pressed[VK_LBUTTON] && hit >= 0) { mu.operatorChoice=hit; snd(SND_UI_CLICK,.5f); }
        bool buttons = pressed[VK_LBUTTON] && mu.my >= H*.84f && mu.my <= H*.91f &&
            ((mu.mx >= W*.20f && mu.mx <= W*.47f) || (mu.mx >= W*.53f && mu.mx <= W*.80f));
        if (pressed[VK_RETURN] || pressed[VK_SPACE] || (buttons && mu.mx >= W*.5f)) {
            if(inf&&mu.operatorChoice==INFECTION_SCREAMER&&infectionOn()&&pvpm.infectionScreamerLocked()){snd(SND_UI_CLICK,.25f);return;}
            if(inf) {g_set.infectedClass=infectionPreference=mu.operatorChoice;infectionClassRetry=0;}
            else {g_set.skin=mu.operatorChoice;net.setLocalSkin(g_set.skin);}
            g_setDirty = true; settingsSave();
            mu.operatorChoosing = false; snd(SND_UI_CLICK,.6f);
        } else if (pressed[VK_ESCAPE] || (buttons && mu.mx < W*.5f)) {
            mu.operatorChoosing = false; snd(SND_UI_CLICK,.4f);
        }
        return;
    }

    // ---- waiting for a key to bind (modal)
    if (mu.capturing) {
        mu.wheel=0;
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

    if (!pauseCtx || (mu.pausePage == 1 && !mu.confirm)) { menuScreensFrame(dt, pauseCtx); return; }

    // ---- pause list
    mu.wheel = 0;
    std::vector<MenuRow> rows;
    menuBuildRows(rows);
    const int n = (int)rows.size();
    if (!n) return;
    mu.row = clampInt(mu.row, 0, n - 1);
    auto moveSel = [&](int d) {
        int r = mu.row;
        for (int k = 0; k < n; k++) { r = (r + d + n) % n; if (rows[r].enabled) break; }
        if (r != mu.row) { mu.row = r; snd(SND_UI_HOVER, 0.5f); }
    };
    if (pressed[VK_DOWN] || pressed['S']) moveSel(1);
    if (pressed[VK_UP] || pressed['W']) moveSel(-1);
    if (pressed[VK_HOME]) { mu.row = 0; if (!rows[mu.row].enabled) moveSel(1); }          // I2: Home / End jump to the first / last enabled row
    if (pressed[VK_END]) { mu.row = n - 1; if (!rows[mu.row].enabled) moveSel(-1); }
    if ((pressed[VK_RETURN] || pressed[VK_SPACE]) && rows[mu.row].enabled) { menuActivate(rows[mu.row].id); return; }
    if (mu.confirm && pressed[VK_ESCAPE]) { menuActivate(RID_CONFIRM_NO); return; }   // I10
    if (clicked) {
        const MenuLayout layout = menuLayout(W, H, n);
        for (int i = 0; i < n; i++) if (layout.row(i).contains(mu.mx, mu.my) && rows[i].enabled) { mu.row = i; menuActivate(rows[i].id); return; }
    }
}

// ------------------------------------------------------------------ draw
void Game::drawMenu() { menuDraw(false); }
void Game::drawPause() { menuDraw(true); }

void Game::menuDraw(bool pauseCtx) {
    if(!pauseCtx&&welcomeDraw())return;
    if(pauseCtx&&mu.pausePage==3) {
        drawScoreboard();
        hud.centered(fontSmall,width*.5f,height*.93f,.45f,Vec4(.65f,.72f,.69f,1),"ESC / ENTER / CLICK TO GO BACK");
        return;
    }
    if (msUi.open && (pauseCtx||state==ST_MENU)) { matchModalDraw(); return; }
    if (armoryVisible()) { arsenalDraw(); return; }
    const float W = (float)width, H = (float)height;
    if (mu.operatorChoosing) {
        const bool inf=mu.infectedChoosing;
        const int count=inf?INFECTION_CLASS_COUNT:SKIN_COUNT;
        OperatorLayout cards(W,H,count);
        hud.rect(0,0,W,H,Vec4(.012f,.018f,.025f,.97f));
        hud.centered(fontBig,W*.5f,H*(inf?.045f:.065f),.85f,Vec4(.93f,.96f,1,1),inf?"CHOOSE YOUR INFECTED":"CHOOSE YOUR OPERATOR");
        hud.centered(fontSmall,W*.5f,H*(inf?.155f:.145f),.48f,Vec4(.57f,.70f,.77f,1),inf?"INFECTION  /  APPLIES ON YOUR NEXT INFECTED SPAWN":"MULTIPLAYER  /  APPEARANCE ONLY");
        Texture& portraits = operatorTexture();
        const float left[] = {20,401,779,1156}, right[] = {382,760,1137,1515};
        const char* details[] = {"SIGNATURE: SPECTRE .300", "SIGNATURE: BASTION 7.62", "SIGNATURE: THUNDER-12", "SIGNATURE: SANDSTORM .50"};
        for(int i=0;i<count;i++) {
            float x=cards.left(i), y=cards.top(i);
            bool on=i==mu.operatorChoice;
            Vec4 line=on?Vec4(.25f,.78f,1,1):Vec4(.20f,.26f,.30f,1);
            hud.rect(x-3,y-3,cards.w+6,cards.h+6,line);
            hud.rect(x,y,cards.w,cards.h,Vec4(.025f,.035f,.045f,1));
            if(inf && infectionPortraits[i]) {
                hud.setTextureRGBA(infectionPortraits[i]);
                const float pw=std::min(cards.w-8,cards.h*.69f*.75f),ph=pw/.75f;
                hud.rectTex(x+(cards.w-pw)*.5f,y+(cards.h*.69f-ph)*.5f,pw,ph,0,1,1,0,Vec4(1,1,1,on?1.f:.76f));
                hud.setTexture(hud.whiteTex);
            } else if(!inf && portraits.id) {
                hud.setTextureRGBA(portraits.id);
                hud.rectTex(x,y,cards.w,cards.h*.77f,left[i]/1536.f,135.f/1024.f,right[i]/1536.f,650.f/1024.f,Vec4(1,1,1,on?1.f:.76f));
                hud.setTexture(hud.whiteTex);
            }
            const char* name=inf?infectionClassDef(i).name:skinName(i);
            if(inf&&i==INFECTION_SCREAMER&&infectionOn()&&pvpm.infectionScreamerLocked()){
                hud.rect(x,y,cards.w,cards.h*.68f,{.03f,.01f,.02f,.72f});
                hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*.29f,.38f,{1,.34f,.38f,1},"LOCKED");
                hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*.39f,.22f,{1,.7f,.7f,1},"INFECTED OUTNUMBER HUMANS");
            }
            float scale=std::min(.62f, cards.w/(fontSmall.measure(name,1)+20));
            hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*(inf?.69f:.81f),scale,Vec4(.94f,.96f,1,1),name);
            const char* stats[]={"100 HP / FAST RUN SPEED / CLAWS 70","125 HP / RANGED POISON / 4s RECHARGE","450 HP / SLOW / ONE-HIT CLAWS","140 HP / TEAM REVEAL / 3 PER LIFE","125 HP / SKY LEAP / CLAWS 30","135 HP / TELEPORT 8.125m / 2 PER LIFE","160 HP / FAST ROPE 96m / CLAWS 55","120 HP / ALL-SURFACE RUN / POUNCE 65","140 HP / 2s MIND LOCK / 40s RECHARGE","125 HP / HUMAN DISGUISE / CLAWS 45"};
            const char* tactics[]={"Sprint, flank and lunge into close combat.","G spits glowing poison. Deny escape routes.","Absorb fire and land devastating melee hits.","G screams. Reveal all humans for 3 seconds.","Four claws to kill. Leap high. No fall damage.","G flanks a human. One short step to strike.","Double G breaches frames / 80m / 4x speed.","G enters ceilings. LMB pounces. Sense campers.","G locks a visible human at any range. Disable and hunt.","G copies a survivor. Reveal to attack. Breathing betrays you."};
            const char* detail=inf?stats[i]:details[i];
            float ds=std::min(.34f,cards.w/(fontSmall.measure(detail,1)+16));
            hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*(inf?.81f:.91f),ds,Vec4(.58f,.71f,.78f,1),detail);
            if(inf)hud.centered(fontSmall,x+cards.w*.5f,y+cards.h*.91f,std::min(.30f,cards.w/(fontSmall.measure(tactics[i],1)+16)),Vec4(.68f,.78f,.77f,1),tactics[i]);
            if(on) hud.rect(x,y+cards.h-3,cards.w,3,line);
        }
        hud.centered(fontSmall,W*.5f,H*.78f,.42f,Vec4(.64f,.74f,.80f,1),inf?"ARROWS OR 1-9 / 0 TO CHOOSE / ENTER TO CONFIRM / CHANGING FORM REDEPLOYS / NO LIFE COST":"ARROWS OR 1-4 TO CHOOSE / ENTER TO CONFIRM / " + keyName(g_set.key[ACT_SIGNATURE]) + " EQUIPS YOUR SIGNATURE IN GAME");
        hud.rect(W*.20f,H*.84f,W*.27f,H*.07f,Vec4(.10f,.14f,.18f,1));
        hud.rect(W*.53f,H*.84f,W*.27f,H*.07f,Vec4(.08f,.33f,.45f,1));
        hud.centered(fontSmall,W*.335f,H*.857f,.52f,Vec4(.8f,.86f,.90f,1),"ESC  /  BACK");
        hud.centered(fontSmall,W*.665f,H*.857f,.52f,Vec4(.92f,.97f,1,1),inf?"CONFIRM INFECTED":"CONFIRM OPERATOR");
        return;
    }
    if (!pauseCtx || (mu.pausePage == 1 && !mu.confirm)) { menuScreensDraw(pauseCtx); return; }
    menuDrawPage(pauseCtx);
}

// ------------------------------------------------------------------ loading screen
void Game::showLoading(const char* what, float progress, int pvpMode) {
    if (!hdc || !glrc || !hud.initialized || !fontBig.tex) return;
    extern void drawMapArt(HUD&, int, float, float, float, float, float);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.018f, 0.022f, 0.026f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const float W = (float)width, H = (float)height, s = uiScale(W, H), m = 72 * s;
    const bool match = what && !strcmp(what, mapDisplayName((int)mapIndex));
    hud.begin(width, height);
    if (match) drawMapArt(hud, (int)mapIndex, 0, 0, W, H, .8f);
    else {
        Texture& logo = logoTexture();
        if (logo.id) {
            const float ls = H * 0.18f;
            hud.setTextureRGBA(logo.id);
            hud.rectTex((W - ls) * .5f, H * 0.2f, ls, ls, 0, 0, 1, 1, Vec4(1, 1, 1, 1));
            hud.setTexture(hud.whiteTex);
        }
    }
    uikit::Painter p(hud, fontSmall, fontBig, W, H);
    const float top = H - 330 * s;
    hud.rect(0, top, W, H - top, uitheme::alpha(uitheme::BACKGROUND, .92f));
    hud.rect(0, top, W, 3 * s, uitheme::AMBER);
    static const char* soloRules[] = {"HOLD OUT AGAINST ESCALATING ENEMY WAVES.", "REACH THE SCORE LIMIT FIRST.", "PRACTISE WITH TARGETS AND UNLIMITED RESERVE AMMO.",
        "SURVIVE EACH ROUND AND SPEND POINTS ON UPGRADES.", "COMPLETE THE OBJECTIVES AND REACH THE HELICOPTER.", "BOSS RUSH - DEFEAT ESCALATING BOSS WAVES BEFORE THE TIMER RUNS OUT."};
    const int pvp = pvpMode >= 0 && pvpMode < PVP_COUNT ? pvpMode : -1;
    std::string title = "LOADING", rules;
    if (match) {
        title = pvp >= 0 ? PVP_MODE_NAMES[pvp] : MODE_NAMES[clampInt((int)gameMode, 0, MODE_COUNT - 1)];
        rules = pvp >= 0 ? PVP_MODE_DESC[pvp] : soloRules[clampInt((int)gameMode, 0, MODE_COUNT - 1)];
        const size_t stop = rules.find(". ");
        if (stop != std::string::npos) rules.resize(stop + 1);
    }
    p.text(m, top + 28 * s, uitheme::TYPE_DISPLAY, uitheme::INK, title, W - 2 * m, true);
    p.text(m, top + 104 * s, uitheme::TYPE_HEADING, uitheme::AMBER, what ? what : "", W - 2 * m);
    if (!rules.empty()) p.text(m, top + 146 * s, uitheme::TYPE_BODY, uitheme::INK, rules, W - 2 * m);
    const int tip = (int)((GetTickCount() / 4000u) % (unsigned)TIP_COUNT);
    static const char* extractionTips[]={
        "KEEP A MEDICAL PACK FOR THE FINAL APPROACH. HOLD H TO TREAT WOUNDS.",
        "A VALID RESCUE PAUSES BLEED-OUT. HOLD F CLOSE TO A DOWNED TEAMMATE.",
        "STEP OUTSIDE THE MARKED CHARGE PATH. ATTACK WHEN THE CORE OPENS.",
        "THE TEAL DIAMOND MARKS YOUR OBJECTIVE. SEARCH SIDE ROOMS FOR SUPPLIES.",
        "AFTER TOUCHDOWN, ALL SURVIVORS MUST HOLD INSIDE THE GREEN RING."
    };
    p.text(m, top + 196 * s, uitheme::TYPE_LABEL, uitheme::DIM, std::string("TIP  ") + (match && gameMode==MODE_EXTRACTION ? extractionTips[tip % 5] : TIPS[tip]), W - 2 * m);
    const float done = clampf(progress, 0.f, 1.f), by = top + 250 * s;
    hud.rect(m, by, W - 2 * m, 8 * s, uitheme::alpha(uitheme::DIM, .25f));
    hud.rect(m, by, (W - 2 * m) * done, 8 * s, uitheme::AMBER);
    p.text(m, by + 20 * s, uitheme::TYPE_CAPTION, uitheme::DIM, std::to_string((int)std::lround(done * 100)) + "%", 200 * s);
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
    if (state == ST_MENU || pauseMenuOpen()) {
        float s=std::max(.35f,std::min(width/1280.f,height/720.f));
        hud.text(fontSmall,width-48*s-fontSmall.measure(b,.42f*s),14*s,.42f*s,Vec4(.68f,.74f,.71f,1),b); return;
    }
    // in game: top-right stats zone (under the notices), together with the LAN ping
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& ST = HL[HE_STATS];
    std::string line = b;
    if (net.active()) for (auto& p : net.players()) if (p.local) { line += p.ping >= 0 ? "   PING " + std::to_string(p.ping) : std::string("   PING --"); break; }
    float s = hudFit(0.38f * HL.ui, fontSmall.measure(line, 0.38f * HL.ui), ST.w);
    hud.text(fontSmall, ST.r() - fontSmall.measure(line, s), ST.y + 1.0f * HL.ui, s, Vec4(0.75f, 0.95f, 0.75f, 0.9f), line);
}

// ------------------------------------------------------------------ input routing (window procedure)
void Game::resumeFromPause() {
    if(state==ST_PAUSE)state=ST_PLAY;
    deadPause=false;
    captureMouse(state==ST_PLAY);
    clearGameplayInput();
}

void Game::inputKey(int vk, bool down, bool repeat) {
    if (vk <= 0 || vk >= 256) return;
    // Keyboard and controller use one Escape state machine; Armory owns back/cancel before resume.
    if (matchModalVisible() && vk==VK_ESCAPE) { if (down && !repeat) { keys[vk]=true; pressed[vk]=true; } return; }
    if (vk==VK_F8 && down && !repeat && !net.active()) {
        if (state==ST_PLAY && !(pvpOn() && pvpm.over) && !(gameMode==MODE_EXTRACTION && ex.result)) { matchModalOpen(true); return; }
        if (matchModalVisible()) { matchModalClose(); return; }
    }
    if (vk==VK_ESCAPE && down && !repeat) {
        if (armoryVisible()) { armoryBack(); return; }
        if (pvpOn() && pvpm.over) { keys[vk]=true; pressed[vk]=true; return; }
        if (state==ST_PLAY && upg.open) { upg.open=false; upg.autoOpened=false; clearGameplayInput(); return; }
        if (state==ST_PLAY && wpnMenuOpen) { const bool pointer=wpnMenuSticky;wpnMenuOpen=false;wpnMenuSticky=false;if(pointer)captureMouse(true);clearGameplayInput();return; }
        if (gameMode==MODE_EXTRACTION && (ex.result || state==ST_DEAD)) {
            net.leave(); netChoice=0; netAutoDeploy=false; state=ST_MENU; menuGo(0); captureMouse(false); clearGameplayInput(); return;
        }
        if (pauseMenuOpen() && mu.pausePage==0 && !mu.operatorChoosing && !mu.confirm) {
            resumeFromPause(); if (!mute) audio.play(SND_UI,.5f); return;
        }
        if (state==ST_PLAY || (state==ST_DEAD && !deadPause && net.active())) {
            if(state==ST_DEAD) {
                deadPause=true;
            } else state=ST_PAUSE;
            mu.pausePage=0; mu.row=0; mu.scroll=0; mu.capturing=false; mu.confirm=0; mu.selY=-1;
            captureMouse(false); clearGameplayInput(); if (!mute) audio.play(SND_UI,.5f); return;
        }
    }
    if (down && !repeat && vk==g_set.key[ACT_CHANGE_CLASS] && !matchModalVisible() && classHotkey()) return;
    keys[vk] = down;
    if (down && !repeat) pressed[vk] = true;
    if (vk == g_set.key[ACT_FIRE]) { mouseDown[0] = down; if (down && !repeat) mousePressed[0] = true; }
    if (vk == g_set.key[ACT_AIM]) { mouseDown[1] = down; if (down && !repeat) mousePressed[1] = true; }
}


// ====================================================================================================
//  Weapon thumbnails + panel (plan 1.6): shared by the main-menu ARSENAL page and the in-match X quick menu
// ====================================================================================================
static const char* WEAPON_DESC[] = {
    "ALL-ROUNDER CARBINE. CONTROLLABLE CLIMB, ACOG AS STANDARD. A SAFE CHOICE ON EVERY MAP.",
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
    "AXIS / BOLT-ACTION RIFLE. FIVE-ROUND STRIPPER CLIP. POWERFUL, DELIBERATE IRON-SIGHT FIRE.",
    "AXIS / 9MM SUBMACHINE GUN. THIRTY-TWO ROUNDS, CONTROLLED RATE OF FIRE, FOLDING STEEL STOCK.",
    "ROCKET LAUNCHER. SHOULDER-FIRED EXPLOSIVE SUPPORT.",
    "EVOLUTION / COMPACT .45 SMG. FAST CYCLING, SHORT RECOIL, OPEN APERTURE SIGHTS.",
    "EVOLUTION / 5.56 BULLPUP. THREE-ROUND BURSTS, REAR MAGAZINE AND INTEGRATED CARRY HANDLE.",
    "EVOLUTION / 7.62 BATTLE RIFLE. TWENTY ROUNDS, HEAVY IMPACT AND A DELIBERATE AUTOMATIC CADENCE.",
    "EVOLUTION / .45-70 LEVER ACTION. SIX-ROUND TUBE, WALNUT FURNITURE AND POWERFUL PRECISION FIRE.",
    "EVOLUTION / DOUBLE-BARREL SHOTGUN. TWO SHOTS, BREAK-ACTION RELOAD AND BRUTAL CLOSE-RANGE IMPACT.",
    "EVOLUTION / .357 REVOLVER. SIX ROUNDS, SWING-OUT CYLINDER AND A STRONG, DELIBERATE KICK.",
    "BALANCED ASSAULT RIFLE. THIRTY ROUNDS, CONTROLLED AUTOMATIC FIRE AND A CONVENTIONAL STOCK.",
    "LIGHT ASSAULT RIFLE. SLIM RECEIVER, OPEN STOCK AND QUICK TWENTY-EIGHT-ROUND HANDLING.",
    "HEAVY ASSAULT RIFLE. TWENTY-FIVE ROUNDS, REINFORCED FURNITURE AND STRONGER IMPACT.",
    "COMPACT BULLPUP RIFLE. THIRTY ROUNDS IN A REAR MAGAZINE AND A SHORT OVERALL PROFILE.",
    "FAST ASSAULT RIFLE. THIRTY-TWO ROUNDS, CURVED MAGAZINE AND A LIGHT SPINE STOCK.",
    "CLASSIC ASSAULT RIFLE. WALNUT FURNITURE, OPEN SIGHTS AND STEADY THIRTY-ROUND AUTOMATIC FIRE.",
    "MODULAR ASSAULT RIFLE. LONG FRONT SHROUD, COMPACT STOCK AND THIRTY-ROUND CAPACITY.",
    "PRECISION ASSAULT RIFLE. TWENTY ROUNDS, SEMI-AUTOMATIC FIRE AND A MAGNIFIED OPTIC.",
    "SHORT ASSAULT RIFLE. TWENTY-FIVE ROUNDS, FAST AUTOMATIC FIRE AND A PROTECTED FRONT ASSEMBLY.",
    "ALL-PURPOSE ASSAULT RIFLE. THIRTY ROUNDS, LAYERED RECEIVER AND BALANCED AUTOMATIC HANDLING.",
    "COMPACT SMG. OPEN SIGHTS, THIRTY-TWO ROUNDS AND FAST CLOSE-RANGE HANDLING.",
    "ANGULAR SMG. THIRTY ROUNDS, COMPACT OPTIC AND CONTROLLED AUTOMATIC FIRE.",
    "HIGH-CAPACITY SMG. LONG FORTY-TWO-ROUND MAGAZINE, FOLDING STOCK AND A FAST CADENCE.",
    "SMOOTH COMPACT SMG. TWENTY-EIGHT ROUNDS, REFLEX SIGHT AND A SMOKED MAGAZINE WINDOW.",
    "HEAVY SMG. THIRTY ROUNDS, REINFORCED FRONT ASSEMBLY AND A STRONGER, SLOWER IMPACT.",
    "LIGHTWEIGHT SMG. SLIM WIRE STOCK, OPEN SIGHTS AND A NARROW TWENTY-FOUR-ROUND MAGAZINE.",
    "COMPACT HEAVY SMG. THIRTY-SIX ROUNDS IN A CURVED MAGAZINE, TUBULAR OPTIC AND SOLID STOCK.",
    "SHORT PERSONAL-DEFENSE SMG. TWENTY ROUNDS, RAISED REFLEX BRIDGE AND FAST HANDLING.",
    "TRADITIONAL PUMP SHOTGUN. SIX-SHELL TUBE, WOODEN FURNITURE AND A LONG BARREL.",
    "COMPACT TACTICAL PUMP. FIVE-SHELL TUBE, WIDE FORE-END AND A SHORT, BROAD MUZZLE.",
    "BULLPUP SEMI-AUTOMATIC SHOTGUN. EIGHT-SHELL TUBE, VERTICAL FOREGRIP AND A COMPACT REAR HOUSING.",
    "HEAVY SEMI-AUTOMATIC SHOTGUN. EIGHT-ROUND DETACHABLE BOX, ENCLOSED OPTIC AND REINFORCED STOCK.",
    "SLENDER PUMP SHOTGUN. SEVEN-SHELL TUBE, LONG OVAL FORE-END AND A CLEAN OPEN SIGHT.",
    "INDUSTRIAL PUMP SHOTGUN. FIVE-SHELL TUBE, HEAVY FORE-END AND PROTECTED REFLEX OPTIC.",
    "BOLT-ACTION PRECISION RIFLE. FIVE-ROUND DETACHABLE BOX, LONG BARREL AND TUBULAR SCOPE.",
    "CHASSIS BOLT-ACTION RIFLE. EIGHT-ROUND BOX, SKELETAL STOCK AND BROAD OBJECTIVE SCOPE.",
    "CLASSIC BOLT-ACTION RIFLE. FIVE-ROUND RECESSED BOX, CONTINUOUS WALNUT STOCK AND A SLENDER SCOPE.",
    "COMPACT SEMI-AUTOMATIC PRECISION RIFLE. TEN-ROUND BOX, SHORT SHROUD AND FOLDING-STYLE STOCK.",
    "LIGHTWEIGHT SEMI-AUTOMATIC MARKSMAN RIFLE. TWENTY ROUNDS, LONG NARROW BARREL AND A SLENDER OPTIC.",
    "HEAVY SEMI-AUTOMATIC RIFLE. FIVE ROUNDS, OVERSIZED SHROUD AND SCOPE, SLOW HANDLING AND LIMITED RESERVE.",
    "SQUAD AUTOMATIC LMG. NINETY-ROUND FEED BOX, LONG SHROUD AND A CARRY HANDLE.",
    "HEAVY SUPPORT LMG. TOP-MOUNTED ONE-HUNDRED-TWENTY-ROUND BOX, BROAD ARMOR AND FOLDED SUPPORT LEGS.",
    "COMPACT AUTOMATIC LMG. SEVENTY-FIVE-ROUND DRUM, SHORT STOCK AND A FAST CADENCE.",
    "INDUSTRIAL LMG. ONE-HUNDRED-ROUND BOX, ARMORED FRONT END AND A REINFORCED CARRY HANDLE.",
    "MOBILE SUPPORT LMG. SIXTY-ROUND BOX, LONG SLIM FRONT ASSEMBLY AND AN OPEN FOLDING-STYLE STOCK.",
    "DEFENSIVE SUPPORT LMG. ONE-HUNDRED-FIFTY-ROUND BOX, BROAD LOW RECEIVER AND REINFORCED SUPPORTS.",
    "LONG-BARREL REVOLVER. SIX CHAMBERS, WOODEN GRIP AND A STRONG PRECISION REPORT.",
    "OVERSIZED HAND CANNON. SIX CHAMBERS, HEAVY FRAME AND A SLOW HIGH-IMPACT REPORT.",
    "HERITAGE REVOLVER. SIX CHAMBERS, A MEDIUM TAPERED BARREL AND A CURVED WOODEN GRIP.",
    "SINGLE-SHOT POWER LAUNCHER. LARGE TUBE, HEAVY SHOULDER SUPPORT AND A WIDE BLAST.",
    "ROTARY SUPPORT WEAPON. SIX-BARREL CLUSTER, ONE-HUNDRED-SIXTY-ROUND SIDE MODULE AND SUSTAINED FIRE.",
    "DRUM LAUNCHER. SIX ROUNDS, DENSE HEAVY HOUSING AND CONTROLLED EXPLOSIVE VOLLEYS.",
    "EXPERIMENTAL ENERGY RIFLE. THIRTY-SHOT CELL, LAYERED EMITTER AND EMBEDDED STATUS LIGHTS.",
    "HARRIER ASSAULT RIFLE. THIRTY ROUNDS, ADJUSTABLE STOCK AND A FAST CONTROLLED CADENCE.",
    "IRONWOLF BATTLE RIFLE. TWENTY ROUNDS, WALNUT STOCK AND HEAVY SEMI-AUTOMATIC FIRE.",
    "NIGHTFALL BULLPUP. THIRTY-SIX ROUNDS AND A COMPACT REAR-MAGAZINE LAYOUT.",
    "SIDEWINDER CARBINE. TWENTY-FIVE ROUNDS, OPEN HANDGUARD AND A FOLDING STOCK.",
    "LANCER AUTOMATIC RIFLE. TWENTY-FOUR ROUNDS AND MEASURED HIGH-IMPACT FIRE.",
    "FIREFLY SMG. FORTY ROUNDS, WIRE STOCK AND EXTREMELY FAST CLOSE-RANGE FIRE.",
    "RICOCHET SMG. TWENTY-EIGHT HEAVY ROUNDS IN A COMPACT FOLDING FRAME.",
    "HORNET PDW. FIFTY ROUNDS IN A HORIZONTAL TOP MAGAZINE.",
    "WHIRLWIND SMG. SIXTY-FOUR-ROUND TWIN DRUM WITH SUSTAINED CLOSE-RANGE FIRE.",
    "DOORBREAKER PUMP SHOTGUN. SIX SHELLS, TELESCOPIC STOCK AND A SOLID EIGHT-PELLET SPREAD.",
    "JACKHAMMER AUTOMATIC SHOTGUN. TEN-SHELL DRUM AND A HEAVY BULLPUP FRAME.",
    "SAWBUCK SHORT SHOTGUN. FOUR SHELLS, WALNUT FURNITURE AND A POWERFUL SLOW PUMP.",
    "SENTINEL MARKSMAN RIFLE. SIXTEEN ROUNDS AND A CLEAR PRECISION OPTIC.",
    "WHITEOUT BOLT RIFLE. FIVE ROUNDS, PALE FINISH AND A PRECISION SHOULDER STOCK.",
    "BLACKFIN BULLPUP BOLT RIFLE. SEVEN ROUNDS AND A COMPACT SCOPED SILHOUETTE.",
    "CITADEL SUPPORT WEAPON. SEVENTY-FIVE-ROUND BELT BOX AND DEPLOYED SUPPORT LEGS.",
    "CHAINSAW MACHINE GUN. ONE-HUNDRED-ROUND BELT BOX AND A VERTICAL CONTROL GRIP.",
    "LONGHORN MACHINE GUN. FORTY-ROUND TOP MAGAZINE, WALNUT STOCK AND SLOW HEAVY FIRE.",
    "MANTICORE ROCKET LAUNCHER. SINGLE FRONT-LOADED ROUND WITH A SIX-METER BLAST.",
    "FUSEBOX COMPACT LAUNCHER. SINGLE FRONT-LOADED GRENADE AND A FOUR-AND-A-HALF-METER BLAST.",
    "FLINTLOCK PISTOL. ONE BLACK-POWDER BALL, A LONG RELOAD, AND A KICK THAT LAUNCHES THE SHOOTER BACKWARD. AIM DOWN TO FLY."
};

void Game::bakeWeaponIcons() {
    static_assert(sizeof(WEAPON_DESC)/sizeof(WEAPON_DESC[0])==WEAPON_COUNT,"Every weapon needs an Arsenal description");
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
    float dmg = d.kind == 2 ? 378.0f : d.damage;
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
    const bool allWeapons=gameMode==MODE_DEATHMATCH&&pvpSel==PVP_JUGGERNAUT;
    const int rows=weaponRows(),visible=allWeapons?std::min(8,rows):rows;
    int selectedRow=0;for(int row=0;row<rows;row++)if(weaponSlot(row)==sel)selectedRow=row;
    const int first=allWeapons?clampInt(selectedRow-visible/2,0,rows-visible):0;
    L.rowH=(h-L.hdr)/std::max(1,visible);
    auto A = [&](Vec4 c) { c.w *= alpha; return c; };
    hud.rect(x, y, w, h, A(Vec4(0.02f, 0.025f, 0.025f, 0.80f)));
    hud.rect(x, y, w, 2, A(Vec4(0.95f, 0.62f, 0.24f, 0.9f)));
    hud.rect(x, y, 3, h, A(Vec4(0.95f, 0.62f, 0.24f, 0.8f)));
    if (compact) hud.text(fontSmall, x + 14, y + 6, 0.42f * us, A(Vec4(0.95f, 0.62f, 0.24f, 1)), allWeapons?"WEAPONS / "+std::to_string(selectedRow+1)+" OF "+std::to_string(rows):"WEAPONS");
    auto icon = [&](int i, float ix, float iy, float iw, float ih, float a) {
        if (texWeaponIcon) {
            hud.setTextureRGBA(texWeaponIcon);
            hud.rectTex(ix, iy, iw, ih, weaponIconUV[i][0], weaponIconUV[i][1], weaponIconUV[i][2], weaponIconUV[i][3], Vec4(1, 1, 1, a));
            hud.setTexture(hud.whiteTex);
        } else {
            hud.rect(ix + iw * 0.1f, iy + ih * 0.4f, iw * 0.8f, ih * 0.2f, Vec4(0.5f, 0.52f, 0.55f, a));
        }
    };
    for (int row = first; row < first+visible; row++) {
        int i=weaponSlot(row);
        float ry = L.y + L.hdr + (row-first) * L.rowH;
        bool s = i == sel, e = i == equipped;
        if (s) {
            hud.rect(x + 6, ry + 1, L.listW, L.rowH - 2, A(Vec4(0.95f, 0.62f, 0.24f, 0.20f)));
            hud.rect(x + 6, ry + 1, 3, L.rowH - 2, A(Vec4(0.98f, 0.72f, 0.28f, 1.0f)));
        }
        std::string chip = worldWarOn()?std::to_string(row+1):row<10?std::string(1,row<9?char('1'+row):'0'):allWeapons?"":isSignatureWeapon(i)?keyName(g_set.key[ACT_SIGNATURE]):"X";
        hud.text(fontSmall, x + 16, ry + (L.rowH - 30.0f * 0.40f * us) * 0.5f - 1, 0.40f * us, A(Vec4(0.62f, 0.66f, 0.64f, 1)), chip);
        float th = std::min(L.rowH - 4.0f,56.f*us), tw = th * 2.0f;
        icon(i, x + 34, ry + 2, tw, th, alpha * (s ? 1.0f : 0.80f));
        const float nameScale=allWeapons?hudFit(.46f*us,fontSmall.measure(WEAPONS[i].name,.46f*us),L.listW-tw-58):.46f*us;
        hud.text(fontSmall, x + 34 + tw + 8, ry + (L.rowH - 30.0f * nameScale) * 0.5f - 1, nameScale,
                 A(s ? Vec4(1.0f, 0.92f, 0.76f, 1) : Vec4(0.72f, 0.75f, 0.72f, 1)), WEAPONS[i].name);
        if (e) hud.rect(x + L.listW - 2, ry + L.rowH * 0.5f - 4, 6, 8, A(Vec4(0.45f, 0.95f, 0.5f, 1)));
    }
    if(allWeapons&&rows>visible) {
        const float trackY=y+L.hdr,trackH=h-L.hdr;
        hud.rect(x+L.listW+8,trackY,2*us,trackH,A(Vec4(.20f,.23f,.24f,1)));
        hud.rect(x+L.listW+8,trackY+trackH*first/rows,2*us,trackH*visible/rows,A(Vec4(.95f,.62f,.24f,1)));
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
namespace {
struct FieldWeaponLayout {
    float s,x,y,w,h,left,top,bottom,rowH;
    int visible,first;
    FieldWeaponLayout(int width,int height,int count,int selected) {
        const float W=float(width),H=float(height);s=std::min(W/1280.f,H/720.f);
        x=W*.08f;y=H*.15f;w=W*.84f;h=H*.70f;left=w*.46f;
        visible=std::min(7,count);first=clampInt(selected-visible/2,0,std::max(0,count-visible));
        top=y+78*s;bottom=y+h-66*s;rowH=(bottom-top)/std::max(1,visible);
    }
};
}
int fieldWeaponHit(int width,int height,const std::vector<int>& choices,int selected,float mx,float my) {
    const auto it=std::find(choices.begin(),choices.end(),selected);
    FieldWeaponLayout l(width,height,int(choices.size()),it==choices.end()?0:int(it-choices.begin()));
    if(mx<l.x+12*l.s||mx>=l.x+l.left-12*l.s||my<l.top||my>=l.bottom)return -1;
    const int row=int((my-l.top)/l.rowH);
    return row>=0&&row<l.visible?choices[l.first+row]:-1;
}
void Game::drawWeaponMenu() {
    bakeWeaponIcons();
    const float W=float(width),H=float(height),s=std::min(W/1280.f,H/720.f);
    const auto list=quickWeaponList();
    const auto found=std::find(list.begin(),list.end(),wpnMenuSel);
    FieldWeaponLayout layout(width,height,int(list.size()),found==list.end()?0:int(found-list.begin()));
    const float x=layout.x,y=layout.y,w=layout.w,h=layout.h,left=layout.left;
    const Vec4 ink(.93f,.96f,.95f,1),dim(.58f,.68f,.69f,1),accent(.46f,.88f,.78f,1);
    auto text=[&](float tx,float ty,float tw,float scale,Vec4 c,const std::string& value) {
        hud.text(fontSmall,tx,ty,hudFit(scale*s,fontSmall.measure(value,scale*s),tw),c,value);
    };
    auto icon=[&](int weapon,float ix,float iy,float iw,float ih) {
        if(!texWeaponIcon||weapon<0||weapon>=WEAPON_COUNT)return;
        hud.setTextureRGBA(texWeaponIcon);
        hud.rectTex(ix,iy,iw,ih,weaponIconUV[weapon][0],weaponIconUV[weapon][1],weaponIconUV[weapon][2],weaponIconUV[weapon][3],ink);
        hud.setTexture(hud.whiteTex);
    };
    hud.rect(0,0,W,H,{.005f,.01f,.018f,.48f});
    hud.rect(x,y,w,h,{.022f,.037f,.045f,.97f});
    hud.rect(x,y,w,2*s,accent);
    static const char* names[]={"ASSAULT RIFLES","SMGS","LMGS","PRECISION","SHOTGUNS","SIDEARMS","LAUNCHERS","MELEE"};
    const auto choices=quickWeaponList();
    const std::string category=wpnMenuCategory<0?"ALL CARRIED WEAPONS":names[wpnMenuCategory];
    text(x+18*s,y+15*s,w-36*s,.58f,ink,"LOADOUTS / "+category);
    text(x+18*s,y+43*s,w-36*s,.34f,dim,"Q / E  CATEGORY    |    WHEEL / UP / DOWN  SELECT    |    ENTER / CLICK  EQUIP");
    auto it=std::find(choices.begin(),choices.end(),wpnMenuSel);
    const int selected=it==choices.end()?0:int(it-choices.begin());
    const int visible=layout.visible,first=layout.first;
    const float top=layout.top,bottom=layout.bottom,rowH=layout.rowH;
    for(int r=0;r<visible;r++) {
        const int weapon=choices[first+r];const float ry=top+r*rowH;
        const bool chosen=weapon==wpnMenuSel;
        hud.rect(x+12*s,ry,left-24*s,rowH-3*s,chosen?Vec4(.11f,.24f,.25f,1):Vec4(.035f,.060f,.068f,1));
        if(chosen)hud.rect(x+12*s,ry,3*s,rowH-3*s,accent);
        icon(weapon,x+22*s,ry+7*s,78*s,std::min(39*s,rowH-12*s));
        text(x+112*s,ry+9*s,left-130*s,.44f,ink,armory::weaponName(weapon));
        const auto& state=weapons[weapon];
        text(x+112*s,ry+29*s,left-130*s,.30f,weapon==curWeapon?accent:dim,
            (weapon==curWeapon?"EQUIPPED  /  ":"")+std::to_string(state.mag)+" + "+std::to_string(state.reserve)+" ROUNDS");
    }
    const float dx=x+left+18*s,dw=w-left-36*s;
    text(dx,top,dw,.72f,ink,armory::weaponName(wpnMenuSel));
    icon(wpnMenuSel,dx,top+33*s,dw,std::min(dw*.5f,112*s));
    WStat stats[12];const int count=weaponStats(wpnMenuSel,stats);
    float sy=top+157*s;
    for(int k=0;k<std::min(count,5);k++) {
        text(dx,sy,dw*.35f,.33f,dim,stats[k].label);
        hud.rect(dx+dw*.36f,sy+5*s,dw*.34f,4*s,{.13f,.20f,.22f,1});
        hud.rect(dx+dw*.36f,sy+5*s,dw*.34f*stats[k].frac,4*s,accent);
        text(dx+dw*.74f,sy,dw*.26f,.33f,ink,stats[k].val);sy+=23*s;
    }
    text(dx,bottom-34*s,dw,.32f,dim,"KIT CHANGES: L ON THE DEATH SCREEN");
    text(x+18*s,y+h-48*s,w-36*s,.35f,accent,
        "CURRENT  "+std::string(armory::weaponName(curWeapon))+"    /    PREVIOUS  "+armory::weaponName(lastWeapon));
    text(x+18*s,y+h-24*s,w-36*s,.32f,dim,
        std::to_string(selected+1)+" / "+std::to_string(choices.size())+"   |   RELEASE "+keyName(g_set.key[ACT_WEAPON_MENU])+" TO EQUIP   /   ESC CLOSE");
}
