// Phase 4 headless rules tests (pure state, no rendering).
#include "game.h"
#include "host_config.h"
#include "phase4.h"
#include <cmath>

namespace {
int failures = 0;
void check(const char* name, bool ok) {
    logLine("[phase4] %s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}
bool nearEq(float a, float b) { return std::fabs(a - b) < 0.001f; }
} // namespace

int runPhase4Tests(Game& g) {
    (void)g;
    failures = 0;
    // Host toggles default ON and round-trip through HC1.
    {
        matchset::Config cfg;
        check("phase4 toggles default ON", cfg.botAbilities && cfg.evoAssist && cfg.partyLobby &&
              cfg.playOfMatch && cfg.huntRaceBots && cfg.newGadgets && cfg.wallRun &&
              cfg.captionsVoice && cfg.perfScaling);
        cfg.wallRun = false; cfg.partyLobby = false;
        matchset::Config back;
        check("phase4 toggles HC1 round-trip", hostcfg::decode(hostcfg::encode(cfg), back) &&
              !back.wallRun && !back.partyLobby && back.botAbilities);
        check("proto at least 106", NET_PROTO >= 106);
    }
    // #13 gadget ids appended.
    check("gadget ids appended", GT_BREACH_CHARGE == 14 && GT_TROPHY == 15 && GT_COUNT == 16);
    check("breach falloff", p4::breachDamageAt(0, true) > p4::breachDamageAt(5, true) &&
          p4::breachDamageAt(6, true) == 0 && p4::breachDamageAt(1, false) == 0 &&
          p4::breachStunAt(1, true) > 0);
    check("trophy intercept rules", p4::trophyIntercepts(true, 0, 5, true, 2) &&
          !p4::trophyIntercepts(false, 0, 5, true, 2) &&
          !p4::trophyIntercepts(true, 1, 20, true, 2) &&
          !p4::trophyIntercepts(true, 2, 5, false, 2) &&
          !p4::trophyIntercepts(true, 0, 5, true, 0));
    // #6 assist promotion + dash.
    check("assist promotion every 2nd, never into katana",
          !p4::assistPromotes(1, 3, 21) && p4::assistPromotes(2, 3, 21) &&
          p4::assistPromotes(4, 18, 21) && !p4::assistPromotes(6, 19, 21) &&
          !p4::assistPromotes(6, 20, 21));
    check("katana dash gates", p4::katanaDash(5, true, 0).dash &&
          !p4::katanaDash(2, true, 0).dash && !p4::katanaDash(9, true, 0).dash &&
          !p4::katanaDash(5, false, 0).dash && !p4::katanaDash(5, true, 1).dash);
    // #5 bot abilities.
    {
        p4::BotAbilityInput in; in.kind = INFECTION_SPITTER; in.dist = 12; in.los = true;
        check("spitter bot spits at mid range", p4::infectionBotAbility(in) == p4::BA_SPIT);
        in.kind = INFECTION_SCREAMER; in.survivorsNear = 2;
        check("screamer bot screams at group", p4::infectionBotAbility(in) == p4::BA_SCREAM);
        in.kind = INFECTION_TELEPORTER; in.dist = 10;
        check("teleporter bot blinks gap", p4::infectionBotAbility(in) == p4::BA_TELEPORT);
        in.kind = INFECTION_SHAPE_SHIFTER; in.dist = 20; in.seenBySurvivor = false;
        check("shifter bot disguises unseen", p4::infectionBotAbility(in) == p4::BA_SHAPE);
        in.kind = INFECTION_STALKER;
        check("stalker bot grapples to a surface, then pounces",
              p4::infectionBotAbility(in) == p4::BA_STALK &&
              [&]{ in.onSurface = true; in.dist = 10;
                   return p4::infectionBotAbility(in) == p4::BA_POUNCE; }());
        check("survivor bot gadgets", p4::survivorBotGadget(15, true, 2, 1, 1, true, false) == 1 &&
              p4::survivorBotGadget(15, true, 0, 1, 1, false, false) == 2 &&
              p4::survivorBotGadget(15, false, 2, 1, 1, false, true) == 3 &&
              p4::survivorBotGadget(40, true, 2, 1, 1, true, false) == 0);
    }
    // #7 party lobby.
    {
        check("handicap clamp/snap", nearEq(p4::clampHandicap(3.f), 2.f) &&
              nearEq(p4::clampHandicap(0.1f), 0.5f) && nearEq(p4::clampHandicap(1.13f), 1.25f));
        check("special-health handicap cap",
              nearEq(p4::handicapForMode({2, 2, 2}, true).hp, 1.25f) &&
              nearEq(p4::handicapForMode({2, 2, 2}, false).hp, 2.f));
        check("progression disabled by handicap/cheats",
              p4::progressionAllowed(false, {{1, 1, 1}}) &&
              !p4::progressionAllowed(false, {{1.5f, 1, 1}}) &&
              !p4::progressionAllowed(true, {{1, 1, 1}}));
        const auto teams = p4::shuffleTeams(7, 42);
        int c0 = 0; for (int t : teams) c0 += t == 0;
        check("shuffle balanced + deterministic", teams.size() == 7 && (c0 == 3 || c0 == 4) &&
              teams == p4::shuffleTeams(7, 42));
        check("queue winner", p4::queueWinner({1, 2, 2, -1}, {0, 1, 2}) == 2 &&
              p4::queueWinner({-1, -1}, {0, 1}) == -1);
    }
    // #8 superlatives.
    {
        std::vector<p4::PlayerStats> rows(2);
        rows[0].id = 1; rows[0].name = "A"; rows[0].kills = 10; rows[0].dropkickKills = 2;
        rows[0].longestLife = 95; rows[0].firstBlood = true;
        rows[1].id = 2; rows[1].name = "B"; rows[1].kills = 4; rows[1].carDestructions = 3;
        const auto cards = p4::superlatives(rows, 4);
        check("superlative cards", cards.size() == 4 && cards[0].playerId == 1 &&
              std::string(cards[1].title) == "DROPKICK DEMON");
        check("no cards for empty match", p4::superlatives({}, 4).empty());
    }
    // #9 hunt/race bots.
    check("hunter bot contact-only", p4::huntBotEngage(true, false, true, false, false, 10) &&
          !p4::huntBotEngage(true, false, false, false, false, 10) &&
          !p4::huntBotEngage(false, true, true, true, true, 10) &&
          p4::huntBotEngage(true, false, false, false, true, 10));
    {
        p4::RaceInput in; in.headingErr = 0.2f; in.speed = 10; in.topSpeed = 42;
        check("race bot throttles/steers", p4::raceBotControl(in).throttle > 0 &&
              p4::raceBotControl(in).steer > 0);
        in.curvature = 1; in.speed = 40;
        check("race bot brakes for curvature", p4::raceBotControl(in).throttle < 0);
        in.stuckFor = 3;
        check("race bot recovers stuck", p4::raceBotControl(in).reverse);
        check("rubber-band capped", nearEq(p4::rubberBandScale(0), 1.f) &&
              p4::rubberBandScale(500) <= 1.f + p4::RUBBER_BAND_CAP + 0.001f);
    }
    // #14 wall-run.
    {
        p4::WallRun s; p4::WallRunInput in;
        in.airborne = true; in.speed = 8; in.stamina = 80; in.wallNear = true;
        in.wallId = 3; in.side = 1; in.dt = 0.016f;
        auto out = p4::wallRunStep(s, in);
        check("wall-run engages with grip (no instant sink), rolls", out.active &&
              out.vy > 0 && out.roll > 0 && out.staminaDrain > 0);
        for (int i = 0; i < 40; i++) out = p4::wallRunStep(s, in);   // past the grip phase
        check("wall-run settles into the slow sink", out.active &&
              nearEq(out.vy, -p4::WALLRUN_SINK));
        in.jumpPressed = true;
        out = p4::wallRunStep(s, in);
        check("wall-kick exits", out.wallKick && !s.active);
        in.jumpPressed = false;
        out = p4::wallRunStep(s, in);
        check("no same-wall regrab", !out.active);
        in.grounded = true; p4::wallRunStep(s, in);
        in.grounded = false;
        out = p4::wallRunStep(s, in);
        check("regrab after grounding", out.active);
        p4::WallRun s2; in.speed = 2;
        check("wall-run needs speed", !p4::wallRunStep(s2, in).active);
    }
    // #15 captions + voice mute.
    {
        p4::CaptionQueue q;
        q.push("[scream]", 10, 2.5f, 1.0f, true);
        q.push("[scream]", 11, 2.5f, 1.0f, true);
        check("caption dedupe/refresh", q.items.size() == 1);
        q.prune(14);
        check("caption expiry", q.items.empty());
        check("caption arc direction", p4::CaptionQueue::arcX(1.57f, 0) > 0.9f &&
              p4::CaptionQueue::arcX(-1.57f, 0) < -0.9f &&
              std::fabs(p4::CaptionQueue::arcX(0, 0)) < 0.01f);
        p4::VoiceMutes m; m.toggle("Bob"); m.toggle("Ann"); m.toggle("Bob");
        check("voice mute toggle/persist", !m.muted("Bob") && m.muted("Ann") &&
              m.encode() == "Ann");
        p4::VoiceMutes m2; m2.decode("X,Y,X");
        check("voice mute decode dedupes", m2.names.size() == 2);
    }
    // #16 perf tiers.
    check("perf tiers", !p4::perfTier(0, true).depthPrepass && !p4::perfTier(0, true).ao &&
          !p4::perfTier(1, true).depthPrepass && p4::perfTier(2, true).depthPrepass &&
          p4::perfTier(0, false).depthPrepass && p4::perfTier(3, true).shadowCascades == 4);
    // PV P4 extension round-trip (handicaps + counters).
    {
        PvpSnapshot s; s.epoch = 1; s.seq = 1; s.mode = PVP_TDM; s.map = 0;
        PvpSnapshot::Pl p; p.id = 1; p.team = 0; p.kills = 3; p.life = 1;
        p.handicapHp = 1.5f; p.handicapDmg = 0.75f; p.handicapRespawn = 1.25f;
        p.dropkickKills = 2; p.meleeKills = 1; p.carDestructions = 0;
        p.longestLife = 42.5f; p.firstBlood = true;
        s.pl.push_back(p);
        PvpSnapshot back;
        check("PV P4 extension round-trip", pvpDecodeState(pvpEncodeState(s).c_str(), back) &&
              back.pl.size() == 1 && nearEq(back.pl[0].handicapHp, 1.5f) &&
              back.pl[0].dropkickKills == 2 && back.pl[0].firstBlood);
    }
    // PL party extension round-trip.
    {
        PvpPostMatch post; post.epoch = 1; post.sequence = 1;
        post.lobby.maps = {0};
        NetLobbyPlayer row; row.id = 1; row.team = 0; row.ready = false; row.vote = 0;
        post.lobby.p = {row};
        post.queuedMode = PVP_FFA;
        post.queueVotes = {{1, PVP_FFA}};
        post.handicaps = {{1, 1.5f, 0.75f, 1.25f}};
        PvpPostMatch back;
        check("PL party extension round-trip", pvpDecodePost(pvpEncodePost(post).c_str(), back) &&
              back.queuedMode == PVP_FFA && back.handicaps.size() == 1 &&
              nearEq(back.handicaps[0].hp, 1.5f));
    }
    return failures;
}
