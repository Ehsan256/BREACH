// Headless controller math tests. "[padtest]" lines; run from --alltests.
#include <cmath>
#include <cstdio>
void logLine(const char* fmt, ...);
#include "pad.h"
#include "settings.h"
#include "tutorial.h"
int padMenuKey(unsigned short button,bool dead,int gadgetKey);
static int p_, f_;
static void rep(const char* n, bool ok) { if (ok) p_++; else f_++; logLine("[padtest] %s  %s", ok ? "PASS" : "FAIL", n); }
int runPadTests() {
    p_ = f_ = 0;
    float x, y, lin;
    padShapeStick(0.1f, 0.1f, 0.2f, 1.6f, x, y); rep("inside deadzone = 0", x == 0 && y == 0);
    padShapeStick(1, 0, 0.2f, 1.6f, x, y); rep("full deflection = 1", std::fabs(x - 1) < 1e-4f && y == 0);
    padShapeStick(0.21f, 0, 0.2f, 1.6f, x, y); rep("no jump just above deadzone", x > 0 && x < 0.01f);
    padShapeStick(0.6f, 0.0f, 0.2f, 2.0f, x, y); padShapeStick(0.6f, 0.0f, 0.2f, 1.0f, lin, y); rep("curve slows mid deflection", x < lin);
    padShapeStick(0.5f, 0.5f, 0.2f, 1.6f, x, y); rep("diagonal symmetric", std::fabs(x - y) < 1e-5f && x > 0);
    padShapeStick(NAN, 0, 0.2f, 1.6f, x, y); rep("NaN input is safe", x == 0 && y == 0);
    padShapeStick(-1, 1, 0.2f, 1.6f, x, y); rep("clamped to unit range", std::fabs(x) <= 1 && std::fabs(y) <= 1);
    rep("trigger below dead = 0", padShapeTrigger(0.1f, 0.12f) == 0);
    rep("trigger full = 1", std::fabs(padShapeTrigger(1.0f, 0.12f) - 1) < 1e-5f);
    rep("trigger monotonic", padShapeTrigger(0.5f, 0.12f) < padShapeTrigger(0.7f, 0.12f));
    rep("death screen A requests Space respawn or selects a gadget",padMenuKey(0x1000,true,'Y')==0x20);
    rep("menu and results A retains Enter confirmation",padMenuKey(0x1000,false,'Y')==0x0d);
    rep("death screen X saves the gadget draft",padMenuKey(0x4000,true,'Y')==0x0d);
    rep("death screen Y uses the player's gadget binding",padMenuKey(0x8000,true,'U')=='U');
    rep("B and Start retain cancel without requesting respawn",padMenuKey(0x2000,true,'Y')==0x1b&&padMenuKey(0x0010,true,'Y')==0x1b);
    rep("ordinary menus do not steal X or Y",padMenuKey(0x4000,false,'Y')==0&&padMenuKey(0x8000,false,'Y')==0);
    rep("crouch button slides out of a sprint and ends a slide", padCrouchAction(false, true, false) == ACT_SLIDE && padCrouchAction(true, false, true) == ACT_SLIDE);
    rep("crouch button crouches when not sprinting", padCrouchAction(false, false, false) == ACT_CROUCH && padCrouchAction(false, true, true) == ACT_CROUCH);
    bool prompts = true;
    for (int i = 0; i < TS_COUNT; i++) {
        const std::string s = tutorialFill(Tutorial::hint(i), true);
        prompts &= s.find('{') == std::string::npos && s.find("MOUSE") == std::string::npos && s.find("SCROLL") == std::string::npos && s.find("PRESS  ") == std::string::npos;
    }
    rep("tutorial prompts name controller buttons while a pad is in use", prompts);
    rep("tutorial slide prompt follows the crouch button", tutorialFill("{SLIDE}", true) == padButtonName(g_pad.bCrouch) && tutorialFill("{FIRE}", true) == "RT");
    padConfigLoad(); rep("config values sane", g_pad.stickDead >= 0 && g_pad.stickDead <= 0.5f && g_pad.curve >= 1);
    return f_;
}
