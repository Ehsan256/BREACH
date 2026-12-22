// Phase 5 headless rules tests (pure state, no rendering).
#include "game.h"
#include "host_config.h"
#include "phase4.h"
#include "phase5.h"
#include <cmath>

namespace {
int failures = 0;
void check(const char* name, bool ok) {
    logLine("[phase5] %s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}
bool nearEq(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int runPhase5Tests(Game& g) {
    (void)g;
    failures = 0;
    // Host toggles default ON and round-trip through HC1; proto bumped.
    {
        matchset::Config cfg;
        check("phase5 toggles default ON except grapple (stop-bleeding OFF)", cfg.skyfallShrink && !cfg.grappleAll &&
              cfg.derbyFfa && cfg.propMultiHunter && cfg.evolveAbilities && cfg.potmReplay);
        cfg.grappleAll = true; cfg.derbyFfa = false;
        cfg.mutatorMask = 1 << mutators::BIG_HEAD;
        matchset::Config back;
        check("phase5 toggles + big-head mask HC1 round-trip",
              hostcfg::decode(hostcfg::encode(cfg), back) && back.grappleAll &&
              !back.derbyFfa && back.skyfallShrink &&
              (back.mutatorMask & (1 << mutators::BIG_HEAD)) != 0);
        check("proto at least 106 (Phase 7)", NET_PROTO >= 106);
    }
    // #1 Skyfall shrink schedule.
    check("sky full deck early", nearEq(p5::skyRadiusAt(0, true), 14.f) &&
          nearEq(p5::skyRadiusAt(59, true), 14.f));
    check("sky shrink interpolates", p5::skyRadiusAt(65, true) < 14.f &&
          p5::skyRadiusAt(65, true) > 10.5f && nearEq(p5::skyRadiusAt(70, true), 10.5f));
    check("sky final ring r=5, grace 3s", nearEq(p5::skyRadiusAt(240, true), 5.f) &&
          p5::skyStageAt(240, true) == 4 && nearEq(p5::SKY_OUTSIDE_GRACE, 3.f));
    check("sky disabled pins deck", nearEq(p5::skyRadiusAt(300, false), 14.f) &&
          p5::skyStageAt(300, false) == 0 && p5::skyWarnIn(42, false) < 0);
    {
        float next = 0;
        check("sky warning window", p5::skyWarnIn(57, true, &next) > 0 &&
              nearEq(next, 10.5f) && p5::skyWarnIn(30, true) < 0);
    }
    check("sky outside test", p5::skyOutside(Vec3(10, 14, 0), 7.5f) &&
          !p5::skyOutside(Vec3(3, 14, 4), 7.5f));
    // #2 grapple gate + pull.
    check("grapple gate ok", p5::grappleGate(true, true, 100, 0, 12, true).ok);
    check("grapple gate stamina", !p5::grappleGate(true, true, 10, 0, 12, true).ok);
    check("grapple gate cooldown", !p5::grappleGate(true, true, 100, 2, 12, true).ok);
    check("grapple gate range/solid", !p5::grappleGate(true, true, 100, 0, 40, true).ok &&
          !p5::grappleGate(true, true, 100, 0, 12, false).ok &&
          !p5::grappleGate(true, true, 100, 0, 1, true).ok);
    check("grapple sealed modes (incl. Skyfall ring-outs)", !p5::grappleModeAllowed(17) &&
          !p5::grappleModeAllowed(20) && !p5::grappleModeAllowed(16) &&
          !p5::grappleModeAllowed(19) && !p5::grappleModeAllowed(25) &&
          p5::grappleModeAllowed(0) && p5::grappleModeAllowed(24));
    check("grapple carrier seal", p5::grappleCarrierSealed(true) &&
          !p5::grappleCarrierSealed(false));
    {
        Vec3 v = p5::grapplePull(Vec3(), Vec3(0, 0, 0), Vec3(0, 10, 0), .1f);
        check("grapple pull accelerates up capped", v.y > 0 && length(v) <= p5::GRAPPLE_MAX_SPEED + .01f);
        // Soft arrival: near the anchor the cap shrinks (no wall slam).
        Vec3 nearVec = p5::grapplePull(Vec3(0, 0, -13), Vec3(0, 0, 0), Vec3(0, 0, -2), .016f);
        check("grapple soft arrival caps near-anchor speed", length(nearVec) < 9.f);
        // Grounded + low anchor: no horizontal floor drag.
        Vec3 drag = p5::grapplePull(Vec3(), Vec3(0, 0, 0), Vec3(10, 0.2f, 0), .1f, true);
        check("grapple grounded low anchor does not drag", std::fabs(drag.x) < .01f);
        Vec3 hop = p5::grapplePull(Vec3(), Vec3(0, 0, 0), Vec3(3, 6, 0), .1f, true);
        check("grapple grounded high anchor still pulls", hop.x > 0 && hop.y > 0);
    }
    // #3 Big-Head mutator.
    {
        matchset::Config cfg;
        cfg.mutatorMask = 1 << mutators::BIG_HEAD;
        check("big head bit appended", mutators::BIG_HEAD == 10 && mutators::COUNT == 11);
        check("big head scale + compat", nearEq(mutators::headScale(cfg, 0), 1.9f) &&
              nearEq(mutators::headScale(cfg, 23), 1.f) &&   // Evolve! creature bodies sealed
              mutators::allowedInMode(19, mutators::BIG_HEAD) &&
              !mutators::allowedInMode(17, mutators::BIG_HEAD));
        check("big head survives sanitize", (mutators::sanitizeMask(0, cfg.mutatorMask) &
              (1 << mutators::BIG_HEAD)) != 0);
    }
    // #4 Stalker / Mind bot decisions.
    {
        p4::BotAbilityInput in;
        in.kind = 7; in.los = true; in.dist = 15;
        check("stalker bot grapples", p4::infectionBotAbility(in) == p4::BA_STALK);
        in.onSurface = true; in.dist = 10;
        check("stalker bot pounces", p4::infectionBotAbility(in) == p4::BA_POUNCE);
        in.dist = 40;
        check("stalker bot holds far pounce", p4::infectionBotAbility(in) == p4::BA_NONE);
        in.kind = 8; in.onSurface = false; in.dist = 18;
        check("mind bot locks", p4::infectionBotAbility(in) == p4::BA_MIND);
        in.los = false;
        check("mind bot needs LOS", p4::infectionBotAbility(in) == p4::BA_NONE);
    }
    // #5 Derby N-car FFA sizing, spawns, winner.
    check("derby car count fill/cap", p5::derbyCarCount(1, 7, true) == 4 &&
          p5::derbyCarCount(6, 2, true) == 6 && p5::derbyCarCount(9, 0, true) == 8 &&
          p5::derbyCarCount(1, 0, true) == 2 && p5::derbyCarCount(6, 6, false) == 2);
    {
        bool ring = true;
        for (int i = 0; i < 8; i++) {
            Vec3 p = p5::derbyFfaSpawn(i, 8);
            ring = ring && nearEq(std::sqrt(p.x * p.x + p.z * p.z), 24.f);
        }
        check("derby ring spawns", ring);
    }
    check("derby winner rules", p5::derbyFfaWinner({5, 3, 3, 0}, 5) == 0 &&
          p5::derbyFfaWinner({3, 3, 1, 0}, 5) == -1 &&
          p5::derbyFfaWinner({2, 4, 1, 0}, 5) == 1);
    {
        // N-car state: roster seats 4 drivers, wire round-trips.
        DeathRaceState s;
        DeathRaceConfig cfg; cfg.seconds = 240; cfg.countdown = 0; cfg.health = 900;
        s.reset(7, cfg, true, true, 4);
        std::vector<DeathRaceActor> actors;
        for (int i = 0; i < 4; i++) actors.push_back({i + 1, i % 2, 1, true, true});
        s.roster(actors);
        bool seated = s.carCount == 4 && s.derbyFfa;
        for (int t = 0; t < 4; t++) seated = seated && s.cars[t].driver == t + 1 && s.cars[t].gunner == 0;
        check("derby ffa roster seats drivers", seated);
        { std::array<DeathRaceInput, DeathRaceState::MAX_CARS> inputs;
          for (int i = 0; i < 50 && s.phase != DR_RACING; i++) s.tick(0.1f, actors, inputs); }
        s.time = 10; s.cars[1].protect = 0; s.cars[1].health = 1;   // blast hull cap is 320
        check("derby ffa damage credits score",
              s.damage(1, 5000, 1, DR_BODY, DR_DMG_BLAST) && s.cars[0].score == 1 &&
              s.cars[1].destructions == 1);
        DeathRaceState back;
        check("derby ffa wire round-trip", deathRaceDecode(deathRaceEncode(s), back) &&
              back.carCount == 4 && back.derbyFfa && back.cars[3].driver == 4 &&
              back.cars[0].score == 1);
        DeathRaceState legacy;
        legacy.reset(7, cfg, true, false, 4);
        { std::array<DeathRaceInput, 2> inputs;
          std::vector<DeathRaceActor> two = {{1, 0, 1, true, true}, {2, 1, 1, true, true}};
          for (int i = 0; i < 50 && legacy.phase != DR_RACING; i++) legacy.tickTwo(0.1f, two, inputs); }
        DeathRaceState legacyBack;
        check("derby legacy 2v2 wire round-trip",
              deathRaceDecode(deathRaceEncode(legacy), legacyBack) &&
              legacyBack.carCount == 2 && !legacyBack.derbyFfa);
    }
    // #6 Evolve! abilities per stage.
    check("evolve abilities ladder",
          p5::evolveAbility(0).kind == p5::EA_DASH &&
          p5::evolveAbility(1).kind == p5::EA_LEAP &&
          p5::evolveAbility(2).kind == p5::EA_LUNGE &&
          p5::evolveAbility(3).kind == p5::EA_SCREAM &&
          p5::evolveAbility(4).kind == p5::EA_SLAM &&
          p5::evolveAbility(4).damage > 0 && p5::evolveAbility(99).kind == p5::EA_SLAM);
    // #7 Prop multi-hunter / change-once / decoy.
    check("prop hunter count", p5::propHunterCount(4, true) == 1 &&
          p5::propHunterCount(6, true) == 2 && p5::propHunterCount(8, true) == 2 &&
          p5::propHunterCount(6, false) == 1);
    check("prop hunter health split", p5::propHunterHealthEach(4, 2) == 100 &&
          p5::propHunterHealthEach(7, 1) == 275);
    check("prop change-once", p5::propChangeAllowed(true, 0) &&
          p5::propChangeAllowed(false, 1) && !p5::propChangeAllowed(false, 0));
    check("prop decoy once", p5::propDecoyAllowed(true, 1, true) &&
          !p5::propDecoyAllowed(true, 0, true) && !p5::propDecoyAllowed(true, 1, false));
    {
        HuntState h;
        h.hunterId = 1; h.hunterIds = {1, 2};
        check("hunt multi-hunter predicate", h.hunter(1) && h.hunter(2) && !h.hunter(3) &&
              h.hunterCount() == 2);
    }
    // #8 POTM moment scoring.
    {
        p5::MomentInput plain, fancy;
        fancy.dropkick = true; fancy.ringOut = true;
        check("potm moment scoring", p5::momentScore(fancy) > p5::momentScore(plain) &&
              p5::momentBeats(p5::momentScore(fancy), p5::momentScore(plain)) &&
              !p5::momentBeats(p5::momentScore(plain), p5::momentScore(plain)));
    }
    // P5 PV extension round-trip.
    {
        PvpSnapshot snap;
        snap.epoch = 3; snap.mode = 19; snap.map = 36;
        snap.p5.skyRadius = 7.5f;
        snap.p5.decoys.push_back({2, Vec3(1, 2, 3), .5f, 9});
        snap.p5.grapples.push_back({9, Vec3(4, 5, 6), 42.f});
        PvpSnapshot::Pl pl; pl.id = 9; pl.life = 1;
        snap.pl.push_back(pl);
        PvpSnapshot back;
        const std::string wire = pvpEncodeState(snap);
        check("P5 PV extension round-trip", pvpDecodeState(wire.c_str(), back) &&
              nearEq(back.p5.skyRadius, 7.5f) && back.p5.decoys.size() == 1 &&
              back.p5.decoys[0].kind == 2 && back.p5.grapples.size() == 1 &&
              back.p5.grapples[0].id == 9);
    }
    logLine("[phase5] %s (%d failures)", failures ? "FAIL" : "PASS", failures);
    return failures;
}
