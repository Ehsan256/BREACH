#pragma once
// C15: co-op revive. Pure data model + tick logic (no rendering, no packets) so it is headless-testable (settings_test.cpp).
// A downed teammate bleeds out in REVIVE_BLEED seconds; a living teammate within REVIVE_RANGE who HOLDS F for REVIVE_HOLD seconds brings
// them back with REVIVE_HEALTH hp. Letting go resets the hold; the bleed-out timer is paused while somebody is reviving.
// Game::updateRevive (revive.cpp) drives the local player's side. TODO(net agent): broadcast downed / revived / bled-out per player id
// (Game::revive[id] is indexed by net player id) and set revive[id].downed + revivePos[id] from remote snapshots; no packet format is touched here.
static const float REVIVE_HOLD = 4.0f;       // seconds F must be held   (plan C15)
static const float REVIVE_BLEED = 30.0f;     // seconds until a downed player dies  (GUESS: plan only says "bleed-out timer")
static const float REVIVE_RANGE = 1.8f;      // metres, feet to feet     (GUESS)
static const float REVIVE_HEALTH = 40.0f;    // hp after a revive        (GUESS)
static const int   REVIVE_SLOTS = 8;

struct ReviveState {
    bool downed = false;
    float bleed = 0.0f;       // seconds left while downed
    float progress = 0.0f;    // 0..1 hold progress
    int reviver = -1;         // who is reviving right now (-1 = nobody)
};

enum ReviveEvent { REV_NONE = 0, REV_REVIVED, REV_BLED_OUT };

inline void reviveDown(ReviveState& s) { s.downed = true; s.bleed = REVIVE_BLEED; s.progress = 0.0f; s.reviver = -1; }
inline void reviveClear(ReviveState& s) { s = ReviveState(); }

// One step. `holding` = a living teammate in range is holding F. Returns the event that happened this step.
inline int reviveTick(ReviveState& s, float dt, bool holding, int reviverId) {
    if (!s.downed) return REV_NONE;
    if (holding) {
        s.reviver = reviverId;
        s.progress += dt / REVIVE_HOLD;
        if (s.progress >= 1.0f) { reviveClear(s); return REV_REVIVED; }
        return REV_NONE;                       // bleed-out is paused while being revived
    }
    s.reviver = -1;
    s.progress = 0.0f;
    s.bleed -= dt;
    if (s.bleed <= 0.0f) { reviveClear(s); return REV_BLED_OUT; }
    return REV_NONE;
}
