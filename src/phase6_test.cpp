// Phase 6 headless rules tests (pure state, no rendering).
#include "game.h"
#include "host_config.h"
#include "phase6.h"
#include <cmath>

namespace {
int failures = 0;
void check(const char* name, bool ok) {
    logLine("[phase6] %s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}
bool nearEq(float a, float b) { return std::fabs(a - b) < 0.01f; }
PvpRules testRules() {
    PvpRules r;
    r.modeMask = (1u << PVP_BLACKBOX) | (1u << PVP_CONVOY) | (1u << PVP_TDM);
    for (int i = 0; i < 8; i++) {
        r.ffa.push_back({ Vec3(-20.f + i * 6, 0, (i % 2) ? 14.f : -14.f), 0 });
        r.team[0].push_back({ Vec3(-30, 0, -9.f + i * 2.5f), 0 });
        r.team[1].push_back({ Vec3(30, 0, -9.f + i * 2.5f), 0 });
    }
    r.points = { { Vec3(-18, 0, 0), 5, 'A' }, { Vec3(0, 0, 0), 5, 'B' }, { Vec3(18, 0, 0), 5, 'C' } };
    r.fallback = r.ffa;
    return r;
}
} // namespace

int runPhase6Tests(Game& g) {
    (void)g;
    failures = 0;
    {
        matchset::Config cfg;
        check("phase6 toggles: black box/draft ON, convoy/events OFF (stop-bleeding)", cfg.blackBoxEnabled && !cfg.convoyEnabled &&
              cfg.mutationDraft && !cfg.dynamicEvents);
        cfg.convoyEnabled = false; cfg.dynamicEvents = false;
        matchset::Config back;
        check("phase6 toggles HC1 round-trip",
              hostcfg::decode(hostcfg::encode(cfg), back) && !back.convoyEnabled &&
              !back.dynamicEvents && back.blackBoxEnabled && back.mutationDraft);
        check("proto at least 105 (Phase 7: 106)", NET_PROTO >= 105);
        check("mode ids appended", PVP_BLACKBOX == 24 && PVP_CONVOY == 25 && PVP_COUNT == 26);
        check("enabled gate", p6::enabled(cfg, PVP_BLACKBOX) && !p6::enabled(cfg, PVP_CONVOY));
    }
    // #9 BLACK BOX: pickup (+armor), 1 pt/s, bounty + killer window on
    // drop, pulse-hunting bots, return to mid, win at 50.
    {
        PvpRules r = testRules();
        PvpMatch m;
        check("blackbox supports", r.supports(PVP_BLACKBOX));
        check("blackbox starts", m.start(r, PVP_BLACKBOX));
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 0, "B");
        auto* a = m.find(1); auto* b = m.find(2);
        a->pos = Vec3(0, 0, 0); b->pos = Vec3(10, 0, 10);
        m.t = 1; m.p6Tick(0.1f);
        check("case pickup at mid", m.p6.carrier == 1 && m.p6Carrier(1));
        check("carrier armor floor + retune", a->armor >= p6::BB_ARMOR &&
              p6::BB_TARGET == 50 && nearEq(p6::BB_TIME, 360) && nearEq(p6::BB_SLOW, .90f));
        check("carrier slowed", nearEq(m.p6SpeedScale(1), p6::BB_SLOW) && nearEq(m.p6SpeedScale(2), 1.f));
        for (int i = 0; i < 50; i++) { m.t += 0.1f; m.p6Tick(0.1f); }
        check("carrier scores 1pt/s", a->score == 5 && a->objective == 5);
        Vec3 goal;
        check("bot hunts carrier pulse", m.p6BotGoal(2, goal) && nearEq(goal.x, a->pos.x));
        // Pulse, not wallhack: carrier teleports, bot goal stays last-known.
        a->pos = Vec3(30, 0, 30);
        check("bot goal is last-known, not live pos",
              m.p6BotGoal(2, goal) && !nearEq(goal.x, 30.f));
        a->pos = Vec3(0, 0, 0);
        const int bScore0 = b->score;
        m.kill(2, 1, false, 0);
        check("drop on death", m.p6.carrier == -1 && !m.p6.caseHome);
        check("kill-carrier bounty", b->score == bScore0 + p6::BB_KILL_BOUNTY);
        check("killer pickup window", p6::bbPickupAllowed(m.t, m.p6.pickupGraceUntil, m.p6.dropKiller, 2) &&
              !p6::bbPickupAllowed(m.t, m.p6.pickupGraceUntil, m.p6.dropKiller, 1) &&
              p6::bbPickupAllowed(m.t + p6::BB_KILLER_WINDOW + .1f, m.p6.pickupGraceUntil, m.p6.dropKiller, 1));
        b->pos = Vec3(25, 0, 25);
        for (int i = 0; i < 220; i++) { m.t += 0.1f; m.p6Tick(0.1f); }
        check("idle case returns to mid", m.p6.caseHome && nearEq(m.p6.casePos.x, 0));
        a->alive = true; a->health = 100; a->pos = Vec3(0, 0, 0); a->score = p6::BB_TARGET - 1;
        m.p6.pickupGraceUntil = 0; m.p6Tick(0.1f);
        for (int i = 0; i < 12 && !m.over; i++) { m.t += 0.1f; m.p6Tick(0.1f); }
        check("first to 50 wins", m.over && m.winnerPlayer == 1);
    }
    // #10 CONVOY: infected classes, truck gate, claw damage, checkpoints,
    // respawn waves, both win conditions.
    {
        check("convoy roster covers classes",
              p6::convoyClass(-1, 0) == INFECTION_RUNNER &&
              p6::convoyClass(-1, 2) == INFECTION_STALKER &&
              p6::convoyClass(-1, 5) == INFECTION_SHAPE_SHIFTER &&
              p6::convoyClass(INFECTION_HARPY, 0) == INFECTION_HARPY);
        check("truck claw capped", p6::convoyTruckClawDamage(INFECTION_BRUTE) == 90.f &&
              p6::convoyTruckClawDamage(INFECTION_RUNNER) == 70.f);
        check("truck contest: 1 slows to 40%, 2+ stops, escort required",
              p6::convoySpeedScale(1, 0, 100) == 1.f && p6::convoySpeedScale(1, 1, 100) == .4f &&
              p6::convoySpeedScale(2, 2, 100) == 0.f && p6::convoySpeedScale(0, 0, 100) == 0.f &&
              p6::convoyTruckRolls(1, 1, 100) && !p6::convoyTruckRolls(1, 2, 100));
        check("convoy retune: 5:00, 1800 HP, min 75s delivery",
              p6::CV_TIME == 300.f && p6::CV_TRUCK_HP == 1800.f &&
              nearEq(p6::convoyTruckSpeed(49.f), 49.f / 75.f) &&
              p6::convoyTruckSpeed(600.f) == p6::CV_TRUCK_SPEED);
        check("route viability whitelist",
              p6::convoyRouteViable({{-30,0,-9},{-30,0,-3},{-30,0,3},{-30,0,9}},
                                    {{30,0,-9},{30,0,-3},{30,0,3},{30,0,9}},
                                    {{-18,0,0},{0,0,0},{18,0,0}}) &&
              !p6::convoyRouteViable({{-8,0,-3},{-8,0,-1},{-8,0,1},{-8,0,3}},
                                     {{8,0,-3},{8,0,-1},{8,0,1},{8,0,3}},
                                     {{-4,0,0},{0,0,0},{4,0,0}}));
        check("respawn waves", nearEq(p6::convoyWaveAt(1, 0), 8) && nearEq(p6::convoyWaveAt(9, 0), 16) &&
              nearEq(p6::convoyWaveAt(1, 1), 12) && nearEq(p6::convoyWaveAt(13, 1), 24));
        PvpRules r = testRules();
        PvpMatch m;
        check("convoy supports", r.supports(PVP_CONVOY));
        check("convoy starts", m.start(r, PVP_CONVOY));
        m.addPlayer(1, 0, "ESCORT"); m.addPlayer(2, 1, "AMBUSH");
        auto* esc = m.find(1); auto* amb = m.find(2);
        check("ambusher is infected class", amb->infection.kind >= 0 &&
              amb->infection.kind < INFECTION_CLASS_COUNT);
        esc->pos = m.p6.truckPos; amb->pos = Vec3(60, 0, 60);
        const float prog0 = m.p6.truckProg;
        for (int i = 0; i < 100; i++) { m.t += 0.1f; m.timeLeft = 400; m.p6Tick(0.1f); esc->pos = m.p6.truckPos; }
        check("truck rolls with escort", m.p6.truckProg > prog0 && m.p6.truckMoving);
        amb->pos = m.p6.truckPos + Vec3(2, 0, 0);
        const float hp0 = m.p6.truckHp, prog1 = m.p6.truckProg;
        m.p6Tick(0.1f);
        check("one contester slows (not freezes), no auto claw damage",
              m.p6.truckMoving && m.p6.truckContested && m.p6.truckSpeedScale == .4f &&
              m.p6.truckProg > prog1 && nearEq(m.p6.truckHp, hp0));
        check("swing claw damages truck on cadence",
              p6::convoyTruckClaw(m, 2) > 0 && m.p6.truckHp < hp0 && amb->objective > 0 &&
              p6::convoyTruckClaw(m, 2) == 0);   // immediate re-swing gated
        // LOS gate: host says contester cannot see the truck -> no contest.
        amb->infection.nextStrike = 0;
        m.p6.contestKnown = true; m.p6.contestIds.clear();
        m.p6Tick(0.1f);
        check("no-LOS ambusher does not contest", !m.p6.truckContested && m.p6.truckSpeedScale == 1.f);
        m.p6.contestKnown = false;
        check("ambusher gun kill rejected", !m.kill(2, 1, false, 0).valid);
        check("ambusher claw kill credited", m.kill(2, 1, false, -2).credited);
        check("escort respawn wave", nearEq(esc->respawnAt, p6::convoyWaveAt(m.t + 2, 0)));
        // Deliver: escort-only run to the finish.
        esc->alive = true; esc->health = 100; amb->pos = Vec3(80, 0, 80);
        m.p6.truckProg = 0.999f;
        for (int i = 0; i < 50 && !m.over; i++) { m.t += 0.1f; m.timeLeft = 400; esc->pos = m.p6.truckPos; m.p6Tick(0.1f); }
        check("delivery wins for escort", m.over && m.winnerTeam == 0 && m.p6.checkpoint == 3);
        // Destroy: fresh match, truck HP ground down by claws.
        PvpMatch m2; m2.start(r, PVP_CONVOY);
        m2.addPlayer(1, 0, "E"); m2.addPlayer(2, 1, "A");
        m2.find(1)->pos = Vec3(80, 0, 80);
        m2.find(2)->pos = m2.p6.truckPos;
        m2.p6.truckHp = 50;
        m2.t = 1; m2.timeLeft = 400;
        check("swing claw destroys truck", p6::convoyTruckClaw(m2, 2) > 0);
        check("destroyed truck wins for ambushers", m2.over && m2.winnerTeam == 1);
        // Clock: ambushers win on timeout.
        PvpMatch m3; m3.start(r, PVP_CONVOY);
        m3.addPlayer(1, 0, "E"); m3.addPlayer(2, 1, "A");
        m3.timeLeft = 0; m3.p6Tick(0.1f);
        check("clock wins for ambushers", m3.over && m3.winnerTeam == 1);
        Vec3 goal;
        check("escort bot goal at truck", m3.p6BotGoal(1, goal));
        check("ambusher bot goal at truck", m3.p6BotGoal(2, goal) && nearEq(goal.x, m3.p6.truckPos.x));
    }
    // #11 Mutation Draft offers/stacks.
    {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(123, 3, 7, offer);
        check("draft offer distinct", offer[0] != offer[1] && offer[1] != offer[2] && offer[0] != offer[2]);
        int again[p6::DRAFT_CHOICES];
        p6::draftOffer(123, 3, 7, again);
        check("draft offer deterministic", offer[0] == again[0] && offer[2] == again[2]);
        check("draft contains", p6::draftOfferContains(123, 3, 7, offer[1]));
        const int pick = p6::draftBotPick(123, 3, 7);
        check("bot auto-pick in range", pick >= 0 && pick < 3);
        p6::MutationStacks s;
        s.n[p6::MUT_DAMAGE] = 2; s.n[p6::MUT_HEALTH] = 1; s.n[p6::MUT_GRAPPLE] = 1;
        check("mutation scales", nearEq(p6::mutDamageScale(s), 1.24f) &&
              nearEq(p6::mutMaxHealth(s), 125.f) && nearEq(p6::mutGrappleCooldown(s), 3.f) &&
              s.total() == 4);
    }
    // #12 Dynamic events schedule/compat/effects + PV P6 wire round-trip.
    {
        check("event compat", p6::eventModeAllowed(PVP_TDM) && p6::eventModeAllowed(PVP_BLACKBOX) &&
              !p6::eventModeAllowed(PVP_CONVOY) && !p6::eventModeAllowed(PVP_INFECTION) &&
              !p6::eventModeAllowed(PVP_SKYFALL) && !p6::eventModeAllowed(PVP_PROP));
        bool noRepeat = true;
        for (int i = 1; i < 24; i++)
            if (p6::eventKindFor(42, i) == p6::eventKindFor(42, i - 1)) noRepeat = false;
        check("events never repeat back-to-back", noRepeat);
        check("event schedule", nearEq(p6::eventStartAt(0), 60) && nearEq(p6::eventStartAt(1), 145));
        check("event scales", p6::eventSpeedScale(p6::EV_STORM) < 1 &&
              p6::eventSpeedScale(p6::EV_OVERCLOCK) > 1 &&
              p6::eventBotSightScale(p6::EV_BLACKOUT) < 1);
        PvpRules r = testRules();
        PvpMatch m; m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.find(1)->pos = Vec3(-18, 0, 0); m.find(1)->health = 50;
        m.t = p6::eventStartAt(0) - 5; m.timeLeft = 500; m.p6Tick(0.1f);
        check("event warned ahead", !m.p6.events.empty() && m.p6.events.back().type == P6Event::EV_WARN);
        m.t = p6::eventStartAt(0); m.p6Tick(0.1f);
        check("event starts", m.p6.evKind != p6::EV_NONE && m.p6.evSerial == 1);
        const std::string wire = pvpEncodeState(m.snapshot());
        PvpSnapshot back;
        check("PV P6 wire round-trip", pvpDecodeState(wire.c_str(), back) &&
              back.p6.evKind == m.p6.evKind && back.p6.evSerial == 1);
        std::string bad = wire;
        const size_t at = bad.rfind(" P6 1 ");
        check("PV P6 present", at != std::string::npos);
        if (at != std::string::npos) {
            bad.replace(at, 6, " P6 9 ");
            PvpSnapshot junk;
            check("PV P6 bad version rejected", !pvpDecodeState(bad.c_str(), junk));
        }
        m.t = m.p6.evUntil + 1; m.p6Tick(0.1f);
        check("event ends + advances", m.p6.evKind == p6::EV_NONE && m.p6.evIndex == 1);
        m.eventsOn = false;
        m.t = p6::eventStartAt(1) + 1; m.p6Tick(0.1f);
        check("host toggle seals events", m.p6.evKind == p6::EV_NONE);
    }
    logLine("[phase6] %s (%d failures)", failures ? "FAIL" : "PASS", failures);
    return failures;
}
