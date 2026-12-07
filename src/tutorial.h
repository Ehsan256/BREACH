#pragma once
// Tutorial / shooting range (TRAINING GROUNDS, hidden map key "tutorial"): a small step engine plus Game glue.
// The engine (tutorial.cpp) is pure: it consumes per-frame TutInput facts and advances through the steps; tutorial_game.cpp
// derives those facts from the Game, spawns target dummies and draws the prompt in the HUD prompt zone.
#include <string>
enum TutStepId {
    TS_MOVE = 0, TS_LOOK, TS_SPRINT, TS_TACSPRINT, TS_CROUCH, TS_SLIDE, TS_JUMP, TS_MANTLE, TS_SHOOT, TS_ADS, TS_RELOAD, TS_GRENADE,
    TS_MELEE, TS_SWAP, TS_LOADOUT, TS_UPGRADE, TS_DONE,
    TS_COUNT = TS_DONE
};

struct TutInput {
    float dt = 0;
    float moved = 0;          // horizontal metres walked this frame
    float looked = 0;         // radians turned this frame
    bool sprinting = false;
    bool tacSprinting = false, crouched = false, slid = false;
    bool loadoutOpened = false;   // the Change Class screen was shown
    bool jumped = false, mantled = false, reloaded = false, grenade = false, melee = false, swapped = false;
    bool upgradeOpen = false;
    int hits = 0;             // dummy hits this frame
    bool aiming = false;      // ADS fully raised
};

struct Tutorial {
    bool active = false;
    int step = TS_MOVE;
    float stepT = 0;          // seconds spent on this step
    float acc = 0;            // progress accumulator for the step (metres / radians / seconds / counts)
    float flash = 0;          // "step done" flash timer
    void begin() { active = true; step = TS_MOVE; stepT = acc = flash = 0; }
    void update(const TutInput& in);
    void skip();              // advance without the goal
    bool done() const { return step >= TS_DONE; }
    static float goal(int step);
    float progress() const;   // 0..1 for the current step
    static const char* title(int step);
    static const char* hint(int step);   // action text, "{KEY}" markers are replaced by the glue with the player's bindings
};

int runTutorialTests();
// The hint with its markers replaced: keyboard bindings, or controller buttons (pad).
std::string tutorialFill(const char* tmpl, bool pad);
class Game;
void tutorialFrame(Game& g, float dt);   // called once per frame after Game::update (no-op unless the current map is the tutorial)
void tutorialDraw(Game& g);              // HUD prompt (no-op when inactive)
