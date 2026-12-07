#include "game.h"
#include "hud_layout.h"
#include "mapdef.h"
#include "pad.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace {
float airRand(float a,float b){static unsigned seed=0x7a1b2c3d;seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return a+(b-a)*(seed&65535)/65535.f;}
std::string safeName(const std::string& value) {
    std::string out;for(unsigned char c:value)if(c>=32&&c<127&&out.size()<24)out+=(char)c;
    return out.empty()?"PLAYER":out;
}
Vec3 bombPath(const AirBomb& b,float t){
    t=clampf(t,0,b.flightTime);const float u=b.flightTime>0?t/b.flightTime:0;
    Vec3 p=b.release+b.velocity*t;
    const Vec3 correction=b.target-b.release-b.velocity*b.flightTime;
    p.x+=correction.x*u*u;p.z+=correction.z*u*u;p.y-=.5f*AIR_BOMB_GRAVITY*t*t;
    return p;
}
Vec3 continuedPath(const AirBomb& b,float t) {
    const float u=b.flightTime>0?t/b.flightTime:0;
    Vec3 p=b.release+b.velocity*t,correction=b.target-b.release-b.velocity*b.flightTime;
    p.x+=correction.x*u*u;p.z+=correction.z*u*u;p.y-=.5f*AIR_BOMB_GRAVITY*t*t;return p;
}
bool finiteAirPoint(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<100000000;}
constexpr int ALL_BOMBS=(1<<AIR_BOMB_COUNT)-1;
int countBits(int value){int n=0;for(;value;value>>=1)n+=value&1;return n;}
int gadgetFocus=0;
// Native equipment silhouettes keep the picker sharp at every resolution.
void gadgetThumbnail(HUD& hud,int type,float x,float y,float size,bool selected) {
    const float u=size/64.f;
    const Vec4 ink=selected?Vec4(.98f,.70f,.31f,1):Vec4(.79f,.86f,.83f,1);
    auto r=[&](float a,float b,float w,float h){hud.rect(x+a*u,y+b*u,w*u,h*u,ink);};
    if(type==GT_FRAG){r(21,22,24,31);r(25,14,16,9);r(36,10,5,18);r(40,8,12,4);for(int i=0;i<3;i++)hud.rect(x+24*u,y+(27+i*8)*u,18*u,2*u,Vec4(.12f,.18f,.15f,1));}
    else if(type==GT_FLASH||type==GT_SMOKE){r(23,19,19,36);r(26,12,13,7);r(39,11,8,4);hud.rect(x+23*u,y+31*u,19*u,8*u,Vec4(.22f,.36f,.29f,1));if(type==GT_SMOKE){r(12,6,11,5);r(8,12,9,4);r(4,18,8,3);}else{r(8,28,9,3);r(48,28,9,3);r(30,2,3,6);}}
    else if(type==GT_DRONE){r(25,25,14,14);r(12,29,40,5);r(29,12,5,40);r(5,5,18,5);r(41,5,18,5);r(5,54,18,5);r(41,54,18,5);r(12,8,4,48);r(48,8,4,48);}
    else if(type==GT_GUNSHIP||type==GT_AIR){r(29,4,7,53);r(8,24,49,9);r(18,47,29,5);r(14,17,5,24);r(46,17,5,24);if(type==GT_AIR){r(4,49,5,10);r(53,49,5,10);}}
    else if(type==GT_ANTIAIR){r(8,14,45,13);r(5,12,7,17);r(50,11,9,19);r(29,27,8,17);r(22,29,5,8);}
    else {r(7,17,47,9);r(25,26,10,14);r(29,39,4,18);r(15,52,16,4);r(34,52,16,4);r(40,10,12,8);}
}
}

Vec3 airBombPosition(const AirBomb& b,float age){return age>=b.impactAt?b.impact:bombPath(b,age-b.releaseAt);}
Vec3 airBombVelocity(const AirBomb& b,float age){
    const float t=clampf(age-b.releaseAt,0,b.flightTime),den=std::max(.001f,b.flightTime*b.flightTime);
    Vec3 v=b.velocity,correction=b.target-b.release-b.velocity*b.flightTime;
    v.x+=2*correction.x*t/den;v.z+=2*correction.z*t/den;v.y-=AIR_BOMB_GRAVITY*t;return v;
}
int airWarningStage(const AirStrike& s,int index){
    if(index<0||index>=AIR_BOMB_COUNT||!s.planned||s.receivedMask!=ALL_BOMBS||!s.bombs[index].valid||(s.cancelMask&(1<<index)))return AIR_IMPACTED;
    const auto& b=s.bombs[index];if(s.impactMask&(1<<index))return AIR_IMPACTED;
    return b.impactAt-s.age<=AIR_IMMINENT?AIR_IMMINENT_STAGE:s.age>=b.releaseAt?AIR_INCOMING:AIR_ACQUIRED;
}
float airNextImpact(const AirStrike& s){
    if(!s.planned)return std::max(0.f,AIR_WARNING-s.age);
    float next=1e6f;for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid&&!(s.cancelMask&(1<<i))&&s.bombs[i].impactAt>s.age)next=std::min(next,s.bombs[i].impactAt-s.age);
    return next==1e6f?0:next;
}
float airStrikeEnd(const AirStrike& s){
    if(!s.planned)return AIR_LIFETIME;if(s.receivedMask!=ALL_BOMBS)return 40;
    float end=0;for(const auto& b:s.bombs)if(b.valid)end=std::max(end,b.impactAt);return end+8;
}
float airStrikeRadius(const AirStrike& s){
    if(!s.planned)return AIR_RADIUS;float radius=0;for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid&&!(s.cancelMask&(1<<i))){Vec3 d=s.bombs[i].impact-s.pos;radius=std::max(radius,length(Vec3(d.x,0,d.z))+s.bombs[i].radius);}return radius;
}

bool Game::airPrepareStrike(AirStrike& s,const GunshipFlight& flight){
    s.planned=true;s.fresh=true;s.flight=flight.id;s.flightAge=flight.age;s.receivedMask=ALL_BOMBS;s.seq=0;
    int valid=0;
    for(int i=0;i<AIR_BOMB_COUNT;i++){
        AirBomb b;b.releaseAt=AIR_RELEASE_DELAY+i*AIR_RELEASE_SPACING;
        GunshipFlight future=flight;future.age+=b.releaseAt;future.active=true;future.depart=0;
        b.release=gunshipBombRelease(future,i);b.velocity=gunshipPlaneVelocity(future)+Vec3(0,-2.5f,0);
        const float angle=i*2.39996f;const float radius=i?AIR_CLUSTER_SPREAD:0;
        b.target=s.pos+Vec3(std::cos(angle)*radius,0,std::sin(angle)*radius);
        float floor;Vec3 normal;const Vec3 sky=b.target+Vec3(0,1200,0);
        if(!palaceAirTarget(b.target)||!airRay(sky,{0,-1,0},1600,floor,normal)||normal.y<.3f){s.bombs[i]=b;continue;}
        b.target=sky+Vec3(0,-floor+.08f,0);
        const float drop=b.release.y-b.target.y;
        if(drop<5){s.bombs[i]=b;continue;}
        b.flightTime=(b.velocity.y+std::sqrt(b.velocity.y*b.velocity.y+2*AIR_BOMB_GRAVITY*drop))/AIR_BOMB_GRAVITY;
        b.impactAt=b.releaseAt+b.flightTime;b.impact=b.target;b.normal=normal;b.valid=true;
        // Sweep the curved flight, including roofs and side walls. The visible
        // bomb and warning are bound to the same first physical collision.
        Vec3 previous=b.release;const int steps=std::max(16,(int)std::ceil(b.flightTime/.035f));
        for(int step=1;step<=steps;step++){
            const float at=b.flightTime*step/steps;const Vec3 next=bombPath(b,at),delta=next-previous;const float distance=length(delta);
            float hit;Vec3 hitNormal;
            if(distance>.0001f&&airRay(previous,delta/distance,distance+.002f,hit,hitNormal)){
                const float fraction=clampf(hit/distance,0,1);
                b.impact=previous+delta*fraction+hitNormal*.04f;b.normal=hitNormal;b.impactAt=b.releaseAt+b.flightTime*(step-1+fraction)/steps;
                break;
            }
            previous=next;
        }
        if(!palaceAirTarget(b.impact)||b.impactAt<3.25f||b.impactAt>30)b.valid=false;
        if(b.valid)valid++;s.bombs[i]=b;
    }
    return valid>0;
}

int Game::gadgetPoolSize() const {return infectionOn()||christmasOn()||rocketArenaOn()||knifeModeOn()?0:huntOn()?3:pvpEvolutionOn()?2:juggernautOn()?GT_COUNT:worldWarOn()?5:pvpOn()?9:7;}
int Game::gadgetPoolSlot(int slot) const {
    if(juggernautOn())return clampInt(slot,0,GT_COUNT-1);
    if(huntOn())return clampInt(slot,GT_FRAG,GT_SMOKE);
    if(pvpEvolutionOn())return slot==1?GT_DECOY:GT_DRONE;
    if(worldWarOn()){const int v[]={GT_FRAG,GT_SMOKE,GT_AIR,GT_GUNSHIP,GT_ANTIAIR};return v[clampInt(slot,0,4)];}
    if(!pvpOn()&&slot>=3)return slot==3?GT_AIR:slot==4?GT_GUNSHIP:slot==5?GT_ANTIAIR:GT_DSHK;
    return clampInt(slot,0,GT_DSHK);
}
// Modes with an assigned utility set expose their whole pool; the others carry a 3-gadget kit (loadoutPolicy).
int Game::gadgetSlots() const {return loadoutPolicyNow().gadgetPicker&&gadgetPoolSize()>3?3:gadgetPoolSize();}
int Game::gadgetSlot(int slot) const {
    if(!loadoutPolicyNow().gadgetPicker||gadgetPoolSize()<=3)return gadgetPoolSlot(slot);
    return gadgetPoolSlot(clampInt(gadgetKit[clampInt(slot,0,2)],0,gadgetPoolSize()-1));
}

void Game::gadgetPickOpenNow(){
    if(rocketArenaOn()||christmasOn())return;
    gadgetPickOpen=true;
    gadgetFocus=0;
    for(int i=0;i<16;i++)gadgetDraft[i]=false;
    for(int s=0;s<3;s++)if(gadgetKit[s]>=0&&gadgetKit[s]<16)gadgetDraft[gadgetKit[s]]=true;
}
void Game::gadgetPickClose(bool commit){
    if(commit){
        int n=0,pick[3];
        for(int i=0;i<gadgetPoolSize()&&i<16;i++)if(gadgetDraft[i]&&n<3)pick[n++]=i;
        if(n==3){
            for(int s=0;s<3;s++)gadgetKit[s]=pick[s];
            std::array<int,3> saved;
            for(int s=0;s<3;s++)saved[s]=gadgetPoolSlot(pick[s]);
            auto& inventory=prog::g_prof.inventory;
            armory::Loadout* custom=inventory.active>=0&&inventory.active<(int)inventory.loadouts.size()?&inventory.loadouts[inventory.active]:nullptr;
            auto& stored=custom?custom->gadgets:prog::g_prof.arsenalGadgets;
            if(stored!=saved){
                stored=saved;if(custom)armory::equipmentFromKit(*custom,custom->gadgets[0]);
                if(!prog::g_profReadOnly&&!prog::g_prof.storageReadOnly)prog::g_profDirty=true;
            }
            bool held=false;for(int s=0;s<3;s++)if(gadgetSlot(s)==grenadeType)held=true;
            if(!held)grenadeType=gadgetSlot(0);
        }
    }
    gadgetPickOpen=false;
}
bool Game::gadgetPickUpdate(){
    if(!loadoutPolicyNow().gadgetPicker||gadgetPoolSize()<=3){gadgetPickOpen=false;return false;}
    if(actPressed(ACT_GRENADE_TYPE)){
        if(gadgetPickOpen)gadgetPickClose(false);else gadgetPickOpenNow();
        pressed[g_set.key[ACT_GRENADE_TYPE]]=false;
        return true;
    }
    if(!gadgetPickOpen){
        POINT pointer;if(hwnd&&GetCursorPos(&pointer)&&ScreenToClient(hwnd,&pointer)){mu.mx=(float)pointer.x;mu.my=(float)pointer.y;}
        if(clicked&&mu.mx>=width*.5f-150*hud720((float)width,(float)height)&&mu.mx<=width*.5f+150*hud720((float)width,(float)height)&&mu.my>=height*.82f&&mu.my<=height*.89f){gadgetPickOpenNow();return true;}
        return false;
    }
    int n=0;for(int i=0;i<gadgetPoolSize()&&i<16;i++)if(gadgetDraft[i])n++;
    const int poolCount=gadgetPoolSize();
    if(pressed[VK_ESCAPE]){pressed[VK_ESCAPE]=false;gadgetPickClose(false);return true;}
    if(pressed[VK_LEFT])gadgetFocus=(gadgetFocus+poolCount-1)%poolCount;
    if(pressed[VK_RIGHT])gadgetFocus=(gadgetFocus+1)%poolCount;
    if(pressed[VK_UP])gadgetFocus=(gadgetFocus+poolCount-2)%poolCount;
    if(pressed[VK_DOWN])gadgetFocus=(gadgetFocus+2)%poolCount;
    int toggle=-1;
    for(int i=0;i<poolCount&&i<10;i++)if(pressed[i==9?'0':'1'+i])toggle=i;
    if(pressed[VK_SPACE]){toggle=gadgetFocus;pressed[VK_SPACE]=false;}
    if(toggle>=0){if(gadgetDraft[toggle])gadgetDraft[toggle]=false;else if(n<3)gadgetDraft[toggle]=true;return true;}
    if(pressed[VK_RETURN]&&n==3){pressed[VK_RETURN]=false;gadgetPickClose(true);return true;}
    if(clicked){
        POINT pt;if(hwnd&&GetCursorPos(&pt)&&ScreenToClient(hwnd,&pt)){mu.mx=(float)pt.x;mu.my=(float)pt.y;}
        const float W=(float)width,H=(float)height,ui=H/1080.f;
        const int pool=gadgetPoolSize();
        const float tw=400*ui,th=106*ui,gap=12*ui,x0=W*.5f-(tw*2+gap)*.5f,y0=H*.25f;
        for(int i=0;i<pool&&i<16;i++){
            const float x=x0+(i%2)*(tw+gap),y=y0+(i/2)*(th+gap);
            if(mu.mx>=x&&mu.mx<=x+tw&&mu.my>=y&&mu.my<=y+th){
                if(gadgetDraft[i])gadgetDraft[i]=false;else if(n<3)gadgetDraft[i]=true;
                audio.play(SND_UI_HOVER,.35f);
                return true;
            }
        }
        const int rows=(pool+1)/2;
        const float bx=W*.5f-130*ui,by=y0+rows*(th+gap)+10*ui,bw=260*ui,bh=54*ui;
        if(n==3&&mu.mx>=bx&&mu.mx<=bx+bw&&mu.my>=by&&mu.my<=by+bh){gadgetPickClose(true);return true;}
        return true;   // the modal swallows every other click: no accidental respawn
    }
    return true;
}
void Game::gadgetPickDraw(float W,float H){
    const Vec4 C_WHITE(1,1,1,1),C_DIM(.62f,.66f,.66f,1),C_ACCENT(.98f,.78f,.32f,1);
    if(!gadgetPickOpen){
        if(loadoutPolicyNow().gadgetPicker&&gadgetPoolSize()>3){
            hud.rect(W*.5f-150*hud720(W,H),H*.82f,300*hud720(W,H),H*.07f,Vec4(.06f,.09f,.08f,.97f));
            hud.centered(fontSmall,W*.5f,H*.84f,.52f*hud720(W,H),C_ACCENT,"[Y] CHANGE GADGETS");
        }
        return;
    }
    const float ui=H/1080.f,cx=W*.5f;
    int n=0;for(int i=0;i<gadgetPoolSize()&&i<16;i++)if(gadgetDraft[i])n++;
    hud.rect(0,0,W,H,Vec4(0.01f,0.02f,0.02f,0.82f));
    hud.centered(fontBig,cx,H*.10f,.9f*ui,C_WHITE,"CHOOSE YOUR GADGETS");
    hud.centered(fontSmall,cx,H*.19f,.5f*ui,C_DIM,"SELECTED "+std::to_string(n)+" / 3   |   EQUIPPED ON YOUR NEXT SPAWN");
    const int pool=gadgetPoolSize();
    const float tw=400*ui,th=106*ui,gap=12*ui,x0=cx-(tw*2+gap)*.5f,y0=H*.25f;
    for(int i=0;i<pool&&i<16;i++){
        const float x=x0+(i%2)*(tw+gap),y=y0+(i/2)*(th+gap);
        const bool on=gadgetDraft[i];
        hud.rect(x,y,tw,th,on?Vec4(.30f,.22f,.06f,.95f):Vec4(.07f,.09f,.09f,.92f));
        hud.rect(x,y+th-2*ui,tw,2*ui,on?Vec4(.98f,.78f,.32f,1):Vec4(.3f,.34f,.34f,.8f));
        gadgetThumbnail(hud,gadgetPoolSlot(i),x+18*ui,y+14*ui,76*ui,on);
        hud.text(fontSmall,x+112*ui,y+27*ui,.57f*ui,on?C_ACCENT:C_WHITE,grenadeName(gadgetPoolSlot(i)));
        hud.text(fontSmall,x+112*ui,y+61*ui,.40f*ui,C_DIM,(i==9?std::string("0"):std::to_string(i+1))+(on?"  EQUIPPED":"  SELECT"));
        if(i==gadgetFocus)hud.rect(x,y,3*ui,th,C_WHITE);
    }
    const int rows=(pool+1)/2;
    const float bx=cx-130*ui,by=y0+rows*(th+gap)+10*ui,bw=260*ui,bh=54*ui;
    hud.rect(bx,by,bw,bh,n==3?Vec4(.18f,.45f,.22f,.95f):Vec4(.12f,.14f,.14f,.9f));
    hud.centered(fontSmall,cx,by+bh*.5f-6*ui,.6f*ui,n==3?C_WHITE:C_DIM,"SAVE GADGETS");
    hud.centered(fontSmall,cx,by+bh+22*ui,.42f*ui,C_DIM,padAvailable()?"D-PAD MOVE   A SELECT   X SAVE   B CANCEL":"ARROWS MOVE   SPACE SELECT   ENTER SAVE   Y CANCEL");
}
bool Game::airAvailable() const {return !infectionOn()&&!christmasOn()&&!rocketArenaOn()&&!knifeModeOn()&&!huntOn()&&!pvpEvolutionOn()&&!(pvpOn()&&pvpm.over)&&!(gameMode==MODE_EXTRACTION&&ex.result);}
bool Game::airRay(const Vec3& origin,const Vec3& direction,float limit,float& distance,Vec3& normal) const {
    // GoldSource movement hulls seal the sky and the exterior as solid. Aerial
    // sensors and falling ordnance instead query its actual visible surfaces;
    // the existing triangle BVH excludes sky/clip brushes but retains roofs.
    if(std::strcmp(mapDef(mapIndex).key,"sirocco")==0&&ballisticWorld.ready())return ballisticWorld.ray(origin,direction,limit,distance,normal);
    return rayWorld(origin,direction,limit,distance,normal);
}
int Game::airLife(int owner) const {
    if(pvpOn()){const auto* p=pvpm.find(owner);return p?p->life:0;}
    // A Blackwater revive is not a new spawn and must never refill support.
    if(gameMode==MODE_EXTRACTION)return 1;
    if(net.active()){const auto* p=net.findById(owner);return p?p->deaths+1:0;}
    return netDeaths+1;
}
bool Game::airReserve(int owner,int life) {
    if(net.isHost()&&!throwEpoch)throwReset();
    if(!airAvailable()||(net.active()&&!net.isHost())||life<=0||life!=airLife(owner)||air.strikes.size()>=32)return false;
    if(pvpOn()){const auto* p=pvpm.find(owner);if(!p||!p->present||!p->alive||p->health<=0)return false;}
    else if(net.active()){const auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0)return false;}
    else if(player.health<=0||state!=ST_PLAY)return false;
    if(gameMode==MODE_EXTRACTION&&!extractionActive(owner))return false;
    auto it=air.spentLife.find(owner);if(it!=air.spentLife.end()&&it->second>=life)return false;
    air.spentLife[owner]=life;return true;
}
void Game::airBegin(const Grenade& g,float age) {
    if(!airAvailable()||air.strikes.size()>=32)return;
    const int id=g.throwId?g.throwId:throwNext++;
    for(const auto& s:air.strikes)if(s.id==id)return;
    AirStrike s;s.id=id;s.owner=g.throwOwner?g.throwOwner:(net.active()?net.myId():pvpOn()?pvpLocalId():1);
    s.life=g.airLife;s.team=g.throwTeam;s.pos=g.pos;s.age=age;s.ww2=worldWarOn();
    // A marker that times out after falling out of bounds still resolves to a
    // physical surface. Roofs remain roofs; never teleport it through a ceiling.
    float hit;Vec3 normal;
    if(airRay(s.pos+Vec3(0,.15f,0),{0,-1,0},100,hit,normal))s.pos.y+=.15f-hit+.08f;
    if(!palaceAirTarget(s.pos)) {
        if(s.owner==gunshipLocalId()&&age<AIR_WARNING)addFeed("AIR SUPPORT / TARGET OUTSIDE BATTLEFIELD",{1,.65f,.25f});
        return;
    }
    s.name=playerName;
    if(pvpOn()){if(const auto* p=pvpm.find(s.owner)){s.team=p->team;s.name=p->name;}}
    else if(const auto* p=net.findById(s.owner)){s.team=p->team;s.name=p->name;}
    s.name=safeName(s.name);air.strikes.push_back(s);throwDead[id]|=8;
    if(age<AIR_WARNING){audio.playAt(SND_WAVE_START,s.pos,cameraPos(),cameraRight(),.55f,1.35f);addFeed("AIR SUPPORT / "+s.name+" / PURPLE SMOKE",{.8f,.45f,1});}
}

bool Game::airExposed(const AirStrike& s,const Vec3& feet,const AirBomb* bomb) const {
    if(s.planned&&!bomb){for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid&&!(s.cancelMask&(1<<i))&&airExposed(s,feet,&s.bombs[i]))return true;return false;}
    const Vec3 impact=bomb?bomb->impact:s.pos;const float radius=bomb?bomb->radius:AIR_RADIUS;
    if(!palaceAirTarget(impact)||!palaceAirTarget(feet))return false;
    const float dx=feet.x-impact.x,dz=feet.z-impact.z;
    if(dx*dx+dz*dz>radius*radius||std::fabs(feet.y-impact.y)>8)return false;
    float hit;Vec3 normal;
    // Solid roofs give real cover. Smoke is not solid cover and must not
    // cancel its own strike (lineOfSight intentionally includes smoke).
    if(airRay(feet+Vec3(0,1.75f,0),{0,1,0},160,hit,normal))return false;
    if(bomb){const Vec3 from=impact+bomb->normal*.25f,to=feet+Vec3(0,1.0f,0),delta=to-from;const float distance=length(delta);if(distance>.15f&&airRay(from,delta/distance,distance-.1f,hit,normal))return false;}
    return true;
}
void Game::airDamage(AirStrike& s,const AirBomb* bomb) {
    if(net.active()&&!net.isHost())return;
    if(s.planned&&!bomb)return; // Planned ordnance deals damage only at an actual impact.
    const float scale=s.gunship?GUNSHIP_DAMAGE_SCALE:1.f;
    auto power=[&](const Vec3& feet){if(!bomb)return 1.f;const Vec3 d=feet-bomb->impact;const float u=length(Vec3(d.x,0,d.z))/bomb->radius;return 1.f-.75f*clampf((u-.75f)/.25f,0,1);};
    auto playerDamage=[&](const Vec3& at){return 95.f*scale*power(at);};
    const Vec3 impact=bomb?bomb->impact:s.pos;
    const int weapon=s.gunship?GUNSHIP_WEAPON:AIR_WEAPON;
    if(pvpOn()) {
        for(auto& p:pvpm.pl)if(p.present&&p.alive&&p.health>0) {
            auto key=std::make_pair(p.id,p.life);
            if(s.hit.count(key)||!airExposed(s,p.pos,bomb))continue;
            // Retain the original side after a disconnect. Never convert a
            // departing teammate's marker into unowned friendly-fire damage.
            if(!s.gunship&&p.id!=s.owner&&pvpm.teamMode()&&p.team==s.team)continue;
            int owner=pvpm.find(s.owner)?s.owner:-1;
            if(pvpDamage(owner,p.id,playerDamage(p.pos),false,impact,weapon))s.hit.insert(key);
        }
        return;
    }
    const bool saved=creditKill;creditKill=s.owner==(net.active()?net.myId():1);
    hfx.shooter=s.name;hfx.srcTag=s.gunship?"C130 GUNSHIP":"AIR SUPPORT";hfx.shooterWeapon=-1;
    for(size_t i=0;i<enemies.size();i++) {
        auto& e=enemies[i];if(!e.alive||!airExposed(s,e.pos,bomb))continue;
        // Every spawned AI has a stable spawn ID; do not key by a reusable vector slot.
        auto key=std::make_pair(-1-e.netId,0);if(s.hit.count(key))continue;
        s.hit.insert(key);damageEnemy(e,.95f*scale*e.maxHealth*power(e.pos),false,e.pos+Vec3(0,1,0),false,weapon);
        if(!e.alive&&!creditKill&&net.isHost()){
            if(auto* owner=net.findById(s.owner)){owner->kills++;net.sendThrowable("TK "+std::to_string(throwEpoch)+" "+std::to_string(e.netId),true,s.owner);}
            if(e.creature<0)kills++; // Extraction already counts its shared campaign kills.
        }
    }
    creditKill=saved;hfx.srcTag=nullptr;hfx.shooter.clear();hfx.shooterWeapon=-1;
    // Purple support protects co-op teammates; C130 explicitly damages every exposed player.
    if(net.active()) {
        for(const auto& p:net.players())if(p.alive&&(s.gunship||net.blastEligible(s.owner,p.id,s.team))) {
            Vec3 at=p.local?player.pos:Vec3(p.x,p.y,p.z);auto key=std::make_pair(p.id,airLife(p.id));
            if(!s.hit.count(key)&&airExposed(s,at,bomb)){s.hit.insert(key);if(s.gunship)net.damageClient(p.id,playerDamage(at),impact.x,impact.z);else net.blastHit(s.owner,p.id,playerDamage(at),impact.x,impact.z,s.team,weapon);}
        }
    } else if(player.health>0&&airExposed(s,player.pos,bomb)) {
        auto key=std::make_pair(1,airLife(1));if(!s.hit.count(key)){s.hit.insert(key);damagePlayer(playerDamage(player.pos),impact);}
    }
}

void Game::airUpdate(float dt) {
    if(!std::isfinite(dt)||dt<0)return;
    if(!airAvailable()){air.strikes.clear();return;}
    air.syncT+=dt;
    bool changed=false;
    for(auto& s:air.strikes) {
        if(s.fresh)s.fresh=false;else s.age+=std::min(dt,.1f);s.puff+=dt;
        const bool markerActive=s.gunship?s.impactMask==0:s.age<AIR_WARNING+AIR_BARRAGE;
        if(markerActive&&s.puff>=(s.gunship?.14f:.09f)&&fxRoom(48)) {
            s.puff=0;
            for(int i=0;i<(s.gunship?1:3);i++) {
                Particle p;p.pos=s.pos+Vec3(airRand(-.5f,.5f),.25f,airRand(-.5f,.5f));
                p.vel={airRand(-.8f,.8f),airRand(1.1f,2.2f),airRand(-.8f,.8f)};
                p.color=s.gunship?Vec3(.48f,.04f,.025f):Vec3(.48f,.08f,.64f);p.life=p.maxLife=3.5f;p.size0=.7f;p.size1=s.gunship?2.4f:3.5f;p.alpha=s.gunship?.30f:.6f;p.additive=0;p.texKind=3;p.drag=.25f;
                fx.ps.push_back(p);
            }
        }
        if(s.planned){
            if(s.receivedMask!=ALL_BOMBS)continue;
            const bool authority=!net.active()||net.isHost();
            const auto flight=gunship.flights.find(s.owner);
            for(int i=0;i<AIR_BOMB_COUNT;i++){
                const int bit=1<<i;auto& b=s.bombs[i];if(!b.valid||(s.cancelMask&bit)||b.revision<s.requiredRevisions[i])continue;
                if(authority&&!(s.releaseMask&bit)&&flight!=gunship.flights.end()&&flight->second.id==s.flight&&flight->second.destroyed){s.cancelMask|=bit;changed=true;continue;}
                if(s.age>=b.releaseAt&&!(s.releaseMask&bit)){s.releaseMask|=bit;airBombCue(s,b,i,false);}
                if(s.age>=b.impactAt-AIR_IMMINENT&&s.age<b.impactAt&&!(s.incomingMask&bit)){s.incomingMask|=bit;airBombCue(s,b,i,true);}
                // The train can enter a tunnel after the release plan was sent.
                // Sweep this flight step against the same moving ceiling used
                // by the renderer, and publish a revised authoritative impact.
                if(authority&&mapIndex==trainMapId()&&s.age>b.releaseAt&&s.age<b.impactAt&&!(s.impactMask&bit)&&b.revision<8){
                    const float begin=std::max(0.f,s.age-b.releaseAt-std::min(dt,.1f));
                    const Vec3 from=continuedPath(b,begin),to=continuedPath(b,s.age-b.releaseAt),delta=to-from;
                    const float distance=length(delta);float hit;Vec3 normal;
                    if(distance>.001f&&trainEnvironmentRay(from,delta/distance,distance+.001f,hit,normal)){
                        b.impact=from+delta*(hit/distance)+normal*.04f;b.normal=normal;
                        b.impactAt=b.releaseAt+begin+(s.age-b.releaseAt-begin)*clampf(hit/distance,0,1);
                        ++b.revision;s.requiredRevisions[i]=b.revision;s.plansDirty=true;changed=true;
                    }
                }
                if(authority&&s.age>=b.impactAt&&!(s.impactMask&bit)){
                    // A prior bomb may have removed this surface. Continue the
                    // existing flight through the hole, preserving velocity.
                    float surface;Vec3 surfaceNormal;
                    if((palaceOn()||mapIndex==trainMapId())&&b.revision<8&&!airRay(b.impact+b.normal*.16f,-b.normal,.34f,surface,surfaceNormal)) {
                        AirBomb next=b;bool found=false;float start=std::max(0.f,b.impactAt-b.releaseAt-.035f);
                        Vec3 previous=continuedPath(b,start);
                        for(float t=start+.025f;t<20.f;t+=.025f) {
                            Vec3 point=continuedPath(b,t),delta=point-previous;float lengthStep=length(delta),hit;Vec3 normal;
                            if(lengthStep>.0001f&&airRay(previous,delta/lengthStep,lengthStep+.001f,hit,normal)) {
                                float impactTime=t-.025f+.025f*clampf(hit/lengthStep,0,1);
                                next.flightTime=std::max(b.flightTime,impactTime);next.target=continuedPath(b,next.flightTime);
                                next.impact=previous+delta*(hit/lengthStep)+normal*.04f;next.normal=normal;next.impactAt=b.releaseAt+impactTime;
                                next.revision=b.revision+1;found=palaceAirTarget(next.impact);break;
                            }
                            previous=point;if(point.y< -10)break;
                        }
                        if(found){b=next;s.requiredRevisions[i]=b.revision;s.plansDirty=true;}
                        else s.cancelMask|=bit;
                        changed=true;continue;
                    }
                    s.impactMask|=bit;airDamage(s,&b);palaceBlast(b.impact,b.radius);
                    structureBlast(b.impact,b.radius,95.f*(s.gunship?GUNSHIP_DAMAGE_SCALE:1.f),s.owner,s.gunship?GUNSHIP_WEAPON:AIR_WEAPON);changed=true;
                }
                // Clients wait for the host's impact bit. Predicted visual age
                // can never create damage or duplicate an acknowledged blast.
                if((s.impactMask&bit)&&!(s.presentedMask&bit)){s.presentedMask|=bit;airBombImpact(s,b,i,std::max(0.f,s.age-b.impactAt));}
            }
            s.impacts=countBits(s.impactMask);continue;
        }
        if(!s.flyby&&s.age>=AIR_WARNING-1.5f){s.flyby=true;audio.playAt(SND_EX_ROTORS,s.pos+Vec3(0,12,0),cameraPos(),cameraRight(),.65f,s.ww2?.8f:1.3f);}
        for(;s.impacts<7&&s.age>=AIR_WARNING+s.impacts*.34f;s.impacts++) {
            // Destruction changes the first surface. Clients must present the
            // host's actual impact, never recast against a newer local roof.
            if((palaceOn()||mapIndex==trainMapId())&&net.active()&&!net.isHost())continue;
            const float a=s.impacts*2.39996f,r=s.impacts?2.5f+(s.impacts%3)*2.1f:0;
            Vec3 at=s.pos+Vec3(std::cos(a)*r,0,std::sin(a)*r);float hit;Vec3 normal;
            if(!palaceAirTarget(at))continue;
            Vec3 above=at+Vec3(0,90,0);
            if(airRay(above,{0,-1,0},100,hit,normal))at=above+Vec3(0,-hit+.12f,0);
            else if(mapIndex==trainMapId())continue; // Ordnance missing the moving hull falls away.
            if(palaceOn()||mapIndex==trainMapId()) {
                AirBomb impact;impact.impact=at;impact.normal=normal;impact.radius=AIR_RADIUS;impact.valid=true;
                airDamage(s,&impact); // Existing roofs protect against this impact.
            }
            palaceBlast(at,5.5f); // Gameplay must not depend on the particle budget.
            structureBlast(at,5.5f,95.f,s.owner,AIR_WEAPON);
            if((palaceOn()||mapIndex==trainMapId())&&net.isHost()) {
                std::ostringstream impact;impact<<std::fixed<<std::setprecision(3)<<"TU "<<throwEpoch<<' '<<s.id<<' '<<s.impacts<<' '<<at.x<<' '<<at.y<<' '<<at.z;
                net.sendThrowable(impact.str(),true);
            }
            if(fxRoom(100))explodeFx(at,5.5f);else combatBlast(at,5.5f);
            audio.playAt(SND_EXPLOSION,at,cameraPos(),cameraRight(),.9f,.75f+.04f*s.impacts);
            audio.playAt(SND_EXPLODE_TAIL,at,cameraPos(),cameraRight(),.5f,.8f);
            LightFx light;light.pos=at+Vec3(0,1,0);light.color={1,.43f,.12f};light.radius=14;light.t=light.maxT=.3f;lightFx.push_back(light);
        }
        if(!palaceOn()&&mapIndex!=trainMapId()&&s.age>=AIR_WARNING&&s.age<AIR_WARNING+AIR_BARRAGE)airDamage(s);
    }
    // A reliable plan may arrive before/after its aircraft snapshot. Reconcile
    // the shared flight clock while releasing; rendering and AA use this same
    // state, rather than a visually corrected aircraft with a different hitbox.
    for(auto& flight:gunship.flights)if(!flight.second.destroyed){
        const AirStrike* pending=nullptr;
        for(const auto& s:air.strikes)if(s.planned&&s.owner==flight.first&&s.flight==flight.second.id&&s.receivedMask==ALL_BOMBS)
            for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid&&!(s.cancelMask&(1<<i))&&s.age<=s.bombs[i].releaseAt&&(!pending||s.id>pending->id))pending=&s;
        if(pending){flight.second.age=pending->flightAge+pending->age;flight.second.depart=0;}
    }
    if(changed&&net.isHost())airSync(true);
    air.strikes.erase(std::remove_if(air.strikes.begin(),air.strikes.end(),[](const AirStrike& s){return s.age>=airStrikeEnd(s);}),air.strikes.end());
    for(auto it=air.spentLife.begin();it!=air.spentLife.end();) {
        if(net.active()&&!net.findById(it->first))it=air.spentLife.erase(it);else ++it;
    }
}
void Game::airSync(bool reliable,bool includePlans) {
    if(!net.active()||!net.isHost())return;
    if(!reliable&&air.syncT<.25f)return;air.syncT=0;
    for(auto& s:air.strikes) {
        // Geometry is sent on authorization, roof correction and observer join.
        // Ordinary impact/cancel acknowledgements need only the compact header.
        const bool sendPlans=s.planned&&(includePlans||s.seq==0||s.plansDirty);
        std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"TX "<<throwEpoch<<' '<<s.id<<' '<<s.owner<<' '<<s.team<<' '<<s.life<<' '<<s.age<<' '<<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<((s.ww2?1:0)|(s.gunship?2:0))<<' '<<std::quoted(s.name);
        if(s.planned){out<<' '<<++s.seq<<' '<<s.flight<<' '<<s.flightAge<<' '<<s.impactMask<<' '<<s.cancelMask;for(const auto& b:s.bombs)out<<' '<<b.revision;}
        net.sendThrowable(out.str(),reliable||sendPlans);
        if(sendPlans)for(int i=0;i<AIR_BOMB_COUNT;i++){
            const auto& b=s.bombs[i];std::ostringstream plan;plan<<std::fixed<<std::setprecision(4)<<(b.revision?"TQ ":"TP ")<<throwEpoch<<' '<<s.id<<' '<<s.flight<<' '<<i;
            if(b.revision)plan<<' '<<b.revision;plan<<' '<<(b.valid?1:0);
            for(const Vec3* p:{&b.release,&b.velocity,&b.target,&b.impact,&b.normal})plan<<' '<<p->x<<' '<<p->y<<' '<<p->z;
            plan<<' '<<b.releaseAt<<' '<<b.flightTime<<' '<<b.impactAt<<' '<<b.radius;net.sendThrowable(plan.str(),true);
        }
        s.plansDirty=false;
    }
}
bool Game::airRead(const std::string& line) {
    if(line.rfind("TU ",0)==0) {
        std::istringstream in(line.substr(3));int epoch,id,index;Vec3 at;std::string extra;
        if((!palaceOn()&&mapIndex!=trainMapId())||!(in>>epoch>>id>>index>>at.x>>at.y>>at.z)||in>>extra||epoch!=throwEpoch||id<1||id>10000000||index<0||index>=7||!finiteAirPoint(at)||!palaceAirTarget(at))return false;
        for(auto& s:air.strikes)if(s.id==id) {
            if(s.planned||(s.presentedMask&(1<<index)))return false;
            s.presentedMask|=1<<index;
            if(s.age>AIR_WARNING+index*.34f+1.f)return true;
            if(fxRoom(100))explodeFx(at,5.5f);else combatBlast(at,5.5f);
            audio.playAt(SND_EXPLOSION,at,cameraPos(),cameraRight(),.9f,.75f+.04f*index);
            audio.playAt(SND_EXPLODE_TAIL,at,cameraPos(),cameraRight(),.5f,.8f);
            LightFx light;light.pos=at+Vec3(0,1,0);light.color={1,.43f,.12f};light.radius=14;light.t=light.maxT=.3f;lightFx.push_back(light);
            return true;
        }
        return false;
    }
    if(!airAvailable()||!net.active()||net.isHost()||line.size()>700)return false;
    if(line.rfind("TK ",0)==0) {
        std::istringstream ack(line.substr(3));int epoch,id;std::string extra;
        if(!(ack>>epoch>>id)||ack>>extra||epoch!=throwEpoch||id<=0||id>10000000||!air.creditedEnemies.insert(id).second)return false;
        netKills++;hudFxHitmarker(false,true);hudFxHitConfirm(false,true,false);
        while(air.creditedEnemies.size()>1024)air.creditedEnemies.erase(air.creditedEnemies.begin());
        return true;
    }
    if(line.rfind("TP ",0)==0||line.rfind("TQ ",0)==0){
        std::istringstream in(line.substr(3));int epoch,id,flight,index,valid;AirBomb b;std::string extra;
        if(!(in>>epoch>>id>>flight>>index))return false;
        if(line[1]=='Q'&&(!(in>>b.revision)||b.revision<1||b.revision>8))return false;
        if(!(in>>valid)||epoch!=throwEpoch||id<1||id>10000000||flight<1||flight>10000000||index<0||index>=AIR_BOMB_COUNT||(valid!=0&&valid!=1))return false;
        for(Vec3* p:{&b.release,&b.velocity,&b.target,&b.impact,&b.normal})if(!(in>>p->x>>p->y>>p->z)||!finiteAirPoint(*p))return false;
        if(!(in>>b.releaseAt>>b.flightTime>>b.impactAt>>b.radius)||in>>extra||!std::isfinite(b.releaseAt+b.flightTime+b.impactAt+b.radius)||b.releaseAt<.5f||b.releaseAt>2||b.flightTime<0||b.flightTime>20||b.impactAt<0||b.impactAt>30||std::fabs(b.radius-AIR_BOMB_RADIUS)>.01f)return false;
        b.valid=valid!=0;
        if(b.valid&&(b.flightTime<.1f||b.impactAt<b.releaseAt||b.impactAt>b.releaseAt+b.flightTime+.01f||length(b.normal)<.9f||length(b.normal)>1.1f||length(b.velocity)>100||length(bombPath(b,b.impactAt-b.releaseAt)-b.impact)>.3f))return false;
        for(auto& s:air.strikes)if(s.id==id){
            if(!s.planned||s.flight!=flight||((s.receivedMask&(1<<index))&&b.revision<=s.bombs[index].revision))return false;
            s.bombs[index]=b;s.receivedMask|=1<<index;
            bool complete=s.receivedMask==ALL_BOMBS;for(int i=0;i<AIR_BOMB_COUNT;i++)complete&=s.bombs[i].revision>=s.requiredRevisions[i];
            if(complete){
                // A delayed initial plan reconstructs the current warning and
                // aftermath without replaying historical release/impact sounds.
                for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid){
                    if(s.age>=s.bombs[i].releaseAt)s.releaseMask|=1<<i;
                    if(s.age>=s.bombs[i].impactAt-AIR_IMMINENT)s.incomingMask|=1<<i;
                    if(s.age>=s.bombs[i].impactAt||(s.impactMask&(1<<i)))s.presentedMask|=1<<i;
                    if((s.impactMask&(1<<i))&&!(s.cancelMask&(1<<i)))airBombImpact(s,s.bombs[i],i,std::max(.55f,s.age-s.bombs[i].impactAt));
                }
            }
            return true;
        }
        return false;
    }
    std::istringstream in(line);std::string tag,extra;int epoch,era;AirStrike s;
    if(!(in>>tag>>epoch>>s.id>>s.owner>>s.team>>s.life>>s.age>>s.pos.x>>s.pos.y>>s.pos.z>>era>>std::quoted(s.name))||tag!="TX"||epoch!=throwEpoch||s.id<=0||s.id>10000000||s.owner<=0||s.team< -1||s.team>1||s.life<1||s.life>10000000||(era<0||era>3)||!std::isfinite(s.age+s.pos.x+s.pos.y+s.pos.z)||s.age<0||s.age>=((era&2)?40:AIR_LIFETIME)||!finiteAirPoint(s.pos)||s.name!=safeName(s.name))return false;
    s.ww2=(era&1)!=0;s.gunship=(era&2)!=0;
    if(s.gunship){
        if(!(in>>s.seq>>s.flight>>s.flightAge>>s.impactMask>>s.cancelMask)||s.seq<1||s.seq>10000000||s.flight<1||s.flight>10000000||!std::isfinite(s.flightAge)||s.flightAge<0||s.flightAge>GUNSHIP_DURATION||s.impactMask<0||s.impactMask>ALL_BOMBS||s.cancelMask<0||s.cancelMask>ALL_BOMBS||(s.impactMask&s.cancelMask))return false;
        in>>std::ws;if(!in.eof())for(auto& revision:s.requiredRevisions)if(!(in>>revision)||revision<0||revision>8)return false;
        s.planned=true;s.presentedMask=s.impactMask;
    }
    if(in>>extra)return false;
    if(!palaceAirTarget(s.pos))return false;
    for(auto& current:air.strikes)if(current.id==s.id){
        if(current.planned){
            if(!s.planned||s.seq<=current.seq||s.owner!=current.owner||s.life!=current.life||s.flight!=current.flight||s.team!=current.team||length(current.pos-s.pos)>.02f||(current.cancelMask&s.impactMask)||(current.impactMask&s.cancelMask))return false;
            const int newlyConfirmed=s.impactMask&~current.impactMask;
            for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.requiredRevisions[i]<current.requiredRevisions[i])return false;
            current.requiredRevisions=s.requiredRevisions;current.seq=s.seq;current.impactMask|=s.impactMask;current.cancelMask|=s.cancelMask;current.age=std::max(current.age,s.age);
            if(current.receivedMask==ALL_BOMBS)for(int i=0;i<AIR_BOMB_COUNT;i++)if((newlyConfirmed&current.presentedMask&(1<<i))&&current.bombs[i].valid&&current.bombs[i].revision>=current.requiredRevisions[i])airBombImpact(current,current.bombs[i],i,std::max(.55f,current.age-current.bombs[i].impactAt));
            return true;
        }
        if(s.planned)return false;
        current.age=std::max(current.age,s.age);current.pos=s.pos;current.owner=s.owner;current.team=s.team;current.life=s.life;current.name=s.name;current.ww2=s.ww2;current.gunship=s.gunship;return true;
    }
    if(throwDead[s.id]&8)return false; // finished strikes cannot be resurrected by a delayed snapshot
    throwDead[s.id]|=9;
    // A late observer sees current smoke/aircraft, never a replay of old impacts.
    s.impacts=s.planned?countBits(s.impactMask):s.age<AIR_WARNING?0:std::min(7,1+(int)((s.age-AIR_WARNING)/.34f));
    s.flyby=s.age>=AIR_WARNING-1.5f;
    if(air.strikes.size()>=32)return false;
    air.strikes.push_back(s);return true;
}
