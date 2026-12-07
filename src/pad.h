#pragma once
// Controller support (XInput, xinput1_4.dll loaded dynamically: no import lib, game runs fine without a pad).
// Pure shaping helpers are exposed so padtest can verify them headless.
struct PadConfig {
    float stickDead = 0.20f;    // radial deadzone for both sticks (0..0.5)
    float triggerDead = 0.12f;  // trigger threshold for fire / ADS
    float lookSens = 1.0f;      // 0.25..3
    float curve = 1.6f;         // aim response exponent (1 = linear, 2 = quadratic; slow near center, fast at the edge)
    bool  vibration = false;    // rumble on hit / fire (optional, off by default)
    bool  invertY = false;
    // rebinding (breach_pad.cfg): logical slot -> XInput button mask (0x1000 A, 0x2000 B, 0x4000 X, 0x8000 Y, 0x100 LB, 0x200 RB, 0x40 L3, 0x80 R3, 0x10 START, 0x20 BACK)
    unsigned short bJump = 0x1000, bCrouch = 0x2000, bReload = 0x4000, bSwitch = 0x8000, bGrenade = 0x200, bMelee = 0x80, bSprint = 0x40;
};
extern PadConfig g_pad;

// shaped (x,y) in -1..1: radial deadzone rescaled so there is no jump at its edge, then a response curve
void padShapeStick(float x, float y, float dead, float curve, float& ox, float& oy);
float padShapeTrigger(float v, float dead);          // 0..1 in, 0..1 out (rescaled above the deadzone)
void padConfigLoad();                                // breach_pad.cfg next to the exe (missing = defaults)
void padConfigSave();
bool padAvailable();                                 // a controller is connected
bool padInUse();                                     // the last input came from the controller (menu glyphs)
void padNoteKeyboardMouse();                         // window messages: keyboard / mouse took over
unsigned short padPressedButtons();                  // XInput buttons newly pressed in the last padFrame
void padRumble(float low, float high, float seconds);
const char* padButtonName(unsigned short mask);       // "A", "LB", "D-PAD UP"...; "" for an unknown mask
const char* padActionName(int action);               // button label for a keyboard action; "" when the pad has none
// The crouch button slides out of a sprint (and ends the slide), as the slide key does; otherwise it crouches.
int padCrouchAction(bool sliding, bool sprinting, bool crouched);
class Game;
void padFrame(Game& g, float dt);                    // once per frame before Game::update
int runPadTests();
