// Phase 3 new fun modes: headless rules tests (pure state, no rendering).
#include "game.h"
#include "mapdef.h"   // mapDef(): registry accessor, not declared by game.h
#include "host_config.h"
#include "mutators.h"
#include <cmath>
#include <sstream>

namespace {
int failures = 0;
void check(const char* name, bool ok) {
    logLine("[newmodes] %s %s", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}
PvpRules rulesWithPoints(int points, int ffa) {
    PvpRules r;
    for (int i = 0; i < points; i++) { PvpPoint p; p.pos = Vec3(i * 20.f, 0, 0); p.radius = 4; p.name = char('A' + i); r.points.push_back(p); }
    for (int i = 0; i < ffa; i++) { r.ffa.push_back({Vec3(i * 3.f, 0, 10), 0}); r.team[i % 2].push_back({Vec3(i * 3.f, 0, 10), 0}); }
    r.fallback = r.ffa;
    return r;
}
} // namespace

int runNewModesTests(Game& g) {
    failures = 0;
    // Registration: ids appended, tombstones stable, count 24.
    check("mode ids appended 19..23, PVP_COUNT 24",
          PVP_SKYFALL == 19 && PVP_PROP == 20 && PVP_DERBY == 21 && PVP_LOOT == 22 &&
          PVP_EVOLVE == 23 && PVP_COUNT == 24 && PVP_HVT == 18 && PVP_SND == 3);
    check("new modes selectable, tombstones still removed",
          pvpModeSelectable(PVP_SKYFALL) && pvpModeSelectable(PVP_PROP) && pvpModeSelectable(PVP_DERBY) &&
          pvpModeSelectable(PVP_LOOT) && pvpModeSelectable(PVP_EVOLVE) &&
          pvpModeRemoved(PVP_SND) && pvpModeRemoved(PVP_CASTEL) && pvpModeRemoved(PVP_TRAIN));
    check("individual modes: skyfall/loot/evolve; team: prop/derby",
          pvpIndividualMode(PVP_SKYFALL) && pvpIndividualMode(PVP_LOOT) && pvpIndividualMode(PVP_EVOLVE) &&
          !pvpIndividualMode(PVP_PROP) && !pvpIndividualMode(PVP_DERBY));
    check("names/descriptions registered",
          std::string(PVP_MODE_NAMES[PVP_SKYFALL]) == "SKYFALL" &&
          std::string(PVP_MODE_NAMES[PVP_EVOLVE]) == "EVOLVE!" &&
          std::string(PVP_MODE_DESC[PVP_LOOT]).size() > 10);
    check("skyfall map appended at id 36", skyfallMapId() == 36 &&
          std::string(mapDef(skyfallMapId()).key) == "skyfall");
    const PvpRules* sky = pvpRulesForMap(skyfallMapId());
    check("skyfall arena supports only skyfall",
          sky && sky->supports(PVP_SKYFALL) && !sky->supports(PVP_LOOT) && !sky->supports(PVP_TDM));
    const PvpRules* stadium = pvpRulesForMap(knockoutMapId());
    check("stadium supports knockout + derby, not loot",
          stadium && stadium->supports(PVP_KNOCKOUT) && stadium->supports(PVP_DERBY) && !stadium->supports(PVP_LOOT));
    // All-bits trap: a map authoring every mode bit must not inherit new modes.
    {
        PvpRules trap = rulesWithPoints(0, 0);
        trap.modeMask = (1u << PVP_COUNT) - 1;
        pvpRegisterRules(999, trap);
        const PvpRules* stored = pvpRulesForMap(999);
        check("all-bits map does not inherit skyfall/derby/prop",
              stored && !stored->supports(PVP_SKYFALL) && !stored->supports(PVP_DERBY) && !stored->supports(PVP_PROP));
    }
    // Host toggles default ON and round-trip through HC1.
    {
        matchset::Config cfg;
        check("host toggles default ON",
              cfg.skyfallEnabled && cfg.propPanicEnabled && cfg.derbyEnabled && cfg.lootRunEnabled && cfg.evolveEnabled);
        cfg.lootRunEnabled = false;
        const std::string wire = hostcfg::encode(cfg);
        matchset::Config back;
        check("HC1 round-trips mode toggles", hostcfg::decode(wire, back) && !back.lootRunEnabled && back.skyfallEnabled);
        check("enabled() gates only its own mode",
              !newmodes::enabled(cfg, PVP_LOOT) && newmodes::enabled(cfg, PVP_SKYFALL) && newmodes::enabled(cfg, PVP_TDM));
    }
    // Mutator compatibility.
    check("prop/derby sealed, loot open, skyfall/evolve movement-only",
          !mutators::allowedInMode(PVP_PROP, mutators::LOW_GRAVITY) &&
          !mutators::allowedInMode(PVP_DERBY, mutators::SPEED) &&
          mutators::allowedInMode(PVP_SKYFALL, mutators::LOW_GRAVITY) &&
          !mutators::allowedInMode(PVP_SKYFALL, mutators::PISTOLS_ONLY) &&
          mutators::allowedInMode(PVP_EVOLVE, mutators::HEAVY_DROPKICK) &&
          !mutators::allowedInMode(PVP_EVOLVE, mutators::ONE_HIT_MELEE) &&
          mutators::allowedInMode(PVP_LOOT, mutators::ONE_HIT_MELEE));
    check("chaos roll is empty for sealed modes",
          mutators::rollChaosMask(12345, PVP_PROP, true) == 0 &&
          mutators::rollChaosMask(12345, PVP_DERBY, true) == 0);
    // LOOT RUN pure flow: spawn, pickup, carry slow, snatch, extract bank.
    {
        PvpMatch m;
        PvpRules r = rulesWithPoints(3, 8);
        r.modeMask = 1u << PVP_LOOT;
        check("loot match starts", m.start(r, PVP_LOOT));
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.spawnNow(1, nullptr); m.spawnNow(2, nullptr);
        m.t = 3; m.nmTick(0.1f);   // first loot drop
        check("loot spawns at a point", m.nm.loot.size() == 1);
        auto* a = m.find(1); auto* b = m.find(2);
        a->pos = m.nm.loot[0].pos;
        m.nmTick(0.1f);
        check("pickup carries 1 and slows 7%", m.nmCarry(1) == 1 &&
              std::fabs(m.nmSpeedScale(1) - 0.93f) < 0.001f);
        b->pos = a->pos + Vec3(1, 0, 0);
        check("melee snatch transfers 1", m.nmSnatch(2, 1) && m.nmCarry(2) == 1 && m.nmCarry(1) == 0);
        check("snatch has a cooldown", !m.nmSnatch(1, 2));
        b->pos = r.points[m.nm.extractPoint].pos;
        for (int i = 0; i < 45; i++) m.nmTick(0.1f);
        check("extract hold banks to score", b->score == 1 && m.nmCarry(2) == 0);
        // Death drops carried loot.
        m.nm.ensure(1).carry = 2; a->pos = Vec3(5, 0, 5);
        const size_t before = m.nm.loot.size();
        m.kill(2, 1, false, W_M4);
        check("death drops carried loot, kill itself scores 0",
              m.nm.loot.size() == before + 2 && m.nmCarry(1) == 0 && b->score == 1);
    }
    // SKYFALL ring-out credit.
    {
        PvpMatch m;
        PvpRules r = rulesWithPoints(0, 8);
        r.skyfallAuthored = true; r.modeMask = 1u << PVP_SKYFALL;
        check("skyfall match starts", m.start(r, PVP_SKYFALL));
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.spawnNow(1, nullptr); m.spawnNow(2, nullptr);
        check("skyfall health is the ring-out pool", m.find(1)->health == newmodes::SKY_HEALTH);
        check("ring-out height", newmodes::skyRingOut(Vec3(0, newmodes::SKY_PLATFORM_Y - 5, 0)) &&
              !newmodes::skyRingOut(Vec3(0, newmodes::SKY_PLATFORM_Y, 0)));
        m.nmNoteKnock(1, 2, W_FLINTKNOCK);
        check("last knock credits the ring-out", m.nmRingOutCredit(2) == 1);
        m.t += newmodes::SKY_KNOCK_CREDIT + 1;
        check("stale knock is a suicide", m.nmRingOutCredit(2) == -1);
        m.kill(1, 2, false, W_FLINTKNOCK);
        check("ring-out kill scores 1", m.find(1)->score == 1 && m.find(1)->objective == 1);
        check("bot goal leaves the rim", newmodes::skyfallBotGoal(Vec3(13, 14, 0), Vec3(0, 14, 0), true).x == 0);
    }
    // EVOLVE! ladder.
    {
        check("ladder kinds Runner/Harpy/Knightmare/Screamer/Ironhide",
              newmodes::evolveKind(0) == INFECTION_RUNNER && newmodes::evolveKind(1) == INFECTION_HARPY &&
              newmodes::evolveKind(2) == INFECTION_KNIGHTMARE && newmodes::evolveKind(3) == INFECTION_SCREAMER &&
              newmodes::evolveKind(4) == INFECTION_BRUTE);
        PvpMatch m;
        PvpRules r = rulesWithPoints(0, 8);
        r.modeMask = 1u << PVP_EVOLVE;
        check("evolve match starts", m.start(r, PVP_EVOLVE));
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.spawnNow(1, nullptr); m.spawnNow(2, nullptr);
        m.kill(1, 2, false, -2);
        check("claw kill promotes", m.find(1)->evolutionStage == 1 && m.find(1)->score == 1);
        m.spawnNow(2, nullptr);
        m.kill(2, 1, false, dropkick::WEAPON);
        check("dropkick kill demotes victim, no promotion",
              m.find(1)->evolutionStage == 0 && m.find(2)->evolutionStage == 0);
        m.spawnNow(1, nullptr);
        m.find(1)->evolutionStage = 4; m.find(1)->score = 4;
        m.kill(1, 2, false, -2);
        check("final-form kill wins", m.over && m.winnerPlayer == 1);
        check("gun kill rejected in evolve", [&] {
            PvpMatch m2; m2.start(r, PVP_EVOLVE);
            m2.addPlayer(1, 0, "A"); m2.addPlayer(2, 1, "B");
            m2.spawnNow(1, nullptr); m2.spawnNow(2, nullptr);
            return !m2.kill(1, 2, false, W_M4).valid && m2.find(2)->alive;
        }());
    }
    // PROP PANIC preset + scaling + charges.
    {
        check("hunter scales with prop count",
              newmodes::propHunterHealth(1) == 125 && newmodes::propHunterHealth(7) == 275 &&
              newmodes::propScanCharges(7) == 5);
        HuntState h;
        HuntRules rules;
        rules.preparation = newmodes::PROP_HIDE; rules.active = newmodes::PROP_HUNT - 1;
        rules.escalation = .5f; rules.extraction = .5f; rules.extractionHold = .5f;
        h.reset(1, rules); h.propPanic = true;
        const HuntMap* map = huntMapFor(huntDefaultMap());
        check("prop preset starts on a hunt map", map && h.start({1, 2, 3}, *new HuntRotation(), *map));
        const int hunter = h.hunterId;
        const int prop = hunter == 1 ? 2 : 1;
        check("prop fatal eliminates (no downed)", !h.fatal(prop) && h.find(prop)->status == HUNT_ELIMINATED);
        h.tick(300, nullptr);
        check("timeout is a props win", h.phase == HUNT_FINISHED && h.winner == 0);
    }
    // DEMOLITION DERBY state + bot driver + Death Race regression.
    {
        DeathRaceState race;
        DeathRaceConfig cfg; cfg.seconds = newmodes::DERBY_TIME; cfg.health = 900;
        race.reset(1, cfg, true);
        check("derby arena spawns face centre",
              race.derby && race.cars[0].pos.x == -18 && race.cars[1].pos.x == 18 &&
              race.cars[0].launchers == newmodes::DERBY_LAUNCHERS);
        std::vector<DeathRaceActor> actors = {{1, 0, 1, true, true}, {2, 0, 1, true, true},
                                              {3, 1, 1, true, true}, {4, 1, 1, true, true}};
        std::array<DeathRaceInput, 2> inputs;
        for (int i = 0; i < 200 && race.phase != DR_RACING; i++) race.tickTwo(0.1f, actors, inputs);
        check("derby reaches racing", race.phase == DR_RACING);
        race.time = newmodes::DERBY_WEAPONS_GRACE + 0.1f;
        check("derby weapons live after grace, no gates", race.weaponsLive(0));
        for (int i = 0; i < newmodes::DERBY_TARGET; i++) {
            race.cars[1].protect = 0; race.cars[1].respawn = 0; race.cars[1].health = 1;
            race.damage(1, 500, 1, DR_BODY, DR_DMG_GENERIC);
            if (race.cars[1].respawn > 0) race.recover(1, true);
        }
        race.tickTwo(0.1f, actors, inputs);
        check("first to 5 destructions wins", race.phase == DR_FINISHED && race.winner == 0);
        const auto in = newmodes::derbyBotInput(Vec3(-18, 0, 0), newmodes::derbyYaw(0), 0, Vec3(18, 0, 0), 0);
        check("bot driver throttles toward the enemy", in.throttle > 0.5f);
        const auto stuck = newmodes::derbyBotInput(Vec3(0, 0, 0), 0, 0, Vec3(10, 0, 0), 2);
        check("bot driver reverses when wedged", stuck.throttle < 0);
        // Wire round-trip carries the derby flag.
        DeathRaceState back;
        check("DRS wire carries derby flag", deathRaceDecode(deathRaceEncode(race), back) && back.derby);
        DeathRaceState plain; plain.reset(1, DeathRaceConfig());
        check("death race reset is not derby", !plain.derby && plain.cars[0].protect == DEATH_RACE_WEAPONS_GRACE);
        check("DRS wire rejects a missing derby token", [&] {
            std::string wire = deathRaceEncode(plain);
            const size_t at = wire.rfind(" DB 2 ");
            if (at == std::string::npos) return false;
            DeathRaceState out;
            return !deathRaceDecode(wire.substr(0, at), out);
        }());
    }
    // PV snapshot NM extension: round-trip + strict rejection.
    {
        PvpMatch m;
        PvpRules r = rulesWithPoints(3, 8);
        r.modeMask = 1u << PVP_LOOT;
        m.start(r, PVP_LOOT);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.spawnNow(1, nullptr); m.spawnNow(2, nullptr);
        m.nm.ensure(1).carry = 2;
        m.nm.loot.push_back({7, Vec3(3, 0, 4), 99});
        const std::string wire = pvpEncodeState(m.snapshot());
        PvpSnapshot back;
        check("NM snapshot round-trips", pvpDecodeState(wire.c_str(), back) &&
              back.nm.find(1) && back.nm.find(1)->carry == 2 && back.nm.loot.size() == 1);
        std::string forged = wire;
        const size_t at = forged.find(" NM 1 ");
        check("NM extension present on the wire", at != std::string::npos);
        if (at != std::string::npos) {
            std::string bad = forged;
            bad.replace(at, 6, " NM 9 ");
            PvpSnapshot out;
            check("NM bad version rejected", !pvpDecodeState(bad.c_str(), out));
        }
    }
    // Challenges: new kinds exist and text names the modes.
    {
        prog::ChallengeDef c; c.kind = prog::CH_RINGOUTS; c.target = 5;
        check("challenge text names skyfall", prog::challengeText(c).find("SKYFALL") != std::string::npos);
        c.kind = prog::CH_FUN_WIN; c.param = 5; c.target = 1;
        check("fun-win param 5 is loot run", prog::challengeText(c).find("LOOT RUN") != std::string::npos);
        bool sawNew = false;
        for (int day = 0; day < 400 && !sawNew; day++) {
            prog::ChallengeDef out[3]; prog::dailyChallenges(day, out);
            if (out[2].kind >= prog::CH_RINGOUTS) sawNew = true;
        }
        check("slot 2 rolls new-mode challenges", sawNew);
    }
    (void)g;
    logLine("[newmodes] %s (%d failures)", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
