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

bool Game::infectionFieldAction(int id, int epoch, int life, char action, int a, int b, int c) {
    if (!net.isHost() || !infectionOn() || pvpm.over ||
        epoch != pvpm.epoch || life <= 0) return false;
    auto* p = pvpm.find(id);
    const auto* peer = net.findById(id);
    if (!p || !peer || !p->connected || p->life != life) return false;
    if (action!='B' && action!='D' && action!='F' && action!='H')
        return infectionWorldAction(id,life,action,a,b,c);
    if (!p->alive || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    if ((p->team == INFECTION_INFECTED) != (action == 'H')) return false;
    auto& round = pvpm.infection;
    const auto& config = infectionConfig();
    const Vec3 feet = id == pvpLocalId() ? player.pos : p->pos;
    if (action == 'B') {
        const int site = infectionNearbyBreaker(feet);
        if (site < 0 || pvpm.t < round.breakerReady) return false;
        round.breakerSite = site;
        round.breakerUntil = pvpm.t + config.breakerDuration;
        round.breakerReady = pvpm.t + config.breakerCooldown;
        for (auto& ally : pvpm.pl) if (ally.present && ally.connected && ally.alive && ally.team == INFECTION_SURVIVOR &&
            (ally.id == id || (length2(ally.pos-feet) < 25 && lineOfSight(feet+Vec3(0,1,0),ally.pos+Vec3(0,1,0))))) ++ally.infection.ammoGrants;
        pvpm.infectionAward(*p,30);
    } else if (action == 'D' || action == 'F') {
        auto& field = p->infection;
        if (action == 'D' ? field.bottleAt > 0 : field.flares <= 0 ||
            (field.device == INFECTION_DEVICE_FLARE && pvpm.t < field.flareLandAt)) return false;
        const float yaw = id == pvpLocalId() ? player.yaw : peer->yaw;
        const Vec3 forward(-std::sin(yaw),0,-std::cos(yaw));
        const Vec3 origin = feet + Vec3(0,1.05f,0);
        float hit = 0;
        Vec3 normal;
        if (action == 'F') {
            // Grenade-style throw along the full aim; the host decides where it lands.
            const float pitch = id == pvpLocalId() ? player.pitch : peer->pitch;
            const Vec3 aim(forward.x*std::cos(pitch),std::sin(pitch),forward.z*std::cos(pitch));
            const Vec3 start = feet + Vec3(0,1.45f,0);
            Vec3 pos = start, velocity = aim*config.flareThrowSpeed + Vec3(0,2.f,0);
            constexpr float step = .02f;
            float flight = 0;
            while (flight < 3.f) {
                const Vec3 delta = velocity*step - Vec3(0,.5f*config.flareGravity*step*step,0);
                const float span = length(delta);
                if (span > .00001f && rayBallistic(pos,delta/span,span,hit,normal)) {
                    pos += delta/span*std::max(0.f,hit-.15f);   // stops at the wall and drops there
                    break;
                }
                pos += delta;
                velocity.y -= config.flareGravity*step;
                flight += step;
                if (velocity.y < 0 && pos.y <= groundHeightAt(pos.x,pos.z,.07f,pos.y,.45f)+.11f) break;
            }
            pos.y = groundHeightAt(pos.x,pos.z,.07f,pos.y,.45f)+.11f;
            --field.flares;
            field.device = INFECTION_DEVICE_FLARE;
            field.flareFrom = start;
            field.devicePos = pos;
            field.flareThrownAt = pvpm.t;
            field.flareLandAt = pvpm.t + std::max(.1f,flight);
            field.deviceUntil = field.flareLandAt + config.flareDuration;
            pvpSyncT = 0;
            return true;
        }
        const float reach = rayBallistic(origin,forward,config.bottleRange,hit,normal) ?
            std::max(.0f,hit-.22f) : config.bottleRange;
        if (reach < .4f) return false;
        Vec3 target = origin + forward*reach;
        target.y = groundHeightAt(target.x,target.z,.07f,feet.y,.45f)+.11f;
        field.bottlePos = target;
        field.bottleAt = pvpm.t + .22f + .018f*reach;
    } else if (action == 'H') {
        auto& field = p->infection;
        if (field.device == INFECTION_DEVICE_FLARE && pvpm.t < field.deviceUntil) return false;
        if (field.device == INFECTION_DEVICE_HOWL && pvpm.t < field.deviceUntil + config.howlCooldown-config.howlDuration) return false;
        field.device = INFECTION_DEVICE_HOWL;
        field.devicePos = feet + Vec3(0,1.4f,0);
        field.deviceUntil = pvpm.t + config.howlDuration;
    } else return false;
    pvpSyncT = 0;
    return true;
}

void Game::infectionFieldInput() {
    infectionWorldInput();
    if (!infectionOn() || !infectionCanFight() || state != ST_PLAY ||
        wpnMenuOpen || showScores) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local) return;
    const bool infected = local->team == INFECTION_INFECTED;
    char action = 0;
    if (infected) {
        if (actPressed(ACT_GRENADE)) action = 'H';
        else if (pressed['E'] && pvpm.infection.first==local->id && !infectionField.spoilUsed) action='X';
    } else if (pressed['E'] && infectionNearbyBreaker(player.pos) >= 0 && pvpm.t >= pvpm.infection.breakerReady) action = 'B';
    else if (actPressed(ACT_GRENADE) && local->infection.bottleAt <= 0) action = 'D';
    else if (actPressed(ACT_THROWKNIFE) && local->infection.flares > 0) action = 'F';
    if (!action) return;
    if (net.isHost()) infectionFieldAction(local->id,pvpm.epoch,local->life,action);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(local->life)+" "+action);
}

void Game::infectionFieldUpdate() {
    for (auto entry = net.evModeIn.begin(); entry != net.evModeIn.end();) {
        if (entry->line.rfind("MI IF ",0) != 0) { ++entry; continue; }
        std::istringstream input(entry->line.substr(6));
        int epoch, life, a=0, b=0, c=0;
        char action;
        std::string extra;
        if (input >> epoch >> life >> action) {
            input >> std::ws;
            if (input.eof() || ((input>>a>>b>>c) && !(input>>extra)))
                infectionFieldAction(entry->player,epoch,life,action,a,b,c);
        }
        entry = net.evModeIn.erase(entry);
    }
    if (pvpm.infection.phase != INFECTION_ACTIVE || pvpm.over) return;
    const bool restock = pvpm.infection.event == INFECTION_RESTOCK && infectionRestockEvent != pvpm.infection.eventSerial;
    if (restock) infectionRestockEvent = pvpm.infection.eventSerial;
    for (int i = 0; i < std::min((int)mapPickups.size(),(int)infectionCacheReady.size()); ++i) {
        if (infectionCacheReady[i] <= 0 || (pvpm.t < infectionCacheReady[i] && !restock)) continue;
        spawnPickup(mapPickups[i].pos,mapPickups[i].type);
        pickups.back().life = 900;
        pickups.back().infectionCacheSite = i;
        infectionCacheReady[i] = 0;
    }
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
    infectionWorldAudio();
    const Vec3 eye = cameraPos(), right = cameraRight();
    if (audio.ready() && state == ST_PLAY && player.health > 35 && !infectionInfected(pvpLocalId()) &&
        gameTime >= infectionNextHeartbeat) {
        float nearest = 8.f;
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.connected || !p.alive || p.team != INFECTION_INFECTED) continue;
            const Vec3 chest = p.pos + Vec3(0,1.25f,0);
            const float distance = length(chest-eye);
            if (distance < nearest && (distance <= 3.2f || lineOfSight(eye,chest))) nearest = distance;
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
        if (p.present && bottle.device != INFECTION_DEVICE_NONE && bottle.deviceUntil > pvpm.t &&
            infectionHeardDevices[p.id] != bottle.deviceUntil) {
            infectionHeardDevices[p.id] = bottle.deviceUntil;
            const bool flare = bottle.device == INFECTION_DEVICE_FLARE;
            const float duration = flare ? infectionConfig().flareDuration : infectionConfig().howlDuration;
            if (bottle.deviceUntil - pvpm.t > duration-1.f && length2(eye-bottle.devicePos) < (flare ? 22.f*22.f : 40.f*40.f))
            {
                if (flare) audio.playAt(SND_ENERGY,bottle.devicePos,eye,right,.34f,1.25f,
                    lineOfSight(eye,bottle.devicePos)?0.f:.6f);
                else infectionVoiceHowl(p.id);
            }
        }
        if (!p.present || bottle.bottleAt <= 0 || pvpm.t < bottle.bottleAt ||
            std::find(infectionHeardBottles.begin(),infectionHeardBottles.end(),p.id)!=infectionHeardBottles.end()) continue;
        infectionHeardBottles.push_back(p.id);
        if (pvpm.t-bottle.bottleAt > 1 || length2(eye-bottle.bottlePos) > 36.f*36.f) continue;
        const float cover = lineOfSight(eye,bottle.bottlePos) ? 0.f : .45f;
        audio.playAt(SND_IMPACT_METAL,bottle.bottlePos,eye,right,1.f,1.68f,cover);
        audio.playAt(SND_SHELL_RIFLE,bottle.bottlePos,eye,right,.7f,1.24f,cover);
    }
}
