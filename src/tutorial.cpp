// Tutorial step engine (pure logic) + its headless test ("[tutorialtest]").
#include <cmath>
#include <cstdio>
#include "tutorial.h"
void logLine(const char* fmt, ...);

float Tutorial::goal(int s) {
    switch (s) {
        case TS_MOVE: return 6.0f;       // metres
        case TS_LOOK: return 3.0f;       // radians
        case TS_SPRINT: return 2.0f;     // seconds
        case TS_TACSPRINT: return 0.8f;  // seconds
        case TS_CROUCH: return 0.5f;     // seconds
        case TS_SLIDE: case TS_LOADOUT: return 1.0f;
        case TS_JUMP: case TS_MANTLE: case TS_RELOAD: case TS_GRENADE: case TS_MELEE: case TS_SWAP: return 1.0f;
        case TS_SHOOT: return 3.0f;      // hits
        case TS_ADS: return 2.0f;        // hits while aiming
        case TS_UPGRADE: return 0.5f;    // menu opened
    }
    return 1.0f;
}
const char* Tutorial::title(int s) {
    static const char* t[TS_COUNT] = { "MOVE", "LOOK AROUND", "SPRINT", "TACTICAL SPRINT", "CROUCH", "SLIDE", "JUMP", "MANTLE", "SHOOT THE TARGETS", "AIM DOWN SIGHTS", "RELOAD",
                                       "GRENADE", "GUN BASH", "SWAP WEAPON", "LOADOUT", "UPGRADE MENU" };
    return (s >= 0 && s < TS_COUNT) ? t[s] : "TRAINING COMPLETE";
}
const char* Tutorial::hint(int s) {
    static const char* h[TS_COUNT] = {
        "WALK WITH {FORWARD} {LEFT} {BACK} {RIGHT}", "MOVE THE MOUSE TO LOOK AROUND", "{SPRINTHOW} WHILE MOVING FORWARD",
        "{TACHOW} FOR A FASTER, LIMITED SPRINT", "{CROUCHHOW} TO CROUCH", "SPRINT, THEN PRESS {SLIDE} TO SLIDE\n{SLIDE} OR {JUMP} ENDS IT EARLY",
        "PRESS {JUMP}", "FACE A LEDGE, MOVE FORWARD AND PRESS {JUMP}\nSPRINT AT LOW COVER TO VAULT IT", "{FIRE} TO SHOOT THE TARGET DUMMIES",
        "{AIMHOW} AND HIT 2 TARGETS", "PRESS {RELOAD}", "PRESS {GRENADE} TO THROW A GRENADE", "PRESS {KNIFE} TO STRIKE WITH YOUR GUN",
        "SCROLL OR PRESS 1 / 2 TO SWAP WEAPONS\nQ GOES BACK TO THE LAST ONE",
        "{CLASSHOW} TO CHANGE CLASS: GUNS, GEAR, PERKS\n{GRENADE} LETHAL   {TACTICAL} TACTICAL   {FIELD} FIELD UPGRADE   {STREAK} STREAK",
        "PRESS U FOR THE UPGRADE MENU" };
    return (s >= 0 && s < TS_COUNT) ? h[s] : "ALL DONE - LEAVE WHENEVER YOU LIKE";
}
float Tutorial::progress() const {
    if (done()) return 1.0f;
    float g = goal(step);
    float p = acc / g;
    return p < 0 ? 0 : (p > 1 ? 1 : p);
}
void Tutorial::skip() { if (!done()) { step++; stepT = acc = 0; flash = 1.0f; } }
void Tutorial::update(const TutInput& in) {
    if (!active) return;
    if (flash > 0) flash -= in.dt;
    if (done()) return;
    stepT += in.dt;
    switch (step) {
        case TS_MOVE: acc += (in.moved > 0 && in.moved < 100) ? in.moved : 0; break;
        case TS_LOOK: acc += (in.looked > 0 && in.looked < 100) ? in.looked : 0; break;
        case TS_SPRINT: if (in.sprinting) acc += in.dt; break;
        case TS_TACSPRINT: if (in.tacSprinting) acc += in.dt; break;
        case TS_CROUCH: if (in.crouched) acc += in.dt; break;
        case TS_SLIDE: if (in.slid) acc += 1; break;
        case TS_LOADOUT: if (in.loadoutOpened) acc += 1; break;
        case TS_JUMP: if (in.jumped) acc += 1; break;
        case TS_MANTLE: if (in.mantled) acc += 1; break;
        case TS_SHOOT: acc += (float)in.hits; break;
        case TS_ADS: if (in.aiming) acc += (float)in.hits; break;
        case TS_RELOAD: if (in.reloaded) acc += 1; break;
        case TS_GRENADE: if (in.grenade) acc += 1; break;
        case TS_MELEE: if (in.melee) acc += 1; break;
        case TS_SWAP: if (in.swapped) acc += 1; break;
        case TS_UPGRADE: if (in.upgradeOpen) acc += 1; break;
    }
    if (acc >= goal(step)) { step++; stepT = acc = 0; flash = 1.0f; }
}

namespace {
int p_, f_;
void rep(const char* n, bool ok) { if (ok) p_++; else f_++; logLine("[tutorialtest] %s  %s", ok ? "PASS" : "FAIL", n); }
}
int runTutorialTests() {
    p_ = f_ = 0;
    Tutorial t; t.begin();
    TutInput in; in.dt = 0.1f;
    rep("starts on MOVE", t.step == TS_MOVE && t.active);
    in.looked = 5; t.update(in); rep("wrong action does not advance", t.step == TS_MOVE);
    in = TutInput(); in.dt = 0.1f; in.moved = 0.5f; for (int i = 0; i < 12; i++) t.update(in);
    rep("6 m of walking completes MOVE", t.step == TS_LOOK);
    in = TutInput(); in.dt = 0.1f; in.looked = 0.5f; for (int i = 0; i < 6; i++) t.update(in);
    rep("turning completes LOOK", t.step == TS_SPRINT);
    in = TutInput(); in.dt = 0.5f; in.sprinting = false; for (int i = 0; i < 10; i++) t.update(in);
    rep("sprint needs sprinting", t.step == TS_SPRINT);
    in.sprinting = true; for (int i = 0; i < 4; i++) t.update(in);
    rep("2 s of sprinting completes SPRINT", t.step == TS_TACSPRINT);
    TutInput tac; tac.dt = 0.5f; tac.sprinting = true; t.update(tac); rep("a plain sprint is not a tactical sprint", t.step == TS_TACSPRINT);
    tac.tacSprinting = true; t.update(tac); t.update(tac); rep("tactical sprint", t.step == TS_CROUCH);
    TutInput cr; cr.dt = 0.6f; cr.crouched = true; t.update(cr); rep("crouch", t.step == TS_SLIDE);
    TutInput sl; sl.dt = 0.1f; sl.slid = true; t.update(sl); rep("slide", t.step == TS_JUMP);
    in = TutInput(); in.dt = 0.1f; in.jumped = true; t.update(in); rep("jump", t.step == TS_MANTLE);
    in = TutInput(); in.dt = 0.1f; in.mantled = true; t.update(in); rep("mantle", t.step == TS_SHOOT);
    in = TutInput(); in.dt = 0.1f; in.hits = 3; t.update(in); rep("three hits complete SHOOT", t.step == TS_ADS);
    in = TutInput(); in.dt = 0.1f; in.hits = 5; in.aiming = false; t.update(in); rep("hip hits do not count for ADS", t.step == TS_ADS);
    in.aiming = true; t.update(in); rep("aimed hits complete ADS", t.step == TS_RELOAD);
    TutInput r; r.dt = 0.1f; r.reloaded = true; t.update(r); rep("reload", t.step == TS_GRENADE);
    TutInput gr; gr.dt = 0.1f; gr.grenade = true; t.update(gr); rep("grenade", t.step == TS_MELEE);
    TutInput me; me.dt = 0.1f; me.melee = true; t.update(me); rep("melee", t.step == TS_SWAP);
    TutInput sw; sw.dt = 0.1f; sw.swapped = true; t.update(sw); rep("swap", t.step == TS_LOADOUT);
    TutInput lo; lo.dt = 0.1f; lo.loadoutOpened = true; t.update(lo); rep("opening Change Class completes LOADOUT", t.step == TS_UPGRADE);
    TutInput up; up.dt = 0.1f; up.upgradeOpen = true; t.update(up); rep("upgrade menu completes the tutorial", t.done());
    t.update(up); rep("done is stable", t.done() && t.progress() == 1.0f);
    Tutorial s; s.begin(); for (int i = 0; i < TS_COUNT; i++) s.skip();
    rep("skip walks through every step", s.done());
    bool texts = true; for (int i = 0; i <= TS_COUNT; i++) if (!Tutorial::title(i)[0] || !Tutorial::hint(i)[0]) texts = false;
    rep("every step has a title and a hint", texts);
    Tutorial n; n.begin(); TutInput bad; bad.dt = 0.1f; bad.moved = NAN; n.update(bad);
    rep("NaN input never advances or corrupts progress", n.step == TS_MOVE && n.acc == 0);
    return f_;
}
