#include "game.h"
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>

int runPalaceStructureNetTests(Game&) {
    int pass=0,fail=0;auto check=[&](const char* text,bool ok){(ok?pass:fail)++;logLine("[structurenet] %s %s",ok?"PASS":"FAIL",text);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& l=*late;bool joinedLate=false;
    auto cleanup=[&](){for(Game* g:{&h,&c,&l}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;g_set=settings;};
    for(Game* g:{&h,&c,&l}){g->mapIndex=woodenPalaceMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->pvpBotCount=0;g->clearGameplayInput();g->net.setPreferredTeam(0);}
    h.playerName="STRUCTURE_HOST";c.playerName="BREACHER";l.playerName="LATE_OBSERVER";constexpr int port=25986;
    check("real UDP destruction host binds",h.net.host(port,false,h.mapIndex,h.playerName.c_str()));if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());DWORD until=GetTickCount()+700;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("client joins the compatible destruction protocol",c.net.status()==NET_READY);if(c.net.status()!=NET_READY){cleanup();return fail;}
    h.pvpStart(PVP_TDM);
    auto step=[&](float dt){for(Game* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(joinedLate){l.frameTime=dt;l.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD deadline=GetTickCount()+ms;do{step(0);}while((int)(deadline-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int n=0;n<(int)std::ceil(seconds/.02f);n++)step(.02f);drain(100);};
    drain(700);advance(2.4f);const int cid=c.net.myId(),hid=h.net.myId();
    check("both peers initialize the same complete structural roster and epoch",c.pvpOn()&&c.throwEpoch==h.throwEpoch&&c.palaceStructures.items.size()==h.palaceStructures.items.size()&&h.palaceStructures.items.size()>300);
    int door=-1;for(size_t i=0;i<palaceStructureLayout().size();i++){auto& d=palaceStructureLayout()[i];if(d.kind==PS_DOOR&&length(d.center-Vec3(61,1.6f,-12.5f))<.01f)door=(int)i;}
    if(door<0||!c.pvpOn()){check("door fixture exists",false);cleanup();return fail;}
    h.player.pos={-88,0,0};c.player.pos={57,0,-12.5f};c.curWeapon=W_SPAS;c.weapons[W_SPAS]=WeaponState();c.weapons[W_SPAS].mag=WEAPONS[W_SPAS].magSize;
    Vec3 direction=normalize(palaceStructureLayout()[door].center-c.cameraPos());c.player.yaw=std::atan2(-direction.x,-direction.z);c.player.pitch=std::asin(direction.y);c.adsT=1;c.aiming=true;c.bloom=0;
    h.netPushLocal();c.netPushLocal();drain(300);const int shell=c.weapons[W_SPAS].mag;c.tryFire();drain(300);
    check("remote shotgun input spends one shell and breaches host-owned door exactly once",c.weapons[W_SPAS].mag==shell-1&&h.palaceStructures.items[door].stage==2&&h.palaceStructures.items[door].seq==1);
    check("same breach removes host and client movement collision",c.palaceStructures.items[door].stage==2&&!h.circleBlocked(61,-12.5f,0,.34f,1.8f,0)&&!c.circleBlocked(61,-12.5f,0,.34f,1.8f,0));
    std::ostringstream request;request<<"DR "<<c.throwEpoch<<' '<<c.airLife(cid)<<" 1 "<<door<<" 5 "<<c.cameraPos().x<<' '<<c.cameraPos().y<<' '<<c.cameraPos().z<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;
    c.net.sendThrowable(request.str(),true);drain(100);check("replayed structural request cannot damage or present twice",h.palaceStructures.items[door].seq==1&&c.palaceStructures.items[door].seq==1);
    const int other=door+1;std::string forged="DS "+std::to_string(c.throwEpoch)+" "+std::to_string(c.palaceStructures.items.size())+" 1 "+std::to_string(other)+" 999 0";
    const float previous=h.palaceStructures.items[other].health;
    check("host and client reject peer-authored destruction snapshots",!h.structureRead(cid,forged)&&!c.structureRead(cid,forged));
    c.net.sendThrowable(forged,true);drain(100);check("client transport cannot broadcast a forged breach",h.palaceStructures.items[other].health==previous);
    std::string malformed="DS "+std::to_string(c.throwEpoch)+" "+std::to_string(c.palaceStructures.items.size())+" 2 "+std::to_string(other)+" 999 0 99999 1 0";
    check("a malformed batch is rejected atomically",!c.structureRead(0,malformed)&&c.palaceStructures.items[other].health==previous);
    std::string old="DS "+std::to_string(c.throwEpoch)+" "+std::to_string(c.palaceStructures.items.size())+" 1 "+std::to_string(door)+" 1 80";
    c.structureRead(0,old);check("old intact health cannot restore a breached door",c.palaceStructures.items[door].stage==2);
    int stack=-1;for(size_t i=0;i<palaceStructureLayout().size();i++) {
        const auto& d=palaceStructureLayout()[i];
        if(d.kind==PS_COVER&&d.size.y==3.2f&&length(d.center-Vec3(-14,1.6f,-55.8f))<.01f)stack=(int)i;
    }
    check("shared roster includes the new courtyard crate stack",stack>=0);
    if(stack<0){cleanup();return fail;}
    c.player.pos={-17,0,-55.8f};c.curWeapon=W_M4;c.weapons[W_M4]=WeaponState();c.weapons[W_M4].mag=WEAPONS[W_M4].magSize;
    direction=normalize(palaceStructureLayout()[stack].center-c.cameraPos());
    c.player.yaw=std::atan2(-direction.x,-direction.z);c.player.pitch=std::asin(direction.y);c.adsT=1;c.aiming=true;c.bloom=0;
    c.netPushLocal();drain(300);
    for(int n=0;n<8&&h.palaceStructures.items[stack].stage<2;n++){c.tryFire();advance(.25f);}
    drain(250);
    check("remote rifle fire synchronizes the complete courtyard stack breach",h.palaceStructures.items[stack].stage==2&&
          c.palaceStructures.items[stack].stage==2&&!h.circleBlocked(-14,-55.8f,0,.34f,1.8f,0)&&!c.circleBlocked(-14,-55.8f,0,.34f,1.8f,0));
    // Replicate an initial flight, remove its roof, then deliver the corrected
    // plan through the same authenticated UDP queue used by real matches.
    AirStrike strike;strike.id=800001;strike.owner=hid;strike.life=h.airLife(hid);strike.team=0;strike.name="STRUCTURE_HOST";strike.flight=888;strike.flightAge=3;strike.planned=strike.gunship=true;strike.receivedMask=7;strike.pos={58,20.55f,12};
    for(int i=0;i<3;i++)strike.bombs[i].releaseAt=.85f+i*.30f;
    auto& b=strike.bombs[0];b.valid=true;b.release={58,60,12};b.velocity={0,-2.5f,0};b.target=b.impact=strike.pos;
    b.flightTime=(b.velocity.y+std::sqrt(b.velocity.y*b.velocity.y+2*AIR_BOMB_GRAVITY*(b.release.y-b.target.y)))/AIR_BOMB_GRAVITY;b.impactAt=b.releaseAt+b.flightTime;
    h.air.strikes={strike};h.airSync(true,true);drain(250);
    check("original aircraft trajectory arrives over real UDP",c.air.strikes.size()==1&&c.air.strikes[0].receivedMask==7&&c.air.strikes[0].bombs[0].revision==0);
    h.structureBlast(strike.pos,8,475,hid,GUNSHIP_WEAPON);h.air.strikes[0].age=b.impactAt;h.airUpdate(0);drain(350);
    check("roof loss revises the same bomb to the lower floor on host and client",h.air.strikes[0].bombs[0].revision==1&&c.air.strikes.size()==1&&c.air.strikes[0].bombs[0].revision==1&&c.air.strikes[0].bombs[0].impact.y<16&&length(c.air.strikes[0].bombs[0].impact-h.air.strikes[0].bombs[0].impact)<.01f);
    bool same=true;for(size_t i=0;i<h.palaceStructures.items.size();i++)same&=h.palaceStructures.items[i].stage==c.palaceStructures.items[i].stage;
    check("all affected roof tiles agree across peers",same);
    joinedLate=true;l.net.beginJoin(port,"127.0.0.1",l.playerName.c_str());drain(850);advance(.6f);
    bool caught=l.palaceStructures.items.size()==h.palaceStructures.items.size();if(caught)for(size_t i=0;i<h.palaceStructures.items.size();i++)caught&=h.palaceStructures.items[i].stage==l.palaceStructures.items[i].stage;
    check("late observer receives existing breaches and collision state",l.net.status()==NET_READY&&l.throwEpoch==h.throwEpoch&&caught&&l.palaceStructures.items[door].stage==2);
    check("late observer also receives the courtyard stack breach",l.palaceStructures.items[stack].stage==2&&
          !l.circleBlocked(-14,-55.8f,0,.34f,1.8f,0));
    check("late observer receives the corrected aircraft plan",l.air.strikes.size()==1&&l.air.strikes[0].bombs[0].revision==1);
    // Purple support reports each real impact instead of having clients guess
    // the height after roof-removal snapshots have already arrived.
    h.air.strikes.clear();c.air.strikes.clear();l.air.strikes.clear();
    AirStrike purple;purple.id=800002;purple.owner=hid;purple.life=h.airLife(hid);purple.team=0;purple.name="STRUCTURE_HOST";purple.pos={58,20.55f,12};
    h.air.strikes={purple};h.airSync(true,true);drain(150);advance(6.2f);
    check("purple barrage confirms all seven actual impact positions to both observers",h.air.strikes.size()==1&&h.air.strikes[0].impacts==7&&c.air.strikes.size()==1&&c.air.strikes[0].presentedMask==127&&l.air.strikes.size()==1&&l.air.strikes[0].presentedMask==127);
    const auto lights=c.lightFx.size();
    std::string replay="TU "+std::to_string(h.throwEpoch)+" 800002 0 58 20.55 12";
    check("duplicate barrage impact cannot replay effects",!c.airRead(replay)&&c.lightFx.size()==lights);
    const int epoch=h.throwEpoch;h.pvpStart(PVP_TDM);drain(700);advance(.6f);
    check("next round restores doors and roof protection on all peers",h.throwEpoch>epoch&&c.throwEpoch==h.throwEpoch&&l.throwEpoch==h.throwEpoch&&h.palaceStructures.items[door].stage==0&&c.palaceStructures.items[door].stage==0&&l.palaceStructures.items[door].stage==0);
    check("next round restores the courtyard crate stack on all peers",h.palaceStructures.items[stack].stage==0&&
          c.palaceStructures.items[stack].stage==0&&l.palaceStructures.items[stack].stage==0);
    check("previous-round snapshot cannot reopen a restored door",!c.structureRead(0,old)&&c.palaceStructures.items[door].stage==0);
    cleanup();logLine("[structurenet] %d passed, %d failed",pass,fail);return fail;
}
