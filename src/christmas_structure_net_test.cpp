#include "game.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>

// Uses real authenticated UDP and the production weapon/structure paths.
// Crafted host packets below exercise fragmentation and dependency ordering.
int runChristmasStructureNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[christmasstructurenet] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    struct Restore {decltype(g_set) settings;decltype(prog::g_prof) profile;bool readOnly,dirty;~Restore(){g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;}} restore{settings,profile,readOnly,dirty};
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;rnd01Seed(71);
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*late;
    bool joined=false;
    auto cleanup=[&](){for(Game* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}};
    for(Game* g:{&h,&c,&o}){
        g->mute=true;g->mapIndex=christmasMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->pvpBotCount=0;g->botRoster.clear();g->botRosterCustom=false;g->clearGameplayInput();g->curWeapon=W_M4;g->frameTime=0;g->update(0);
    }
    constexpr int port=25995;
    check("Christmas destruction host binds its real UDP socket",h.net.host(port,false,h.mapIndex,"CHRISTMAS_ROOF_HOST"));
    if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1","REMOTE_SANTA");DWORD deadline=GetTickCount()+1000;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(deadline-GetTickCount())>0);
    check("matching destruction builds complete a real LAN handshake",c.net.status()==NET_READY); // no NET_PROTO equality: handshake itself proves matching builds
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();
    auto step=[&](float dt,bool hostGame=true){if(hostGame){h.frameTime=dt;h.update(dt);}else h.net.update(0);c.frameTime=dt;c.update(dt);if(joined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int ms,bool hostGame=true){DWORD end=GetTickCount()+ms;do{step(0,hostGame);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){while(seconds>0){float dt=std::min(.025f,seconds);step(dt);seconds-=dt;}drain(120);};
    h.net.configureSession(h.mapIndex,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,h.matchApplied);drain(250);
    check("host starts the authoritative Christmas building round",h.pvpStart(PVP_CHRISTMAS));advance(.25f);drain(650);advance(8.1f);
    if(h.christmas.santaId!=cid){h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);advance(8.1f);}
    check("remote Santa and host share a ready complete structural roster",h.christmas.santaId==cid&&c.christmas.santaId==cid&&h.christmasStructures.ready&&c.christmasStructures.ready&&h.christmasStructures.layout==c.christmasStructures.layout&&!h.christmasStructures.items.empty()&&h.christmasStructures.items.size()==c.christmasStructures.items.size());
    if(h.christmas.santaId!=cid||h.christmasStructures.items.empty()||c.christmasStructures.items.size()!=h.christmasStructures.items.size()){cleanup();return fail+1;}
    const auto& defs=christmasStructureLayout();
    auto broken=[&](const Game& g){int count=0;for(size_t i=0;i<defs.size();i++)if(defs[i].kind!=CHS_DOOR&&defs[i].kind!=CHS_BARRICADE&&g.christmasStructures.items[i].health<=0)++count;return count;};
    auto equal=[&](const Game& a,const Game& b){if(a.christmasStructures.items.size()!=b.christmasStructures.items.size())return false;for(size_t i=0;i<a.christmasStructures.items.size();++i)if(std::fabs(a.christmasStructures.items[i].health-b.christmasStructures.items[i].health)>defs[i].health/255.f+.02f)return false;return true;};
    const Vec3 hub=CHRISTMAS_SHELTERS[0],target=hub+Vec3(2.17f,1.1f,1.73f),flight=target+Vec3(8,27,0);
    h.christmas.sleighPos=flight;h.christmas.sleighVel={};h.christmas.flightTarget=flight;h.christmas.nextFlight=1000;h.christmasReconcile();
    h.player.pos={110,0,CHRISTMAS_START_Z};h.player.vel={};h.netPushLocal();advance(.8f);
    c.clearGameplayInput();c.curWeapon=W_M4;c.weapons[W_M4]=WeaponState();c.weapons[W_M4].mag=WEAPONS[W_M4].magSize;c.weapons[W_M4].reserve=90;
    Vec3 shotDir=normalize(target-c.cameraPos());c.player.yaw=std::atan2(-shotDir.x,-shotDir.z);c.player.pitch=std::asin(shotDir.y);c.player.recoilPitch=c.player.recoilYaw=0;c.adsT=1;c.aiming=true;c.bloom=0;
    const Vec3 shotOrigin=c.cameraPos();float roofDistance=40;const int roof=c.structureRay(shotOrigin,shotDir,40,roofDistance);
    check("remote Santa aims at an actual protected structural layer",roof>=0&&!h.lineOfSight(shotOrigin,target));
    const int mag=c.weapons[W_M4].mag,before=broken(h);c.netPushLocal();c.tryFire();advance(.2f);
    check("first remote turn-and-fire consumes one round and damages host-owned cover",c.weapons[W_M4].mag==mag-1&&broken(h)>before);
    check("the same localized breach and collision flags reach the remote Santa",equal(h,c)&&broken(c)==broken(h));
    check("a single rifle hole retains deeper shelter protection",!h.lineOfSight(shotOrigin,target)&&!c.lineOfSight(shotOrigin,target));
    if(roof<0){cleanup();return fail+1;}
    auto request=[&](int turn,int life,int serial,int cell){std::ostringstream out;out<<"CR "<<h.christmas.epoch<<' '<<turn<<' '<<h.christmasStructures.stageSerial<<' '<<h.christmasStructures.layout<<' '<<life<<' '<<serial<<' '<<cell<<" 0 "<<shotOrigin.x<<' '<<shotOrigin.y<<' '<<shotOrigin.z<<' '<<shotDir.x<<' '<<shotDir.y<<' '<<shotDir.z;return out.str();};
    const int priorTurn=h.christmas.turn,priorLife=h.airLife(cid);const auto oldRequest=request(priorTurn,priorLife,1,roof);
    const int afterShot=broken(h);c.net.sendThrowable(oldRequest,true);drain(180);
    check("replayed remote structural shots cannot remove another layer",broken(h)==afterShot);
    float hit=40;const int next=h.structureRay(shotOrigin,shotDir,40,hit);
    // Launch on the remote player and let the authenticated TR path assign the
    // host projectile's owner/id. A fabricated id-zero host rocket is correctly
    // attributed to the host cookie by throwSubmit, not to remote Santa.
    c.clearGameplayInput();c.curWeapon=W_RPG;c.weapons[W_RPG]=WeaponState();c.weapons[W_RPG].mag=WEAPONS[W_RPG].magSize;c.weapons[W_RPG].reserve=WEAPONS[W_RPG].maxReserve;
    shotDir=normalize(target-c.cameraPos());c.player.yaw=std::atan2(-shotDir.x,-shotDir.z);c.player.pitch=std::asin(shotDir.y);c.player.recoilPitch=c.player.recoilYaw=0;c.adsT=1;c.aiming=true;c.bloom=0;
    c.netPushLocal();drain(120);const int rocketMag=c.weapons[W_RPG].mag;c.tryFire();drain(180);
    const bool acceptedRocket=c.weapons[W_RPG].mag==rocketMag-1&&std::any_of(h.grenadesList.begin(),h.grenadesList.end(),[&](const Grenade& g){return g.alive&&g.rocket&&g.throwOwner==cid&&g.throwId>0;});
    check("an actual remote RPG trigger creates an authenticated Santa-owned projectile",acceptedRocket);
    advance(1.5f);
    for(int n=0;n<80&&!equal(h,c);++n)advance(.05f);
    check("host simulated RPG impacts synchronize a broader localized opening",next>=0&&broken(h)>afterShot+1&&equal(h,c));
    check("RPG damage does not flatten the entire structural registry",broken(h)<(int)h.christmasStructures.items.size()/8);
    c.curWeapon=W_M4;c.netPushLocal();drain(120);

    joined=true;o.net.beginJoin(port,"127.0.0.1","LATE_ROOF_OBSERVER");drain(500);
    for(int n=0;n<100&&(!o.christmasOn()||!o.christmasStructures.ready||!equal(h,o));++n)advance(.05f);
    const int oid=o.net.myId();
    check("late joining players receive the complete existing damage baseline",o.net.status()==NET_READY&&o.christmasOn()&&o.christmasStructures.ready&&equal(h,o)&&broken(o)==broken(h));
    if(!h.christmas.find(oid)||o.christmasStructures.items.size()!=h.christmasStructures.items.size()){cleanup();return fail+1;}
    // A delayed initial throwable header is independent of the already
    // committed Christmas building generation and must not repair its holes.
    const int beforeHeader=broken(h);const unsigned clientGeneration=c.christmasStructures.generation,lateGeneration=o.christmasStructures.generation;
    c.throwEpoch=o.throwEpoch=0;h.net.sendThrowable("TY "+std::to_string(h.throwEpoch),true);drain(250);
    check("a delayed throwable epoch header preserves the current damaged building baseline",beforeHeader>0&&c.throwEpoch==h.throwEpoch&&o.throwEpoch==h.throwEpoch&&equal(h,c)&&equal(h,o)&&c.christmasStructures.ready&&o.christmasStructures.ready&&c.christmasStructures.generation==clientGeneration&&o.christmasStructures.generation==lateGeneration);
    // Re-enter the real baseline-recovery path and exercise gameplay controls
    // before its CQ/CB exchange completes, then let normal UDP resume play.
    c.christmasStructureReset();o.christmasStructureReset();
    c.clearGameplayInput();const int waitingMag=c.weapons[W_M4].mag;c.tryFire();
    check("Santa cannot spend ammunition against incomplete client collision while host authority stays available",!c.christmasStructures.ready&&!c.christmasCanFire()&&h.christmasCanFire(cid)&&c.weapons[W_M4].mag==waitingMag);
    o.clearGameplayInput();o.player.vel={5,0,3};o.keys['W']=true;o.mousePressed[0]=true;const int waitingRequest=o.christmasRt.request;
    const bool held=o.christmasMoveLocal(.1f);o.christmasControls(.1f);
    check("a cookie waiting for its atomic building baseline cannot move or throw snow",!o.christmasStructures.ready&&held&&length2(o.player.vel)==0&&o.christmasRt.request==waitingRequest);
    o.clearGameplayInput();h.christmasStructureSync(true,true);
    for(int n=0;n<100&&(!c.christmasStructures.ready||!o.christmasStructures.ready||!equal(h,c)||!equal(h,o));++n)advance(.05f);
    check("the real host baseline releases waiting controls with matching collision",c.christmasStructures.ready&&o.christmasStructures.ready&&c.christmasCanFire()&&!o.christmasMoveLocal(0)&&equal(h,c)&&equal(h,o));
    auto bytes=[&](const Game& g){std::vector<unsigned char> data;data.reserve(defs.size());for(size_t i=0;i<defs.size();++i)data.push_back((unsigned char)clampInt(int(std::lround(g.christmasStructures.items[i].health*255.f/defs[i].health)),0,255));return data;};
    auto packets=[&](const std::vector<unsigned char>& data,unsigned revision,int turn,size_t chunk){
        const auto encoded=christmasStructureEncode(data);chunk=std::min<size_t>(560,std::max(chunk,(encoded.size()+7)/8));const size_t count=(encoded.size()+chunk-1)/chunk;std::vector<std::string> result;
        for(size_t i=0;i<count;++i)result.push_back("CB "+std::to_string(h.christmas.epoch)+" "+std::to_string(turn)+" "+std::to_string(h.christmasStructures.stageSerial)+" "+std::to_string(h.christmasStructures.layout)+" "+std::to_string(revision)+" "+std::to_string(data.size())+" "+std::to_string(count)+" "+std::to_string(i)+" "+encoded.substr(i*chunk,chunk));return result;
    };
    auto delta=[&](int turn,unsigned revision,int cell){return "CD "+std::to_string(h.christmas.epoch)+" "+std::to_string(turn)+" "+std::to_string(h.christmasStructures.stageSerial)+" "+std::to_string(h.christmasStructures.layout)+" "+std::to_string(revision)+" 1 "+std::to_string(cell)+" 0";};
    std::vector<int> intact;for(size_t i=0;i<defs.size()&&intact.size()<3;++i)if(h.christmasStructures.items[i].health>0)intact.push_back((int)i);
    if(intact.size()<3){check("remaining cells support ordered baseline regression",false);cleanup();return fail;}
    const int a=intact[0],b=intact[1],futureCell=intact[2];const unsigned synthetic=h.christmasStructures.revision+100;
    auto authored=bytes(h);authored[a]=0;const auto fragmented=packets(authored,synthetic,priorTurn,5);
    const float intactA=c.christmasStructures.items[a].health;
    for(size_t n=fragmented.size();n>1;--n)h.net.sendThrowable(fragmented[n-1],true,cid);drain(220,false);
    check("incomplete out-of-order baselines cannot partially alter live collision",fragmented.size()>1&&c.christmasStructures.items[a].health==intactA);
    h.net.sendThrowable(fragmented.front(),true,cid);drain(220,false);
    check("the final missing fragment commits the complete baseline atomically",c.christmasStructures.items[a].health==0&&(c.colliders[c.christmasStructures.items[a].collider].flags&CF_NO_BULLET));
    const unsigned visualRevision=c.christmasStructures.visualRevision;for(const auto& p:fragmented)h.net.sendThrowable(p,true,cid);drain(180,false);
    check("duplicate baselines cannot replay destruction effects",c.christmasStructures.visualRevision==visualRevision);
    h.net.sendThrowable(delta(priorTurn,synthetic+1,b),true,cid);drain(150,false);for(const auto& p:fragmented)h.net.sendThrowable(p,true,cid);drain(180,false);
    check("an older baseline cannot restore a cell changed by a newer delta",c.christmasStructures.items[b].health==0);
    const int hostBroken=broken(h);c.net.sendModeInput(delta(priorTurn,synthetic+500,futureCell));drain(180,false);
    check("a client cannot forge authoritative building destruction",broken(h)==hostBroken&&h.christmasStructures.items[futureCell].health>0);

    // Advance only host rules: network peers still see the previous CX turn.
    // This deliberately delivers new-round building packets before role state.
    h.christmas.endTurn();float elapsed=14.2f;while(elapsed>0){const float dt=std::min(.025f,elapsed);h.christmas.tick(dt);elapsed-=dt;}h.christmasReconcile();
    check("a new Santa turn restores the host's entire collision shell",h.christmas.turn==priorTurn+1&&broken(h)==0&&h.christmasStructures.turn==h.christmas.turn);
    h.structureDamage(futureCell,defs[futureCell].health+1,defs[futureCell].bounds.center());
    const auto future=packets(bytes(h),h.christmasStructures.revision,h.christmas.turn,80);
    for(auto it=future.rbegin();it!=future.rend();++it)h.net.sendThrowable(*it,true);h.net.sendThrowable(delta(h.christmas.turn,h.christmasStructures.revision,futureCell),true);drain(300,false);
    check("future-turn building state waits for the matching Christmas role snapshot",c.christmas.turn==priorTurn&&c.christmasStructures.items[b].health==0&&c.christmasStructures.items[futureCell].health>0&&o.christmas.turn==priorTurn);
    ++h.christmas.seq;for(const auto& p:christmasPackets(h.christmas))h.net.sendPvp(p,true);drain(350,false);
    check("matching role state restores old holes and applies deferred new-turn damage",c.christmas.turn==h.christmas.turn&&o.christmas.turn==h.christmas.turn&&c.christmasStructures.ready&&o.christmasStructures.ready&&equal(h,c)&&equal(h,o)&&c.christmasStructures.items[a].health>0&&c.christmasStructures.items[b].health>0&&c.christmasStructures.items[futureCell].health==0);
    const int newBroken=broken(h);c.net.sendThrowable(oldRequest,true);for(const auto& p:fragmented)h.net.sendThrowable(p,true);h.net.sendThrowable(delta(priorTurn,synthetic+900,a),true);drain(250);
    check("previous-turn shots and snapshots cannot reopen repaired buildings",broken(h)==newBroken&&equal(h,c)&&equal(h,o)&&c.christmasStructures.items[a].health>0);
    const int oldEpoch=h.christmas.epoch;h.pvpStart(PVP_CHRISTMAS);advance(.3f);drain(500);
    check("a new match repairs all shelters on every peer with a fresh epoch",h.christmas.epoch>oldEpoch&&c.christmas.epoch==h.christmas.epoch&&o.christmas.epoch==h.christmas.epoch&&broken(h)==0&&broken(c)==0&&broken(o)==0);
    advance(8.2f);const auto huntBaseline=packets(bytes(h),h.christmasStructures.revision,h.christmas.turn,560);
    h.christmas.phaseLeft=0;h.christmas.beginStage(CHRISTMAS_SIEGE);h.christmas.prepLeft=0;h.christmasReconcile();h.christmasRt.send=0;advance(.3f);
    for(int n=0;n<100&&(!c.christmasStructures.ready||!o.christmasStructures.ready||!equal(h,c)||!equal(h,o));n++)advance(.05f);
    const int door=h.christmasStructures.doors.empty()?-1:h.christmasStructures.doors.front();
    check("Siege stage activates the same doors on host and both clients",door>=0&&h.christmas.stage==CHRISTMAS_SIEGE&&c.christmas.stage==CHRISTMAS_SIEGE&&o.christmas.stage==CHRISTMAS_SIEGE&&equal(h,c)&&equal(h,o)&&h.christmasStructures.items[door].health>0);
    for(const auto& packet:huntBaseline)h.net.sendThrowable(packet,true);drain(180);
    check("delayed Hunt baselines cannot remove freshly activated Siege doors",door>=0&&equal(h,c)&&equal(h,o)&&c.christmasStructures.items[door].health>0);
    Game& builder=h.christmas.isSanta(cid)?o:c;const int builderId=builder.net.myId();
    auto placeBuilder=[&](Vec3 p){builder.player.pos=p;builder.player.vel={};builder.netPushLocal();advance(.2f);};
    auto interact=[&](int request){builder.net.sendModeInput("MI CS "+std::to_string(h.christmas.epoch)+" "+std::to_string(h.christmas.find(builderId)->life)+" "+std::to_string(h.christmas.stageSerial)+" "+std::to_string(request)+" 6 0 0 -1");advance(.6f);};
    const int startingTimber=h.christmas.find(builderId)->materials;
    placeBuilder({-7,0,549});interact(1001);
    check("remote cookies collect finite timber through authenticated mode input",h.christmas.find(builderId)->materials==startingTimber+3&&builder.christmas.find(builderId)->materials==startingTimber+3);
    for(int index:h.christmasStructures.barriers[0])h.structureDamage(index,10000,defs[index].bounds.center());
    placeBuilder({0,0,540.3f});interact(1002);
    const int barricade=h.christmasStructures.barriers[0].empty()?-1:h.christmasStructures.barriers[0].front();
    for(int n=0;n<80&&(!equal(h,c)||!equal(h,o));n++)advance(.05f);
    check("remote barricade construction synchronizes health and real collision",barricade>=0&&h.christmas.find(builderId)->materials==startingTimber+2&&equal(h,c)&&equal(h,o)&&h.christmasStructures.items[barricade].health>0);
    if(barricade>=0){
        h.structureDamage(barricade,10000,defs[barricade].bounds.center());const unsigned breakSequence=h.christmasStructures.revision;advance(.3f);
        const auto staleBreak=delta(h.christmas.turn,breakSequence,barricade);interact(1003);
        for(int n=0;n<80&&(!equal(h,c)||!equal(h,o));n++)advance(.05f);
        check("remote repairs restore the same collider on every peer",h.christmas.find(builderId)->materials==startingTimber+1&&equal(h,c)&&equal(h,o)&&c.christmasStructures.items[barricade].health>0&&!(c.colliders[c.christmasStructures.items[barricade].collider].flags&CF_NO_PLAYER));
        h.net.sendThrowable(staleBreak,true);drain(180);
        check("reordered damage cannot undo a newer remote repair",equal(h,c)&&equal(h,o)&&c.christmasStructures.items[barricade].health>0);
    }
    const int siegeSerial=h.christmas.stageSerial;h.christmas.phaseLeft=0;h.christmas.beginStage(CHRISTMAS_KINGDOM);h.christmasReconcile();
    const auto opened=packets(bytes(h),h.christmasStructures.revision,h.christmas.turn,560);for(const auto& packet:opened)h.net.sendThrowable(packet,true);drain(220,false);
    check("future-stage destruction waits for the authoritative phase snapshot",c.christmas.stageSerial==siegeSerial&&o.christmas.stageSerial==siegeSerial&&!c.lineOfSight({0,1,568},{0,1,600}));
    ++h.christmas.seq;for(const auto& packet:christmasPackets(h.christmas))h.net.sendPvp(packet,true);drain(300,false);
    check("Kingdom phase opens the same physical passage on every peer",c.christmas.stage==CHRISTMAS_KINGDOM&&o.christmas.stage==CHRISTMAS_KINGDOM&&equal(h,c)&&equal(h,o)&&c.lineOfSight({0,1,568},{0,1,600})&&o.lineOfSight({0,1,568},{0,1,600}));
    check("the previously fortified front lane opens on all three peers for the chase",barricade>=0&&h.christmasStructures.items[barricade].health==0&&c.christmasStructures.items[barricade].health==0&&o.christmasStructures.items[barricade].health==0&&h.lineOfSight({0,1,537},{0,1,545})&&c.lineOfSight({0,1,537},{0,1,545})&&o.lineOfSight({0,1,537},{0,1,545}));
    cleanup();logLine("[christmasstructurenet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
