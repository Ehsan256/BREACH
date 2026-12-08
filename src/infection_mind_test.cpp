#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "extraction_assets.h"
#include "net_pvp_snapshot.h"

int runInfectionMindTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-mind] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host binds",h.net.host(0,false,map->id,"MIND_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","HUMAN_CLIENT");drain(400);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","OBSERVER");drain(400);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("host victim and observer complete current protocol handshake",joined);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(160);};
    h.infectionPreference=INFECTION_MIND_CONTROLLER;
    h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={cid,oid};advance(10.5f);
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->colliders.push_back({{-600,-2,-600},{600,0,600}});g->buildCollisionGrid();}};emptyLane();
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=true;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto setup=[&](){
        h.pvpm.find(hid)->infection.mind={};h.infectionMindControl={};h.infectionBroadcastState();drain(150);
        place(h,{});place(c,{0,0,-12},.4f);place(o,{12,0,-12});drain(200);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o}){g->spawnShield=0;g->player.shake=0;}
        h.infectionBroadcastState();drain(150);
    };
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    setup();
    check("ninth form selected and replicated without aliasing Runner",h.pvpm.find(hid)->infection.kind==INFECTION_MIND_CONTROLLER&&c.pvpm.find(hid)->infection.kind==INFECTION_MIND_CONTROLLER&&o.pvpm.find(hid)->infection.selected==INFECTION_MIND_CONTROLLER);
    g_set.infectedClass=INFECTION_MIND_CONTROLLER;settingsSaveTo("mind-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("mind-settings-test.cfg");std::remove("mind-settings-test.cfg");
    check("ninth infected preference persists",g_set.infectedClass==INFECTION_MIND_CONTROLLER);
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(hid)->life;
    check("human cannot cast mind control",!h.infectionMindAction(cid,epoch,c.pvpAppliedLife,0,0,1));
    check("stale epoch and life are rejected",!h.infectionMindAction(hid,epoch-1,life,0,0,1)&&!h.infectionMindAction(hid,epoch,life-1,0,0,1));
    check("invalid angles and request serials are rejected",!h.infectionMindAction(hid,epoch,life,4000,0,1)&&!h.infectionMindAction(hid,epoch,life,0,1600,1)&&!h.infectionMindAction(hid,epoch,life,0,0,-1));
    h.pvpm.find(cid)->pos={0,0,-500};
    check("aim can acquire a human 500 metres away",h.infectionMindTarget(hid,0,0)==cid);
    h.pvpm.find(cid)->pos={0,45,-500};
    check("vertical aiming finds high distant humans",h.infectionMindTarget(hid,0,std::atan2(45.f,500.f))==cid);
    h.pvpm.find(cid)->pos={0,0,-12};
    check("looking away does not acquire an arbitrary human",h.infectionMindTarget(hid,PI,0)==0);
    h.colliders.push_back({{-3,0,-8},{3,4,-7}});h.buildCollisionGrid();
    check("solid wall blocks long range acquisition",h.infectionMindTarget(hid,0,0)==0&&!h.infectionMindAction(hid,epoch,life,0,0,1));
    check("failed lock does not spend recharge",h.pvpm.find(hid)->infection.mind.ready==0);emptyLane();
    h.pvpm.find(cid)->protectUntil=h.pvpm.t+1;
    check("temporary human spawn protection is respected",!h.infectionMindAction(hid,epoch,life,0,0,2)&&h.pvpm.find(hid)->infection.mind.result==IM_PROTECTED);
    h.pvpm.find(cid)->protectUntil=0;
    pressG(h);drain(350);
    auto first=h.pvpm.find(hid)->infection.mind;
    check("host G locks selected remote human",first.target==cid&&first.serial==1&&first.result==IM_LOCKED&&h.infectionMindControlled(cid));
    check("lock and recharge deadlines are exactly two and forty seconds",std::fabs(first.until-first.at-2)<.001f&&std::fabs(first.ready-first.at-40)<.001f);
    check("UDP victim and observer agree on lock target and deadline",c.infectionMindControlled(cid)&&o.infectionMindControlled(cid)&&std::fabs(c.pvpm.find(hid)->infection.mind.until-first.until)<.002f&&std::fabs(o.pvpm.find(hid)->infection.mind.ready-first.ready)<.002f);
    check("red vision affects victim only without spending human NV",c.infectionMindVision()&&c.infectionVisionActive()&&!h.infectionMindVision()&&!o.infectionMindVision()&&!c.infectionNightVisionActive()&&!c.pvpm.find(cid)->infection.visionUsed);
    check("red vision extends world visibility",c.infectionDrawDistance()>=128&&c.infectionLightingForLocal().fogDensity<=.0011f);
    const Vec3 pinned=c.player.pos;const float yaw=c.player.yaw,pitch=c.player.pitch;
    c.keys[g_set.key[ACT_FORWARD]]=c.keys[g_set.key[ACT_JUMP]]=true;c.mouseDX=200;c.mouseDY=-100;c.updatePlayerMotion(.2f);
    check("forward jump and mouse cannot move frozen body or camera",length(c.player.pos-pinned)<.015f&&length(c.player.vel)<.001f&&std::fabs(c.player.yaw-yaw)<.002f&&std::fabs(c.player.pitch-pitch)<.002f&&c.mouseDX==0&&c.mouseDY==0);
    const int rounds=c.weapons[c.curWeapon].mag;c.tryFire();
    check("locked client cannot fire or consume ammunition",!c.infectionCanFight()&&c.weapons[c.curWeapon].mag==rounds);
    check("host rejects damage and equipment from locked human",!h.pvpDamage(cid,hid,30,false,pinned,W_M4)&&!h.infectionUseGear(cid,c.pvpAppliedLife,'F',1)&&!h.infectionUseGear(cid,c.pvpAppliedLife,'N',2));
    c.player.pos=pinned+Vec3(6,0,0);c.player.yaw=2;c.netPushLocal();drain(240);
    check("forged owner pose cannot move authoritative frozen target",length(h.pvpm.find(cid)->pos-first.anchor)<.02f&&length(Vec3(h.net.findById(cid)->x,h.net.findById(cid)->y,h.net.findById(cid)->z)-first.anchor)<.02f);
    c.clearGameplayInput();
    check("repeated request cannot extend active lock",!h.infectionMindAction(hid,epoch,life,0,0,first.request)&&!h.infectionMindAction(hid,epoch,life,0,0,first.request+1)&&h.pvpm.find(hid)->infection.mind.until==first.until&&h.pvpm.find(hid)->infection.mind.serial==1);
    auto* second=h.pvpm.find(oid);const auto secondState=second->infection;const Vec3 secondPos=second->pos;
    second->team=INFECTION_INFECTED;second->infection.kind=INFECTION_MIND_CONTROLLER;second->pos={2,0,0};
    check("second controller cannot extend or stack existing lock",!h.infectionMindAction(oid,epoch,second->life,int(std::lround(std::atan2(2.f,12.f)*1000)),0,1)&&second->infection.mind.result==IM_BUSY&&second->infection.mind.ready==0&&h.pvpm.find(hid)->infection.mind.until==first.until);
    second->team=INFECTION_SURVIVOR;second->infection=secondState;second->pos=secondPos;h.infectionBroadcastState();drain(150);
    const float savedClock=h.pvpm.t;h.pvpm.t=first.until-.001f;check("lock holds immediately before two-second boundary",h.infectionMindControlled(cid));h.pvpm.t=first.until;check("lock ends at exactly two-second boundary",!h.infectionMindControlled(cid));h.pvpm.t=savedClock;
    advance(2.1f);
    check("all peers release expired lock and red vision",!h.infectionMindControlled(cid)&&!c.infectionMindVision()&&!o.infectionMindControlled(cid)&&c.infectionCanFight());
    c.mouseDX=40;c.updatePlayerMotion(.02f);check("camera responds again after release",std::fabs(c.player.yaw-yaw)>.01f);
    check("ability still recharging after victim is released",!h.infectionMindAction(hid,epoch,life,0,0,first.request+2));
    const float beforeCooldown=h.pvpm.t;h.pvpm.t=first.ready-.001f;
    check("39.999 seconds is not ready",!h.infectionMindAction(hid,epoch,life,0,0,first.request+3));
    h.pvpm.t=first.ready;
    check("ability can be used at forty seconds",h.infectionMindAction(hid,epoch,life,0,0,first.request+4));
    h.infectionBroadcastState();drain(300);
    auto snapshot=h.pvpm.snapshot();snapshot.map=h.mapIndex;PvpSnapshot decoded;
    check("full IF20 state including ninth form round trips",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    auto wire=h.pvpm.find(hid)->infection.mind;std::ostringstream out;infectionMindEncode(out,wire);std::istringstream input(out.str());InfectionMind decodedMind;
    check("millisecond wire keeps exact effect deadlines",infectionMindDecode(input,decodedMind,life,h.pvpm.t)&&std::fabs(decodedMind.until-wire.until)<.002f&&decodedMind.target==cid);
    bool clockEdges=true;
    for(float t:{33.3195f,64.1235f,128.4995f,255.0005f,300.6415f}){
        auto edge=wire;edge.at=t;edge.until=t+2;edge.ready=t+40;
        std::ostringstream encoded;infectionMindEncode(encoded,edge);std::istringstream reader(encoded.str());
        clockEdges&=infectionMindDecode(reader,decodedMind,life,t+1)&&std::fabs(decodedMind.until-decodedMind.at-2)<.0001f;
    }
    check("float half-millisecond boundaries cannot poison snapshots",clockEdges);
    auto legacy=wire;legacy.until=legacy.at+5;
    std::ostringstream legacyWire;infectionMindEncode(legacyWire,legacy);std::istringstream legacyReader(legacyWire.str());
    check("obsolete five-second lock snapshot is rejected",!infectionMindDecode(legacyReader,decodedMind,life,h.pvpm.t));
    for(int invalid=0;invalid<5;++invalid){auto bad=wire;if(invalid==0)bad.until+=.25f;if(invalid==1)bad.ready-=1;if(invalid==2)bad.life=life+1;if(invalid==3)bad.targetLife=0;if(invalid==4)bad.anchor.x=3000;
        std::ostringstream encoded;infectionMindEncode(encoded,bad);std::istringstream reader(encoded.str());check("malformed lock snapshot rejected",!infectionMindDecode(reader,decodedMind,life,h.pvpm.t));}
    auto crowded=snapshot;crowded.pl.clear();crowded.infection.playersAtStart=8;crowded.infection.first=crowded.infection.last=-1;
    for(int id=1;id<=8;++id){PvpSnapshot::Pl p;p.id=id;p.life=1;p.alive=p.connected=true;p.team=id==8?INFECTION_SURVIVOR:INFECTION_INFECTED;
        p.infection.kind=p.infection.selected=INFECTION_MIND_CONTROLLER;
        if(id<8){p.infection.mind=wire;p.infection.mind.life=1;p.infection.mind.target=8;p.infection.mind.targetLife=1;p.infection.mind.until=0;}crowded.pl.push_back(p);}
    const auto crowdWire=pvpEncodeState(crowded);const auto packets=netPvpPackets(crowdWire);NetPvpAssembly assembly;std::string assembled;
    for(auto it=packets.rbegin();it!=packets.rend();++it)assembly.push(it->c_str(),1,assembled);
    check("reordered fragmented snapshot reconstructs mind control",packets.size()>1&&crowdWire.size()<=7200&&assembled==crowdWire&&pvpDecodeState(assembled.c_str(),decoded));
    // Distinct life stamps and roles invalidate effects immediately, even before
    // the next periodic snapshot; the reliable update clears the stored lock.
    auto* victim=h.pvpm.find(cid);const int targetLife=victim->life;
    ++victim->life;check("new victim life never inherits old control",!h.infectionMindControlled(cid));victim->life=targetLife;
    victim->team=INFECTION_INFECTED;check("conversion cancels human restrictions",!h.infectionMindControlled(cid));victim->team=INFECTION_SURVIVOR;
    victim->alive=false;check("dead victim releases immediately",!h.infectionMindControlled(cid));victim->alive=true;
    victim->connected=false;h.infectionMindUpdate();check("invalid victim clears stored effect",h.pvpm.find(hid)->infection.mind.until==0);victim->connected=true;
    setup();pressG(h);drain(220);
    check("unaffected observer can kill controller",h.pvpDamage(oid,hid,500,false,o.player.pos,W_M4));drain(220);
    check("controller death releases victim on every peer",!h.infectionMindControlled(cid)&&!c.infectionMindVision()&&!o.infectionMindControlled(cid));
    const float rechargeAfterDeath=h.pvpm.find(hid)->infection.mind.ready;advance(3);
    check("respawn cannot reset forty second recharge",h.pvpm.find(hid)->alive&&h.pvpm.find(hid)->infection.mind.ready==rechargeAfterDeath&&rechargeAfterDeath>h.pvpm.t);
    const int currentLife=h.pvpm.find(hid)->life;
    h.infectionPreference=INFECTION_RUNNER;h.infectionChooseClass(hid,h.pvpm.epoch,currentLife,INFECTION_RUNNER);advance(3);
    h.infectionPreference=INFECTION_MIND_CONTROLLER;h.infectionChooseClass(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,INFECTION_MIND_CONTROLLER);advance(3);
    check("switching form cannot bypass mind cooldown",h.pvpm.find(hid)->infection.mind.ready==rechargeAfterDeath&&rechargeAfterDeath>h.pvpm.t);
    setup();pressG(h);drain(200);
    place(h,{0,0,-10.8f});drain(180);const float healthBefore=h.pvpm.find(cid)->health;
    h.melee();advance(1.05f);
    check("animated claw attack damages controlled human by forty",h.infectionMindControlled(cid)&&std::fabs(h.pvpm.find(cid)->health-healthBefore+40)<.01f);
    h.melee();advance(1.05f);h.melee();advance(.7f);
    check("repeated connected claw attacks can kill controlled human",h.pvpm.find(cid)->health<=0&&!h.pvpm.find(cid)->alive);
    check("death and infection conversion clear paralysis and red screen",!h.infectionMindControlled(cid)&&!c.infectionMindVision()&&h.pvpm.find(cid)->team==INFECTION_INFECTED);

    // Reverse ownership: a remote infected locks the host, while the third peer
    // remains an unaffected human. This uses the real MI IF action transport.
    h.infectionPreference=INFECTION_RUNNER;c.infectionPreference=INFECTION_MIND_CONTROLLER;
    h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={hid,oid};advance(10.5f);emptyLane();
    place(c,{});place(h,{0,0,-12});place(o,{12,0,-12});drain(200);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}h.infectionBroadcastState();drain(150);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,830+g->net.myId());
    pressG(c);drain(1800);
    check("remote G travels through host action parser and locks host",h.infectionMindControlled(hid)&&h.infectionMindVision()&&c.pvpm.find(cid)->infection.mind.target==hid&&!o.infectionMindVision());
    const auto remote=h.pvpm.find(cid)->infection.mind;
    c.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" Q 0 0 "+std::to_string(remote.request));drain(200);
    check("duplicate UDP activation does not stack or extend",h.pvpm.find(cid)->infection.mind.serial==remote.serial&&h.pvpm.find(cid)->infection.mind.until==remote.until);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    c.net.leave();drain(500);
    check("controller disconnect clears host paralysis and vision",!h.infectionMindControlled(hid)&&!h.infectionMindVision());
    h.pvpStart(PVP_INFECTION);drain(200);bool fresh=true;
    for(const auto& p:h.pvpm.pl)fresh&=p.infection.mind.request==0&&p.infection.mind.serial==0&&p.infection.mind.ready==0;
    check("new round clears lock and cooldown history",fresh);
    h.pvpStart(PVP_FFA);check("ordinary PvP has no mind restrictions or red vision",!h.infectionMindControlled(hid)&&!h.infectionMindVision());

    // Existing lift motion is an environmental carry, never a voluntary escape
    // from paralysis. Sample the same replicated trajectory at multiple times.
    if(const auto* city=mapDefByKey("night_city")){
        h.mapIndex=city->id;h.pvpm.mode=PVP_INFECTION;h.nightCity.map=city->id;h.nightCity.clock=20;
        auto& lift=h.nightCity.lifts[0];lift.phase=NC_MOVING;lift.from=0;lift.target=3;lift.began=20;
        InfectionMind riding;riding.anchor=nightCityLiftOrigin(0);riding.lift=0;riding.liftHeight=0;
        h.nightCity.clock=22;const auto middle=h.infectionMindPosition(riding);
        check("frozen passenger rides existing lift trajectory",middle.y>0&&middle.y<12&&std::fabs(middle.x-riding.anchor.x)<.001f&&std::fabs(middle.z-riding.anchor.z)<.001f);
        h.nightCity.clock=24;const auto arrived=h.infectionMindPosition(riding);
        check("frozen passenger reaches landing rather than being stranded in shaft",std::fabs(arrived.y-riding.anchor.y-12)<.001f);
        riding.lift=-1;check("ordinary frozen anchor does not inherit lift motion",length(h.infectionMindPosition(riding)-riding.anchor)<.001f);
    }

    std::ifstream file("assets/extraction/creatures/mind_controller.bwm",std::ios::binary);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());std::string error;
    check("real model passes strict topology normal and animation parser",extractionValidateAssetBytes(bytes,&error));
    Enemy e;e.creature=XC_CHOIR;e.mindForm=true;e.scale=.92f;e.alive=true;e.seed=17;
    std::vector<Vertex> idle,walk,cast;std::vector<uint32_t> indices;
    const bool loaded=extractionSampleImported(e,1,idle,&indices);e.animReach=1;e.animSpd=2;e.walkPhase=PI*.4f;extractionSampleImported(e,1.2f,walk);
    e.mindAge=1;e.mindRemaining=4;extractionSampleImported(e,1.4f,cast);
    float walking=0,casting=0;bool finite=true;
    if(idle.size()==walk.size()&&walk.size()==cast.size())for(size_t i=0;i<idle.size();++i){walking=std::max(walking,length(idle[i].pos-walk[i].pos));casting=std::max(casting,length(walk[i].pos-cast[i].pos));finite&=std::isfinite(cast[i].pos.x)&&std::isfinite(cast[i].normal.y)&&cast[i].pos.y>=-.002f;}
    e.mindRemaining=0;std::vector<Vertex> stride;
    for(int phase=0;phase<16;++phase){e.walkPhase=phase*2*PI/16;extractionSampleImported(e,1,stride);
        if(stride.size()==idle.size())for(size_t i=0;i<idle.size();++i)walking=std::max(walking,length(idle[i].pos-stride[i].pos));}
    check("distinct skinned body stays within renderer budget",loaded&&idle.size()>1000&&idle.size()<16384&&indices.size()<98304&&finite);
    logLine("[infection-mind] model walk=%.3f cast=%.3f",walking,casting);
    check("walk and psychic cast animate actual geometry",walking>.1f&&casting>.15f);
    e.alive=false;e.deathTime=1.4f;std::vector<Vertex> dead;extractionSampleImported(e,2,dead);float top=0;for(const auto& vertex:dead)top=std::max(top,vertex.pos.y);
    logLine("[infection-mind] model death top=%.3f",top);
    check("death animation puts body on ground",!dead.empty()&&top<.8f);
    cleanup();logLine("[infection-mind] summary %d passed %d failed",passed,failed);return failed;
}
