// Infection comeback powers: last stand and horde blackout. The host owns all of them;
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

bool blackoutReady(const PvpMatch& match) {
    const auto& powers = match.infection.powers;
    return !match.infectionBellOn() && powers.on(IPW_BLACKOUT) && match.infection.phase == INFECTION_ACTIVE && !match.over &&
        match.t >= powers.blackoutReady && horderLives(match) >= INFECTION_BLACKOUT_COST;
}

long tenths(float time) { return std::lround(time*10); }
}

bool PvpMatch::infectionStunned(int id) const {
    const auto* p = find(id);
    return mode == PVP_INFECTION && p && p->team == INFECTION_INFECTED && t < p->infection.stunUntil;
}

// ---------------------------------------------------------------- wire

void infectionPowersEncode(std::ostream& out, const PvpSnapshot& snapshot) {
    const auto& s = snapshot.infection.powers;
    out << " PW " << s.enabled << ' ' << s.standKills << ' ' << s.standSerial << ' ' << tenths(s.blackoutUntil)
        << ' ' << tenths(s.blackoutReady) << ' ' << s.blackoutSerial;
    for (const auto& player : snapshot.pl) out << ' ' << tenths(player.infection.stunUntil);
}

bool infectionPowersDecode(std::istream& in, PvpSnapshot& snapshot) {
    auto& s = snapshot.infection.powers;
    std::string tag;
    long blackoutUntil, blackoutReadyAt;
    if (!(in >> tag >> s.enabled >> s.standKills >> s.standSerial >> blackoutUntil >> blackoutReadyAt >> s.blackoutSerial) || tag != "PW" ||
        s.enabled < 0 || s.enabled >= (1 << IPW_COUNT)) return false;
    s.blackoutUntil = blackoutUntil*.1f;
    s.blackoutReady = blackoutReadyAt*.1f;
    for (auto& player : snapshot.pl) {
        long stun;
        if (!(in >> stun) || stun < 0) return false;
        player.infection.stunUntil = stun*.1f;
    }
    return true;
}

// ---------------------------------------------------------------- host actions

bool Game::infectionPowerAction(int id, char action, int) {
    auto* p = pvpm.find(id);
    if (!net.isHost() || !p || !p->connected || !p->alive || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    if (p->team != INFECTION_INFECTED || pvpm.infectionStunned(id)) return false;
    return action == 'O' && infectionPowerBlackout(id);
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

// ---------------------------------------------------------------- host update

void Game::infectionPowersUpdate(float dt) {
    if (!infectionOn() || !net.isHost()) return;
    auto& round = pvpm.infection;
    auto& powers = round.powers;
    powers.enabled = matchApplied.infectionPowers;
    if (round.phase != INFECTION_ACTIVE || pvpm.over) {
        for (auto& p : pvpm.pl) p.infection.stunUntil = 0;
        powers.blackoutUntil = 0;
        infectionStandSynced = powers.standSerial;
        return;
    }
    if (!powers.on(IPW_BLACKOUT)) powers.blackoutUntil = 0;

    // Stunned infected lose their grip.
    for (auto& q : pvpm.pl) {
        if (!living(q, INFECTION_INFECTED) || !pvpm.infectionStunned(q.id)) continue;
        if (infectionGrappleActive(q.id)) infectionGrappleEnd(q, false);
        if (infectionStalkerActive(q.id)) infectionStalkerEnd(q);
    }
    if (infectionStandSynced != powers.standSerial) {
        infectionStandSynced = powers.standSerial;
        if (round.last > 0) pvpSyncVitals(round.last);
        infectionBroadcastState();
    }
    // Falling out of an arena that was not built for this mode is a death.
    std::vector<int> fallen;
    for (const auto& p : pvpm.pl) if (p.present && p.connected && p.alive &&
        (p.id == pvpLocalId() ? player.pos.y : p.pos.y) < -30.f) fallen.push_back(p.id);
    for (int id : fallen) if (const auto* p = pvpm.find(id)) pvpDamage(-1, id, 2000, false, p->pos);
}

// ---------------------------------------------------------------- local player

// The Bell in reach owns E: spoil, doors, radios and arena breakers wait.
bool Game::infectionBellOwnsE() const {
    return !infectionInfected(pvpLocalId()) && infectionBellReach(player.pos);
}

bool Game::infectionGearAvailable(int slot) const {
    return slot == IGEAR_FLARE || slot == IGEAR_VISION;
}

void Game::infectionPowersInput() {
    if (!infectionOn() || !infectionCanFight() || state != ST_PLAY || wpnMenuOpen || showScores || msUi.open) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local || pvpm.infection.phase != INFECTION_ACTIVE) return;
    if (local->team == INFECTION_INFECTED) {
        infectionGear = IGEAR_FLARE;
        if (pressed['B'] && blackoutReady(pvpm)) infectionWorldSend('O');
        return;
    }
    if (!infectionGearAvailable(infectionGear)) infectionGear = IGEAR_FLARE;
}

void Game::infectionPowersPresent() {
    const auto& round = pvpm.infection;
    const auto& powers = round.powers;
    auto& seen = infectionPowersSeen;
    const int me = pvpLocalId();
    if (seen.epoch != pvpm.epoch) {
        seen = {pvpm.epoch, powers.standSerial, powers.blackoutSerial, -10, {}};
        infectionStandSynced = powers.standSerial;
        return;
    }
    if (seen.stand != powers.standSerial) {
        seen.stand = powers.standSerial;
        const auto* last = pvpm.find(round.last);
        if (last) { seen.standAt = gameTime; seen.standPos = round.last == me ? player.pos : last->pos; }
        addFeed("LAST STAND / SHOCKWAVE", {1.f, .83f, .35f});
        audio.play(SND_AIR_IMPACT, .8f, 0, .8f);
        if (round.last == me && !infectionInfected(me)) { // full magazines and reserves
            for (const int weapon : infectionGuns) {
                auto& gun = weapons[weapon];
                reloadCancel(gun);
                gun.mag = weaponMagSize(gun, weapon);
                gun.reserve = weaponMaxReserve(gun, weapon);
            }
            player.shake = std::max(player.shake, .25f);
        }
    }
    if (seen.blackout != powers.blackoutSerial) {
        seen.blackout = powers.blackoutSerial;
        addFeed("THE HORDE CUT THE LIGHTS", {.85f, .55f, .75f});
        audio.play(SND_ENERGY, .7f, 0, .4f);
    }
}

void Game::infectionPowersDraw() {
    const auto& round = pvpm.infection;
    const auto& powers = round.powers;
    if (round.phase != INFECTION_ACTIVE) return;
    const Vec3 eye = cameraPos();
    const float sight = infectionSight();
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
        if (p.id != pvpLocalId() && p.alive && p.present && pvpm.infectionStunned(p.id) &&
            length2(p.pos - eye) < sight*sight) for (int i = 0; i < 3; ++i) {
            const float angle = pvpm.t*5 + i*2.1f;
            box(p.pos + Vec3(std::cos(angle)*.3f, 2.05f, std::sin(angle)*.3f), {.08f, .08f, .08f}, Vec3(2.6f, 2.f, .3f));
        }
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
    const Vec4 pale(.80f, .91f, .93f, 1), amber(1, .8f, .35f, 1), red(1, .47f, .37f, 1);
    const bool infected = local->team == INFECTION_INFECTED;
    float y = height*.68f;
    const auto line = [&](const std::string& text, const Vec4& color) {
        hud.centered(fontSmall, x, y, .30f*u, color, text);
        y += 17*u;
    };
    if (!local->alive) return;
    if (infected) {
        if (pvpm.infectionStunned(local->id))
            line("STUNNED " + std::to_string(int(std::ceil(local->infection.stunUntil - pvpm.t))) + "s", red);
        std::string keys;
        if (blackoutReady(pvpm)) keys += "B / BLACKOUT (" + std::to_string(INFECTION_BLACKOUT_COST) + " LIVES)    ";
        if (!keys.empty()) line(keys, pale);
        return;
    }
    if (powers.on(IPW_LAST_STAND) && round.last == local->id)
        line("LAST STAND  " + std::to_string(powers.standKills % INFECTION_STAND_KILLS) + " / " +
            std::to_string(INFECTION_STAND_KILLS), amber);
}
