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
    if(infectionMindControlled(id))return false;
    if(p->alive&&pvpm.infectionStunned(id))return false;
    if(p->alive&&pvpm.infectionSilenced(id)&&std::string("YcmQSCVKZDEOIH").find(action)!=std::string::npos)return false; // the Bell took every power
    if(infectionCarrying(id)&&(action=='F'||action=='h'||action=='b'||action=='N'||action=='G'||action=='L'||action=='M'))return false; // no free hand
    if(action=='Y')return infectionSwapAction(id,epoch,life,a,b,c);
    if(action=='c')return infectionLeashAction(id,epoch,life,a,b,c);
    if(action=='m')return infectionBoxThrow(id,life,a,b);
    if(action=='k')return infectionBoxCarry(id,life,a);
    if(action=='x')return !infectionShapePacified(id)&&infectionHeartStruck(a,id);
    if(action=='b') { // hold-E on the Bell; infectionSurvivalUpdate judges place and progress
        if(!p->alive||p->team!=INFECTION_SURVIVOR)return false;
        p->infection.bellAt=pvpm.t;return true;
    }
    if(action=='d')return infectionChainHit(id,life,a,b,c);
    // Comeback powers (infection_powers.cpp).
    if(action=='G'||action=='L'||action=='W'||action=='E'||action=='O'||action=='I')return infectionPowerAction(id,action,a);
    // Q is reserved for psychic control; M remains human ammunition sharing.
    if(action=='Q')return infectionMindAction(id,epoch,life,a,b,c);
    if (action=='S' && p->alive) return infectionScream(id,epoch,life);
    if (action=='T') return infectionTeleportRequest(id,epoch,life,a);
    if (action=='C') return infectionGrappleHold(id,epoch,life,a,b,c);
    if (action=='V') return infectionGrappleRetarget(id,epoch,life,a,b,c);
    if ((action=='K'||action=='U'||action=='Z')&&c!=p->infection.grapple.serial) return false;
    if (action=='K'||action=='U'||action=='Z') return infectionGrappleAction(id,epoch,life,a,b,action=='U',action=='Z');
    if (action=='F' || action=='N' || action=='h') return infectionUseGear(id,life,action,a);
    if (action=='D') return infectionShapeAction(id,epoch,life,a);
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
    } else if (action == 'H') {
        if(p->infection.kind==INFECTION_SPITTER || p->infection.kind==INFECTION_SCREAMER || p->infection.kind==INFECTION_TELEPORTER || p->infection.kind==INFECTION_KNIGHTMARE || p->infection.kind==INFECTION_STALKER || p->infection.kind==INFECTION_MIND_CONTROLLER || p->infection.kind==INFECTION_SHAPE_SHIFTER || p->infection.kind==INFECTION_SWAPPER || p->infection.kind==INFECTION_LEASH)return false;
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
    if(infectionMindControlled(pvpLocalId()))return;
    if(infectionPowerKeyMuted())return;
    if(infectionBoxInput())return;
    nightCityInput();
    infectionWorldInput();
    infectionGearInput();
    infectionPowersInput();
    infectionBellInput();
    if (!infectionOn() || !infectionCanFight() || state != ST_PLAY ||
        wpnMenuOpen || showScores) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local) return;
    const bool infected = local->team == INFECTION_INFECTED;
    char action = 0;
    if (infected) {
        if(actPressed(ACT_GRENADE)&&local->infection.kind==INFECTION_SHAPE_SHIFTER){infectionShapeInput();return;}
        if(actPressed(ACT_GRENADE)&&local->infection.kind==INFECTION_MIND_CONTROLLER){infectionMindInput();return;}
        if(actPressed(ACT_GRENADE)&&(local->infection.kind==INFECTION_SWAPPER||local->infection.kind==INFECTION_LEASH)){infectionCastInput();return;}
        if(actPressed(ACT_GRENADE)&&local->infection.kind==INFECTION_STALKER){infectionStalkerInput();return;}
        // Knightmare owns a single short input buffer, including claw recovery.
        if (actPressed(ACT_GRENADE) && !msUi.open && local->infection.kind==INFECTION_KNIGHTMARE) {
            infectionFrameTap();return;
        }
        if (actPressed(ACT_GRENADE) && !msUi.open && meleeTimer<=0) {
            if(local->infection.kind==INFECTION_TELEPORTER){infectionTeleportInput();return;}
            else if(local->infection.kind==INFECTION_SCREAMER)action='S';
            else if(local->infection.kind!=INFECTION_SPITTER)action='H';
        }
        else if (pressed['E'] && !infectionSirenInReach() && pvpm.infection.first==local->id && !infectionField.spoilUsed) action='X';
    } else if (pressed['E'] && !infectionSirenInReach() && infectionNearbyBreaker(player.pos) >= 0 && pvpm.t >= pvpm.infection.breakerReady) action = 'B';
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
    infectionTeleportEffects();
    infectionExtrasPresent();
    for(const auto& p:pvpm.pl)if(infectionTakeScreamCue(p)) {
        audio.stopClip(); // Interrupt the ambient/attack vocal already in flight.
        audio.play(SND_INFECTION_SCREAM,.95f,0,1.f);
        player.shake=std::max(player.shake,.10f);
    }
    const Vec3 eye = cameraPos(), right = cameraRight();
    for(const auto& p:pvpm.pl)for(int i=0;i<p.infection.flaresUsed;++i) {
        const auto& f=p.infection.flares[i];const int key=-1-p.id*INFECTION_FLARES-i;
        if(infectionHeardDevices[key]==f.born || pvpm.t<f.born+f.flight)continue;
        infectionHeardDevices[key]=f.born;
        if(pvpm.t<f.born+f.flight+1 && length2(eye-f.end)<22.f*22.f)
            audio.playAt(SND_ENERGY,f.end,eye,right,.3f,1.4f,lineOfSight(eye,f.end)?0.f:.5f);
    }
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
