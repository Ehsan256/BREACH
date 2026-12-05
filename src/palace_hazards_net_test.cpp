#include "game.h"
#include "wooden_palace.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>

int runPalaceHazardNetTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[palacenet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& l=*late;bool lateJoined=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&l}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const int map=woodenPalaceMapId();check("authored palace exists",map>=0);if(map<0){cleanup();return fail;}
    for(auto* g:{&h,&c,&l}) {
        g->mapIndex=map;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();g->net.setPreferredTeam(0);
    }
    h.playerName="POWDER_TARGET";c.playerName="POWDER_SHOOTER";l.playerName="LATE_OBSERVER";
    constexpr int port=25979;
    check("hazards bind an actual host UDP session",h.net.host(port,false,map,h.playerName.c_str()));
    if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());DWORD end=GetTickCount()+700;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);
    check("remote participant joins same chosen team",c.net.status()==NET_READY&&h.net.myTeam()==c.net.myTeam());
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    h.pvpStart(PVP_TDM);
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(lateJoined){l.frameTime=dt;l.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(100);};
    auto publish=[&](){for(auto* g:{&h,&c}){g->player.vel={};g->player.onGround=true;g->netPushLocal();}drain(250);};
    drain(650);advance(2.3f);
    const int cid=c.net.myId(),hid=h.net.myId();
    check("both peers adopt same hazard epoch and static prop roster",c.pvpOn()&&c.throwEpoch==h.throwEpoch&&c.throwEpoch>0&&h.palaceHazards.items.size()==28&&c.palaceHazards.items.size()==28);
    if(!c.pvpOn()||c.throwEpoch!=h.throwEpoch){cleanup();return fail;}
    int keg=-1,trap=-1;Vec3 shooter,target;
    // Find real map geometry clearance instead of assuming a barrel's neighbor
    // is free of a wall, pillar or incidental cover.
    for(int i=0;i<(int)h.palaceHazards.items.size()&&keg<0;i++) {
        const auto& prop=h.palaceHazards.items[i];if(prop.kind||std::fabs(prop.pos.y)>.1f)continue;
        const Vec3 at=prop.pos+Vec3(0,.65f,0);
        for(int a=0;a<16&&keg<0;a++)for(int b=0;b<16&&keg<0;b++) {
            float aa=a*2*PI/16,bb=b*2*PI/16;
            Vec3 from=prop.pos+Vec3(std::cos(aa)*8,0,std::sin(aa)*8),victim=prop.pos+Vec3(std::cos(bb)*3.6f,0,std::sin(bb)*3.6f);
            if(h.circleBlocked(from.x,from.z,0,.4f,1.9f,0)||h.circleBlocked(victim.x,victim.z,0,.4f,1.9f,0)||length(from-victim)<5)continue;
            Vec3 eye=from+Vec3(0,1.6f,0),dir=normalize(at-eye);float hit=WEAPONS[W_M4].range;Vec3 n;
            h.rayBallistic(eye,dir,WEAPONS[W_M4].range,hit,n);float propT=0;
            if(h.palaceRay(eye,dir,hit,propT)!=i||!h.lineOfSight(at,victim+Vec3(0,.9f,0)))continue;
            float tNear=0,tFar=0;if(rayAABB(eye,dir,{victim+Vec3(-.4f,0,-.4f),victim+Vec3(.4f,1.9f,.4f)},tNear,tFar)&&tNear>0&&tNear<propT)continue;
            keg=i;shooter=from;target=victim;
        }
    }
    for(int i=0;i<(int)h.palaceHazards.items.size();i++)if(h.palaceHazards.items[i].kind&&std::fabs(h.palaceHazards.items[i].pos.y)<.1f&&!h.circleBlocked(h.palaceHazards.items[i].pos.x,h.palaceHazards.items[i].pos.z,0,.4f,1.9f,0)){trap=i;break;}
    check("actual map supplies a clear powder-keg firing lane and reachable pressure plate",keg>=0&&trap>=0);
    if(keg<0||trap<0){cleanup();return fail;}
    h.player.pos=target;c.player.pos=shooter;c.curWeapon=W_M4;c.weapons[W_M4]=WeaponState();c.weapons[W_M4].mag=30;c.weapons[W_M4].reserve=120;
    auto aim=[&](){Vec3 dir=normalize(h.palaceHazards.items[keg].pos+Vec3(0,.65f,0)-c.cameraPos());c.player.yaw=std::atan2(-dir.x,-dir.z);c.player.pitch=std::asin(clampf(dir.y,-1,1));c.player.recoilPitch=c.player.recoilYaw=0;c.adsT=1;c.aiming=true;c.bloom=0;};
    aim();publish();
    const Vec3 origin=c.cameraPos(),direction=normalize(h.palaceHazards.items[keg].pos+Vec3(0,.65f,0)-origin);
    auto request=[&](int serial,int epoch,int life,int weapon=W_M4){std::ostringstream out;out<<std::fixed<<std::setprecision(5)<<"WR "<<epoch<<' '<<life<<' '<<serial<<' '<<keg<<' '<<weapon<<' '<<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;return out.str();};
    const float initial=h.palaceHazards.items[keg].health;const int mag=c.weapons[W_M4].mag;
    c.tryFire();drain(300);
    check("real remote rifle input spends one cartridge and damages host keg",c.weapons[W_M4].mag==mag-1&&h.palaceHazards.items[keg].health<initial&&h.palaceHazards.items[keg].health>0);
    const int accepted=h.palaceHazards.requests[cid];const float after=h.palaceHazards.items[keg].health;
    c.net.sendThrowable(request(accepted,c.throwEpoch,c.airLife(cid)),true);
    c.net.sendThrowable(request(accepted+1,c.throwEpoch,c.airLife(cid)),true);drain(180);
    check("duplicate and impossible rapid-fire requests cannot damage keg twice",h.palaceHazards.items[keg].health==after&&h.palaceHazards.requests[cid]==accepted);
    c.net.sendThrowable(request(accepted+1,c.throwEpoch-1,c.airLife(cid)),true);
    c.net.sendThrowable(request(accepted+1,c.throwEpoch,c.airLife(cid)-1),true);
    c.net.sendThrowable(request(accepted+1,c.throwEpoch,c.airLife(cid),W_DEAGLE),true);drain(180);
    check("stale epoch stale life and false held weapon requests are rejected",h.palaceHazards.items[keg].health==after&&h.palaceHazards.requests[cid]==accepted);
    const std::string forged="WX "+std::to_string(c.throwEpoch)+" "+std::to_string(keg)+" 999";
    check("client and host reject a peer-authored detonation snapshot",!h.palaceRead(cid,forged)&&!c.palaceRead(cid,forged)&&!h.palaceHazards.items[keg].spent);
    c.net.sendThrowable(forged,true);drain(120);check("normal client transport cannot broadcast a forged hazard detonation",!h.palaceHazards.items[keg].spent&&!c.palaceHazards.items[keg].spent);
    advance(.13f);aim();publish();c.tryFire();drain(250);
    check("second real rifle shot arms one replicated delayed powder explosion",h.palaceHazards.items[keg].health==0&&h.palaceHazards.items[keg].fuse>0&&c.palaceHazards.items[keg].fuse>0&&!h.palaceHazards.items[keg].spent);
    const float targetBefore=h.player.health;advance(1.f);
    check("host powder explosion damages nearby teammate and synchronizes health",h.palaceHazards.items[keg].spent&&c.palaceHazards.items[keg].spent&&h.player.health<targetBefore&&c.pvpm.find(hid)&&std::fabs(c.pvpm.find(hid)->health-h.player.health)<.01f);
    check("remote presentation executes once while shooter outside radius remains safe",c.palaceHazards.items[keg].presented&&c.player.health==100);
    const float hpAfter=h.player.health;const int seq=h.palaceHazards.items[keg].seq;
    std::string replay="WX "+std::to_string(c.throwEpoch)+" "+std::to_string(keg)+" "+std::to_string(seq);
    check("replayed authoritative detonation is ignored by its receiver",!c.palaceRead(0,replay));
    h.net.sendThrowable(replay,true);drain(150);check("repeated transport delivery cannot repeat damage or presentation",h.player.health==hpAfter&&h.palaceHazards.items[keg].seq==seq&&c.palaceHazards.items[keg].seq==seq);

    // A real remote body presses the plate through ordinary replicated movement.
    h.player.pos={-88,0,0};c.player.pos=h.palaceHazards.items[trap].pos;publish();advance(.1f);
    check("remote feet trigger one host-owned pressure fuse with a warning window",h.palaceHazards.items[trap].fuse>1.f&&c.palaceHazards.items[trap].fuse>=0&&!h.palaceHazards.items[trap].spent);
    const float runnerBefore=c.player.health;advance(1.25f);
    check("pressure blast applies authoritative remote health loss and visible feedback",h.palaceHazards.items[trap].spent&&c.palaceHazards.items[trap].spent&&c.player.health<runnerBefore&&c.player.damageFlash>0&&std::fabs(h.pvpm.find(cid)->health-c.player.health)<.01f);
    const int pressureSeq=h.palaceHazards.items[trap].seq;advance(.2f);
    check("standing on spent pressure trap cannot farm repeated explosions",h.palaceHazards.items[trap].seq==pressureSeq&&c.palaceHazards.items[trap].presented);

    lateJoined=true;l.net.beginJoin(port,"127.0.0.1",l.playerName.c_str());drain(850);advance(.6f);
    check("late observer receives both spent hazards without replaying historical blasts",l.net.status()==NET_READY&&l.pvpOn()&&l.throwEpoch==h.throwEpoch&&l.palaceHazards.items[keg].spent&&l.palaceHazards.items[trap].spent&&!l.palaceHazards.items[keg].presented&&!l.palaceHazards.items[trap].presented&&l.player.health==100);
    const int epoch=h.throwEpoch;h.pvpStart(PVP_TDM);drain(700);advance(.6f);
    check("fresh match resets hazards and publishes new epoch to every participant",h.throwEpoch>epoch&&c.throwEpoch==h.throwEpoch&&l.throwEpoch==h.throwEpoch&&!h.palaceHazards.items[keg].spent&&!c.palaceHazards.items[keg].spent&&!l.palaceHazards.items[keg].spent&&h.palaceHazards.items[keg].health==45&&h.palaceHazards.items[trap].fuse<0&&c.palaceHazards.items[trap].fuse<0);
    h.net.sendThrowable(replay,true);drain(140);check("old-epoch detonation cannot destroy restored prop",!c.palaceHazards.items[keg].spent&&!l.palaceHazards.items[keg].spent);
    cleanup();logLine("[palacenet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
