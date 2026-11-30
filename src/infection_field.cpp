#include "game.h"

#include <algorithm>
#include <cmath>
#include <sstream>

Vec3 Game::infectionBreakerPos(int site) const {
    int count;
    const auto* routes = infectionRoutes(mapIndex, count);
    if (site < 0 || site >= std::min(2,count)) return {};
    return routes[site].pickup + Vec3(0,.86f,0);
}

int Game::infectionNearbyBreaker(const Vec3& pos) const {
    int count;
    infectionRoutes(mapIndex, count);
    for (int site = 0; site < std::min(2,count); ++site) {
        const Vec3 panel = infectionBreakerPos(site);
        const Vec3 eye = pos + Vec3(0,1.25f,0);
        if (length2(panel-eye) < 1.8f*1.8f && lineOfSight(eye,panel)) return site;
    }
    return -1;
}

bool Game::infectionFieldAction(int id, int epoch, int life, char action) {
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE ||
        epoch != pvpm.epoch || life <= 0) return false;
    auto* p = pvpm.find(id);
    const auto* peer = net.findById(id);
    if (!p || !peer || !p->connected || !p->alive || p->life != life || p->team != INFECTION_SURVIVOR) return false;
    auto& round = pvpm.infection;
    const auto& config = infectionConfig();
    const Vec3 feet = id == pvpLocalId() ? player.pos : p->pos;
    if (action == 'B') {
        const int site = infectionNearbyBreaker(feet);
        if (site < 0 || pvpm.t < round.breakerReady) return false;
        round.breakerSite = site;
        round.breakerUntil = pvpm.t + config.breakerDuration;
        round.breakerReady = pvpm.t + config.breakerCooldown;
    } else if (action == 'D') {
        if (p->infection.bottleAt > 0) return false;
        const float yaw = id == pvpLocalId() ? player.yaw : peer->yaw;
        const Vec3 forward(-std::sin(yaw),0,-std::cos(yaw));
        const Vec3 origin = feet + Vec3(0,1.05f,0);
        float hit = 0;
        Vec3 normal;
        const float reach = rayBallistic(origin,forward,config.bottleRange,hit,normal) ?
            std::max(.0f,hit-.22f) : config.bottleRange;
        if (reach < .4f) return false;
        Vec3 target = origin + forward*reach;
        target.y = groundHeightAt(target.x,target.z,.07f,feet.y,.45f)+.11f;
        p->infection.bottlePos = target;
        p->infection.bottleAt = pvpm.t + .22f + .018f*reach;
    } else return false;
    pvpSyncT = 0;
    return true;
}

void Game::infectionFieldInput() {
    if (!infectionOn() || !infectionCanFight() || infectionInfected(pvpLocalId()) || state != ST_PLAY ||
        wpnMenuOpen || showScores) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local) return;
    const bool breaker = pressed['E'] && infectionNearbyBreaker(player.pos) >= 0 && pvpm.t >= pvpm.infection.breakerReady;
    const bool bottle = actPressed(ACT_GRENADE) && local->infection.bottleAt <= 0;
    if (!breaker && !bottle) return;
    const char action = breaker ? 'B' : 'D';
    if (net.isHost()) infectionFieldAction(local->id,pvpm.epoch,local->life,action);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(local->life)+" "+action);
}

void Game::infectionFieldUpdate() {
    for (auto entry = net.evModeIn.begin(); entry != net.evModeIn.end();) {
        if (entry->line.rfind("MI IF ",0) != 0) { ++entry; continue; }
        std::istringstream input(entry->line.substr(6));
        int epoch, life;
        char action;
        std::string extra;
        if (input >> epoch >> life >> action && !(input >> extra))
            infectionFieldAction(entry->player,epoch,life,action);
        entry = net.evModeIn.erase(entry);
    }
    if (pvpm.infection.phase != INFECTION_ACTIVE || pvpm.over ||
        pvpm.timeLeft <= infectionConfig().quietFinalSeconds) return;
    for (int i = 0; i < std::min((int)mapPickups.size(),(int)infectionCacheReady.size()); ++i) {
        if (infectionCacheReady[i] <= 0 || pvpm.t < infectionCacheReady[i]) continue;
        spawnPickup(mapPickups[i].pos,0);
        pickups.back().life = 900;
        pickups.back().infectionCacheSite = i;
        infectionCacheReady[i] = 0;
        infectionCacheRefilled[i] = true;
    }
}

void Game::infectionCacheCollected(int site) {
    if (site < 0 || site >= (int)infectionCacheReady.size() || infectionCacheRefilled[site]) return;
    infectionCacheReady[site] = pvpm.t + infectionConfig().cacheRefillDelay;
}

void Game::infectionFieldAudio() {
    const auto& round = pvpm.infection;
    if (infectionClockPhase != round.phase) {
        infectionClockPhase = round.phase;
        infectionClockCue = -1;
    }
    const int seconds = (int)std::ceil(pvpm.timeLeft);
    const bool preparation = round.phase == INFECTION_PREPARING;
    const bool active = round.phase == INFECTION_ACTIVE;
    if (((preparation && seconds <= 5) || (active && seconds <= 10)) && seconds > 0 && seconds != infectionClockCue) {
        infectionClockCue = seconds;
        audio.play(SND_UI_CLICK, .32f, 0, preparation ? .93f : .62f);
    }
    if (!active) return;
    const Vec3 eye = cameraPos(), right = cameraRight();
    if (audio.ready() && state == ST_PLAY && player.health > 35 && !infectionInfected(pvpLocalId()) &&
        gameTime >= infectionNextHeartbeat) {
        float nearest = 8.f;
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.connected || !p.alive || p.team != INFECTION_INFECTED) continue;
            const Vec3 chest = p.pos + Vec3(0,1.25f,0);
            const float distance = length(chest-eye);
            if (distance < nearest && lineOfSight(eye,chest)) nearest = distance;
        }
        if (nearest < 8.f) {
            const float pressure = 1-clampf((nearest-1.5f)/6.5f,0,1);
            audio.play(SND_HEARTBEAT, .17f + .20f*pressure, 0, .92f + .16f*pressure);
            infectionNextHeartbeat = gameTime + lerpf(1.38f,.8f,pressure);
        } else infectionNextHeartbeat = gameTime + .17f;
    }
    if (round.breakerSite >= 0 && round.breakerUntil > infectionHeardBreakerUntil &&
        pvpm.t >= round.breakerUntil-infectionConfig().breakerDuration-.1f) {
        infectionHeardBreakerUntil = round.breakerUntil;
        if (round.breakerUntil-pvpm.t > infectionConfig().breakerDuration-1) {
            const Vec3 source = infectionBreakerPos(round.breakerSite);
            if (length2(eye-source) < 28.f*28.f) {
                const float cover = lineOfSight(eye,source) ? 0.f : .65f;
                audio.playAt(SND_IMPACT_METAL,source,eye,right,.95f,.68f,cover);
                audio.playAt(SND_ENERGY,source,eye,right,.32f,1.24f,cover);
            }
        }
    }
    for (const auto& p : pvpm.pl) {
        const auto& bottle = p.infection;
        if (!p.present || bottle.bottleAt <= 0 || pvpm.t < bottle.bottleAt ||
            std::find(infectionHeardBottles.begin(),infectionHeardBottles.end(),p.id)!=infectionHeardBottles.end()) continue;
        infectionHeardBottles.push_back(p.id);
        if (pvpm.t-bottle.bottleAt > 1 || length2(eye-bottle.bottlePos) > 36.f*36.f) continue;
        const float cover = lineOfSight(eye,bottle.bottlePos) ? 0.f : .45f;
        audio.playAt(SND_IMPACT_METAL,bottle.bottlePos,eye,right,1.f,1.68f,cover);
        audio.playAt(SND_SHELL_RIFLE,bottle.bottlePos,eye,right,.7f,1.24f,cover);
    }
}
