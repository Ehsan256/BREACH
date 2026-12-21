// Phase 7 pure rules (see phase7.h / docs/PHASE7.md).
#include "phase7.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace p7 {

// ---- #13 photo mode --------------------------------------------------------
PhotoGate photoGate(bool enabled, bool inMatch, bool matchOver) {
    if (!enabled) return {false, "PHOTO MODE DISABLED BY HOST"};
    if (!inMatch) return {false, "PHOTO MODE NEEDS A MATCH"};
    if (matchOver) return {false, "MATCH OVER"};
    return {true, ""};
}
bool photoFreezeAllowed(bool netActive, bool isHost) {
    return !netActive || isHost;
}
bool photoExitNeeded(bool alive, bool inMatch, bool matchOver) {
    return !alive || !inMatch || matchOver;
}
Vec3 photoCamStep(Vec3 pos, float& yaw, float& pitch, float strafe,
                  float rise, float forward, float dYaw, float dPitch,
                  float dt, bool fast) {
    yaw += dYaw;
    pitch = std::max(-1.52f, std::min(1.52f, pitch + dPitch));
    const float speed = PHOTO_CAM_SPEED * (fast ? 3.f : 1.f) *
                        std::max(0.f, std::min(dt, 0.1f));
    const Vec3 fwd(-std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                   -std::cos(yaw) * std::cos(pitch));
    const Vec3 right(std::cos(yaw), 0, -std::sin(yaw));
    pos += fwd * (forward * speed) + right * (strafe * speed) +
           Vec3(0, rise * speed, 0);
    const float flat = std::sqrt(pos.x * pos.x + pos.z * pos.z);
    if (flat > PHOTO_CAM_RADIUS && flat > 0.001f) {
        pos.x *= PHOTO_CAM_RADIUS / flat;
        pos.z *= PHOTO_CAM_RADIUS / flat;
    }
    pos.y = std::max(PHOTO_CAM_MIN_Y, std::min(PHOTO_CAM_MAX_Y, pos.y));
    return pos;
}

// ---- #13 emote / taunt wheel ----------------------------------------------
namespace {
const EmoteDef EMOTES[EMOTE_COUNT] = {
    // name      dur   pitch  bob    lean   arm
    {"WAVE",     1.6f, 1.30f, 0.03f, 0.04f, 1.0f},
    {"SALUTE",   1.4f, 0.90f, 0.00f, 0.00f, 0.8f},
    {"TAUNT",    1.8f, 0.70f, 0.06f, 0.12f, 0.4f},
    {"DANCE",    2.6f, 1.50f, 0.09f, 0.16f, 0.9f},
    {"POINT",    1.2f, 1.10f, 0.01f, 0.06f, 0.7f},
    {"CLAP",     1.8f, 1.20f, 0.04f, 0.02f, 0.6f},
    {"BOW",      1.6f, 0.80f, 0.00f, 0.35f, 0.1f},
    {"FLEX",     1.8f, 0.60f, 0.02f,-0.05f, 1.0f},
};
} // namespace
const EmoteDef& emoteDef(int emote) {
    return EMOTES[std::max(0, std::min(EMOTE_COUNT - 1, emote))];
}
bool emoteValid(int emote) { return emote >= 0 && emote < EMOTE_COUNT; }
EmoteGate emoteGate(bool enabled, bool alive, bool sealed, int emote,
                    float now, float readyAt, int lastEmote, float lastAt) {
    if (!enabled) return {false, "EMOTES DISABLED BY HOST"};
    if (!emoteValid(emote)) return {false, "UNKNOWN EMOTE"};
    if (!alive) return {false, "DEAD"};
    if (sealed) return {false, "SEALED IN THIS MODE"};
    if (now < readyAt) return {false, "EMOTE COOLDOWN"};
    if (emote == lastEmote && now - lastAt < EMOTE_REPEAT_COOLDOWN)
        return {false, "SAME EMOTE TOO SOON"};
    return {true, ""};
}
int emoteFromWheel(float dx, float dy) {
    const float r2 = dx * dx + dy * dy;
    if (r2 < 0.04f) return -1;                    // centre deadzone
    float a = std::atan2(-dy, dx);                // screen up = sector 0
    if (a < 0) a += 6.28318530718f;
    const float sector = 6.28318530718f / EMOTE_COUNT;
    int idx = (int)std::floor((a + sector * 0.5f) / sector) % EMOTE_COUNT;
    // Map angle sectors (0 = right, CCW) onto wheel order (0 = top, CW).
    static const int MAP[EMOTE_COUNT] = {2, 1, 0, 7, 6, 5, 4, 3};
    return MAP[idx];
}
float emoteEnvelope(float age, float duration) {
    if (duration <= 0 || age < 0 || age >= duration) return 0.f;
    const float u = age / duration;
    if (u < 0.18f) return u / 0.18f;
    if (u > 0.78f) return (1.f - u) / 0.22f;
    return 1.f;
}

// ---- #14 map editor lite ---------------------------------------------------
float arenaRadius(int arena) {
    return arena == ARENA_DERBY ? 34.f : 12.5f;   // inside rim / stadium
}
float arenaFloorY(int arena) {
    return arena == ARENA_DERBY ? 0.f : 14.f;     // SKY_PLATFORM_Y
}
namespace {
bool fail(std::string* why, const char* msg) {
    if (why) *why = msg;
    return false;
}
} // namespace
bool layoutValid(const Layout& layout, std::string* why) {
    if (layout.arena < 0 || layout.arena >= ARENA_COUNT)
        return fail(why, "UNKNOWN ARENA");
    if ((int)layout.pieces.size() > LAYOUT_MAX_PIECES)
        return fail(why, "TOO MANY PIECES (MAX 64)");
    int ramps = 0;
    const float bound = arenaRadius(layout.arena);
    for (size_t i = 0; i < layout.pieces.size(); i++) {
        const Piece& p = layout.pieces[i];
        if (p.kind < 0 || p.kind >= PIECE_COUNT)
            return fail(why, "UNKNOWN PIECE KIND");
        if (p.yaw < 0 || p.yaw > 3) return fail(why, "BAD YAW");
        if (p.level < 0 || p.level > LAYOUT_MAX_LEVEL)
            return fail(why, "BAD STACK LEVEL");
        if (p.kind == PIECE_RAMP) {
            ramps++;
            if (p.level > 0) return fail(why, "RAMPS SIT ON THE FLOOR");
        }
        const float d = std::sqrt((float)(p.gx * p.gx + p.gz * p.gz));
        if (d > bound) return fail(why, "PIECE OUTSIDE THE ARENA");
        if (d < 2.0f) return fail(why, "CENTRE SPAWN MUST STAY CLEAR");
        bool supported = p.level == 0;
        for (size_t j = 0; j < layout.pieces.size(); j++) {
            if (j == i) continue;
            const Piece& q = layout.pieces[j];
            if (q.gx == p.gx && q.gz == p.gz) {
                if (q.level == p.level)
                    return fail(why, "PIECES OVERLAP");
                if (q.level == p.level - 1 && q.kind == PIECE_CRATE)
                    supported = true;
            }
        }
        if (!supported) return fail(why, "STACKED PIECE NEEDS SUPPORT");
    }
    if (ramps > LAYOUT_MAX_RAMPS) return fail(why, "TOO MANY RAMPS (MAX 24)");
    if (why) *why = "";
    return true;
}
bool layoutCanAdd(const Layout& layout, const Piece& piece, std::string* why) {
    Layout next = layout;
    next.pieces.push_back(piece);
    return layoutValid(next, why);
}
std::string layoutEncode(const Layout& layout) {
    std::string out = "BL1 " + std::to_string(layout.arena) + " " +
                      std::to_string(layout.pieces.size());
    for (const Piece& p : layout.pieces) {
        out += ' ';
        out += std::to_string(p.kind) + "," + std::to_string(p.gx) + "," +
               std::to_string(p.gz) + "," + std::to_string(p.yaw) + "," +
               std::to_string(p.level);
    }
    return out;
}
bool layoutDecode(const std::string& line, Layout& out) {
    if (line.size() > 4096) return false;
    int arena = -1, count = -1, used = 0;
    if (std::sscanf(line.c_str(), "BL1 %d %d%n", &arena, &count, &used) != 2)
        return false;
    if (arena < 0 || arena >= ARENA_COUNT || count < 0 ||
        count > LAYOUT_MAX_PIECES)
        return false;
    Layout next;
    next.arena = arena;
    size_t at = (size_t)used;
    for (int i = 0; i < count; i++) {
        if (at >= line.size() || line[at] != ' ') return false;
        Piece p;
        int n = 0;
        if (std::sscanf(line.c_str() + at + 1, "%d,%d,%d,%d,%d%n",
                        &p.kind, &p.gx, &p.gz, &p.yaw, &p.level, &n) != 5)
            return false;
        if (std::abs(p.gx) > 64 || std::abs(p.gz) > 64) return false;
        next.pieces.push_back(p);
        at += 1 + (size_t)n;
    }
    if (at != line.size()) return false;          // no trailing junk
    if (!layoutValid(next)) return false;
    out = next;
    return true;
}
unsigned layoutHash(const Layout& layout) {
    const std::string s = layoutEncode(layout);
    unsigned h = 2166136261u;
    for (char c : s) { h ^= (unsigned char)c; h *= 16777619u; }
    return h;
}
Vec3 pieceCentre(const Layout& layout, const Piece& piece) {
    const float y = arenaFloorY(layout.arena) +
                    piece.level * CRATE_SIZE + CRATE_SIZE * 0.5f;
    return Vec3((float)piece.gx, y, (float)piece.gz);
}

// ---- #15 enemy draw-call merge accounting ----------------------------------
MergeCount mergeCount(const std::vector<DrawKey>& keys, int fallback) {
    MergeCount c;
    c.fallback = std::max(0, fallback);
    c.before = (int)keys.size() + c.fallback;
    std::vector<DrawKey> sorted = keys;
    std::sort(sorted.begin(), sorted.end());
    int groups = 0;
    for (size_t i = 0; i < sorted.size(); i++)
        if (i == 0 || !(sorted[i] == sorted[i - 1])) groups++;
    c.groups = groups;
    c.after = groups + c.fallback;
    return c;
}
bool enemySlotLodSkip(int slot, float dist) {
    // SL_* (models.h): SKIN 0, UNI 1, UNI2 2, VEST 3, HELM 4, BOOT 5,
    // GEAR 6, GLOVE 7, GUN 8, METAL 9, ACCENT 10.
    if (dist > ENEMY_LOD_FAR && (slot == 6 || slot == 7 || slot == 9))
        return true;
    if (dist > ENEMY_LOD_MID && (slot == 4 || slot == 5 || slot == 10))
        return true;
    return false;
}

// ---- #16 dormant mode tombstones -------------------------------------------
bool dormantMode(int mode) {
    return mode == 3 || mode == 8 || mode == 10;   // S&D / Castel / Train
}
int migrateSavedMode(int mode, int fallback) {
    return dormantMode(mode) || mode < 0 ? fallback : mode;
}
unsigned migrateQuickModes(unsigned mask) {
    return mask & ~((1u << 3) | (1u << 8) | (1u << 10));
}

} // namespace p7
