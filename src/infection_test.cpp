#include "pvp.h"
#include "audio.h"
#include "mapdef.h"
#include "net_pvp_snapshot.h"

#include <algorithm>
#include <cmath>

int menuArtworkMap(int row, int current);

int runInfectionTests(Game& game) {
    int passed = 0, failed = 0;
    auto check = [&](const char* label, bool success) {
        (success ? passed : failed)++;
        logLine("[infectiontest] %s %s", success ? "PASS" : "FAIL", label);
    };
    PvpRules rules;
    rules.modeMask = 1u << PVP_INFECTION;
    rules.team[0] = {{{0,0,0},0},{{10,0,0},0}};
    rules.team[1] = {{{0,0,-30},0},{{10,0,-30},0}};
    rules.fallback = rules.team[0];
    PvpLosFn los = [](const Vec3&, const Vec3&) { return false; };
    const auto& config = infectionConfig();
    const auto survivorLight = infectionLighting(false,false);
    const auto blackoutLight = infectionLighting(false,true);
    const auto hunterLight = infectionLighting(true,false);
    check("Survivors use full Chaos blackout with ordinary map lights disabled at all times",
        survivorLight.darkness == 1.f && survivorLight.mapLampGain == 0 &&
        blackoutLight.darkness == 1.f && blackoutLight.mapLampGain == 0 &&
        blackoutLight.fogDensity == survivorLight.fogDensity);
    check("Infected keep their longer sight and distinct low-light view",
        hunterLight.sight == 45 && hunterLight.darkness < survivorLight.darkness && hunterLight.mapLampGain == 1.f &&
        hunterLight.fogDensity < survivorLight.fogDensity);
    check("the Survivor flashlight only covers a close pool aimed toward the ground",
        config.flashlightRange == 7.5f && config.flashlightRange < survivorLight.sight && config.flashlightDownTilt > .1f);
    check("emergency lamp dips are localized and keep a visible minimum",
        infectionEmergencyLamp(8.6f,0) > .5f && infectionEmergencyLamp(8.6f,0) < .6f &&
        infectionEmergencyLamp(8.6f,1) == 1.f && infectionEmergencyLamp(9.3f,0) == 1.f);
    InfectionFlashlight flashlight;
    constexpr unsigned flashSeed = 17;
    bool warningFlicker = false;
    float used = 0;
    while (flashlight.outage == 0 && used < 39.f) {
        const float glow = flashlight.advance(true,.01f,flashSeed);
        warningFlicker |= glow > 0 && glow < .5f;
        used += .01f;
    }
    check("continuous beam use warns before a short outage", warningFlicker && used >= 24.f && used <= 38.02f &&
        flashlight.outage >= 1.5f && flashlight.outage <= 2.5f);
    const float off = flashlight.advance(false,.2f,flashSeed);
    const float switchedBack = flashlight.advance(true,.2f,flashSeed);
    const float recovered = flashlight.advance(true,flashlight.outage+.01f,flashSeed);
    check("toggling cannot bypass the outage and the beam restores automatically",
        off == 0 && switchedBack == 0 && recovered == 1.f && flashlight.cycle == 1);
    const float restoredUse = flashlight.used;
    check("keeping the beam off pauses the failure interval",
        flashlight.advance(false,20.f,flashSeed) == 0 && flashlight.used == restoredUse);
    check("Hunt Surge cannot overlap a duel pulse and is available after it",
        !infectionSurgeAllowed(51,13,60,43,2) && !infectionSurgeAllowed(61,13,80,63,2) &&
        infectionSurgeAllowed(63,13,80,63,2) && infectionSurgeAllowed(51,13,60,43,3));
    const auto* foundry = mapDefByKey("foundry");
    const auto* foundryRules = foundry ? pvpRulesForMap(foundry->id) : nullptr;
    check("Night Depot and Foundry Crossing are supported", infectionMapSupported(MAP_NIGHT) &&
        foundryRules && foundryRules->supports(PVP_INFECTION));
    check("the Infection mode card resolves to the Night Depot preview", menuArtworkMap(500+PVP_INFECTION, MAP_STREET) == MAP_NIGHT);
    check("the longer claw wind-up lines up with the impact pose",
        std::fabs(infectionClawPose(config.clawWindup/config.clawDuration,.57f)-.57f)<.001f &&
        infectionClawPose(.3f,.57f)<.57f && config.clawWindup<config.clawDuration && config.clawDuration<config.meleeCooldown);
    int mapCount = 0;
    std::vector<std::string> arenaCues;
    for (int map = 0; map < mapDefCount(); ++map) {
        if (!infectionMapSupported(map)) continue;
        const std::string_view key=mapDef(map).key;
        // Large player-only layouts have spawn/supply collision and LAN-launch checks
        // in infection_expansion_test; this suite audits the six original grids
        // and Night City's authored supply approaches on multiple floors.
        if (key!="night" && key!="foundry" && key!="street" && key!="maze" && key!="nuketown" && key!="shoothouse" && key!="night_city") continue;
        ++mapCount;
        game.mapIndex = (MapId)map;
        game.buildLevel();
        int count;
        const auto* routes = infectionRoutes(map, count);
        const auto warning=infectionArenaCue(map,25.5f), running=infectionArenaCue(map,28.f),
            ended=infectionArenaCue(map,34.f);
        check("arena scare warns, runs and clears at an authored route",
            warning.name && warning.site>=0 && warning.site<count && warning.warning>0 && !warning.active &&
            running.active>0 && !ended.active && !ended.warning);
        arenaCues.push_back(warning.name?warning.name:"");
        int ammunition = 0;
        for (int i = 0; i < count; ++i) {
            const auto& route = routes[i];
            if (route.pickupType == 0) ++ammunition;
            const bool pickupClear = !game.circleBlocked(route.pickup.x,route.pickup.z,route.pickup.y,.35f,1.8f,0);
            Vec3 heading[2];
            bool paths = true;
            for (int side = 0; side < 2; ++side) {
                std::vector<Vec3> path;
                const bool reachable = game.nav.findPath(route.pickup,route.approach[side],path) &&
                    !game.nav.lastPathPartial() && !path.empty() && length2(path.back()-route.approach[side])<1.f;
                if (!reachable) { paths = false; continue; }
                const auto point = std::find_if(path.begin(),path.end(),[&](const Vec3& p) { return length2(p-route.pickup)>2.25f; });
                if (point == path.end()) paths = false;
                else heading[side] = normalize(*point-route.pickup);
            }
            const std::string label = std::string(mapDisplayName(map))+" / "+route.name;
            logLine("[infection-route] %s pickup=%d paths=%d approachDot=%.2f", label.c_str(), pickupClear, paths, dot(heading[0],heading[1]));
            check(label.c_str(), pickupClear && paths && dot(heading[0],heading[1])<.73f);
        }
        game.infectionPlaceSupplies();
        check("verified map layout supplies at least three separate ammo routes", ammunition>=3 && int(game.mapPickups.size())==count);
        const auto before=game.colliders.size();
        bool shutters=true;
        for (int door=0;door<2;++door) {
            const auto at=game.infectionDoorPos(door);
            shutters &= !game.circleBlocked(at.x,at.z,at.y,.34f,1.8f,0);
        }
        game.pvpm.start(rules,PVP_INFECTION);
        game.pvpm.epoch=map+1;
        game.pvpm.infection.phase=INFECTION_PREPARING;
        const bool hadBallistics=game.ballisticWorld.ready();
        game.infectionSyncDoors();
        const int open=game.infectionOpenDoor;
        const auto at=game.infectionDoorPos(open), sealed=game.infectionDoorPos(1-open);
        const bool first = game.colliders.size()==before+2 &&
            !game.circleBlocked(at.x,at.z,at.y,.34f,1.8f,0) && game.circleBlocked(sealed.x,sealed.z,sealed.y,.34f,1.8f,0);
        ++game.pvpm.epoch;
        game.infectionSyncDoors();
        const bool second = game.infectionOpenDoor!=open && game.colliders.size()==before+2 &&
            game.circleBlocked(at.x,at.z,at.y,.34f,1.8f,0) && !game.circleBlocked(sealed.x,sealed.z,sealed.y,.34f,1.8f,0);
        game.infectionWorldStop();
        const std::string label=std::string(mapDisplayName(map))+" toggles usable shutters and clears them on mode exit";
        check(label.c_str(),shutters && first && second && game.colliders.size()==before &&
            game.ballisticWorld.ready()==hadBallistics);
        game.pvpm.active=false;
    }
    check("six original arenas and Night City have authored supplies",mapCount==7);
    std::sort(arenaCues.begin(),arenaCues.end());
    check("each arena has a distinct signature cue",arenaCues.size()==7 &&
        std::adjacent_find(arenaCues.begin(),arenaCues.end())==arenaCues.end());
    game.pvpm.start(rules,PVP_INFECTION);
    game.pvpm.addPlayer(1,0,"A");
    game.pvpm.addPlayer(2,0,"B");
    game.pvpm.tick(config.preparation,los);
    game.infectionField.rescueEnabled=true;
    game.pvpm.timeLeft=40;
    game.infectionWorldUpdate();
    check("legacy rescue settings cannot enable a third win condition",!game.pvpm.over && game.infectionField.rescueSite<0);
    game.infectionWorldStop();
    game.pvpm.active=false;
    for (int count = 2; count <= 8; ++count) {
        PvpMatch match;
        check("Infection accepts its map rules", match.start(rules, PVP_INFECTION));
        match.addPlayer(1, 1, "Player");
        match.tick(5, los);
        check("a solo host waits without starting the clock", match.infection.phase == INFECTION_WAITING && match.timeLeft == 0);
        for (int id = 2; id <= count; ++id) match.addPlayer(id, id%2, "Player");
        match.tick(config.preparation-1, los);
        check("preparation assigns survivors and blocks combat", match.infection.phase == INFECTION_PREPARING &&
            match.infectionCount(0) == count && !match.canDamage(1, 2) && !match.kill(-1, 1, false).valid);
        const auto spawns = match.tick(1, los);
        const int first = match.infection.first;
        check("one Patient Zero starts with the profile for this lobby size", match.infectionCount(1) == 1 &&
            match.infectionCount(0) == count-1 && spawns.size() == 1 && spawns[0].id == first &&
            match.timeLeft == config.lobbies[count-2].seconds && std::fabs(match.find(first)->health - config.lobbies[count-2].openingHealth*infectionClassDef(INFECTION_RUNNER).health/config.infectedHealth) < .01f);
        match.tick(3, los);
        int survivor = first == 1 ? 2 : 1;
        check("Patient Zero cannot use guns", !match.kill(first, survivor, false, 0).valid);
        if (count == 2) {
            check("a duel starts with the last-Survivor phase and delayed reveal", match.infection.last == survivor &&
                match.find(survivor)->health == config.lastHealth && match.infection.nextReveal >= config.firstDuelReveal);
        }
        match.find(first)->health = 110;
        check("melee converts a survivor once and normalizes health without healing", match.kill(first, survivor, false, -2).credited &&
            !match.kill(first, survivor, false, -2).valid && match.infection.first == -1 &&
            match.find(first)->health == std::min(110.f,infectionClassDef(INFECTION_RUNNER).health) && match.find(first)->infection.infections == 1 &&
            match.find(survivor)->team == INFECTION_INFECTED);
        if (count > 2) {
            match.tick(config.infectedRespawn, los);
            check("converted player gets a living infected body and cannot teamkill", match.find(survivor)->alive &&
                match.find(survivor)->health == infectionClassDef(INFECTION_RUNNER).health && !match.kill(first, survivor, false, -2).valid);
            for (int id = 1; id <= count; ++id) if (match.find(id)->team == INFECTION_SURVIVOR) match.kill(-1, id, false);
        }
        check("the last conversion ends the round exactly once", match.over && match.winnerTeam == INFECTION_INFECTED &&
            match.infection.conversion == count-1 && match.summary().headline == "INFECTION COMPLETE");
        auto snapshot = match.snapshot();
        // Live matches assign an epoch before snapshots enter transport. The
        // ninth class pushes the largest lobby past the fragmentation boundary.
        snapshot.epoch=1;snapshot.seq=count;
        PvpSnapshot received;
        const auto wire = pvpEncodeState(snapshot);
        const auto packets=netPvpPackets(wire);
        NetPvpAssembly assembly;std::string reassembled;
        if(packets.size()>1)for(auto it=packets.rbegin();it!=packets.rend();++it)assembly.push(it->c_str(),1,reassembled);
        else if(!packets.empty())reassembled=packets.front();
        check("all lobby sizes fit bounded UDP packets and keep result stats", !packets.empty() &&
            std::all_of(packets.begin(),packets.end(),[](const auto& p){return p.size()<1000;}) &&
            reassembled==wire && pvpDecodeState(reassembled.c_str(), received) && received.infection.conversion == count-1 &&
            received.pl.size() == (size_t)count && received.infection.firstConversion == 3 &&
            received.infection.lastSurvivorAt >= 0);
        PvpMatch client;
        client.apply(received);
        check("client derives identical MVP", client.summary().mvpId == match.summary().mvpId);
        match.start(rules, PVP_INFECTION);
        match.tick(config.preparation, los);
        check("rematch excludes the previous Patient Zero", match.infection.first > 0 && match.infection.first != first);
        const int roundZero = match.infection.first;
        match.tick(match.timeLeft, los);
        check("deadline locks a survivor victory and rejects a late kill", match.over && match.winnerTeam == INFECTION_SURVIVOR &&
            match.summary().headline == "HUMANITY SURVIVES" && !match.kill(roundZero, roundZero == 1 ? 2 : 1, false, -2).valid);
    }
    PvpMatch disconnect;
    disconnect.start(rules, PVP_INFECTION);
    for (int i = 1; i <= 4; ++i) disconnect.addPlayer(i, 0, "Player");
    disconnect.tick(config.preparation, los);
    disconnect.removePlayer(disconnect.infection.first);
    check("disconnecting the sole infected resolves the round", disconnect.over && disconnect.winnerTeam == INFECTION_SURVIVOR);

    for (int seats = 2; seats <= 8; ++seats) {
        PvpMatch horde;
        horde.start(rules,PVP_INFECTION);
        for (int id=1; id<=seats; ++id) horde.addPlayer(id,0,"Player");
        horde.tick(config.preparation,los);
        const int hunter = horde.infection.first, defender = hunter==1 ? 2 : 1;
        const int budget = 20;
        bool correct = horde.infection.respawnLimit == budget;
        const float delay = config.lobbies[seats-2].openingRespawn;
        for (int i=0; i<budget; ++i) {
            horde.find(hunter)->protectUntil = 0;
            correct &= horde.kill(defender,hunter,false,0).credited && horde.find(hunter)->infection.respawnsUsed==i+1 &&
                !horde.kill(defender,hunter,false,0).valid;
            correct &= horde.tick(delay*.5f,los).empty() && !horde.over && !horde.find(hunter)->alive;
            correct &= horde.tick(delay,los).size()==1 && horde.find(hunter)->alive;
        }
        horde.find(hunter)->protectUntil = 0;
        correct &= horde.kill(defender,hunter,false,0).credited && horde.over && horde.timeLeft>0 &&
            horde.winnerTeam==INFECTION_SURVIVOR && horde.infection.outcome==INFECTION_OUTCOME_EXHAUSTED &&
            horde.find(defender)->infection.ammoGrants==budget+1 && horde.tick(5,los).empty();
        check("each lobby size gives a zombie exactly twenty respawns by default and awards an early Survivor victory",correct);
    }
    PvpRules entranceRules=rules;
    entranceRules.team[1].push_back({{-25,0,-30},0});
    PvpMatch entranceMatch;
    entranceMatch.start(entranceRules,PVP_INFECTION);
    entranceMatch.addPlayer(1,0,"A");
    entranceMatch.addPlayer(2,0,"B");
    entranceMatch.tick(config.preparation,los);
    const int reinforced=entranceMatch.infection.first, other=reinforced==1?2:1;
    entranceMatch.find(reinforced)->protectUntil=0;
    entranceMatch.kill(other,reinforced,false,0);
    const auto choices=entranceMatch.infectionEntrances(reinforced,los);
    entranceMatch.find(reinforced)->infection.entrance=2;
    const auto deployed=entranceMatch.tick(3,los);
    check("an infected respawn can choose a distinct covered entrance",
        choices.size()==2 && deployed.size()==1 && deployed[0].spawn.safe &&
        length2(deployed[0].spawn.spawn.pos-choices[1].pos)<.01f && entranceMatch.find(reinforced)->infection.respawnsUsed==1);
    PvpMatch crowded;
    crowded.start(rules,PVP_INFECTION);
    for (int id=1; id<=8; ++id) crowded.addPlayer(id,0,"Player");
    crowded.tick(config.preparation+60,los);
    for (auto& p : crowded.pl) {
        p.infection.bottleAt = crowded.t-1;
        p.infection.bottlePos = {12,0,-10};
        p.infection.device = p.team == INFECTION_SURVIVOR ? INFECTION_DEVICE_FLARE : INFECTION_DEVICE_HOWL;
        p.infection.deviceUntil = crowded.t+3;
        p.infection.devicePos = {-8,1,19};
    }
    PvpSnapshot crowdedWire;
    auto tacticalSnapshot=crowded.snapshot();
    // Live transport assigns a positive epoch before it can fragment a state.
    tacticalSnapshot.epoch=1;tacticalSnapshot.seq=1;
    const auto maxWire = pvpEncodeState(tacticalSnapshot);
    const auto tacticalPackets=netPvpPackets(maxWire);
    NetPvpAssembly tacticalAssembly;std::string tacticalReassembled;
    bool tacticalComplete=false;
    if(tacticalPackets.size()>1)for(auto it=tacticalPackets.rbegin();it!=tacticalPackets.rend();++it)
        tacticalComplete|=tacticalAssembly.push(it->c_str(),1,tacticalReassembled);
    else {tacticalComplete=!tacticalPackets.empty();tacticalReassembled=maxWire;}
    check("an eight-player snapshot with tactical positions fits bounded UDP packets",
        !tacticalPackets.empty() && std::all_of(tacticalPackets.begin(),tacticalPackets.end(),[](const auto& p){return p.size()<1000;}) &&
        tacticalComplete && tacticalReassembled==maxWire &&
        pvpDecodeState(tacticalReassembled.c_str(),crowdedWire) && crowdedWire.pl.size()==8 &&
        crowdedWire.infection.respawnLimit==20 && crowdedWire.pl.back().infection.deviceUntil>crowded.t);

    PvpMatch events;
    events.start(rules, PVP_INFECTION);
    for (int i = 1; i <= 4; ++i) events.addPlayer(i, 0, "Player");
    events.tick(config.preparation + config.firstEvent - 1, los);
    check("random event waits until the configured start", events.infection.event == INFECTION_NO_EVENT);
    events.tick(1, los);
    check("the host opens one timed event", events.infection.eventSerial == 1 && events.infection.event > INFECTION_NO_EVENT);
    events.tick(30, los);
    check("the event expires before the cooldown allows another", events.infection.event == INFECTION_NO_EVENT && events.infection.eventSerial == 1);
    const int openingEvent = events.infection.previousEvent;
    events.tick(config.eventCooldown - 30, los);
    check("chaos events do not repeat back to back", events.infection.eventSerial == 2 && events.infection.event != openingEvent);
    events.tick(events.timeLeft-config.quietFinalSeconds+1,los);
    check("the final 25 seconds stay free of chaos events", events.infection.event == INFECTION_NO_EVENT && events.infection.eventSerial == 2);

    PvpMatch rotation;
    rotation.start(rules,PVP_INFECTION);
    for (int i = 1; i <= 4; ++i) rotation.addPlayer(i,0,"Player");
    std::vector<int> starters;
    for (int i = 0; i < 4; ++i) {
        rotation.tick(config.preparation,los);
        starters.push_back(rotation.infection.first);
        if (i != 3) rotation.start(rules,PVP_INFECTION);
    }
    const int previous = starters.back();
    std::sort(starters.begin(),starters.end());
    check("each member of a stable four-player lobby plays Patient Zero before anyone repeats",
        starters == std::vector<int>({1,2,3,4}));
    rotation.start(rules,PVP_INFECTION);
    rotation.tick(config.preparation,los);
    check("a new rotation still avoids an immediate repeat", rotation.infection.first != previous);

    rotation.find(rotation.infection.first == 1 ? 2 : 1)->infection.bottleAt = rotation.t + .4f;
    rotation.find(rotation.infection.first == 1 ? 2 : 1)->infection.bottlePos = {12.3f,.1f,-16.8f};
    rotation.infection.breakerSite = 1;
    rotation.infection.breakerUntil = rotation.t+config.breakerDuration;
    rotation.infection.breakerReady = rotation.t+config.breakerCooldown;
    PvpSnapshot fields;
    const auto fieldWire = pvpEncodeState(rotation.snapshot());
    const auto heard = [&](const PvpSnapshot::Pl& p) {
        return p.infection.bottleAt > 0 && length2(p.infection.bottlePos-Vec3(12.3f,.1f,-16.8f))<.01f;
    };
    check("field actions carry breaker timers and positional bottle audio in the existing snapshot",
        pvpDecodeState(fieldWire.c_str(),fields) && fields.infection.breakerSite==1 &&
        std::fabs(fields.infection.breakerUntil-rotation.infection.breakerUntil)<.051f &&
        std::count_if(fields.pl.begin(),fields.pl.end(),heard)==1);

    PvpMatch reveal;
    reveal.start(rules, PVP_INFECTION);
    reveal.addPlayer(1, 0, "A");
    reveal.addPlayer(2, 0, "B");
    reveal.tick(config.preparation, los);
    reveal.find(reveal.infection.last)->pos = {-18.9f, 5, 3.8f};
    reveal.tick(config.firstDuelReveal-1, los);
    PvpSnapshot warning;
    check("the Last Survivor gets the warning deadline before any position pulse",
        pvpDecodeState(pvpEncodeState(reveal.snapshot()).c_str(),warning) &&
        std::fabs(warning.infection.nextReveal-warning.t-1)<.051f && warning.infection.revealUntil==0);
    reveal.tick(1, los);
    check("the reveal shares a temporary coarse area", reveal.infection.reveal.x == -20 &&
        reveal.infection.reveal.z == 0 && reveal.infection.revealUntil == reveal.t + config.revealDuration);
    reveal.find(reveal.infection.last)->pos = {25,0,-14};
    reveal.tick(.5f,los);
    check("the pulsed location stays at the sample so the Last Survivor can double back",
          reveal.infection.reveal.x == -20 && reveal.infection.reveal.z == 0);
    reveal.tick(config.revealDuration+1, los);
    check("the reveal expires on the authoritative clock", reveal.infection.revealUntil < reveal.t);

    // Bot fill: two humans plus three bots (ids >= 20). Patient Zero must
    // rotate among the humans, and the opening grace blocks instant claws.
    for (int round = 0; round < 2; ++round) {
        PvpMatch filled;
        filled.start(rules, PVP_INFECTION);
        filled.addPlayer(1, 0, "Human A");
        filled.addPlayer(2, 0, "Human B");
        for (int id = 20; id <= 22; ++id) filled.addPlayer(id, 0, "BOT");
        filled.tick(config.preparation, los);
        check("bot fill starts a five-participant round with a human Patient Zero",
            filled.infection.phase == INFECTION_ACTIVE && filled.infection.playersAtStart == 5 &&
            filled.infection.first >= 1 && filled.infection.first <= 2 &&
            filled.infectionCount(INFECTION_SURVIVOR) == 4);
        const int zero = filled.infection.first, prey = zero == 1 ? 2 : 1;
        check("opening grace blocks an instant claw and an instant shot",
            filled.isProtected(prey) && filled.isProtected(zero) &&
            !filled.kill(zero, prey, false, -2).valid && !filled.kill(prey, zero, false, 0).valid);
        filled.tick(config.openingGrace + .1f, los);
        check("the hunt opens once the grace expires",
            !filled.isProtected(prey) && filled.kill(zero, prey, false, -2).credited &&
            filled.find(prey)->team == INFECTION_INFECTED);
        // Carry the rotation into the next round of the same lobby.
        if (round == 0) {
            PvpMatch next;
            next.infectionStarters = filled.infectionStarters;
            next.infectionPreviousFirst = filled.infectionPreviousFirst;
            next.start(rules, PVP_INFECTION);
            next.addPlayer(1, 0, "Human A");
            next.addPlayer(2, 0, "Human B");
            for (int id = 20; id <= 22; ++id) next.addPlayer(id, 0, "BOT");
            next.tick(config.preparation, los);
            check("the other human hunts next round, never a bot",
                next.infection.first == prey);
        }
    }
    // A solo human keeps the full pool: bots can be Patient Zero too.
    {
        bool botHunted = false, humanHunted = false;
        for (int i = 0; i < 40 && !(botHunted && humanHunted); ++i) {
            PvpMatch solo;
            solo.start(rules, PVP_INFECTION);
            solo.addPlayer(1, 0, "Solo");
            for (int id = 20; id <= 22; ++id) solo.addPlayer(id, 0, "BOT");
            solo.tick(config.preparation, los);
            if (solo.infection.first >= 20) botHunted = true;
            if (solo.infection.first == 1) humanHunted = true;
        }
        check("solo bot fill can hunt or be hunted", botHunted && humanHunted);
    }
    // Final-minute anti-stall pulse cycles every survivor, not just the last.
    {
        PvpMatch stall;
        stall.start(rules, PVP_INFECTION);
        for (int id = 1; id <= 4; ++id) stall.addPlayer(id, 0, "Player");
        stall.tick(config.preparation + config.openingGrace + .1f, los);
        stall.timeLeft = config.finalRevealWindow - 1;
        std::vector<int> shown;
        for (const auto& p : stall.pl) if (p.team == INFECTION_SURVIVOR)
            stall.find(p.id)->pos = {float(p.id * 30), 0, float(p.id * -30)};
        for (int pulse = 0; pulse < 3; ++pulse) {
            stall.infection.nextReveal = stall.t;
            stall.tick(.1f, los);
            check("final minute pulses a coarse survivor area",
                stall.infection.last <= 0 && stall.infection.revealUntil > stall.t &&
                stall.infection.nextReveal >= stall.t + config.finalRevealInterval - .1f);
            shown.push_back((int)stall.infection.reveal.x);
            stall.tick(config.finalRevealInterval, los);
        }
        std::sort(shown.begin(), shown.end());
        check("the pulse cycles through all camping survivors",
            std::adjacent_find(shown.begin(), shown.end()) == shown.end());
    }
    check("utility forms pay a claw tax and Harpy is a three-hit form",
        infectionClassDef(INFECTION_SCREAMER).damage == infectionClassDef(INFECTION_RUNNER).damage &&
        infectionClassDef(INFECTION_HARPY).damage == 40);

    Audio mixer;
    mixer.initOffline();
    mixer.setAmbientVolume(0);
    mixer.setMusicMode(MUSIC_INFECTION);
    std::vector<short> output(4*mixer.sampleRateHz());
    mixer.renderOffline(output.data(), (int)output.size()/2);
    check("packaged soundtrack decodes and plays through the music mixer", mixer.blackwaterPlayheadSeconds(3) > 1 &&
        std::any_of(output.begin(), output.end(), [](short sample) { return std::abs((int)sample) > 8; }));
    mixer.setMusicVolume(0);
    mixer.renderOffline(output.data(), (int)output.size()/2);
    check("music slider mutes the soundtrack", std::all_of(output.end()-2048, output.end(), [](short sample) { return std::abs((int)sample) <= 2; }));
    logLine("[infectiontest] %d pass / %d fail", passed, failed);
    return failed;
}
