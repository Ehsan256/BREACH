#include "game.h"

bool Game::infectionFlying(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    return p&&p->alive&&p->connected&&p->team==INFECTION_INFECTED&&
        p->infection.kind==INFECTION_HARPY&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE;
}

void Game::infectionFlightUpdate() {
    if(!net.isHost()||!infectionOn())return;
    if(infectionFlightEpoch!=pvpm.epoch){infectionFlights.clear();infectionFlightEpoch=pvpm.epoch;}
    for(auto it=infectionFlights.begin();it!=infectionFlights.end();)
        if(!infectionFlying(it->first))it=infectionFlights.erase(it);else ++it;
    for(const auto& actor:pvpm.pl) {
        if(!infectionFlying(actor.id))continue;
        const auto* peer=net.findById(actor.id);
        if(!peer||peer->ownerLife!=actor.life)continue;
        const Vec3 pos=actor.id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
        const float floor=groundHeightAt(pos.x,pos.z,.36f,pos.y,.10f);
        const bool grounded=pos.y-floor<.14f;
        auto& flight=infectionFlights[actor.id];
        if(flight.life!=actor.life) {
            flight={actor.life,pos,pvpm.t,grounded,false,false};continue;
        }
        const Vec3 from=flight.pos,delta=pos-from;
        if(length2(delta)<.000001f) {
            // Waiting on the ground must not make the next take-off stale.
            // Airborne gaps still retain their last moving sample timestamp.
            if(grounded){flight.clock=pvpm.t;flight.ready=true;}
            continue;
        }
        const float gap=pvpm.t-flight.clock;
        flight.pos=pos;flight.clock=pvpm.t;
        if(gap>.35f||length2(delta)>36.f) {
            // Respawn/teleport/stalled transport cannot create an impact sweep.
            flight.ready=grounded;flight.armed=flight.spent=false;continue;
        }
        if(flight.ready&&delta.y>.01f&&pos.y-floor>.8f)flight.armed=true;
        if(flight.armed&&!flight.spent&&delta.y<-.01f&&!pvpm.isProtected(actor.id)) {
            // Sweep the feet through a human's crown, not a radius around the
            // landing site. The host alone creates this hit; no client hit claim.
            for(const auto& human:pvpm.pl) {
                if(!human.present||!human.connected||!human.alive||human.team!=INFECTION_SURVIVOR)continue;
                const auto* body=net.findById(human.id);if(!body||body->ownerLife!=human.life)continue;
                const Vec3 feet=human.id==pvpLocalId()?player.pos:Vec3(body->x,body->y,body->z);
                const float head=feet.y+((body->presentation.flags&WP_CROUCH)?1.25f:1.8f);
                if(from.y<head-.12f||pos.y>head+.12f)continue;
                const float u=clampf((head-from.y)/delta.y,0,1);
                const Vec3 impact=lerp(from,pos,u),crown(feet.x,head,feet.z);
                const float dx=impact.x-feet.x,dz=impact.z-feet.z;
                if(dx*dx+dz*dz>.62f*.62f)continue;
                // Covers both a roof crossed during this packet and a wall
                // between the point of contact and the actual head.
                auto clear=[&](Vec3 a,Vec3 b){const Vec3 d=b-a;const float n=length(d);float wall;Vec3 normal;
                    return n<.01f||!rayBallistic(a,d/n,std::max(0.f,n-.02f),wall,normal);};
                if(!clear(from+Vec3(0,.04f,0),impact+Vec3(0,.04f,0))||!clear(impact+Vec3(0,.04f,0),crown))continue;
                if(pvpDamage(actor.id,human.id,infectionClassDef(INFECTION_HARPY).damage,false,pos,-2)) {
                    flight.spent=true; // Claws and pounce also share the normal authoritative cooldown.
                    break;
                }
            }
        }
        if(grounded){flight.ready=true;flight.armed=flight.spent=false;}
    }
}
