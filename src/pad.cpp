// XInput controller layer. Feeds the existing input path (Game::inputKey / mouseDX) so every system keeps working unchanged:
// buttons are translated to the player's CURRENT keyboard bindings, the right stick adds to mouseDX/DY, and in menus the
// d-pad / left stick / A / B become arrow keys / Enter / Escape.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define private public
#include "game.h"
#undef private
#include "pad.h"

PadConfig g_pad;

// Shared by the physical controller path and the headless routing tests.
// A remains the usual menu confirmation everywhere except the death screen.
int padMenuKey(unsigned short button,bool dead,int gadgetKey) {
    if(button==0x1000)return dead?VK_SPACE:VK_RETURN;
    if(button==0x2000||button==0x0010)return VK_ESCAPE;
    if(dead&&button==0x4000)return VK_RETURN; // X saves the gadget draft.
    if(dead&&button==0x8000)return gadgetKey; // Y opens/cancels the picker.
    return 0;
}

int padCrouchAction(bool sliding, bool sprinting, bool crouched) {
    return sliding || (sprinting && !crouched) ? ACT_SLIDE : ACT_CROUCH;
}
const char* padButtonName(unsigned short mask) {
    static const struct { unsigned short mask; const char* name; } names[] = {
        {0x1000, "A"}, {0x2000, "B"}, {0x4000, "X"}, {0x8000, "Y"}, {0x0100, "LB"}, {0x0200, "RB"}, {0x0040, "L3"}, {0x0080, "R3"},
        {0x0020, "BACK"}, {0x0010, "START"}, {0x0001, "D-PAD UP"}, {0x0002, "D-PAD DOWN"}, {0x0004, "D-PAD LEFT"}, {0x0008, "D-PAD RIGHT"} };
    for (const auto& n : names) if (mask == n.mask) return n.name;
    return "";
}
const char* padActionName(int action) {
    unsigned short mask = 0;
    switch (action) {
        case ACT_FORWARD: case ACT_BACK: case ACT_LEFT: case ACT_RIGHT: return "LEFT STICK";
        case ACT_FIRE: return "RT";
        case ACT_AIM: return "LT";
        case ACT_JUMP: mask = g_pad.bJump; break;
        case ACT_CROUCH: case ACT_SLIDE: mask = g_pad.bCrouch; break;
        case ACT_RELOAD: mask = g_pad.bReload; break;
        case ACT_GRENADE: mask = g_pad.bGrenade; break;
        case ACT_KNIFE: mask = g_pad.bMelee; break;
        case ACT_SPRINT: mask = g_pad.bSprint; break;
        case ACT_GRENADE_TYPE: mask = 0x0100; break;     // the fixed bindings below in padFrame
        case ACT_FIELD_UPGRADE: mask = 0x0020; break;
        case ACT_STREAK: mask = 0x0001; break;
        case ACT_WEAPON_MENU: mask = 0x0002; break;
        case ACT_THROWKNIFE: mask = 0x0008; break;
    }
    return padButtonName(mask);
}

namespace {
struct XState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
struct XVib { WORD l, r; };
typedef DWORD (WINAPI *GetStateFn)(DWORD, XState*);
typedef DWORD (WINAPI *SetStateFn)(DWORD, XVib*);
GetStateFn pGet = nullptr; SetStateFn pSet = nullptr;
bool tried = false, connected = false, lastInputPad = false;
unsigned short freshButtons = 0;
DWORD nextProbe = 0;
float rumbleT = 0;
WORD prevBtn = 0; bool prevFire = false, prevAds = false;
int crouchSent = ACT_CROUCH;   // which action the held crouch button pressed, so the release matches
bool mvDown[4] = {false, false, false, false};
bool navDown[4] = {false, false, false, false};
float navRep[4] = {0, 0, 0, 0};
const int moveAct[4] = {ACT_FORWARD, ACT_LEFT, ACT_BACK, ACT_RIGHT};
std::string cfgPath() {
    char p[MAX_PATH] = {0}; GetModuleFileNameA(nullptr, p, MAX_PATH);
    char* s = strrchr(p, 92); if (s) s[1] = 0;
    return std::string(p) + "breach_pad.cfg";
}
float cl(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
void load() {
    if (tried) return; tried = true;
    HMODULE m = LoadLibraryA("xinput1_4.dll");
    if (!m) m = LoadLibraryA("xinput1_3.dll");
    if (!m) m = LoadLibraryA("xinput9_1_0.dll");
    if (m) { pGet = (GetStateFn)GetProcAddress(m, "XInputGetState"); pSet = (SetStateFn)GetProcAddress(m, "XInputSetState"); }
    padConfigLoad();
}
}

void padShapeStick(float x, float y, float dead, float curve, float& ox, float& oy) {
    float raw = std::sqrt(x * x + y * y);
    if (!(raw > dead)) { ox = oy = 0; return; }       // also catches NaN
    float m = raw > 1 ? 1 : raw;
    float t = (m - dead) / (1.0f - dead);
    float k = std::pow(t, curve) / raw;
    ox = cl(x * k, -1, 1); oy = cl(y * k, -1, 1);
}
float padShapeTrigger(float v, float dead) {
    if (!(v > dead)) return 0;
    float r = (v - dead) / (1.0f - dead);
    return r > 1 ? 1 : r;
}
void padConfigLoad() {
    FILE* f = fopen(cfgPath().c_str(), "r"); if (!f) return;
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        char k[48]; float v;
        if (sscanf(line, "%47[^=]=%f", k, &v) != 2) continue;
        std::string s = k;
        if (s == "stickDead") g_pad.stickDead = cl(v, 0.0f, 0.5f);
        else if (s == "triggerDead") g_pad.triggerDead = cl(v, 0.02f, 0.6f);
        else if (s == "lookSens") g_pad.lookSens = cl(v, 0.25f, 3.0f);
        else if (s == "curve") g_pad.curve = cl(v, 1.0f, 3.0f);
        else if (s == "vibration") g_pad.vibration = v != 0;
        else if (s == "invertY") g_pad.invertY = v != 0;
        else if (s == "bJump") g_pad.bJump = (unsigned short)v;
        else if (s == "bCrouch") g_pad.bCrouch = (unsigned short)v;
        else if (s == "bReload") g_pad.bReload = (unsigned short)v;
        else if (s == "bSwitch") g_pad.bSwitch = (unsigned short)v;
        else if (s == "bGrenade") g_pad.bGrenade = (unsigned short)v;
        else if (s == "bMelee") g_pad.bMelee = (unsigned short)v;
        else if (s == "bSprint") g_pad.bSprint = (unsigned short)v;
    }
    fclose(f);
}
void padConfigSave() {
    FILE* f = fopen(cfgPath().c_str(), "w"); if (!f) return;
    fprintf(f, "stickDead=%.3f\ntriggerDead=%.3f\nlookSens=%.3f\ncurve=%.3f\nvibration=%d\ninvertY=%d\n", g_pad.stickDead, g_pad.triggerDead, g_pad.lookSens, g_pad.curve, (int)g_pad.vibration, (int)g_pad.invertY);
    fprintf(f, "bJump=%u\nbCrouch=%u\nbReload=%u\nbSwitch=%u\nbGrenade=%u\nbMelee=%u\nbSprint=%u\n", g_pad.bJump, g_pad.bCrouch, g_pad.bReload, g_pad.bSwitch, g_pad.bGrenade, g_pad.bMelee, g_pad.bSprint);
    fclose(f);
}
bool padAvailable() { return connected; }
bool padInUse() { return connected && lastInputPad; }
void padNoteKeyboardMouse() { lastInputPad = false; }
unsigned short padPressedButtons() { return freshButtons; }
void padRumble(float low, float high, float seconds) {
    if (!connected || !g_pad.vibration || !pSet) return;
    XVib v{ (WORD)(cl(low, 0, 1) * 65535), (WORD)(cl(high, 0, 1) * 65535) };
    pSet(0, &v); rumbleT = seconds;
}

void padFrame(Game& g, float dt) {
    load();
    freshButtons = 0;
    if (!pGet) return;
    if (!connected) {   // probing an empty slot can be slow: once every 2 s
        DWORD now = GetTickCount(); if (now < nextProbe) return; nextProbe = now + 2000;
    }
    XState s; memset(&s, 0, sizeof(s));
    if (pGet(0, &s) != 0) {
        if (connected) {   // unplugged: release everything we latched
            for (int i = 0; i < 4; i++) if (mvDown[i]) { g.inputKey(g_set.key[moveAct[i]], false, false); mvDown[i] = false; }
            if (prevFire) g.inputKey(g_set.key[ACT_FIRE], false, false);
            if (prevAds) g.inputKey(g_set.key[ACT_AIM], false, false);
            prevFire = prevAds = false; prevBtn = 0; connected = false;
        }
        return;
    }
    connected = true;
    if (rumbleT > 0 && (rumbleT -= dt) <= 0 && pSet) { XVib z{0, 0}; pSet(0, &z); }
    float lx = s.lx / 32767.0f, ly = s.ly / 32767.0f, rx = s.rx / 32767.0f, ry = s.ry / 32767.0f;
    float mx, my, lkx, lky;
    padShapeStick(lx, ly, g_pad.stickDead, 1.0f, mx, my);
    padShapeStick(rx, ry, g_pad.stickDead, g_pad.curve, lkx, lky);
    float rt = padShapeTrigger(s.rt / 255.0f, g_pad.triggerDead), lt = padShapeTrigger(s.lt / 255.0f, g_pad.triggerDead);
    WORD b = s.buttons, ch = b ^ prevBtn;
    auto edge = [&](WORD mask) { return mask && (ch & mask) && (b & mask); };
    freshButtons = ch & b;
    if (freshButtons || mx != 0 || my != 0 || lkx != 0 || lky != 0 || rt > 0.05f || lt > 0.05f) lastInputPad = true;

    if (g.state == ST_PLAY && !(g.pvpOn() && g.pvpm.over)) {
        bool want[4] = { my > 0.35f, mx < -0.35f, my < -0.35f, mx > 0.35f };
        for (int i = 0; i < 4; i++) if (want[i] != mvDown[i]) { g.inputKey(g_set.key[moveAct[i]], want[i], false); mvDown[i] = want[i]; }
        float inv = g_pad.invertY ? -1.0f : 1.0f;
        g.mouseDX += lkx * g_pad.lookSens * 900.0f * dt;
        g.mouseDY += -lky * inv * g_pad.lookSens * 700.0f * dt;
        bool fire = rt > 0.05f, ads = lt > 0.05f;
        if (fire != prevFire) g.inputKey(g_set.key[ACT_FIRE], fire, false);
        if (ads != prevAds) g.inputKey(g_set.key[ACT_AIM], ads, false);
        prevFire = fire; prevAds = ads;
        struct Map { unsigned short m; int act; };
        if (g_pad.bCrouch && (ch & g_pad.bCrouch)) {
            const bool down = (b & g_pad.bCrouch) != 0;
            if (down) crouchSent = g_set.key[ACT_SLIDE] && !g.huntOn() ? padCrouchAction(g.player.slideT > 0, g.player.sprinting, g.player.crouched) : ACT_CROUCH;
            g.inputKey(g_set.key[crouchSent], down, false);
        }
        Map maps[] = { {g_pad.bJump, ACT_JUMP}, {g_pad.bReload, ACT_RELOAD}, {g_pad.bGrenade, ACT_GRENADE},
                       {g_pad.bMelee, ACT_KNIFE}, {g_pad.bSprint, ACT_SPRINT},
                       {0x0008, ACT_THROWKNIFE},        // d-pad right: hold to aim a throwing knife, release to throw
                       {0x0100, ACT_GRENADE_TYPE}, {0x0020, ACT_FIELD_UPGRADE}, {0x0001, ACT_STREAK} };   // LB tactical, BACK field upgrade, d-pad up streak
        for (auto& m : maps) if (m.m && (ch & m.m)) g.inputKey(g_set.key[m.act], (b & m.m) != 0, false);
        if (edge(g_pad.bSwitch)) g.wheelQueue += 1;
        if (edge(0x0004)) g.inputKey('Q', true, false);                         // d-pad left: quick swap
        if (edge(0x0002)) g.inputKey(g_set.key[ACT_WEAPON_MENU], true, false);  // d-pad down: weapon menu
        if (edge(0x0010)) g.inputKey(VK_ESCAPE, true, false);                   // START = pause (same state machine as keyboard)
    } else {
        for (int i = 0; i < 4; i++) if (mvDown[i]) { g.inputKey(g_set.key[moveAct[i]], false, false); mvDown[i] = false; }
        if (prevFire) { g.inputKey(g_set.key[ACT_FIRE], false, false); prevFire = false; }
        if (prevAds) { g.inputKey(g_set.key[ACT_AIM], false, false); prevAds = false; }
        bool want[4] = { (b & 0x1) || ly > 0.5f, (b & 0x2) || ly < -0.5f, (b & 0x4) || lx < -0.5f, (b & 0x8) || lx > 0.5f };
        int vk[4] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
        for (int i = 0; i < 4; i++) {
            if (want[i]) {
                if (!navDown[i]) { g.inputKey(vk[i], true, false); navRep[i] = 0.4f; }
                else if ((navRep[i] -= dt) <= 0) { g.pressed[vk[i]] = true; navRep[i] = 0.09f; }
            } else if (navDown[i]) g.inputKey(vk[i], false, false);
            navDown[i] = want[i];
        }
        const bool deadControls=g.state==ST_DEAD&&!g.pauseMenuOpen()&&!(g.pvpOn()&&g.pvpm.over);
        for(WORD button:{WORD(0x1000),WORD(0x2000),WORD(0x0010),WORD(0x4000),WORD(0x8000)}) {
            const int key=padMenuKey(button,deadControls,g_set.key[ACT_GRENADE_TYPE]);
            if(key&&(ch&button))g.inputKey(key,(b&button)!=0,false);
        }
        if (g.armoryVisible()) {   // sticks orbit the Gunsmith preview; bumpers / X reach the toolkit directly
            armory::uiOrbit(g.armoryUi,lkx*dt*1.6f,-lky*dt*1.6f,(rt-lt)*dt*.7f);
        }
    }
    prevBtn = b;
}
