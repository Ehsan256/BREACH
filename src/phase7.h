#pragma once
// Phase 7 (photo / editor / perf / dormant cleanup): pure rules shared by
// Game and the headless tests. No game.h / Windows dependency, so this
// module also compiles in the Linux harness. Items: #13 photo mode +
// emote/taunt wheel, #14 map editor lite (Skyfall / Derby arena layouts),
// #15 enemy draw-call merge accounting + far LOD, #16 dormant
// S&D/Castel/Train tombstones + save migration. See docs/PHASE7.md.
#include "math.h"
#include "match_settings.h"
#include <string>
#include <vector>

namespace p7 {

// ---- #13 photo mode --------------------------------------------------------
// Local free camera + hidden HUD. "Freeze" stops the local simulation only
// where that cannot desync anyone: offline, or on the LAN host's own body
// input (the match keeps ticking for everyone else; a client never freezes
// the host). The host toggle gates the whole feature for every player.
struct PhotoGate { bool ok = false; const char* why = ""; };
PhotoGate photoGate(bool enabled, bool inMatch, bool matchOver);
bool photoFreezeAllowed(bool netActive, bool isHost);   // offline or host
// Freecam must never outlive the life/match it was opened in: exit on
// death, match end, or leaving play (menu/pause handled by the caller
// clearing freecam with the same helper).
bool photoExitNeeded(bool alive, bool inMatch, bool matchOver);
constexpr float PHOTO_CAM_SPEED = 9.f;                  // m/s, shift = x3
constexpr float PHOTO_CAM_RADIUS = 140.f;               // from arena centre
constexpr float PHOTO_CAM_MIN_Y = -2.f, PHOTO_CAM_MAX_Y = 90.f;
// One free-cam step: axes are -1..1 (strafe, rise, forward), mouse deltas
// already scaled to radians. Position is clamped to the photo volume.
Vec3 photoCamStep(Vec3 pos, float& yaw, float& pitch, float strafe,
                  float rise, float forward, float dYaw, float dPitch,
                  float dt, bool fast);

// ---- #13 emote / taunt wheel ----------------------------------------------
// Eight replicated poses. The host owns the anti-spam cooldown; clients
// only request (MI EM). Sealed while seated (Derby/Death Race cars),
// disguised (Hunt/Prop Panic) or dead, so an emote can never leak a
// disguise or fight a vehicle body.
constexpr int EMOTE_COUNT = 8;
constexpr float EMOTE_COOLDOWN = 2.5f;        // host anti-spam, seconds
constexpr float EMOTE_REPEAT_COOLDOWN = 5.f;  // same emote again
struct EmoteDef {
    const char* name;
    float duration;     // pose length, seconds
    float soundPitch;   // multiplier on the shared UI/voice blip
    float bob;          // body bob amplitude, metres
    float lean;         // body lean, radians
    float armRaise;     // 0..1 presentation arm lift (marker height)
};
const EmoteDef& emoteDef(int emote);          // clamped 0..EMOTE_COUNT-1
bool emoteValid(int emote);
struct EmoteGate { bool ok = false; const char* why = ""; };
EmoteGate emoteGate(bool enabled, bool alive, bool sealed, int emote,
                    float now, float readyAt, int lastEmote, float lastAt);
// Wheel sector from a stick/mouse offset; -1 inside the centre deadzone.
int emoteFromWheel(float dx, float dy);
// Pose envelope 0..1 over the emote (ease in, hold, ease out).
float emoteEnvelope(float age, float duration);

// ---- #14 map editor lite ---------------------------------------------------
// Crates and ramps on a 1 m grid for the two fixed arenas. A layout is a
// small validated value: it saves to a text file, the host shares it on
// LAN (reliable LAY line), and every peer rebuilds the same colliders.
enum ArenaKind { ARENA_SKYFALL = 0, ARENA_DERBY = 1, ARENA_COUNT };
enum PieceKind { PIECE_CRATE = 0, PIECE_RAMP = 1, PIECE_COUNT };
constexpr int LAYOUT_MAX_PIECES = 64;
constexpr int LAYOUT_MAX_RAMPS = 24;
constexpr int LAYOUT_MAX_LEVEL = 2;           // stack height 0..2
constexpr float CRATE_SIZE = 1.2f;            // cube edge, metres
constexpr float RAMP_LENGTH = 2.4f, RAMP_WIDTH = 1.2f, RAMP_RISE = 1.2f;
struct Piece {
    int kind = PIECE_CRATE;
    int gx = 0, gz = 0;     // grid cell, 1 m, arena centre = 0,0
    int yaw = 0;            // quarter turns 0..3 (ramp ascent direction)
    int level = 0;          // stack level 0..LAYOUT_MAX_LEVEL
    bool operator==(const Piece& o) const {
        return kind == o.kind && gx == o.gx && gz == o.gz &&
               yaw == o.yaw && level == o.level;
    }
};
struct Layout {
    int arena = ARENA_SKYFALL;
    std::vector<Piece> pieces;
    bool operator==(const Layout& o) const {
        return arena == o.arena && pieces == o.pieces;
    }
};
float arenaRadius(int arena);        // placement bound from centre
float arenaFloorY(int arena);        // world Y of the arena floor
// Full validation with a human-readable reason. Caps, bounds, grid,
// overlap (same cell+level), support (level>0 needs a piece below) and
// centre spawn clearance are all enforced here, host and client alike.
bool layoutValid(const Layout& layout, std::string* why = nullptr);
// Would adding this piece keep the layout valid? (editor ghost check)
bool layoutCanAdd(const Layout& layout, const Piece& piece,
                  std::string* why = nullptr);
// Compact text form, one line, used for both the save file and the wire:
//   BL1 <arena> <count> <kind>,<gx>,<gz>,<yaw>,<level>;...
std::string layoutEncode(const Layout& layout);
bool layoutDecode(const std::string& line, Layout& out);  // strict
unsigned layoutHash(const Layout& layout);                // FNV-1a of encode
// World-space footprint centre / top of a piece (floor-relative Y added).
Vec3 pieceCentre(const Layout& layout, const Piece& piece);

// ---- #15 enemy draw-call merge accounting ----------------------------------
// The renderer collects every enemy part, groups identical
// (mesh, material slot, surface texture, surface kind, heat) draws and
// issues one instanced draw per group (per-instance colour rides the
// instance tint). This pure counter is the before/after accounting the
// tests and the perf log share; fallback parts (held weapons, muzzle
// flash, signature/extraction meshes) stay individual draws.
struct DrawKey {
    int mesh = -1, slot = -1, surface = 0, heat = 1, normalOn = 0;
    unsigned tex = 0;
    int colQ[3] = {0, 0, 0};   // base colour quantized to 1/32 steps
    bool operator==(const DrawKey& o) const {
        return mesh == o.mesh && slot == o.slot && surface == o.surface &&
               heat == o.heat && normalOn == o.normalOn && tex == o.tex &&
               colQ[0] == o.colQ[0] && colQ[1] == o.colQ[1] &&
               colQ[2] == o.colQ[2];
    }
    bool operator<(const DrawKey& o) const {
        if (mesh != o.mesh) return mesh < o.mesh;
        if (slot != o.slot) return slot < o.slot;
        if (tex != o.tex) return tex < o.tex;
        if (surface != o.surface) return surface < o.surface;
        if (heat != o.heat) return heat < o.heat;
        if (normalOn != o.normalOn) return normalOn < o.normalOn;
        for (int i = 0; i < 3; i++)
            if (colQ[i] != o.colQ[i]) return colQ[i] < o.colQ[i];
        return false;
    }
};
inline int quantizeColor(float c) {
    int q = (int)(c * 32.f + (c >= 0 ? 0.5f : -0.5f));
    return q < -64 ? -64 : q > 160 ? 160 : q;
}
struct MergeCount { int before = 0, after = 0, groups = 0, fallback = 0; };
MergeCount mergeCount(const std::vector<DrawKey>& keys, int fallback);
// Far-enemy LOD: sub-pixel slots are dropped past this range (the merge
// keeps the silhouette slots). Slot ids mirror models.h SL_*.
constexpr float ENEMY_LOD_FAR = 45.f;    // existing glove/metal/gear cut
constexpr float ENEMY_LOD_MID = 28.f;    // Phase 7 accent/boot/helm cut
bool enemySlotLodSkip(int slot, float dist);

// ---- #16 dormant mode tombstones -------------------------------------------
// PVP_SND (3), PVP_CASTEL (8) and PVP_TRAIN (10) keep their enum values,
// wire fields and save bits forever; their simulations are deleted. Old
// saves migrate: a removed selected mode falls back, removed Quick Play
// bits are cleared, everything else is untouched.
bool dormantMode(int mode);                       // 3 / 8 / 10
int migrateSavedMode(int mode, int fallback);     // removed -> fallback
unsigned migrateQuickModes(unsigned mask);        // clears removed bits

} // namespace p7

// Replicated Phase 7 state (PV snapshot "P7" extension, pvp.cpp): live
// emotes and the shared arena layout revision/hash. The layout body rides
// the reliable "LAY" line (host -> clients); the snapshot only proves
// which revision a client should have applied.
struct P7Emote { int id = 0, emote = 0; float until = 0; };
struct P7State {
    std::vector<P7Emote> emotes;
    int layoutRev = 0;
    unsigned layoutHash = 0;
    p7::Layout layout;          // applied layout (host-authored)
    bool layoutApplied = false;
    void reset() { *this = P7State(); }
};
