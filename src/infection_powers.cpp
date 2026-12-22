// Infection comeback powers: antidote gun, last stand, emergency siren, UV lamp,
// alpha evolution, horde blackout and corpse nest. The host owns all of them;
// clients only send requests and read the replicated InfectionPowers state.
#include "game.h"
#include "hud_layout.h"
#include "mapdef.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace {
bool living(const PvpPlayer& p, int team) {
    return p.present && p.connected && p.alive && p.team == team;
}

int horderLives(const PvpMatch& match) {
    int lives = 0;
    for (const auto& p : match.pl) if (p.present && p.connected && p.team == INFECTION_INFECTED)
        lives += std::max(0, match.infection.respawnLimit - p.infection.respawnsUsed);
    return lives;
}

// Patient Zero evolves; if they left or were cured, any living infected may.
bool alphaCandidate(const PvpMatch& match, const PvpPlayer& p) {
    const auto& round = match.infection;
    if (!round.powers.on(IPW_ALPHA) || round.phase != INFECTION_ACTIVE || match.over || round.powers.alpha >= 0 ||
        !living(p, INFECTION_INFECTED) || round.elapsed - round.powers.lastConversion < INFECTION_ALPHA_DROUGHT) return false;
    if (p.infection.wasFirst) return true;
    return std::none_of(match.pl.begin(), match.pl.end(), [](const PvpPlayer& q) {
        return q.present && q.connected && q.team == INFECTION_INFECTED && q.infection.wasFirst;
    });
}

bool blackoutReady(const PvpMatch& match) {
    const auto& powers = match.infection.powers;
    return powers.on(IPW_BLACKOUT) && match.infection.phase == INFECTION_ACTIVE && !match.over &&
        match.t >= powers.blackoutReady && horderLives(match) >= INFECTION_BLACKOUT_COST;
}

void writeVec(std::ostream& out, const Vec3& v) {
    out << ' ' << std::lround(v.x*100) << ' ' << std::lround(v.y*100) << ' ' << std::lround(v.z*100);
}

bool readVec(std::istream& in, Vec3& v) {
    long x, y, z;
    if (!(in >> x >> y >> z) || std::max({std::labs(x), std::labs(y), std::labs(z)}) > 200000) return false;
    v = Vec3(float(x), float(y), float(z))*.01f;
    return true;
}

long tenths(float time) { return std::lround(time*10); }
}

Vec3 infectionSirenPos(int map, int site) {
    int count;
    const auto* routes = infectionRoutes(map, count);
    if (!routes || count < 1 || site < 0 || site >= INFECTION_SIREN_SITES) return {};
    return routes[(site+1)%count].approach[1] + Vec3(0, .9f, 0);
}

bool PvpMatch::infectionStunned(int id) const {
    const auto* p = find(id);
    return mode == PVP_INFECTION && p && p->team == INFECTION_INFECTED && t < p->infection.stunUntil;
}

// ---------------------------------------------------------------- wire

void infectionPowersEncode(std::ostream& out, const PvpSnapshot& snapshot) {
    const auto& s = snapshot.infection.powers;
    out << " PW " << s.enabled << ' ' << int(s.cureUsed) << ' ' << s.cureSerial << ' ' << s.curedId
        << ' ' << s.shotSerial << ' ' << tenths(s.shotAt);
    writeVec(out, s.shotFrom);
    writeVec(out, s.shotTo);
    out << ' ' << s.standKills << ' ' << s.standSerial;
    for (float progress : s.siren) out << ' ' << std::lround(progress*1000);
    out << ' ' << s.sirenSerial << ' ' << s.alpha << ' ' << s.alphaSerial << ' ' << tenths(s.alphaUntil)
        << ' ' << tenths(s.lastConversion) << ' ' << tenths(s.blackoutUntil) << ' ' << tenths(s.blackoutReady)
        << ' ' << s.blackoutSerial << ' ' << s.nestUses << ' ' << s.nestSerial << ' ' << s.nestBurns
        << ' ' << tenths(s.nestReady);
    writeVec(out, s.nest);
    for (const auto& player : snapshot.pl) {
        const auto& p = player.infection;
        out << ' ' << tenths(p.stunUntil) << ' ' << std::lround(p.uvLeft*100) << ' ' << int(p.uvOn);
        if (p.uvOn) writeVec(out, p.uvPos);
    }
}

bool infectionPowersDecode(std::istream& in, PvpSnapshot& snapshot) {
    auto& s = snapshot.infection.powers;
    std::string tag;
    int cureUsed;
    long shotAt, alphaUntil, lastConversion, blackoutUntil, blackoutReadyAt, nestReady;
    if (!(in >> tag >> s.enabled >> cureUsed >> s.cureSerial >> s.curedId >> s.shotSerial >> shotAt) || tag != "PW" ||
        s.enabled < 0 || s.enabled >= (1 << IPW_COUNT) || cureUsed < 0 || cureUsed > 1 ||
        !readVec(in, s.shotFrom) || !readVec(in, s.shotTo) || !(in >> s.standKills >> s.standSerial)) return false;
    s.cureUsed = cureUsed != 0;
    s.shotAt = shotAt*.1f;
    for (float& progress : s.siren) {
        long raw;
        if (!(in >> raw) || raw < 0 || raw > 1000) return false;
        progress = raw*.001f;
    }
    if (!(in >> s.sirenSerial >> s.alpha >> s.alphaSerial >> alphaUntil >> lastConversion >> blackoutUntil
             >> blackoutReadyAt >> s.blackoutSerial >> s.nestUses >> s.nestSerial >> s.nestBurns >> nestReady) ||
        s.nestUses < 0 || s.nestUses > INFECTION_NEST_SPAWNS || !readVec(in, s.nest)) return false;
    s.alphaUntil = alphaUntil*.1f;
    s.lastConversion = lastConversion*.1f;
    s.blackoutUntil = blackoutUntil*.1f;
    s.blackoutReady = blackoutReadyAt*.1f;
    s.nestReady = nestReady*.1f;
    for (auto& player : snapshot.pl) {
        auto& p = player.infection;
        long stun, left;
        int on;
        if (!(in >> stun >> left >> on) || stun < 0 || left < 0 || left > std::lround(INFECTION_UV_SECONDS*100) ||
            on < 0 || on > 1 || (on && !readVec(in, p.uvPos))) return false;
        p.stunUntil = stun*.1f;
        p.uvLeft = left*.01f;
        p.uvOn = on != 0;
    }
    return true;
}

// ---------------------------------------------------------------- host actions

bool Game::infectionPowerAction(int id, char action, int a) {
    auto* p = pvpm.find(id);
    if (!net.isHost() || !p || !p->connected || !p->alive || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    const bool infected = p->team == INFECTION_INFECTED;
    if (infected && pvpm.infectionStunned(id)) return false;
    auto& powers = pvpm.infection.powers;
    const Vec3 feet = id == pvpLocalId() ? player.pos : p->pos;

    if (action == 'W') { // hold-E work on a siren breaker: humans repair, infected drain
        if (!powers.on(IPW_SIREN) || powers.sirenSerial || a < 0 || a >= INFECTION_SIREN_SITES ||
            pvpm.t - p->infection.workAt < .15f) return false;
        const Vec3 panel = infectionSirenPos(mapIndex, a);
        if (length2(feet + Vec3(0, .9f, 0) - panel) > INFECTION_SIREN_REACH*INFECTION_SIREN_REACH) return false;
        p->infection.workAt = pvpm.t;
        float& progress = powers.siren[a];
        const float before = progress;
        progress = clampf(progress + (infected ? -.22f/INFECTION_SIREN_DRAIN : .22f/INFECTION_SIREN_REPAIR), 0, 1);
        if (before < 1 && progress >= 1) { // a repaired breaker clanks: the horde learns where
            pvpm.infection.reveal = {std::round(panel.x/10)*10, 0, std::round(panel.z/10)*10};
            pvpm.infection.revealUntil = pvpm.t + infectionConfig().revealDuration;
            pvpm.infectionAward(*p, 25);
        }
        if (std::all_of(powers.siren.begin(), powers.siren.end(), [](float v) { return v >= 1; })) {
            powers.sirenSerial = 1;
            for (auto& q : pvpm.pl) if (living(q, INFECTION_INFECTED)) q.infection.stunUntil = pvpm.t + INFECTION_SIREN_STUN;
            infectionBroadcastState();
        }
        pvpSyncT = std::min(pvpSyncT, .08f);
        return true;
    }

    bool done = false;
    if (action == 'G') {
        if (infected || pvpm.t < p->infection.cureReady || !infectionCureAvailable()) return false;
        const auto* peer = net.findById(id);
        if (!peer) return false;
        const float yaw = id == pvpLocalId() ? player.yaw : peer->yaw;
        const float pitch = id == pvpLocalId() ? player.pitch : peer->pitch;
        p->infection.cureReady = pvpm.t + INFECTION_CURE_RELOAD - .15f;
        infectionPowerFireCure(id, feet + Vec3(0, 1.55f, 0),
            Vec3(-std::sin(yaw)*std::cos(pitch), std::sin(pitch), -std::cos(yaw)*std::cos(pitch)));
        return true;
    }
    if (action == 'L') done = !infected && infectionPowerUv(id);
    else if (action == 'E') done = infected && infectionPowerAlpha(id);
    else if (action == 'O') done = infected && infectionPowerBlackout(id);
    else if (action == 'I') done = infected && infectionPowerNest(id);
    return done;
}

bool Game::infectionPowerFireCure(int id, const Vec3& from, const Vec3& direction) {
    auto& powers = pvpm.infection.powers;
    const Vec3 dir = normalize(direction);
    float range = INFECTION_CURE_RANGE;
    Vec3 normal;
    float wall = 0;
    if (rayBallistic(from, dir, range, wall, normal)) range = std::max(0.f, wall);
    int victim = -1;
    float nearest = range;
    for (const auto& q : pvpm.pl) {
        if (!living(q, INFECTION_INFECTED) || pvpm.isProtected(q.id)) continue;
        const Vec3 feet = q.id == pvpLocalId() ? player.pos : q.pos;
        const float height = q.infection.kind == INFECTION_STALKER ? 1.f : 1.6f;
        for (int i = 0; i < 6; ++i) { // body as a stack of points from shin to head
            const Vec3 point = feet + Vec3(0, .25f + (height-.25f)*i/5.f, 0);
            const float along = dot(point-from, dir);
            if (along <= 0 || along >= nearest || length2(from + dir*along - point) > .55f*.55f) continue;
            nearest = along;
            victim = q.id;
        }
    }
    ++powers.shotSerial;
    powers.shotAt = pvpm.t;
    powers.shotFrom = from + dir*.6f - Vec3(0, .18f, 0);
    powers.shotTo = from + dir*nearest;
    const bool cured = victim >= 0 && infectionPowerCure(id, victim);
    infectionBroadcastState();
    return cured;
}

bool Game::infectionPowerCure(int shooter, int victim) {
    auto& round = pvpm.infection;
    auto* q = pvpm.find(victim);
    if (!q || !living(*q, INFECTION_INFECTED) || !infectionCureAvailable()) return false;
    auto& powers = round.powers;
    powers.cureUsed = true;
    powers.curedId = victim;
    ++powers.cureSerial;
    powers.standKills = 0;
    if (round.first == victim) round.first = -1;
    if (powers.alpha == victim) powers.alpha = -1;
    infectionGrappleEnd(*q, false);
    infectionStalkerEnd(*q);
    // The infected life is retired exactly like a form change: no kill, no
    // death statistic. infectionTick spawns the new human life.
    q->team = INFECTION_SURVIVOR;
    q->alive = false;
    q->health = q->armor = 0;
    q->protectUntil = 0;
    q->impactSeq = q->impactLife = 0;
    q->impactDamage = 0;
    q->infection.shape = {};
    q->infection.mind.until = 0;
    q->infection.ambushUntil = 0;
    q->infection.stunUntil = 0;
    q->infection.reinforcement = false;
    q->infection.redeploy = true;
    q->respawnAt = pvpm.t + .8f;
    q->respawnRequested = true;
    net.applyPvpTeam(victim, q->team);
    pvpm.timeLeft += INFECTION_CURE_BONUS;
    if (const int last = round.last; last > 0) { // no longer alone
        round.last = -1;
        if (auto* finalist = pvpm.find(last)) {
            finalist->health = std::min(finalist->health, pvpm.infectionHealth(last));
            pvpSyncVitals(last);
        }
    }
    if (auto* s = pvpm.find(shooter)) pvpm.infectionAward(*s, 200);
    infectionBroadcastState();
    pvpSyncVitals(victim);
    return true;
}

bool Game::infectionPowerUv(int id) {
    auto* p = pvpm.find(id);
    auto& powers = pvpm.infection.powers;
    if (!p || !powers.on(IPW_UV) || !living(*p, INFECTION_SURVIVOR)) return false;
    if (p->infection.uvOn) p->infection.uvOn = false; // picked up; the remaining charge is kept
    else {
        if (p->infection.uvLeft <= 0) return false;
        Vec3 at = id == pvpLocalId() ? player.pos : p->pos;
        const float floor = groundHeightAt(at.x, at.z, .1f, at.y, .5f);
        if (at.y - floor < 2.5f) at.y = floor;
        p->infection.uvPos = at;
        p->infection.uvOn = true;
    }
    infectionBroadcastState();
    return true;
}

bool Game::infectionPowerAlpha(int id) {
    auto* p = pvpm.find(id);
    if (!p || !alphaCandidate(pvpm, *p)) return false;
    auto& powers = pvpm.infection.powers;
    powers.alpha = id;
    powers.alphaUntil = pvpm.t + INFECTION_ALPHA_SECONDS;
    ++powers.alphaSerial;
    p->health = pvpm.infectionHealth(id);
    pvpSyncVitals(id);
    infectionBroadcastState();
    return true;
}

bool Game::infectionPowerBlackout(int id) {
    auto* p = pvpm.find(id);
    if (!p || !living(*p, INFECTION_INFECTED) || !blackoutReady(pvpm)) return false;
    auto& round = pvpm.infection;
    for (int n = 0; n < INFECTION_BLACKOUT_COST; ++n) {
        PvpPlayer* richest = nullptr;
        for (auto& q : pvpm.pl) if (q.present && q.connected && q.team == INFECTION_INFECTED &&
            q.infection.respawnsUsed < round.respawnLimit &&
            (!richest || q.infection.respawnsUsed < richest->infection.respawnsUsed)) richest = &q;
        if (!richest) break;
        ++richest->infection.respawnsUsed;
        ++round.ticketsUsed;
    }
    round.powers.blackoutUntil = pvpm.t + INFECTION_BLACKOUT_SECONDS;
    round.powers.blackoutReady = pvpm.t + INFECTION_BLACKOUT_REUSE;
    ++round.powers.blackoutSerial;
    infectionBroadcastState();
    return true;
}

bool Game::infectionPowerNest(int id) {
    auto* p = pvpm.find(id);
    auto& powers = pvpm.infection.powers;
    if (!p || !powers.on(IPW_NEST) || !living(*p, INFECTION_INFECTED) || pvpm.t < powers.nestReady) return false;
    const Vec3 feet = id == pvpLocalId() ? player.pos : p->pos;
    const float floor = groundHeightAt(feet.x, feet.z, .1f, feet.y, .5f);
    if (std::fabs(feet.y - floor) > .5f) return false;
    for (const auto& q : pvpm.pl) if (living(q, INFECTION_SURVIVOR) &&
        length2((q.id == pvpLocalId() ? player.pos : q.pos) - feet) < INFECTION_NEST_CLEARANCE*INFECTION_NEST_CLEARANCE) return false;
    powers.nest = {feet.x, floor, feet.z};
    powers.nestUses = INFECTION_NEST_SPAWNS;
    powers.nestReady = pvpm.t + INFECTION_NEST_REUSE;
    ++powers.nestSerial;
    infectionBroadcastState();
    return true;
}

// ---------------------------------------------------------------- host update

void Game::infectionPowersUpdate(float dt) {
    if (!infectionOn() || !net.isHost()) return;
    auto& round = pvpm.infection;
    auto& powers = round.powers;
    powers.enabled =
        (matchApplied.infAntidote ? 1 << IPW_ANTIDOTE : 0) | (matchApplied.infLastStand ? 1 << IPW_LAST_STAND : 0) |
        (matchApplied.infSiren ? 1 << IPW_SIREN : 0) | (matchApplied.infUv ? 1 << IPW_UV : 0) |
        (matchApplied.infAlpha ? 1 << IPW_ALPHA : 0) | (matchApplied.infBlackout ? 1 << IPW_BLACKOUT : 0) |
        (matchApplied.infNest ? 1 << IPW_NEST : 0);
    if (round.phase != INFECTION_ACTIVE || pvpm.over) {
        for (auto& p : pvpm.pl) { p.infection.uvOn = false; p.infection.stunUntil = 0; }
        powers.alpha = -1;
        powers.blackoutUntil = 0;
        powers.nestUses = 0;
        infectionStandSynced = powers.standSerial;
        return;
    }
    if (!powers.on(IPW_BLACKOUT)) powers.blackoutUntil = 0;
    if (!powers.on(IPW_NEST)) powers.nestUses = 0;

    // UV lamps burn their owner's one ten-second budget.
    for (auto& p : pvpm.pl) if (p.infection.uvOn) {
        if (!powers.on(IPW_UV) || !living(p, INFECTION_SURVIVOR)) { p.infection.uvOn = false; continue; }
        p.infection.uvLeft = std::max(0.f, p.infection.uvLeft - dt);
        if (p.infection.uvLeft <= 0) p.infection.uvOn = false;
    }
    // Stunned or UV-lit infected lose their grip.
    for (auto& q : pvpm.pl) {
        if (!living(q, INFECTION_INFECTED)) continue;
        const Vec3 at = q.id == pvpLocalId() ? player.pos : q.pos;
        const bool lit = std::any_of(pvpm.pl.begin(), pvpm.pl.end(), [&](const PvpPlayer& s) {
            return s.infection.uvOn && length2(s.infection.uvPos - at) < INFECTION_UV_RADIUS*INFECTION_UV_RADIUS;
        });
        if (!lit && !pvpm.infectionStunned(q.id)) continue;
        if (infectionGrappleActive(q.id)) infectionGrappleEnd(q, false);
        if (infectionStalkerActive(q.id)) infectionStalkerEnd(q);
    }
    if (powers.alpha >= 0) {
        auto* alpha = pvpm.find(powers.alpha);
        const bool alive = alpha && living(*alpha, INFECTION_INFECTED);
        if (!alive || pvpm.t >= powers.alphaUntil || !powers.on(IPW_ALPHA)) {
            powers.alpha = -1;
            powers.lastConversion = round.elapsed; // another full dry spell is needed
            if (alive) {
                alpha->health = std::min(alpha->health, pvpm.infectionHealth(alpha->id));
                pvpSyncVitals(alpha->id);
            }
            infectionBroadcastState();
        }
    }
    if (infectionStandSynced != powers.standSerial) {
        infectionStandSynced = powers.standSerial;
        if (round.last > 0) pvpSyncVitals(round.last);
        infectionBroadcastState();
    }
    if (powers.nestUses > 0) for (const auto& p : pvpm.pl) for (int i = 0; i < p.infection.flaresUsed; ++i) {
        const auto& flare = p.infection.flares[i];
        const float landed = flare.born + flare.flight;
        if (powers.nestUses <= 0 || pvpm.t < landed || pvpm.t > landed + infectionConfig().flareDuration ||
            length2(flare.end - powers.nest) > INFECTION_NEST_BURN*INFECTION_NEST_BURN) continue;
        powers.nestUses = 0;
        ++powers.nestBurns;
        infectionBroadcastState();
    }
    // Falling out of an arena that was not built for this mode is a death.
    std::vector<int> fallen;
    for (const auto& p : pvpm.pl) if (p.present && p.connected && p.alive &&
        (p.id == pvpLocalId() ? player.pos.y : p.pos.y) < -30.f) fallen.push_back(p.id);
    for (int id : fallen) if (const auto* p = pvpm.find(id)) pvpDamage(-1, id, 2000, false, p->pos);
    infectionPowersBots();
}

void Game::infectionPowersBots() {
    if (!matchApplied.botAbilities || pvpm.t < infectionBotPowersAt) return;
    infectionBotPowersAt = pvpm.t + .5f;
    const auto& powers = pvpm.infection.powers;
    std::vector<int> bots;
    for (const auto& p : pvpm.pl) if (p.id >= matchset::BOT_ID_BASE && p.present && p.alive) bots.push_back(p.id);
    for (int id : bots) {
        auto* bot = pvpm.find(id);
        if (!bot || !bot->alive) continue;
        const bool infected = bot->team == INFECTION_INFECTED;
        const PvpPlayer* nearest = nullptr;
        float distance = 1e9f;
        for (const auto& q : pvpm.pl) {
            if (!living(q, infected ? INFECTION_SURVIVOR : INFECTION_INFECTED)) continue;
            const float d = length(q.pos - bot->pos);
            if (d < distance) { distance = d; nearest = &q; }
        }
        if (!nearest) continue;
        if (infected) {
            if (alphaCandidate(pvpm, *bot)) infectionPowerAlpha(id);
            else if (pvpm.infectionCount(INFECTION_SURVIVOR) <= 2 && horderLives(pvpm) >= 2*INFECTION_BLACKOUT_COST &&
                     blackoutReady(pvpm)) infectionPowerBlackout(id);
            else if (powers.nestUses == 0 && distance > 12 && distance < 24) infectionPowerNest(id);
            continue;
        }
        if (bot->infection.uvOn) {
            if (distance > INFECTION_UV_RADIUS + 3) infectionPowerUv(id);
        } else if (distance < 5) infectionPowerUv(id);
        const Vec3 eye = bot->pos + Vec3(0, 1.55f, 0), chest = nearest->pos + Vec3(0, 1.f, 0);
        if (infectionCureAvailable() && pvpm.t >= bot->infection.cureReady && distance < 20 && lineOfSight(eye, chest)) {
            bot->infection.cureReady = pvpm.t + INFECTION_CURE_RELOAD*1.5f;
            infectionPowerFireCure(id, eye, chest - eye);
        }
    }
    for (auto& e : enemies) if (e.pvpBotId) e.scale = e.pvpBotId == powers.alpha ? INFECTION_ALPHA_SCALE : 1.f;
}

// ---------------------------------------------------------------- local player

bool Game::infectionCureAvailable() const {
    if (!infectionOn() || pvpm.over) return false;
    const auto& round = pvpm.infection;
    return round.powers.on(IPW_ANTIDOTE) && !round.powers.cureUsed && round.phase == INFECTION_ACTIVE &&
        round.playersAtStart >= 3 && pvpm.infectionCount(INFECTION_SURVIVOR) <= 2 &&
        pvpm.infectionCount(INFECTION_INFECTED) >= 2; // curing the only infected would just end the round
}

bool Game::infectionGearAvailable(int slot) const {
    if (slot == IGEAR_FLARE || slot == IGEAR_VISION) return true;
    const auto* p = infectionOn() ? pvpm.find(pvpLocalId()) : nullptr;
    if (!p) return false;
    if (slot == IGEAR_UV) return pvpm.infection.powers.on(IPW_UV) && (p->infection.uvLeft > 0 || p->infection.uvOn);
    return slot == IGEAR_CURE && infectionCureAvailable();
}

bool Game::infectionCureEquipped() const {
    return infectionOn() && infectionGear == IGEAR_CURE && !infectionInfected(pvpLocalId()) &&
        curWeapon == infectionSecondary && infectionCureAvailable();
}

void Game::infectionFireCureInput() {
    if (gameTime < infectionCurePredict) return;
    infectionCurePredict = gameTime + INFECTION_CURE_RELOAD;
    infectionWorldSend('G');
    vmFire(.8f);
    audio.play(SND_AIR_RELEASE, .5f, 0, 1.7f);
}

void Game::infectionPowersInput() {
    if (!infectionOn() || !infectionCanFight() || state != ST_PLAY || wpnMenuOpen || showScores || msUi.open) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local || pvpm.infection.phase != INFECTION_ACTIVE) return;
    const auto& powers = pvpm.infection.powers;

    if (powers.on(IPW_SIREN) && !powers.sirenSerial && keys['E'] && gameTime >= infectionWorkAt) {
        for (int site = 0; site < INFECTION_SIREN_SITES; ++site) {
            const Vec3 panel = infectionSirenPos(mapIndex, site);
            if (length2(player.pos + Vec3(0, .9f, 0) - panel) > INFECTION_SIREN_REACH*INFECTION_SIREN_REACH) continue;
            infectionWorkAt = gameTime + .22f;
            infectionWorldSend('W', site);
            break;
        }
    }
    if (local->team == INFECTION_INFECTED) {
        infectionGear = IGEAR_FLARE;
        infectionCureDrawn = false;
        if (pressed['H'] && alphaCandidate(pvpm, *local)) infectionWorldSend('E');
        if (pressed['B'] && blackoutReady(pvpm)) infectionWorldSend('O');
        if (pressed['N'] && powers.on(IPW_NEST)) infectionWorldSend('I');
        return;
    }
    if (!infectionGearAvailable(infectionGear)) {
        infectionGear = IGEAR_FLARE;
        infectionCureDrawn = false;
    }
    if (infectionGear == IGEAR_UV && actPressed(ACT_GRENADE)) {
        infectionWorldSend('L');
        audio.play(SND_UI_CLICK, .35f, 0, 1.4f);
    }
    if (infectionGear != IGEAR_CURE) { infectionCureDrawn = false; return; }
    if (!infectionCureDrawn) { // the dart gun is carried on the sidearm
        if (curWeapon == infectionSecondary) infectionCureDrawn = true;
        else switchWeapon(infectionSecondary);
    } else if (curWeapon != infectionSecondary) { // the player switched away
        infectionGear = IGEAR_FLARE;
        infectionCureDrawn = false;
    } else if (actPressed(ACT_GRENADE)) infectionFireCureInput();
}

void Game::infectionPowersPresent() {
    const auto& round = pvpm.infection;
    const auto& powers = round.powers;
    auto& seen = infectionPowersSeen;
    const int me = pvpLocalId();
    if (seen.epoch != pvpm.epoch) {
        seen = {pvpm.epoch, powers.cureSerial, powers.shotSerial, powers.standSerial, powers.sirenSerial,
                powers.alphaSerial, powers.blackoutSerial, powers.nestSerial, powers.nestBurns, -10, {}};
        infectionCurePredict = infectionWorkAt = 0;
        infectionBotPowersAt = 0;
        infectionStandSynced = powers.standSerial;
        infectionCureDrawn = infectionCureHinted = false;
        return;
    }
    const Vec3 eye = cameraPos(), right = cameraRight();
    if (seen.shot != powers.shotSerial) {
        seen.shot = powers.shotSerial;
        audio.playAt(SND_AIR_RELEASE, powers.shotFrom, eye, right, .7f, 1.7f);
    }
    if (seen.cure != powers.cureSerial) {
        seen.cure = powers.cureSerial;
        const auto* cured = pvpm.find(powers.curedId);
        addFeed(powers.curedId == me ? "YOU ARE HUMAN AGAIN / +1 MINUTE" :
            (cured ? cured->name : std::string("PLAYER")) + " WAS CURED / +1 MINUTE", {.42f, .95f, .6f});
        audio.play(SND_POWERUP, .65f, 0, 1.2f);
    }
    if (infectionCureAvailable() && !infectionCureHinted && !infectionInfected(me)) {
        infectionCureHinted = true;
        addFeed("ANTIDOTE READY / PRESS Y TO DRAW THE GUN", {.42f, .95f, .6f});
    }
    if (seen.stand != powers.standSerial) {
        seen.stand = powers.standSerial;
        const auto* last = pvpm.find(round.last);
        if (last) { seen.standAt = gameTime; seen.standPos = round.last == me ? player.pos : last->pos; }
        addFeed("LAST STAND / SHOCKWAVE", {1.f, .83f, .35f});
        audio.play(SND_AIR_IMPACT, .8f, 0, .8f);
        if (round.last == me && !infectionInfected(me)) { // full magazines and reserves
            for (const int weapon : {infectionPrimary, infectionSecondary}) {
                auto& gun = weapons[weapon];
                reloadCancel(gun);
                gun.mag = weaponMagSize(gun, weapon);
                gun.reserve = weaponMaxReserve(gun, weapon);
            }
            player.shake = std::max(player.shake, .25f);
        }
    }
    if (seen.siren != powers.sirenSerial) {
        seen.siren = powers.sirenSerial;
        if (powers.sirenSerial) {
            addFeed("EMERGENCY SIREN / THE HORDE IS STUNNED", {1.f, .45f, .3f});
            audio.play(SND_AIR_INCOMING, 1.f, 0, .6f);
        }
    }
    if (seen.alpha != powers.alphaSerial) {
        seen.alpha = powers.alphaSerial;
        addFeed("AN ALPHA HAS EVOLVED", {1.f, .3f, .25f});
        audio.play(SND_BOSS_ROAR, 1.f, 0, .7f);
        player.shake = std::max(player.shake, .2f);
    }
    if (seen.blackout != powers.blackoutSerial) {
        seen.blackout = powers.blackoutSerial;
        addFeed("THE HORDE CUT THE LIGHTS", {.85f, .55f, .75f});
        audio.play(SND_ENERGY, .7f, 0, .4f);
    }
    if (seen.nest != powers.nestSerial) {
        seen.nest = powers.nestSerial;
        if (infectionInfected(me)) addFeed("CORPSE NEST PLANTED / YOU RESPAWN THERE", {.95f, .5f, .45f});
    }
    if (seen.burns != powers.nestBurns) {
        seen.burns = powers.nestBurns;
        addFeed("CORPSE NEST BURNED", {1.f, .72f, .3f});
        audio.play(SND_ENERGY, .6f, 0, 1.3f);
    }
}

void Game::infectionPowersDraw() {
    const auto& round = pvpm.infection;
    const auto& powers = round.powers;
    if (round.phase != INFECTION_ACTIVE) return;
    const Vec3 eye = cameraPos();
    const float sight = infectionSight();
    const bool infected = infectionInfected(pvpLocalId());
    const auto box = [&](const Vec3& pos, const Vec3& scale, const Vec3& color) {
        sceneShader.set3f("uBaseColor", color);
        sceneShader.setMat4("uModel", Mat4::translation(pos)*Mat4::scaling(scale));
        cubeMesh.draw();
    };
    const auto ring = [&](const Vec3& center, float radius, const Vec3& color) {
        for (int i = 0; i < 28; ++i) {
            const float angle = i*2*PI/28;
            box(center + Vec3(std::cos(angle)*radius, .04f, std::sin(angle)*radius), {.14f, .03f, .14f}, color);
        }
    };
    for (const auto& p : pvpm.pl) {
        if (p.infection.uvOn && length2(p.infection.uvPos - eye) < (sight+12)*(sight+12)) {
            const Vec3 at = p.infection.uvPos;
            box(at + Vec3(0, .08f, 0), {.36f, .14f, .36f}, {.08f, .08f, .1f});
            box(at + Vec3(0, .36f, 0), {.12f, .44f, .12f}, Vec3(1.6f, .5f, 3.4f));
            ring(at, INFECTION_UV_RADIUS, Vec3(.5f, .18f, 1.2f));
        }
        if (p.id != pvpLocalId() && p.alive && p.present && pvpm.infectionStunned(p.id) &&
            length2(p.pos - eye) < sight*sight) for (int i = 0; i < 3; ++i) {
            const float angle = pvpm.t*5 + i*2.1f;
            box(p.pos + Vec3(std::cos(angle)*.3f, 2.05f, std::sin(angle)*.3f), {.08f, .08f, .08f}, Vec3(2.6f, 2.f, .3f));
        }
    }
    if (powers.on(IPW_SIREN)) for (int site = 0; site < INFECTION_SIREN_SITES; ++site) {
        const Vec3 at = infectionSirenPos(mapIndex, site);
        if (length2(at - eye) > (sight+6)*(sight+6)) continue;
        const float progress = powers.sirenSerial ? 1.f : powers.siren[site];
        box(at - Vec3(0, .45f, 0), {.09f, .9f, .09f}, {.05f, .06f, .07f});
        box(at + Vec3(0, .25f, 0), {.42f, .56f, .24f}, {.09f, .07f, .05f});
        box(at + Vec3(0, .02f + .23f*progress, .13f), {.14f, std::max(.02f, .46f*progress), .02f},
            progress >= 1 ? Vec3(.3f, 2.2f, .7f) : Vec3(2.4f, 1.4f, .2f));
        const bool wailing = powers.sirenSerial && std::fmod(pvpm.t*4, 1.f) < .5f;
        box(at + Vec3(0, .62f, 0), {.16f, .12f, .16f}, wailing ? Vec3(3.4f, .2f, .1f) : Vec3(.45f, .08f, .05f));
    }
    if (powers.nestUses > 0 && length2(powers.nest - eye) < (infected ? sight*sight : 81.f)) {
        const float pulse = .85f + .15f*std::sin(pvpm.t*3);
        box(powers.nest + Vec3(0, .12f, 0), {.95f, .24f, .8f}, Vec3(.16f, .02f, .02f)*pulse);
        box(powers.nest + Vec3(.2f, .3f, .1f), {.4f, .26f, .4f}, Vec3(.34f, .04f, .05f)*pulse);
        box(powers.nest + Vec3(-.28f, .24f, -.12f), {.3f, .2f, .3f}, Vec3(.26f, .08f, .03f)*pulse);
    }
    if (pvpm.t - powers.shotAt < .3f && powers.shotSerial) {
        const Vec3 span = powers.shotTo - powers.shotFrom;
        const int steps = std::max(2, std::min(60, int(length(span)*2.5f)));
        for (int i = 0; i <= steps; ++i)
            box(powers.shotFrom + span*(float(i)/steps), {.05f, .05f, .05f}, Vec3(.4f, 3.f, 1.1f));
    }
    const float wave = gameTime - infectionPowersSeen.standAt;
    if (wave >= 0 && wave < .55f)
        ring(infectionPowersSeen.standPos, 1 + wave/.55f*(INFECTION_STAND_RADIUS-1), Vec3(3.f, 2.2f, .7f));
}

void Game::infectionPowersHud() {
    const auto& round = pvpm.infection;
    const auto& powers = round.powers;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local || round.phase != INFECTION_ACTIVE || pvpm.over) return;
    const float u = hudUi((float)width, (float)height), x = width*.5f;
    const Vec4 pale(.80f, .91f, .93f, 1), green(.42f, .95f, .6f, 1), amber(1, .8f, .35f, 1), red(1, .47f, .37f, 1);
    const bool infected = local->team == INFECTION_INFECTED;
    float y = height*.68f;
    const auto line = [&](const std::string& text, const Vec4& color) {
        hud.centered(fontSmall, x, y, .30f*u, color, text);
        y += 17*u;
    };
    if (powers.on(IPW_SIREN) && !powers.sirenSerial &&
        std::any_of(powers.siren.begin(), powers.siren.end(), [](float v) { return v > 0; })) {
        std::string text = "SIREN";
        for (float v : powers.siren) text += "  " + std::to_string(int(v*100)) + "%";
        line(text, amber);
    }
    if (powers.on(IPW_SIREN) && !powers.sirenSerial) for (int site = 0; site < INFECTION_SIREN_SITES; ++site)
        if (local->alive && length2(player.pos + Vec3(0, .9f, 0) - infectionSirenPos(mapIndex, site)) <
            INFECTION_SIREN_REACH*INFECTION_SIREN_REACH)
            line(infected ? "HOLD E / DRAIN SIREN BREAKER" : "HOLD E / REPAIR SIREN BREAKER (ALL 3 STUN THE HORDE)", pale);
    if (!local->alive) return;
    if (infected) {
        if (pvpm.infectionStunned(local->id))
            line("STUNNED " + std::to_string(int(std::ceil(local->infection.stunUntil - pvpm.t))) + "s", red);
        if (powers.alpha == local->id)
            line("ALPHA " + std::to_string(int(std::ceil(powers.alphaUntil - pvpm.t))) + "s", red);
        std::string keys;
        if (alphaCandidate(pvpm, *local)) keys += "H / EVOLVE ALPHA    ";
        if (blackoutReady(pvpm)) keys += "B / BLACKOUT (" + std::to_string(INFECTION_BLACKOUT_COST) + " LIVES)    ";
        if (powers.on(IPW_NEST) && pvpm.t >= powers.nestReady) keys += "N / PLANT CORPSE NEST";
        if (!keys.empty()) line(keys, pale);
        return;
    }
    if (powers.on(IPW_LAST_STAND) && round.last == local->id)
        line("LAST STAND  " + std::to_string(powers.standKills % INFECTION_STAND_KILLS) + " / " +
            std::to_string(INFECTION_STAND_KILLS), amber);
    if (infectionGear == IGEAR_UV)
        line(std::string(local->infection.uvOn ? "UV LAMP ON / " : "UV LAMP / ") + keyName(g_set.key[ACT_GRENADE]) +
            (local->infection.uvOn ? " PICK UP / " : " PLANT / ") +
            std::to_string(int(std::ceil(local->infection.uvLeft))) + "s LEFT", Vec4(.72f, .52f, 1, 1));
    else if (infectionGear == IGEAR_CURE) {
        const float wait = infectionCurePredict - gameTime;
        line(wait > 0 ? "ANTIDOTE RELOADING " + std::to_string(int(std::ceil(wait))) + "s" :
            std::string("ANTIDOTE GUN / FIRE AT AN INFECTED"), green);
    } else if (infectionCureAvailable()) line("Y / ANTIDOTE GUN AVAILABLE", green);
}
