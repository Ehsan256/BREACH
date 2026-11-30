#include "game.h"
#include "mapdef.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
constexpr unsigned char openDoorFlags = CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV;
constexpr float braceLease = .48f;
constexpr float doorRadius = 2.15f;
constexpr int maxAmmoDrops = 8, maxBloodMarks = 16;
enum Noise { NOISE_TAP=1, NOISE_TRIP, NOISE_SPOILED, NOISE_DOOR, NOISE_RESCUE };

bool nearPoint(const Vec3& a, const Vec3& b, float distance) {
    return length2(a-b) < distance*distance;
}

bool liveSurvivor(const PvpPlayer& p) {
    return p.present && p.connected && p.alive && p.team == INFECTION_SURVIVOR;
}

int ticks(float t) { return (int)std::lround(t*10); }

void writePosition(std::ostream& out, const Vec3& pos) {
    out << ' ' << ticks(pos.x) << ' ' << ticks(pos.y) << ' ' << ticks(pos.z);
}

bool readPosition(std::istream& in, Vec3& pos) {
    int x,y,z;
    if (!(in>>x>>y>>z) || std::max({std::abs(float(x)),std::abs(float(y)),std::abs(float(z))})>20000) return false;
    pos = Vec3(x,y,z)*.1f;
    return true;
}

bool readMarks(std::istream& in, std::vector<InfectionMark>& marks, int maximum, float now, float lifetime, bool ammo=false) {
    int count;
    if (!(in>>count) || count<0 || count>maximum) return false;
    for (int i=0; i<count; ++i) {
        InfectionMark mark;
        int until;
        if (!(in>>until) || until<=0 || until/10.f>now+lifetime+2 || !readPosition(in,mark.pos)) return false;
        if (ammo && (!(in>>mark.ammoMask) || mark.ammoMask<1 || mark.ammoMask>3)) return false;
        mark.until=until*.1f;
        marks.push_back(mark);
    }
    return true;
}

void writeMarks(std::ostream& out, const std::vector<InfectionMark>& marks) {
    out << ' ' << marks.size();
    for (const auto& mark : marks) {
        out << ' ' << ticks(mark.until);
        writePosition(out,mark.pos);
        if (mark.ammoMask) out << ' ' << mark.ammoMask;
    }
}
}

Vec3 Game::infectionDoorPos(int door) const {
    int count;
    const auto* routes=infectionRoutes(mapIndex,count);
    if (door<0 || door>=2 || count<3) return {};
    const int index=infectionDoorColliders[door];
    if (infectionDoorMap==mapIndex && index>=0 && index<(int)colliders.size())
        return colliders[index].center()-Vec3(0,1.075f,0);
    // Place a shutter just beyond a supply approach so either shutter
    // configuration preserves both of the route's original approaches.
    const auto& route=routes[door];
    const Vec3 outward=normalize(route.approach[0]-route.pickup);
    const Vec3 across(-outward.z,0,outward.x);
    const auto clear=[&](const Vec3& pos){
        return !circleBlocked(pos.x,pos.z,pos.y,.34f,1.8f,0);
    };
    for (float distance : {2.2f,1.25f,3.4f,4.5f,5.6f,.4f})
        for (float lateral : {0.f,.9f,-.9f,1.8f,-1.8f}) {
            const Vec3 pos=route.approach[0]+outward*distance+across*lateral;
            if (clear(pos) && clear(pos+across*.75f) && clear(pos-across*.75f) &&
                clear(pos+outward*.65f) && clear(pos-outward*.65f)) return pos;
        }
    return route.approach[0];
}

int Game::infectionDoorNear(const Vec3& feet) const {
    const int door=infectionOpenDoor;
    const Vec3 center=infectionDoorPos(door);
    if (!nearPoint(feet,center,doorRadius)) return -1;
    const Vec3 eye=feet+Vec3(0,1,0);
    const Vec3 target=center+Vec3(0,1,0);
    const Vec3 delta=target-eye;
    const float range=length(delta);
    float hit;
    Vec3 normal;
    if (range>.25f && rayWorld(eye,delta/range,range,hit,normal) &&
        (infectionField.bracer<0 || hit<range-.26f)) return -1;
    return door;
}

void Game::infectionSyncDoors() {
    if (!infectionOn() || pvpm.epoch<=0) return;
    infectionOpenDoor=(pvpm.epoch+mapIndex)&1;
    const bool ready=pvpm.infection.phase>=INFECTION_PREPARING;
    const bool braced=infectionField.bracer>0 && infectionField.braceUntil>pvpm.t && infectionField.doorHealth>0;
    if (infectionDoorMap!=mapIndex) {
        infectionDoorMap=mapIndex;
        for (int i=0;i<2;++i) {
            const Vec3 center=infectionDoorPos(i);
            int count;
            const auto* routes=infectionRoutes(mapIndex,count);
            const Vec3 approach=routes[i].approach[0]-routes[i].pickup;
            const Vec3 half=std::fabs(approach.x)>std::fabs(approach.z)?Vec3(.1f,0,1.23f):Vec3(1.23f,0,.1f);
            infectionDoorColliders[i]=(int)colliders.size();
            colliders.push_back({center-half,center+half+Vec3(0,2.15f,0),MAT_PAINTED_METAL,openDoorFlags});
        }
        auto levelBallistics=std::move(ballisticWorld);
        buildCollisionGrid();
        ballisticWorld=std::move(levelBallistics);
    }
    for (int i=0;i<2;++i) {
        const int index=infectionDoorColliders[i];
        if (index>=0 && index<(int)colliders.size())
            colliders[index].flags=ready && (i!=infectionOpenDoor || braced) ? 0 : openDoorFlags;
    }
}

void Game::infectionWorldStop() {
    if (infectionDoorMap==mapIndex) {
        const auto matches=[&](int i){
            const int index=infectionDoorColliders[i];
            if (index<0 || index>=(int)colliders.size()) return false;
            int count;
            const auto* routes=infectionRoutes(mapIndex,count);
            const auto& box=colliders[index];
            return count>i && box.mat==MAT_PAINTED_METAL && std::fabs(box.size().y-2.15f)<.025f &&
                nearPoint(box.center(),routes[i].approach[0],6.3f);
        };
        if (infectionDoorColliders[1]==(int)colliders.size()-1 &&
            infectionDoorColliders[0]==(int)colliders.size()-2 && matches(0) && matches(1)) {
            colliders.resize(colliders.size()-2);
            auto levelBallistics=std::move(ballisticWorld);
            buildCollisionGrid();
            ballisticWorld=std::move(levelBallistics);
        } else for (int i=0;i<2;++i) if (matches(i)) colliders[infectionDoorColliders[i]].flags=openDoorFlags;
    }
    infectionDoorMap=-1;
    infectionDoorColliders={{-1,-1}};
    infectionField={};
    infectionTransfer={};
    infectionActionReady.clear();
    infectionDoorHitReady.clear();
    infectionTransferRequests.clear();
    infectionRadioRequests.clear();
    infectionTransferReceipts.clear();
    infectionAlarmPositions.clear();
    infectionLocalTransferSequence=infectionRadioSequence=0;
    infectionDropSerial=infectionDropSeen=0;
    infectionRadioSite=-1;
    infectionRadioUntil=infectionShareHold=0;
    infectionShareSent=false;
    infectionBraceInputAt=infectionEHold=infectionAttackCharge=0;
    infectionWideLight=infectionLunge=false;
    infectionLastVisibleThreat=-100;
    infectionWasThreatened=false;
}

bool Game::infectionBraced() const {
    return infectionOn() && infectionField.bracer==pvpLocalId() && infectionField.braceUntil>pvpm.t &&
        infectionField.doorHealth>0 && keys['E'];
}

bool Game::infectionListening() const {
    return infectionOn() && infectionInfected(pvpLocalId()) && state==ST_PLAY &&
        mouseDown[1] && (infectionLocalClass().creature!=XC_SPITTER || keys[VK_SHIFT]) &&
        player.onGround && length2(player.vel)<.45f && meleeTimer<=0 && !mouseDown[0];
}

float Game::infectionLungeCooldown() const {
    const auto& config=infectionConfig();
    return infectionLocalClass().cooldown+config.lungeCooldown-config.meleeCooldown;
}

bool Game::infectionTapLight() {
    if (!flashOn || !infectionFlashlight.tap()) return false;
    audio.play(SND_UI_CLICK,.7f,0,.7f);
    infectionWorldSend('T');
    return true;
}

void Game::infectionWorldSend(char action,int a,int b,int c) {
    const auto* local=pvpm.find(pvpLocalId());
    if (!local) return;
    if (net.isHost()) infectionFieldAction(local->id,pvpm.epoch,local->life,action,a,b,c);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(local->life)+" "+action+" "+
        std::to_string(a)+" "+std::to_string(b)+" "+std::to_string(c));
}

void Game::infectionReinforcementInput() {
    if (pressed['1'] || pressed['2']) infectionWorldSend('S',pressed['2']?2:1);
}

void Game::infectionWorldInput() {
    if (state!=ST_PLAY || wpnMenuOpen || showScores) return;
    const auto* local=pvpm.find(pvpLocalId());
    if (!local || !local->alive || local->life!=pvpAppliedLife) return;
    const bool survivor=local->team==INFECTION_SURVIVOR;
    const bool preparing=pvpm.infection.phase==INFECTION_PREPARING;
    const bool share=keys[VK_SHIFT] && keys['V'];
    infectionShareHold=share?infectionShareHold+frameTime:0;
    if (!share) infectionShareSent=false;
    const bool sendShare=share && !infectionShareSent && infectionShareHold>=.32f;
    if (survivor && (pressed['V'] || sendShare) && !preparing && infectionCanFight()) {
        const Vec3 eye=cameraPos(), forward=cameraForward();
        int ally=-1;
        for (const auto& p : pvpm.pl) {
            const Vec3 target=p.pos+Vec3(0,1.35f,0), delta=target-eye;
            if (p.id!=local->id && liveSurvivor(p) && nearPoint(eye,target,3.2f) &&
                dot(normalize(delta),forward)>.92f && lineOfSight(eye,target)) {
                ally=p.id;
                break;
            }
        }
        auto& gun=weapons[curWeapon];
        const int rounds=weaponMagSize(gun,curWeapon);
        if (sendShare && ally>0 && !infectionTransfer.request && infectionWeaponAllowed(curWeapon) && gun.reserve>=rounds) {
            infectionShareSent=true;
            gun.reserve-=rounds;
            infectionTransfer={++infectionLocalTransferSequence,local->life,curWeapon,rounds};
            infectionWorldSend('M',infectionTransfer.request,curWeapon,rounds);
        } else if (!keys[VK_SHIFT]) {
            const Vec3 end=eye+forward*12;
            const bool danger=std::any_of(pvpm.pl.begin(),pvpm.pl.end(),[&](const PvpPlayer& p){
                const Vec3 at=p.pos+Vec3(0,1.2f,0);
                return p.present && p.connected && p.alive && p.team==INFECTION_INFECTED &&
                    nearPoint(at,eye,12) && dot(normalize(at-eye),forward)>.92f && lineOfSight(eye,at);
            });
            infectionWorldSend('R',++infectionRadioSequence,danger?1:0,infectionNearestRoute(mapIndex,end));
        }
    }
    if (!keys['E'] || !survivor) {
        if (survivor && infectionEHold>.25f && infectionField.bracer==local->id) infectionWorldSend('p');
        infectionEHold=0;
        return;
    }
    infectionEHold+=frameTime;
    if (preparing && pressed['E']) infectionWorldSend('A');
    const int door=infectionDoorNear(player.pos);
    if (!preparing && door>=0 && infectionEHold>=.25f && gameTime>=infectionBraceInputAt) {
        infectionBraceInputAt=gameTime+.24f;
        infectionWorldSend('P');
    }
    if (!preparing && pressed['E'] && infectionNearbyBreaker(player.pos)<0) infectionWorldSend('U');
}

void Game::infectionWorldNoise(int kind,const Vec3& pos) {
    infectionField.noise={pos,pvpm.t+1.25f};
    infectionField.noiseKind=kind;
    ++infectionField.noiseSerial;
    pvpSyncT=0;
}

void Game::infectionCacheCollected(int site,int collector) {
    if (site<0 || site>=(int)infectionCacheReady.size() || site>=(int)mapPickups.size()) return;
    const auto& pickup=mapPickups[site];
    if (site==infectionField.spoiled && collector>0) {
        infectionField.spoiled=-1;
        infectionWorldNoise(NOISE_SPOILED,pickup.pos+Vec3(0,.5f,0));
    }
    const auto& config=infectionConfig();
    infectionCacheReady[site]=pvpm.t+(pickup.type==1?config.medkitRefillDelay:config.cacheRefillDelay);
}

void Game::infectionWorldConverted(int id,const Vec3& pos) {
    int mask=0;
    if (id==pvpLocalId()) {
        if (weapons[infectionPrimary].reserve>=weaponMagSize(weapons[infectionPrimary],infectionPrimary)) mask|=1;
        if (weapons[infectionSecondary].reserve>=weaponMagSize(weapons[infectionSecondary],infectionSecondary)) mask|=2;
    } else if (const auto* peer=net.findById(id)) {
        if (peer->presentation.flags&WP_SPARE_PRIMARY) mask|=1;
        if (peer->presentation.flags&WP_SPARE_SIDEARM) mask|=2;
    }
    if (!mask) return;
    auto& field=infectionField;
    if (field.droppedAmmo.size()>=maxAmmoDrops) {
        field.droppedAmmo.erase(field.droppedAmmo.begin());
    }
    field.droppedAmmo.push_back({pos,pvpm.t+25,mask});
}

bool Game::infectionWorldAction(int id,int life,char action,int a,int b,int c) {
    auto* p=pvpm.find(id);
    if (!p || !p->connected || p->life!=life) return false;
    auto& field=infectionField;
    const Vec3 feet=id==pvpLocalId()?player.pos:p->pos;
    const Vec3 eye=feet+Vec3(0,1.25f,0);
    const auto& round=pvpm.infection;
    const bool survivor=p->team==INFECTION_SURVIVOR;
    const auto direct=[&](const Vec3& pos,float reach){
        return nearPoint(feet,pos,reach) && lineOfSight(eye,pos+Vec3(0,.65f,0));
    };
    if (action=='S') {
        if (round.phase!=INFECTION_ACTIVE || p->alive || !p->infection.reinforcement || p->respawnAt<pvpm.t ||
            (a!=1 && a!=2)) return false;
        p->infection.entrance=a;
        pvpSyncT=0;
        return true;
    }
    if (!p->alive) return false;
    if (action=='A') {
        if (round.phase!=INFECTION_PREPARING || !survivor || field.alarmUsed || infectionDoorNear(feet)<0) return false;
        field.alarmUsed=true;
        field.alarm=infectionOpenDoor;
        infectionAlarmPositions.clear();
        pvpSyncT=0;
        return true;
    }
    if (round.phase!=INFECTION_ACTIVE) return false;
    if (action=='X') {
        if (survivor || round.first!=id || round.conversion!=0 || field.spoilUsed) return false;
        for (int i=0;i<(int)mapPickups.size();++i) if (mapPickups[i].type==0 &&
            infectionCacheReady[i]<=0 && direct(mapPickups[i].pos,2.4f)) {
            field.spoiled=i;
            field.spoilUsed=true;
            pvpSyncT=0;
            return true;
        }
        return false;
    }
    if (action=='J') {
        if (survivor || field.bracer<=0 || field.braceUntil<=pvpm.t || field.doorHealth<=0 ||
            infectionDoorNear(feet)<0 || infectionDoorHitReady[id]>pvpm.t) return false;
        const auto* peer=net.findById(id);
        const float yaw=id==pvpLocalId()?player.yaw:peer->yaw;
        const Vec3 forward(-std::sin(yaw),0,-std::cos(yaw));
        if (dot(forward,normalize(infectionDoorPos(infectionOpenDoor)-feet))<.55f) return false;
        infectionDoorHitReady[id]=pvpm.t+infectionClassDef(p->infection.kind).cooldown;
        --field.doorHealth;
        if (!field.doorHealth) { field.bracer=-1; field.braceUntil=0; }
        infectionWorldNoise(NOISE_DOOR,infectionDoorPos(infectionOpenDoor));
        infectionSyncDoors();
        return true;
    }
    if (!survivor) return false;
    if (action=='p' && field.bracer==id) {
        field.bracer=-1;
        field.braceUntil=0;
        infectionSyncDoors();
        pvpSyncT=0;
        return true;
    }
    if (action=='P') {
        if (infectionDoorNear(feet)<0 || field.doorHealth<=0 ||
            (field.bracer>0 && field.bracer!=id && field.braceUntil>pvpm.t)) return false;
        const int index=infectionDoorColliders[infectionOpenDoor];
        if (index<0 || index>=(int)colliders.size()) return false;
        const auto& box=colliders[index];
        for (const auto& q : pvpm.pl) if (q.present && q.alive && q.connected) {
            const Vec3 pos=q.id==pvpLocalId()?player.pos:q.pos;
            if (pos.y+1.7f>box.mn.y && pos.y<box.mx.y && pos.x>box.mn.x-.37f && pos.x<box.mx.x+.37f &&
                pos.z>box.mn.z-.37f && pos.z<box.mx.z+.37f) return false;
        }
        const bool already=field.bracer==id && field.braceUntil>pvpm.t;
        field.bracer=id;
        field.braceUntil=pvpm.t+braceLease;
        if (!already) { infectionSyncDoors(); pvpSyncT=0; }
        return true;
    }
    if (action=='U') {
        for (auto it=field.droppedAmmo.begin();it!=field.droppedAmmo.end();++it) {
            if (it->until<=pvpm.t || !direct(it->pos,2.25f)) continue;
            const std::string receipt="IX "+std::to_string(pvpm.epoch)+" A "+std::to_string(id)+" "+
                std::to_string(life)+" "+std::to_string(++infectionDropSerial)+" "+std::to_string(it->ammoMask);
            if (id==pvpLocalId()) infectionWorldRead(receipt);
            else net.sendToPlayer(id,receipt);
            field.droppedAmmo.erase(it);
            pvpSyncT=0;
            return true;
        }
        const auto& config=infectionConfig();
        if (!field.rescueEnabled || field.rescueAt>0 || round.last!=id || pvpm.timeLeft>config.rescueWindow ||
            pvpm.timeLeft<config.rescueWait+config.rescueBoard+1 || field.rescueSite<0) return false;
        int count;
        const auto* routes=infectionRoutes(mapIndex,count);
        if (!direct(routes[field.rescueSite].approach[1],2.8f)) return false;
        field.rescueAt=pvpm.t+config.rescueWait;
        infectionWorldNoise(NOISE_RESCUE,routes[field.rescueSite].approach[1]);
        return true;
    }
    if (action=='T') {
        auto& ready=infectionActionReady[id][0];
        if (pvpm.t<ready) return false;
        ready=pvpm.t+2;
        infectionWorldNoise(NOISE_TAP,eye);
        return true;
    }
    if (action=='M') {
        if (a<=infectionTransferRequests[id] || a>10000) return false;
        infectionTransferRequests[id]=a;
        int recipient=0, recipientLife=0;
        const auto* donor=net.findById(id);
        const float yaw=id==pvpLocalId()?player.yaw:donor->yaw;
        const Vec3 forward(-std::sin(yaw),0,-std::cos(yaw));
        auto& ready=infectionActionReady[id][1];
        if (donor && b>=0 && b<WEAPON_COUNT && WEAPONS[b].kind==0 && c>0 &&
            c<=std::max(WEAPONS[b].magSize*2,15) && c<=120 &&
            (id==pvpLocalId()?curWeapon:donor->weapon)==b && pvpm.t>=ready) {
            for (const auto& ally : pvpm.pl) {
                if (ally.id==id || !liveSurvivor(ally) || !direct(ally.pos,3.2f) ||
                    dot(forward,normalize(ally.pos-feet))<.88f) continue;
                const auto* peer=net.findById(ally.id);
                if (!peer || (ally.id==pvpLocalId()?curWeapon:peer->weapon)!=b) continue;
                recipient=ally.id;
                recipientLife=ally.life;
                ready=pvpm.t+5;
                break;
            }
        }
        std::ostringstream out;
        out<<"IX "<<pvpm.epoch<<" M "<<id<<' '<<life<<' '<<a<<' '<<recipient<<' '<<recipientLife<<' '<<b<<' '<<c;
        const auto receipt=out.str();
        if (id!=pvpLocalId()) net.sendToPlayer(id,receipt);
        if (recipient>0 && recipient!=pvpLocalId()) net.sendToPlayer(recipient,receipt);
        if (id==pvpLocalId() || recipient==pvpLocalId()) infectionWorldRead(receipt);
        return recipient>0;
    }
    if (action=='R') {
        int count;
        const auto* routes=infectionRoutes(mapIndex,count);
        auto& ready=infectionActionReady[id][2];
        if (a<=infectionRadioRequests[id] || a>10000 || (b!=0 && b!=1) || c<0 || c>=count ||
            pvpm.t<ready || !nearPoint(feet,routes[c].pickup,26)) return false;
        infectionRadioRequests[id]=a;
        ready=pvpm.t+3;
        const std::string line="IX "+std::to_string(pvpm.epoch)+" R "+std::to_string(id)+" "+
            std::to_string(life)+" "+std::to_string(a)+" "+std::to_string(b)+" "+std::to_string(c);
        for (const auto& ally : pvpm.pl) if (liveSurvivor(ally) && ally.id!=pvpLocalId()) net.sendToPlayer(ally.id,line);
        if (!infectionInfected(pvpLocalId())) infectionWorldRead(line);
        return true;
    }
    return false;
}

void Game::infectionWorldUpdate() {
    auto& field=infectionField;
    const auto& round=pvpm.infection;
    const auto& config=infectionConfig();
    infectionSyncDoors();
    if (round.phase==INFECTION_WAITING) {
        field.alarm=-1;
        field.alarmUsed=false;
    }
    if (round.phase==INFECTION_ACTIVE && !pvpm.over) {
        const auto* bracer=pvpm.find(field.bracer);
        if (field.bracer>0 && (!bracer || !liveSurvivor(*bracer) || field.braceUntil<=pvpm.t ||
            !nearPoint(bracer->id==pvpLocalId()?player.pos:bracer->pos,infectionDoorPos(infectionOpenDoor),doorRadius))) {
            field.bracer=-1;
            field.braceUntil=0;
            infectionSyncDoors();
        }
        const auto expire=[&](InfectionMark mark){return mark.until<=pvpm.t;};
        field.blood.erase(std::remove_if(field.blood.begin(),field.blood.end(),expire),field.blood.end());
        field.droppedAmmo.erase(std::remove_if(field.droppedAmmo.begin(),field.droppedAmmo.end(),expire),field.droppedAmmo.end());
        if (field.alarm>=0) for (const auto& p : pvpm.pl) {
            if (!p.present || !p.connected || !p.alive) continue;
            const Vec3 pos=p.id==pvpLocalId()?player.pos:p.pos;
            const auto previous=infectionAlarmPositions.find(p.id);
            const Vec3 prior=previous==infectionAlarmPositions.end()?pos:previous->second;
            infectionAlarmPositions[p.id]=pos;
            if (!nearPoint(prior,pos,3.f)) continue;
            const auto& box=colliders[infectionDoorColliders[field.alarm]];
            const Vec3 center=box.center();
            const bool alongX=box.size().x<box.size().z;
            const float a=alongX?prior.x-center.x:prior.z-center.z;
            const float b=alongX?pos.x-center.x:pos.z-center.z;
            if ((a<0)==(b<0)) continue;
            const Vec3 crossing=lerp(prior,pos,a/(a-b));
            if (crossing.y>box.mx.y || crossing.y+1.5f<box.mn.y ||
                (alongX?(crossing.z<box.mn.z || crossing.z>box.mx.z):(crossing.x<box.mn.x || crossing.x>box.mx.x))) continue;
            infectionWorldNoise(NOISE_TRIP,center-Vec3(0,.5f,0));
            field.alarm=-1;
            break;
        }
        if (pvpm.t>=field.nextTrailAt) {
            field.nextTrailAt=pvpm.t+.45f;
            for (const auto& p : pvpm.pl) {
                if (!liveSurvivor(p) || p.health>=pvpm.infectionHealth(p.id)-.01f) continue;
                Vec3 pos=p.pos;
                const float floor=groundHeightAt(pos.x,pos.z,.1f,pos.y,.5f);
                if (pos.y-floor>.7f || std::any_of(field.blood.begin(),field.blood.end(),[&](const InfectionMark& mark){
                    return nearPoint(pos,mark.pos,.78f);
                })) continue;
                pos.y=floor+.023f;
                if (field.blood.size()>=maxBloodMarks) field.blood.erase(field.blood.begin());
                field.blood.push_back({pos,pvpm.t+5});
            }
        }
        if (field.rescueEnabled && field.rescueSite<0 && pvpm.timeLeft<=config.rescueWindow) {
            int count;
            infectionRoutes(mapIndex,count);
            if (count>=3) field.rescueSite=2+(pvpm.epoch%(count-2));
        }
        if (field.rescueAt>0) {
            int count;
            const auto* routes=infectionRoutes(mapIndex,count);
            const auto* p=pvpm.find(round.last);
            const Vec3 site=routes[field.rescueSite].approach[1];
            const Vec3 pos=p && p->id==pvpLocalId()?player.pos:p ? p->pos : Vec3();
            const bool boarding=p && liveSurvivor(*p) && pvpm.t>=field.rescueAt &&
                nearPoint(pos,site,1.35f) && lineOfSight(pos+Vec3(0,1,0),site+Vec3(0,.7f,0));
            if (!boarding) field.boardingSince=0;
            else if (field.boardingSince<=0) field.boardingSince=pvpm.t;
            else if (pvpm.t-field.boardingSince>=config.rescueBoard) {
                pvpm.infection.outcome=INFECTION_OUTCOME_RESCUED;
                pvpm.infectionFinish(INFECTION_SURVIVOR);
            }
        }
    }
    if (field.publishAt>pvpm.t && pvpSyncT>0) return;
    field.publishAt=pvpm.t+.18f;
    const int flags=(field.alarmUsed?1:0)|(field.spoilUsed?2:0)|(field.rescueEnabled?4:0);
    std::ostringstream out;
    out<<"IX "<<pvpm.epoch<<" W "<<++field.sequence<<' '<<flags<<' '<<field.alarm<<' '<<field.spoiled
        <<' '<<field.bracer<<' '<<field.doorHealth<<' '<<ticks(field.braceUntil)<<' '<<field.rescueSite
        <<' '<<ticks(field.rescueAt)<<' '<<ticks(field.boardingSince)<<' '<<field.noiseSerial
        <<' '<<field.noiseKind<<' '<<ticks(field.noise.until);
    writePosition(out,field.noise.pos);
    writeMarks(out,field.droppedAmmo);
    writeMarks(out,field.blood);
    net.sendPvp(out.str(),false);
}

void Game::infectionWorldRead(const std::string& line) {
    if (!infectionOn() || line.size()>950) return;
    std::istringstream in(line);
    std::string tag,extra;
    int epoch;
    char kind;
    if (!(in>>tag>>epoch>>kind) || tag!="IX" || epoch!=pvpm.epoch) return;
    auto& field=infectionField;
    if (kind=='A') {
        int to,life,serial,mask;
        if ((in>>to>>life>>serial>>mask) && !(in>>extra) && to==pvpLocalId() &&
            life==pvpAppliedLife && serial>infectionDropSeen && mask>=1 && mask<=3 && !infectionInfected(to)) {
            infectionDropSeen=serial;
            infectionGiveAmmo(mask&1,(mask>>1)&1);
            addFeed("TEAM AMMO RECOVERED",{.59f,.8f,.86f});
        }
        return;
    }
    if (kind=='M') {
        int id,life,request,to,toLife,weapon,rounds;
        if (!(in>>id>>life>>request>>to>>toLife>>weapon>>rounds) || in>>extra ||
            life<=0 || request<=0 || weapon<0 || weapon>=WEAPON_COUNT || rounds<=0 || rounds>120) return;
        const int me=pvpLocalId();
        if (id==me && infectionTransfer.request==request && infectionTransfer.life==life) {
            if (to==0 && pvpAppliedLife==life && !infectionInfected(me)) {
                auto& state=weapons[infectionTransfer.weapon];
                const int cap=std::max(weaponMaxReserve(state,infectionTransfer.weapon),
                    weaponMagSize(state,infectionTransfer.weapon)*7);
                state.reserve=std::min(cap,state.reserve+infectionTransfer.rounds);
            }
            addFeed(to>0?"MAGAZINE SHARED":"AMMO TRANSFER CANCELLED",{.59f,.8f,.86f});
            infectionTransfer={};
        }
        const auto* self=pvpm.find(me);
        const auto version=std::make_pair(life,request);
        if (to==me && self && liveSurvivor(*self) && pvpAppliedLife==toLife && infectionWeaponAllowed(weapon) &&
            version>infectionTransferReceipts[id]) {
            infectionTransferReceipts[id]=version;
            auto& state=weapons[weapon];
            const int cap=std::max(weaponMaxReserve(state,weapon),weaponMagSize(state,weapon)*7);
            state.reserve=std::min(cap,state.reserve+rounds);
            addFeed("MAGAZINE RECEIVED",{.59f,.8f,.86f});
        }
        return;
    }
    if (kind=='R') {
        int id,life,serial,alert,site,count;
        const auto* routes=infectionRoutes(mapIndex,count);
        if ((in>>id>>life>>serial>>alert>>site) && !(in>>extra) && id>0 && life>0 && serial>0 &&
            site>=0 && site<count && (alert==0 || alert==1) && !infectionInfected(pvpLocalId())) {
            infectionRadioSite=site;
            infectionRadioUntil=pvpm.t+4;
            addFeed(std::string(alert?"INFECTED AT ":"CHECK AMMO AT ")+routes[site].name,{.59f,.8f,.86f});
        }
        return;
    }
    if (kind!='W' || net.isHost()) return;
    InfectionField next;
    int flags,brace,rescue,boarding,noise;
    int count;
    infectionRoutes(mapIndex,count);
    if (!(in>>next.received>>flags>>next.alarm>>next.spoiled>>next.bracer>>next.doorHealth>>brace
          >>next.rescueSite>>rescue>>boarding>>next.noiseSerial>>next.noiseKind>>noise) ||
        next.received<=field.received || flags<0 || flags>7 || next.alarm< -1 || next.alarm>1 ||
        next.spoiled< -1 || next.spoiled>=count || next.bracer< -1 || next.bracer>1000000 ||
        next.doorHealth<0 || next.doorHealth>3 || next.rescueSite< -1 || next.rescueSite>=count ||
        std::min({brace,rescue,boarding,noise,next.noiseSerial,next.noiseKind})<0 || next.noiseKind>NOISE_RESCUE ||
        brace/10.f>pvpm.t+3 || rescue/10.f>pvpm.t+15 || boarding/10.f>pvpm.t+2 || noise/10.f>pvpm.t+4 ||
        !readPosition(in,next.noise.pos) || !readMarks(in,next.droppedAmmo,maxAmmoDrops,pvpm.t,25,true) ||
        !readMarks(in,next.blood,maxBloodMarks,pvpm.t,5) || in>>extra) return;
    next.alarmUsed=(flags&1)!=0;
    next.spoilUsed=(flags&2)!=0;
    next.rescueEnabled=(flags&4)!=0;
    next.braceUntil=brace*.1f;
    next.rescueAt=rescue*.1f;
    next.boardingSince=boarding*.1f;
    next.noise.until=noise*.1f;
    next.noiseSeen=field.noiseSeen;
    next.nextCueAt=field.nextCueAt;
    field=std::move(next);
    infectionSyncDoors();
}

void Game::infectionWorldAudio() {
    if (pvpm.infection.phase!=INFECTION_ACTIVE) return;
    auto& field=infectionField;
    const Vec3 eye=cameraPos(), right=cameraRight();
    const auto positional=[&](SoundId sound,const Vec3& source,float gain,float pitch,float radius){
        if (nearPoint(eye,source,radius)) audio.playAt(sound,source,eye,right,gain,pitch,
            lineOfSight(eye,source)?0.f:.55f);
    };
    if (field.noiseSeen!=field.noiseSerial) {
        field.noiseSeen=field.noiseSerial;
        if (field.noise.until>pvpm.t) {
            const auto& pos=field.noise.pos;
            if (field.noiseKind==NOISE_TAP) positional(SND_UI_CLICK,pos,.65f,.69f,16);
            else if (field.noiseKind==NOISE_RESCUE) positional(SND_AIR_ENGINE,pos,1.f,.76f,90);
            else {
                positional(SND_IMPACT_METAL,pos,.85f,field.noiseKind==NOISE_DOOR?.63f:1.25f,27);
                if (field.noiseKind!=NOISE_DOOR) positional(SND_SHELL_RIFLE,pos,.72f,1.43f,27);
            }
        }
    }
    const auto cue=infectionArenaCue(mapIndex,pvpm.infection.elapsed);
    if (gameTime<field.nextCueAt || (!cue.warning && !cue.active)) return;
    int count;
    const auto* routes=infectionRoutes(mapIndex,count);
    if (cue.site>=count) return;
    Vec3 source=routes[cue.site].light;
    if (mapIndex==MAP_NIGHT && cue.active>0) source.z+=lerpf(-23.f,20.f,1-cue.active/6.f);
    field.nextCueAt=gameTime+(cue.warning?cue.warning+.03f:1.35f);
    if (cue.warning) positional(SND_UI_CLICK,source,.82f,.51f,37);
    else if (mapIndex==MAP_NIGHT) positional(SND_AIR_ENGINE,source,.85f,.67f,45);
    else {
        const std::string_view key=mapDef(mapIndex).key;
        const SoundId sound=key=="foundry"?SND_AIR_RUMBLE:key=="maze"?SND_UI:
            key=="street"?SND_ENERGY:key=="nuketown"?SND_UI_CLICK:SND_AIR_ENGINE;
        positional(sound,source,.64f,key=="maze"?1.43f:.78f,35);
    }
}

float Game::infectionArenaMask(const Vec3& feet) const {
    if (!infectionOn() || mapIndex!=MAP_NIGHT || pvpm.infection.phase!=INFECTION_ACTIVE) return 1;
    const auto cue=infectionArenaCue(mapIndex,pvpm.infection.elapsed);
    int count;
    const auto* routes=infectionRoutes(mapIndex,count);
    return cue.active>0 && nearPoint(feet,routes[cue.site].pickup,21) ? .32f : 1.f;
}

float Game::infectionMusicPressure() {
    if (infectionInfected(pvpLocalId())) return .63f;
    const Vec3 eye=cameraPos(), forward=cameraForward();
    bool visible=false;
    for (const auto& p : pvpm.pl) {
        if (!p.present || !p.connected || !p.alive || p.team!=INFECTION_INFECTED) continue;
        const Vec3 at=p.pos+Vec3(0,1.2f,0), difference=at-eye;
        const float beamRange=infectionWideLight?infectionConfig().wideFlashlightRange:infectionConfig().flashlightRange;
        const float alignment=dot(forward,normalize(difference));
        const bool inBeam=infectionFlashlightIntensity()>.40f && alignment>(infectionWideLight?.88f:.956f) &&
            nearPoint(at,eye,beamRange);
        const bool inLitSector=pvpm.infection.breakerSite>=0 && pvpm.infection.breakerUntil>pvpm.t &&
            nearPoint(at,infectionBreakerPos(pvpm.infection.breakerSite),5.f);
        if (alignment>.64f && nearPoint(at,eye,infectionSight()) &&
            (inBeam || inLitSector || nearPoint(at,eye,2.3f)) && lineOfSight(eye,at)) {
            visible=true;
            break;
        }
    }
    if (visible) {
        infectionWasThreatened=true;
        infectionLastVisibleThreat=gameTime;
        return 1.f;
    }
    if (!infectionWasThreatened) return .57f;
    const float age=gameTime-infectionLastVisibleThreat;
    return age<1.4f ? lerpf(.8f,.02f,age/1.4f) : .02f+.55f*smoothstepf(3.5f,10.f,age);
}

int Game::infectionStepSound(const Vec3& feet,float& gain) const {
    gain=1;
    const int natural=stepSoundAt(feet);
    if (!infectionOn()) return natural;
    int count;
    const auto* routes=infectionRoutes(mapIndex,count);
    if (count>=3 && nearPoint(feet,routes[0].approach[1],2.f)) {
        gain=1.26f;
        return SND_SHELL_RIFLE;
    }
    if (count>=3 && nearPoint(feet,routes[1].approach[1],2.5f)) {
        gain=.38f;
        return SND_STEP_SAND;
    }
    if (natural==SND_STEP_METAL) gain=1.2f;
    return natural;
}

void Game::infectionWorldDraw() {
    const auto& field=infectionField;
    const Vec3 eye=cameraPos();
    const auto box=[&](const Vec3& pos,const Vec3& scale,const Vec3& color){
        sceneShader.set3f("uBaseColor",color);
        sceneShader.setMat4("uModel",Mat4::translation(pos)*Mat4::scaling(scale));
        cubeMesh.draw();
    };
    int count;
    const auto* routes=infectionRoutes(mapIndex,count);
    if (count>=3) {
        const Vec3 glass=routes[0].approach[1]+Vec3(0,.018f,0);
        if (nearPoint(glass,eye,infectionSight())) for (int i=0;i<12;++i) {
            const Vec3 offset(hashf(27+i*17)*2.2f-1.1f,0,hashf(51+i*23)*2.2f-1.1f);
            sceneShader.set3f("uBaseColor",Vec3(.09f,.12f,.125f));
            sceneShader.setMat4("uModel",Mat4::translation(glass+offset)*Mat4::rotationY(hashf(39+i)*PI)*
                Mat4::scaling({.11f,.012f,.04f}));
            cubeMesh.draw();
        }
        const Vec3 carpet=routes[1].approach[1]+Vec3(0,.012f,0);
        if (nearPoint(carpet,eye,infectionSight())) {
            box(carpet,{3.20f,.018f,3.20f},{.055f,.04f,.045f});
            for (float side : {-1.f,1.f}) box(carpet+Vec3(side*1.48f,.012f,0),{.08f,.013f,3.18f},{.13f,.08f,.055f});
        }
    }
    for (int i=0;i<2;++i) {
        const int index=infectionDoorColliders[i];
        if (index<0 || index>=(int)colliders.size()) continue;
        const auto& collider=colliders[index];
        const Vec3 center=collider.center();
        if (!nearPoint(center,eye,infectionSight()+3)) continue;
        const bool closed=(collider.flags&CF_NO_PLAYER)==0;
        auto size=collider.size();
        if (closed) box(center,size,field.bracer>0 && i==infectionOpenDoor ? Vec3(.29f,.12f,.07f):Vec3(.13f,.16f,.16f));
        box(center+Vec3(0,1.12f,0),{.38f,.1f,.38f},closed?Vec3(.72f,.13f,.065f):Vec3(.12f,.72f,.29f));
        if (field.alarm==i) box(center-Vec3(0,.35f,0),{.17f,.14f,.17f},{.41f,.26f,.14f});
    }
    for (const auto& mark : field.droppedAmmo) if (mark.until>pvpm.t && nearPoint(mark.pos,eye,infectionSight()))
        box(mark.pos+Vec3(0,.12f,0),{.32f,.18f,.21f},{.47f,.43f,.24f});
    for (const auto& mark : field.blood) if (mark.until>pvpm.t && nearPoint(mark.pos,eye,infectionSight()))
        box(mark.pos,{.18f,.016f,.12f},Vec3(.33f,.035f,.032f)*clampf((mark.until-pvpm.t),0,1));
    if (field.rescueSite>=0 && field.rescueAt>0) {
        const auto pos=routes[field.rescueSite].approach[1];
        if (nearPoint(pos,eye,infectionSight()+3)) {
            const float height=clampf((field.rescueAt-pvpm.t)*.75f,0,5);
            const Vec3 floor=pos+Vec3(0,.055f+height,0);
            const Vec3 beacon=pvpm.t>=field.rescueAt?Vec3(.24f,.75f,.31f):Vec3(.78f,.36f,.08f);
            box(floor,{2.2f,.09f,2.2f},{.12f,.14f,.15f});
            for (float sign : {-1.f,1.f}) {
                const Vec3 edge=floor+Vec3(sign,0,0);
                box(edge+Vec3(0,.07f,0),{.10f,.08f,2.16f},beacon);
                box(edge+Vec3(0,.57f,-.98f),{.08f,1.f,.08f},{.26f,.29f,.31f});
                box(edge+Vec3(0,.57f,.98f),{.08f,1.f,.08f},{.26f,.29f,.31f});
                box(edge+Vec3(0,1.07f,0),{.06f,.06f,2.05f},{.26f,.29f,.31f});
            }
        }
    }
    if (infectionInfected(pvpLocalId())) return;
    const auto cue=infectionArenaCue(mapIndex,pvpm.infection.elapsed);
    const int powered=pvpm.infection.breakerSite;
    const int site=powered>=0 && pvpm.infection.breakerUntil>pvpm.t?powered:cue.active>0?cue.site:-1;
    if (site<0 || site>=count) return;
    const Vec3 lamp=routes[site].light;
    for (const auto& p : pvpm.pl) {
        if (!p.present || !p.alive || !p.connected || p.team!=INFECTION_INFECTED ||
            !nearPoint(p.pos,lamp,6.5f)) continue;
        const Vec3 body=p.pos+Vec3(0,1.15f,0);
        const Vec3 dir=normalize(body-lamp);
        float hit;
        Vec3 normal;
        if (!lineOfSight(lamp,body) || !rayWorld(body,dir,4.f,hit,normal) || std::fabs(normal.y)>.45f) continue;
        const Vec3 wall=body+dir*hit+normal*.035f;
        if (!nearPoint(wall,eye,infectionSight()) || !lineOfSight(eye,wall)) continue;
        const bool facesX=std::fabs(normal.x)>std::fabs(normal.z);
        const Vec3 side=facesX?Vec3(0,0,1):Vec3(1,0,0);
        const float scale=1+std::min(hit,3.f)*.2f;
        const auto silhouette=[&](Vec3 pos,float width,float tall){
            sceneShader.set3f("uBaseColor",Vec3(.013f,.012f,.016f));
            sceneShader.setMat4("uModel",Mat4::translation(pos)*
                Mat4::scaling(facesX?Vec3(.01f,tall*scale,width*scale):Vec3(width*scale,tall*scale,.01f)));
            sphereMesh.draw();
        };
        silhouette(wall,.46f,.89f);
        silhouette(wall+Vec3(0,.53f*scale,0),.25f,.28f);
        for (float sign : {-1.f,1.f}) {
            const float sway=.07f*std::sin(pvpm.t*6+p.id);
            silhouette(wall+side*sign*(.32f+sway)*scale,.19f,.63f);
            silhouette(wall+side*sign*.14f*scale-Vec3(0,.51f*scale,0),.19f,.69f);
        }
    }
}
