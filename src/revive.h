#pragma once
// C15: co-op revive. Pure data model + tick logic (no rendering, no packets) so it is headless-testable (settings_test.cpp).
// A downed teammate bleeds out in REVIVE_BLEED seconds; a living teammate within REVIVE_RANGE who HOLDS F for REVIVE_HOLD seconds brings
// them back with REVIVE_HEALTH hp. Letting go resets the hold; the bleed-out timer is paused while somebody is reviving.
// Game::updateRevive (revive.cpp) drives the local player's side. TODO(net agent): broadcast downed / revived / bled-out per player id
// (Game::revive[id] is indexed by net player id) and set revive[id].downed + revivePos[id] from remote snapshots; no packet format is touched here.
static const float REVIVE_HOLD = 4.0f;       // seconds F must be held   (plan C15)
static const float REVIVE_RESPAWN_LOCK = 3.0f;   // seconds after going down before the downed player may give up and respawn
static const float REVIVE_BLEED = 10.0f;     // seconds until a downed player dies  (GUESS: plan only says "bleed-out timer")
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

// ---- network side. The HOST owns the state (downed / bleed / progress / reviver). It broadcasts one "VR" line per player:
//   VR <id> <rev> <downed> <revived> <bleedDs> <progPct> <reviver> <x> <y> <z>
// `rev` grows with every host-side change of a slot, so a stale unreliable refresh can never undo a newer reliable notice.
// Reliable on change (down / revived / bled out) and on a late join (burst of every downed slot), unreliable 5 Hz refresh of downed slots
// and of recently cleared ones. Clients send "VH <target> <0|1>" (unreliable, 10 Hz while holding F) and the host validates the range.
#include <string>
#include <cstdio>
struct ReviveWire { int id = 0, rev = 0, downed = 0, revived = 0, bleedDs = 0, progPct = 0, reviver = -1; float x = 0, y = 0, z = 0; };
inline std::string reviveEncode(const ReviveWire& w) {
    char b[160];
    snprintf(b, sizeof b, "VR %d %d %d %d %d %d %d %.2f %.2f %.2f", w.id, w.rev, w.downed, w.revived, w.bleedDs, w.progPct, w.reviver, w.x, w.y, w.z);
    return b;
}
inline bool reviveDecode(const char* l, ReviveWire& w) {
    ReviveWire t;
    if (sscanf(l, "VR %d %d %d %d %d %d %d %f %f %f", &t.id, &t.rev, &t.downed, &t.revived, &t.bleedDs, &t.progPct, &t.reviver, &t.x, &t.y, &t.z) != 10) return false;
    if (t.id < 0 || t.id >= REVIVE_SLOTS) return false;
    w = t;
    return true;
}
struct ReviveNet {
    int rev[REVIVE_SLOTS] = {0}, seen[REVIVE_SLOTS] = {0}, handled[REVIVE_SLOTS] = {0};
    float holdT[REVIVE_SLOTS] = {0};        // host: seconds a remote hold stays valid (refreshed by VH 1)
    int holdBy[REVIVE_SLOTS] = {0};         // host: net id of the remote reviver
    float clearT[REVIVE_SLOTS] = {0};       // host: keep refreshing the cleared state for a while (lost reliable notice insurance)
    bool revivedFlag[REVIVE_SLOTS] = {false};
    bool died[REVIVE_SLOTS] = {false};      // host: this player's current death already produced a downed state
    int localHold = -1;                     // host: slot the local player is holding F on this frame
    float sendT = 0, holdSendT = 0;
    int joined = -1, lastHoldTarget = -1; bool lastHold = false;
    void reset() { *this = ReviveNet(); }
};
