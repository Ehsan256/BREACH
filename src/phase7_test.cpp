// Phase 7 headless rules tests (pure state, no rendering).
#include "game.h"
#include "host_config.h"
#include "phase7.h"
#include <cmath>

namespace {
int failures = 0;
void check(const char* name, bool ok) {
    logLine("[phase7] %s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}
bool nearEq(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int runPhase7Tests(Game& g) {
    (void)g;
    failures = 0;
    // Host toggles default ON, round-trip through HC1 + prefs; proto 106
    // (105 reserved for Phase 6, this branch stacks on it after retarget).
    {
        matchset::Config cfg;
        check("phase7 toggles: photo/batching ON, emotes/editor OFF (stop-bleeding)", cfg.photoMode && !cfg.emotes &&
              !cfg.mapEditor && cfg.enemyBatching);
        cfg.photoMode = false; cfg.enemyBatching = false; cfg.emotes = true; cfg.mapEditor = true;
        matchset::Config back;
        check("phase7 toggles HC1 round-trip",
              hostcfg::decode(hostcfg::encode(cfg), back) && !back.photoMode &&
              !back.enemyBatching && back.emotes && back.mapEditor);
        std::map<std::string, int> prefs;
        hostcfg::capturePrefs(cfg, prefs);
        matchset::Config restored;
        hostcfg::applyPrefs(prefs, restored);
        check("phase7 toggles persist via prefs",
              !restored.photoMode && restored.emotes);
        check("proto at least 106", NET_PROTO >= 106);
        check("HC1 token fits the wire cap", hostcfg::encode(cfg).size() < (size_t)hostcfg::WIRE_TOKEN_MAX);
    }
    // #13 photo gate / freeze / camera clamp.
    check("photo gate", p7::photoGate(true, true, false).ok &&
          !p7::photoGate(false, true, false).ok &&
          !p7::photoGate(true, false, false).ok &&
          !p7::photoGate(true, true, true).ok);
    check("photo exits on death/match end/leaving play",
          p7::photoExitNeeded(false, true, false) &&
          p7::photoExitNeeded(true, true, true) &&
          p7::photoExitNeeded(true, false, false) &&
          !p7::photoExitNeeded(true, true, false));
    check("photo freeze offline/host only",
          p7::photoFreezeAllowed(false, false) &&
          p7::photoFreezeAllowed(true, true) &&
          !p7::photoFreezeAllowed(true, false));
    {
        float yaw = 0, pitch = 0;
        Vec3 p = p7::photoCamStep(Vec3(0, 2, 0), yaw, pitch, 0, 0, 1, 0, 0, 1.f, false);
        check("photo cam moves forward, dt clamped", p.z < 0 && p.z > -1.0f);
        Vec3 q = p7::photoCamStep(Vec3(500, 500, 0), yaw, pitch, 0, 0, 0, 0, 9.f, 0.016f, false);
        check("photo cam clamped to volume", q.x <= p7::PHOTO_CAM_RADIUS + 0.01f &&
              q.y <= p7::PHOTO_CAM_MAX_Y && pitch <= 1.52f);
    }
    // #13 emote gate / wheel / envelope.
    check("emote gate ok", p7::emoteGate(true, true, false, 0, 10, 0, -1, -99).ok);
    check("emote anti-spam cooldown",
          !p7::emoteGate(true, true, false, 1, 10, 12, -1, -99).ok);
    check("emote repeat guard",
          !p7::emoteGate(true, true, false, 2, 12, 0, 2, 10).ok &&
          p7::emoteGate(true, true, false, 3, 12, 0, 2, 10).ok);
    check("emote sealed/dead/off/invalid",
          !p7::emoteGate(true, true, true, 0, 10, 0, -1, -99).ok &&
          !p7::emoteGate(true, false, false, 0, 10, 0, -1, -99).ok &&
          !p7::emoteGate(false, true, false, 0, 10, 0, -1, -99).ok &&
          !p7::emoteGate(true, true, false, 8, 10, 0, -1, -99).ok);
    check("emote wheel sectors",
          p7::emoteFromWheel(0, -1) == 0 && p7::emoteFromWheel(1, 0) == 2 &&
          p7::emoteFromWheel(0, 1) == 4 && p7::emoteFromWheel(-1, 0) == 6 &&
          p7::emoteFromWheel(0, 0) == -1);
    check("emote envelope", p7::emoteEnvelope(0, 2) == 0 &&
          nearEq(p7::emoteEnvelope(1, 2), 1) && p7::emoteEnvelope(2, 2) == 0);
    // #14 layout validation / encode / caps.
    {
        p7::Layout layout; layout.arena = p7::ARENA_SKYFALL;
        layout.pieces = {{p7::PIECE_CRATE, 3, 0, 0, 0},
                         {p7::PIECE_CRATE, 3, 0, 0, 1},
                         {p7::PIECE_RAMP, -4, 2, 1, 0}};
        std::string why;
        check("layout valid", p7::layoutValid(layout, &why));
        p7::Layout back;
        check("layout encode/decode round-trip",
              p7::layoutDecode(p7::layoutEncode(layout), back) && back == layout &&
              p7::layoutHash(back) == p7::layoutHash(layout));
        check("layout overlap rejected",
              !p7::layoutCanAdd(layout, {p7::PIECE_CRATE, 3, 0, 0, 0}, &why));
        check("layout unsupported stack rejected",
              !p7::layoutCanAdd(layout, {p7::PIECE_CRATE, 6, 6, 0, 2}, &why));
        check("layout centre spawn clearance",
              !p7::layoutCanAdd(layout, {p7::PIECE_CRATE, 0, 1, 0, 0}, &why));
        check("layout out of arena rejected",
              !p7::layoutCanAdd(layout, {p7::PIECE_CRATE, 13, 0, 0, 0}, &why));
        check("ramp cannot stack",
              !p7::layoutCanAdd(layout, {p7::PIECE_RAMP, 5, 5, 0, 1}, &why));
        p7::Layout derby; derby.arena = p7::ARENA_DERBY;
        check("derby arena is bigger",
              p7::layoutCanAdd(derby, {p7::PIECE_CRATE, 30, 0, 0, 0}, &why) &&
              !p7::layoutCanAdd(layout, {p7::PIECE_CRATE, 30, 0, 0, 0}, &why));
        p7::Layout full; full.arena = p7::ARENA_DERBY;
        for (int i = 0; i < p7::LAYOUT_MAX_PIECES; i++)
            full.pieces.push_back({p7::PIECE_CRATE, -21 + (i % 8) * 6,
                                   -21 + (i / 8) * 6, 0, 0});
        check("layout piece cap", p7::layoutValid(full, &why) &&
              !p7::layoutCanAdd(full, {p7::PIECE_CRATE, 0, 30, 0, 0}, &why));
        p7::Layout junk;
        check("layout decode strict",
              !p7::layoutDecode("BL1 0 1 0,3,0,0,0 trailing", junk) &&
              !p7::layoutDecode("BL1 9 0", junk) &&
              !p7::layoutDecode("BL1 0 65", junk) &&
              !p7::layoutDecode("nonsense", junk));
        check("piece centre on skyfall floor",
              nearEq(p7::pieceCentre(layout, layout.pieces[0]).y, 14.6f));
    }
    // #15 merge accounting: 14 soldiers x 22 parts, shared looks.
    {
        std::vector<p7::DrawKey> keys;
        for (int e = 0; e < 14; e++)
            for (int part = 0; part < 22; part++) {
                p7::DrawKey k;
                k.mesh = part; k.slot = part % 11;
                k.colQ[0] = 16; k.colQ[1] = 12; k.colQ[2] = 8;
                keys.push_back(k);
            }
        p7::MergeCount merged = p7::mergeCount(keys, 14);
        check("enemy merge before/after counts",
              merged.before == 14 * 22 + 14 && merged.groups == 22 &&
              merged.after == 22 + 14);
        check("enemy LOD slots",
              p7::enemySlotLodSkip(7, 50) && p7::enemySlotLodSkip(4, 30) &&
              !p7::enemySlotLodSkip(0, 60) && !p7::enemySlotLodSkip(7, 20));
    }
    // #16 dormant tombstones + save migration.
    check("dormant modes are 3/8/10",
          p7::dormantMode(3) && p7::dormantMode(8) && p7::dormantMode(10) &&
          !p7::dormantMode(0) && !p7::dormantMode(19));
    check("saved mode migration",
          p7::migrateSavedMode(3, 0) == 0 && p7::migrateSavedMode(8, 0) == 0 &&
          p7::migrateSavedMode(10, 0) == 0 && p7::migrateSavedMode(19, 0) == 19);
    check("quick-play mask migration",
          p7::migrateQuickModes((1u << 3) | (1u << 8) | (1u << 10) | (1u << 19)) ==
              (1u << 19));
    // PV P7 extension round-trip (emotes + layout rev/hash).
    {
        PvpSnapshot snap; snap.mode = PVP_TDM; snap.epoch = 2;
        snap.p7.layoutRev = 7; snap.p7.layoutHash = 123456789u;
        snap.p7.emotes = {{1, 3, 12.5f}, {2, 0, 11.0f}};
        PvpSnapshot decoded;
        std::string wire = pvpEncodeState(snap);
        check("PV P7 extension round-trip",
              pvpDecodeState(wire.c_str(), decoded) &&
              decoded.p7.layoutRev == 7 && decoded.p7.layoutHash == 123456789u &&
              decoded.p7.emotes.size() == 2 && decoded.p7.emotes[0].emote == 3);
        snap.p7.emotes = {{1, 99, 1.f}};
        check("PV P7 rejects invalid emote",
              !pvpDecodeState(pvpEncodeState(snap).c_str(), decoded));
    }
    logLine("[phase7] %s (%d failures)", failures ? "FAIL" : "PASS", failures);
    return failures;
}
