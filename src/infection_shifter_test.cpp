#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "extraction_assets.h"
#include "net_pvp_snapshot.h"
#include "armory_net.h"
#include "infection_shifter_view.h"

int runInfectionShifterTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-shifter] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    h.playerName="SHIFTER_HOST";c.playerName="HUMAN_CLIENT";o.playerName="OBSERVER";
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    // Prepare audio before opening the three UDP peers. Cold disk reads inside
    // this single-process fixture must not stop their real heartbeat clocks.
    check("offline sound device initializes",c.audio.initOffline(false,false));c.audio.setMusicMode(MUSIC_OFF);
    const auto idleMatch=c.pvpm;
    c.pvpm.active=true;c.pvpm.mode=PVP_INFECTION;c.pvpm.infection.phase=INFECTION_ACTIVE;
    check("positional voice assets load before peers connect",c.infectionVoiceReady()&&c.audio.clipsLoaded());
    c.pvpm=idleMatch;
    check("UDP host binds",h.net.host(0,false,map->id,"SHIFTER_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;int pumps=0;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}++pumps;Sleep(2);}while(pumps<5||int(end-GetTickCount())>0);};
    auto join=[&](Game& g,const char* name){g.net.beginJoin(h.net.hostPort(),"127.0.0.1",name);DWORD end=GetTickCount()+5000;do{drain(50);}while(g.net.status()!=NET_READY&&int(end-GetTickCount())>0);drain(100);};
    join(c,"HUMAN_CLIENT");join(o,"OBSERVER");
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three peers handshake with current protocol",joined&&NET_PROTO==119);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(100);};
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->pickups.clear();g->colliders.push_back({{-600,-2,-600},{600,0,600}});g->buildCollisionGrid();}};
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=true;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    auto pingRequest=[&](Game& sender,int target){
        const auto* p=h.pvpm.find(target);const auto* owner=h.pvpm.find(sender.pvpLocalId());
        const Vec3 at=p->pos+Vec3(0,1.8f,0);
        std::ostringstream out;out<<"MI PING "<<h.squadState.epoch<<' '<<owner->life<<' '<<++sender.squadState.request<<' '<<squad::ENEMY<<' '<<at.x<<' '<<at.y<<' '<<at.z;
        if(sender.net.isHost())h.squadInput(owner->id,out.str());else sender.net.sendModeInput(out.str());
    };
    auto marked=[&](const Game& viewer,int owner,int kind){
        return std::any_of(viewer.squadState.pings.begin(),viewer.squadState.pings.end(),[&](const squad::Ping& p){return p.owner==owner&&p.kind==kind;});
    };
    h.infectionPreference=INFECTION_SHAPE_SHIFTER;
    h.pvpStart(PVP_INFECTION);drain(300);h.pvpm.infectionStarters={cid,oid};advance(10.5f);emptyLane();
    place(h,{});place(c,{0,0,-1.5f});place(o,{12,0,-12});drain(200);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}h.infectionBroadcastState();drain(150);
    check("tenth class selected and synchronized",INFECTION_CLASS_COUNT==11&&h.pvpm.find(hid)->infection.kind==INFECTION_SHAPE_SHIFTER&&c.pvpm.find(hid)->infection.kind==INFECTION_SHAPE_SHIFTER);
    g_set.infectedClass=INFECTION_SHAPE_SHIFTER;settingsSaveTo("shifter-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("shifter-settings-test.cfg");std::remove("shifter-settings-test.cfg");
    check("tenth class settings persist",g_set.infectedClass==INFECTION_SHAPE_SHIFTER);
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(hid)->life;
    check("human and stale epoch life cannot transform",!h.infectionShapeAction(cid,epoch,c.pvpAppliedLife,1)&&!h.infectionShapeAction(hid,epoch-1,life,1)&&!h.infectionShapeAction(hid,epoch,life-1,1));
    check("invalid serial rejected",!h.infectionShapeAction(hid,epoch,life,0)&&!h.infectionShapeAction(hid,epoch,life,1000001));
    h.player.vel={1,0,-4};h.player.pitch=.2f;const auto velocity=h.player.vel;const auto position=h.player.pos;
    const auto original=h.weapons[W_M4].configuration;const bool configured=h.weapons[W_M4].armoryConfigured;
    // A real roster name must survive an incomplete transport identity, and
    // the host must capture it before the next owner pose repairs that cache.
    h.net.findById(cid)->name="PLAYER";h.pvpUpdate(0);
    check("placeholder transport name cannot overwrite known match name",h.pvpm.find(cid)->name=="HUMAN_CLIENT");
    pressG(h);h.infectionShapeUpdate();
    check("disguise captures known survivor name despite placeholder pose",h.pvpm.find(hid)->infection.shape.name=="HUMAN_CLIENT");
    h.net.findById(cid)->name="HUMAN_CLIENT";
    check("G preserves position velocity and vertical aim",length(h.player.pos-position)<.001f&&length(h.player.vel-velocity)<.001f&&std::fabs(h.player.pitch-.2f)<.001f);
    h.player.vel={};h.player.pitch=0;drain(300);
    auto first=h.pvpm.find(hid)->infection.shape;
    check("host copies nearest living human",h.infectionShapeHuman(hid)&&first.target==cid&&first.targetLife==c.pvpAppliedLife&&first.name=="HUMAN_CLIENT");
    check("both remote peers agree on disguise",c.infectionShapeHuman(hid)&&o.infectionShapeHuman(hid)&&c.pvpm.find(hid)->infection.shape.skin==first.skin&&o.pvpm.find(hid)->infection.shape.target==cid);
    check("owner and observers resolve the same copied identity",h.infectionShapeName(hid)=="HUMAN_CLIENT"&&c.infectionShapeName(hid)=="HUMAN_CLIENT"&&o.infectionShapeName(hid)=="HUMAN_CLIENT");
    check("disguise fools human presentation without changing allegiance",h.infectionShapeDeceives(cid,hid)&&c.infectionShapeDeceives(oid,hid)&&!h.infectionShapeDeceives(hid,hid));
    h.pvpm.find(hid)->infection.shape.name="PLAYER";h.infectionShapeUpdate();
    check("late named roster repairs an active placeholder identity",h.pvpm.find(hid)->infection.shape.name=="HUMAN_CLIENT");
    check("joined clients replace offline ping epochs with host epoch",h.squadState.epoch>0&&c.squadState.epoch==h.squadState.epoch&&o.squadState.epoch==h.squadState.epoch);
    pingRequest(c,hid);drain(350);
    for(auto* g:{&h,&c,&o}){logLine("[infection-shifter] ping peer=%d epoch=%d markers=%d map=%d mode=%d heartbeat=%.1f",g->pvpLocalId(),g->squadState.epoch,int(g->squadState.pings.size()),int(g->mapIndex),int(g->gameMode),g->squadState.heartbeat);for(const auto& p:g->squadState.pings)logLine("[infection-shifter] ping owner=%d kind=%d",p.owner,p.kind);}
    check("human ping of disguised host is a location marker on both clients",marked(h,cid,squad::OBJECTIVE)&&marked(c,cid,squad::OBJECTIVE)&&marked(o,cid,squad::OBJECTIVE));
    squad::Ping oldPin;oldPin.owner=cid;oldPin.kind=squad::ENEMY;oldPin.pos=h.pvpm.find(hid)->pos+Vec3(0,1.8f,0);
    check("previous red pin cannot reveal a transformed body",h.squadPingKind(oldPin)==squad::OBJECTIVE&&c.squadPingKind(oldPin)==squad::OBJECTIVE);
    check("disguise has exactly 20 percent human movement",std::fabs(h.pvpm.infectionSpeed(hid)-1.2f)<.0001f&&std::fabs(c.pvpm.infectionSpeed(hid)-1.2f)<.0001f);
    {
        const auto hostBody=h.player,humanBody=c.player;
        place(h,{});place(c,{});h.keys[g_set.key[ACT_FORWARD]]=c.keys[g_set.key[ACT_FORWARD]]=true;
        for(int i=0;i<100;++i){h.updatePlayerMotion(.02f);c.updatePlayerMotion(.02f);}
        const float humanSpeed=length(Vec3(c.player.vel.x,0,c.player.vel.z)),copySpeed=length(Vec3(h.player.vel.x,0,h.player.vel.z));
        logLine("[infection-shifter] walking human=%.3f disguised=%.3f",humanSpeed,copySpeed);
        check("real human movement controller reaches 1.2x speed",h.modernMotion()==c.modernMotion()&&humanSpeed>1&&std::fabs(copySpeed/humanSpeed-1.2f)<.025f);
        place(h,{});place(c,{});h.keys[g_set.key[ACT_JUMP]]=c.keys[g_set.key[ACT_JUMP]]=true;
        int hostHops=0,humanHops=0;bool hostGround=true,humanGround=true;
        for(int i=0;i<150;++i){
            h.updatePlayerMotion(.02f);c.updatePlayerMotion(.02f);
            if(hostGround&&!h.player.onGround)++hostHops;if(humanGround&&!c.player.onGround)++humanHops;
            hostGround=h.player.onGround;humanGround=c.player.onGround;
        }
        check("human and disguised shifter can both hold Space to bunny hop",hostHops>=4&&humanHops>=4);
        h.clearGameplayInput();c.clearGameplayInput();h.player=hostBody;c.player=humanBody;h.netPushLocal();c.netPushLocal();
    }
    h.pvpm.infection.event=INFECTION_HUNT_SURGE;check("horde bonuses do not accelerate disguise",std::fabs(h.pvpm.infectionSpeed(hid)-1.2f)<.0001f);h.pvpm.infection.event=0;
    const float health=h.pvpm.find(cid)->health;
    h.tryFire();h.melee();h.meleeStrike();
    bool blocked=true;for(int weapon:std::array<int,7>{W_M4,W_DEAGLE,W_RPG,-2,-1,PVP_FRAG_WEAPON,INFECTION_POUNCE_WEAPON})blocked&=!h.pvpDamage(hid,cid,90,false,h.player.pos,weapon);
    check("local fire claws and forged host damage are blocked",blocked&&h.meleeTimer==0&&h.vmFlash==0&&h.weapons[h.curWeapon].mag==0&&h.pvpm.find(cid)->health==health);
    check("decoy cannot use human gear or bash doors",!h.infectionFieldAction(hid,epoch,life,'F',1)&&!h.infectionFieldAction(hid,epoch,life,'N',2)&&!h.infectionWorldAction(hid,life,'J',0,0,0));
    check("duplicate request and rapid spam cannot double toggle",!h.infectionShapeAction(hid,epoch,life,first.request)&&!h.infectionShapeAction(hid,epoch,life,first.request+1)&&h.infectionShapeHuman(hid));
    advance(65);
    check("human disguise has no duration or recharge limit",h.infectionShapeHuman(hid)&&c.infectionShapeHuman(hid)&&h.pvpm.find(hid)->infection.shape.serial==first.serial);
    const bool sessionReady=h.net.peerCount()==3&&c.net.status()==NET_READY&&o.net.status()==NET_READY&&!h.pvpm.over;
    check("three peers remain connected through sustained disguise",sessionReady);
    if(!sessionReady){cleanup();logLine("[infection-shifter] summary %d passed %d failed",passed,failed);return failed;}
    // Exercise every operator and retain the host's canonical weapon build,
    // rather than trusting the disguise owner's requested skin or loadout.
    for(int skin=0;skin<SKIN_COUNT;++skin){
        const DWORD began=GetTickCount();
        logLine("[infection-shifter] operator=%d before reveal clientAge=%.2f observerAge=%.2f",skin,netSnapshotAge(h.net.findById(cid)->lastHeard),netSnapshotAge(h.net.findById(oid)->lastHeard));
        pressG(h);advance(.4f);
        logLine("[infection-shifter] operator=%d reveal elapsed=%lu ms over=%d",skin,GetTickCount()-began,h.pvpm.over);
        auto* human=h.net.findById(cid);human->skin=skin;human->weapon=skin%2?W_MP7:W_M4;
        human->armoryConfig=armory::fromLegacy(human->weapon,1,true,true,0);human->armoryConfigured=true;
        armory::Loadout kit;kit.build[0]=human->armoryConfig;kit.build[1]=armory::fromLegacy(W_DEAGLE,-1,false,false);human->loadout=netLoadoutEncode(kit);
        const auto expected=netArmoryEncode(human->armoryConfig);const auto kitToken=human->loadout;
        pressG(h);h.infectionShapeUpdate();drain(180);
        const auto& s=h.pvpm.find(hid)->infection.shape;
        check("operator weapon attachments and carried loadout copied",s.skin==skin&&netArmoryEncode(s.weapon)==expected&&s.loadout==kitToken&&h.viewHandSkin()==skin&&c.pvpm.find(hid)->infection.shape.skin==skin);
        check("copied gun stays inert and matches first person build",h.curWeapon==s.weapon.weapon&&netArmoryEncode(h.weapons[h.curWeapon].configuration)==expected&&h.weapons[h.curWeapon].mag==0);
        advance(.4f);
    }
    check("disguise keeps actual infected allegiance",h.pvpm.find(hid)->team==INFECTION_INFECTED&&h.net.findById(hid)->team==INFECTION_INFECTED&&!h.pvpm.sameSide(*h.pvpm.find(hid),*h.pvpm.find(cid)));
    // Offline mixing uses the actual positional voice channel, without playing
    // audio on the user's speakers or depending on a sound device.
    // The listener has stood here for over a minute: without this, camping paranoia would give the disguise its roar back.
    c.infectionPhantomUntil=0;
    c.infectionVoiceEpoch=-1;c.infectionVoiceUpdate();
    std::vector<short> pcm(8192);c.audio.renderOffline(pcm.data(),4096);long long energy=0;for(short v:pcm)energy+=std::abs(int(v));
    logLine("[infection-shifter] breath: speaker %d of %d, clip %d, %.2f s left, energy %lld, paranoid %d after %.0f s in one place, distance %.2f",c.infectionVoiceSpeaker,hid,c.infectionVoiceLast,c.infectionVoiceUntil-c.gameTime,energy,int(c.pvpm.infectionParanoid(cid)),c.pvpm.infectionCampTime(cid),length(c.pvpm.find(hid)->pos-c.player.pos));
    check("nearby survivor hears actual monster breathing clip",c.infectionVoiceSpeaker==hid&&c.infectionVoiceLast==2&&c.infectionVoiceUntil>c.gameTime&&energy>100);
    place(c,{0,0,-30});drain(150);c.audio.stopClip();c.infectionVoiceUntil=0;c.infectionVoiceScan=0;c.infectionVoices[hid].shapeBreathAt=-1;c.infectionVoiceUpdate();
    check("breathing cannot broadcast disguise across map",c.infectionVoiceUntil<=c.gameTime);c.audio.shutdown();place(c,{0,0,-1.5f});drain(150);
    auto* target=h.pvpm.find(cid);target->connected=false;h.infectionShapeUpdate();
    check("copied human leaving does not remove indefinite disguise",h.infectionShapeHuman(hid));target->connected=true;
    const float before=h.pvpm.find(hid)->health;check("humans can damage disguised body normally",h.pvpDamage(cid,hid,20,false,c.player.pos,W_M4)&&h.pvpm.find(hid)->health<before);drain(180);
    pressG(h);advance(.4f);
    check("G reveals on all peers and restores old weapon configuration",!h.infectionShapeHuman(hid)&&!c.infectionShapeHuman(hid)&&!o.infectionShapeHuman(hid)&&h.weapons[W_M4].armoryConfigured==configured&&netArmoryEncode(h.weapons[W_M4].configuration)==netArmoryEncode(original));
    advance(.6f);pingRequest(c,hid);drain(250);
    check("revealed monster can again receive a red enemy pin",marked(h,cid,squad::ENEMY)&&marked(c,cid,squad::ENEMY)&&marked(o,cid,squad::ENEMY)&&h.squadPingKind(oldPin)==squad::ENEMY);
    advance(.5f);pressG(h);drain(200);
    check("existing enemy pin becomes a blue location while body is disguised",marked(c,cid,squad::ENEMY)&&std::all_of(c.squadState.pings.begin(),c.squadState.pings.end(),[&](const squad::Ping& p){return p.owner!=cid||c.squadPingKind(p)==squad::OBJECTIVE;}));
    advance(.4f);pressG(h);advance(.4f);
    h.pvpm.find(cid)->connected=h.pvpm.find(oid)->connected=false;
    check("no living human gives feedback without acquiring disguise",!h.infectionShapeAction(hid,epoch,life,h.pvpm.find(hid)->infection.shape.request+1)&&h.pvpm.find(hid)->infection.shape.result==ISH_NO_HUMAN&&!h.infectionShapeHuman(hid));
    h.pvpm.find(cid)->connected=h.pvpm.find(oid)->connected=true;h.infectionBroadcastState();
    place(h,{});place(c,{0,0,-1.5f});drain(150);
    check("human is at full health before the revealed claw",h.pvpm.find(cid)->team==INFECTION_SURVIVOR&&h.pvpm.find(cid)->health>=100);
    h.melee();advance(1);
    check("one revealed claw infects a full-health human",h.pvpm.find(cid)->team==INFECTION_INFECTED&&!h.pvpm.find(cid)->alive);
    // Host-owned disguise: the sole survivor is on a remote client. Copy a
    // converted player's original operator, not that survivor's own identity.
    advance(3);place(h,{});place(c,{0,0,-4});place(o,{0,0,-1.5f});drain(180);
    const int allySkin=h.net.findById(cid)->skin;
    pressG(h);drain(450);
    const auto hostMask=h.pvpm.find(hid)->infection.shape;
    const auto clientIllusion=infectionShapeIllusion(o.pvpm,oid);
    check("last survivor forces host to copy an infected identity",hostMask.human&&hostMask.target==cid&&hostMask.name=="HUMAN_CLIENT"&&hostMask.skin==allySkin);
    check("only last survivor client receives the false human roster",clientIllusion.actor==hid&&clientIllusion.row==cid&&clientIllusion.name=="HUMAN_CLIENT"&&!infectionShapeIllusion(h.pvpm,hid)&&!infectionShapeIllusion(c.pvpm,cid));
    check("false roster leaves authoritative teams and counts untouched",h.pvpm.infectionCount(INFECTION_SURVIVOR)==1&&h.pvpm.infectionCount(INFECTION_INFECTED)==2&&h.pvpm.find(cid)->team==INFECTION_INFECTED&&!h.pvpm.over);
    advance(.4f);pressG(h);drain(300);
    check("revealing removes the remote survivor illusion",!infectionShapeIllusion(o.pvpm,oid));
    // Reverse ownership and use the real reliable MI IF path under loss and
    // duplication; the host and another client must see the same identity.
    h.infectionPreference=INFECTION_RUNNER;c.infectionPreference=INFECTION_SHAPE_SHIFTER;
    h.pvpStart(PVP_INFECTION);drain(300);h.pvpm.infectionStarters={hid,oid};advance(10.5f);emptyLane();
    place(c,{});place(h,{0,0,-1.5f});place(o,{12,0,-12});drain(180);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}h.infectionBroadcastState();drain(150);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,391+g->net.myId());
    pressG(c);drain(1800);
    check("remote G disguises with loss and duplication",h.infectionShapeHuman(cid)&&c.infectionShapeHuman(cid)&&o.infectionShapeHuman(cid)&&h.pvpm.find(cid)->infection.shape.target==hid);
    check("remote disguise copies host name on owner and both observers",h.infectionShapeName(cid)=="SHIFTER_HOST"&&c.infectionShapeName(cid)=="SHIFTER_HOST"&&o.infectionShapeName(cid)=="SHIFTER_HOST");
    pingRequest(h,cid);drain(600);
    check("host ping of disguised client remains a location under packet loss",marked(h,hid,squad::OBJECTIVE)&&marked(o,hid,squad::OBJECTIVE));
    auto remote=h.pvpm.find(cid)->infection.shape;
    c.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" D "+std::to_string(remote.request)+" 0 0");drain(300);
    check("retransmission does not undo disguise",h.pvpm.find(cid)->infection.shape.serial==remote.serial&&h.infectionShapeHuman(cid));
    check("remote decoy cannot hit host",!h.pvpDamage(cid,hid,50,false,c.player.pos,-2)&&!h.pvpDamage(cid,hid,50,false,c.player.pos,W_M4));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    auto snapshot=h.pvpm.snapshot();snapshot.map=h.mapIndex;PvpSnapshot decoded;
    check("IF21 shape state round trips",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    for(int invalid=0;invalid<7;++invalid){auto bad=remote;if(invalid==0)bad.skin=SKIN_COUNT;if(invalid==1)bad.life++;if(invalid==2)bad.targetLife=0;if(invalid==3)bad.at=h.pvpm.t+1;if(invalid==4)bad.name="bad\nname";if(invalid==5)bad.loadout="invalid";if(invalid==6)bad.serial=bad.request+1;
        std::ostringstream out;infectionShapeEncode(out,bad);std::istringstream reader(out.str());InfectionShape result;
        check("malformed disguise snapshot rejected",!infectionShapeDecode(reader,result,remote.life,h.pvpm.t));}
    auto crowd=snapshot;crowd.pl.clear();crowd.infection.playersAtStart=8;crowd.infection.first=crowd.infection.last=-1;
    for(int id=1;id<=8;++id){PvpSnapshot::Pl p;p.id=id;p.life=1;p.alive=p.connected=true;p.team=id==8?INFECTION_SURVIVOR:INFECTION_INFECTED;
        p.infection.kind=p.infection.selected=INFECTION_SHAPE_SHIFTER;if(id<8){p.infection.shape=remote;p.infection.shape.life=1;p.infection.shape.target=8;p.infection.shape.targetLife=1;p.infection.shape.name=std::string(23,'x');armory::Loadout kit;p.infection.shape.loadout=netLoadoutEncode(kit);}crowd.pl.push_back(p);}
    const auto wire=pvpEncodeState(crowd);const auto packets=netPvpPackets(wire);NetPvpAssembly assembly;std::string assembled;
    for(auto it=packets.rbegin();it!=packets.rend();++it)assembly.push(it->c_str(),1,assembled);
    check("eight player identity snapshot stays within fragment budget",packets.size()>1&&wire.size()<=7200&&assembled==wire&&pvpDecodeState(assembled.c_str(),decoded));
    logLine("[infection-shifter] eight-player bytes=%d fragments=%d",int(wire.size()),int(packets.size()));

    // Client-owned disguise: convert the other human through actual remote
    // claw input, leaving the host as the last survivor.
    advance(.4f);pressG(c);advance(.4f);place(c,{12,0,-10.5f});place(o,{12,0,-12});drain(180);
    for(int i=0;i<3;++i){c.melee();advance(1.f);}
    check("remote claws create a real last-survivor situation",h.pvpm.find(oid)->team==INFECTION_INFECTED&&h.pvpm.infectionCount(INFECTION_SURVIVOR)==1);
    advance(3);place(c,{});place(h,{0,0,-1.5f});place(o,{12,0,-12});drain(180);
    const auto truthBefore=h.pvpm.snapshot();const float survivorHealth=h.pvpm.find(hid)->health;
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,617+g->net.myId());
    pressG(c);drain(1800);
    const auto lastMask=h.pvpm.find(cid)->infection.shape;
    const auto hostIllusion=infectionShapeIllusion(h.pvpm,hid);
    check("remote last-survivor disguise copies infected rather than nearby human",lastMask.human&&lastMask.target==oid&&lastMask.name=="OBSERVER"&&c.infectionShapeName(cid)=="OBSERVER");
    check("host sees exactly one fabricated survivor under loss and duplication",hostIllusion.actor==cid&&hostIllusion.row==oid&&hostIllusion.name=="OBSERVER"&&!infectionShapeIllusion(c.pvpm,cid)&&!infectionShapeIllusion(o.pvpm,oid));
    const auto truthAfter=h.pvpm.snapshot();
    check("view projection changes no health score or actual population",h.pvpm.infectionCount(INFECTION_SURVIVOR)==1&&h.pvpm.find(hid)->health==survivorHealth&&h.pvpm.find(oid)->team==INFECTION_INFECTED&&truthAfter.teamScore[0]==truthBefore.teamScore[0]&&truthAfter.teamScore[1]==truthBefore.teamScore[1]);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    {
        auto viewMatch=h.pvpm;auto* second=viewMatch.find(oid);
        second->infection.kind=INFECTION_SHAPE_SHIFTER;second->infection.shape=lastMask;
        second->infection.shape.life=second->life;second->infection.shape.target=cid;
        second->infection.shape.targetLife=viewMatch.find(cid)->life;second->infection.shape.name="HUMAN_CLIENT";second->infection.shape.at+=.1f;
        const auto multiple=infectionShapeIllusion(viewMatch,hid);int extra=0;
        for(const auto& p:viewMatch.pl)if(multiple.replaces(p.id))++extra;
        check("multiple disguised casters still fabricate only one extra human",multiple.actor==cid&&extra==1);
        viewMatch.find(cid)->alive=false;
        check("another active mimic takes over after the selected caster dies",infectionShapeIllusion(viewMatch,hid).actor==oid);
        viewMatch.find(oid)->alive=false;
        check("all casters dying clears the false roster",!infectionShapeIllusion(viewMatch,hid));
        viewMatch=h.pvpm;viewMatch.find(oid)->connected=false;
        const auto disconnected=infectionShapeIllusion(viewMatch,hid);int visible=0,copied=0;
        for(const auto& p:viewMatch.pl)if(p.present&&!disconnected.hides(p.id)){
            ++visible;if((disconnected.replaces(p.id)?disconnected.name:p.name)==lastMask.name)++copied;
        }
        check("reconnecting source leaves one copied name and exactly two visible rows",disconnected.row==cid&&visible==2&&copied==1);
        viewMatch.removePlayer(oid);
        check("departed identity falls back to the caster row",infectionShapeIllusion(viewMatch,hid).row==cid);
        viewMatch=h.pvpm;viewMatch.over=true;
        check("finished match exposes the true scoreboard",!infectionShapeIllusion(viewMatch,hid));
        viewMatch=h.pvpm;viewMatch.find(hid)->alive=false;
        check("dead survivors never keep the illusion",!infectionShapeIllusion(viewMatch,hid));
        viewMatch.infectionCheckEnd();
        check("false survivor cannot prevent the infected victory",viewMatch.over&&viewMatch.winnerTeam==INFECTION_INFECTED);
        viewMatch=h.pvpm;viewMatch.timeLeft=0;viewMatch.infectionCheckEnd();
        check("timeout still awards the real surviving human",viewMatch.over&&viewMatch.winnerTeam==INFECTION_SURVIVOR&&!infectionShapeIllusion(viewMatch,hid));
        viewMatch=h.pvpm;viewMatch.find(oid)->team=INFECTION_SURVIVOR;
        check("two real humans disable the last-survivor illusion",!infectionShapeIllusion(viewMatch,hid));
    }
    // With no other connected infected, the mask uses its own original human
    // identity. Only the host chooses this fallback; G still needs no charges.
    advance(.4f);pressG(c);advance(.4f);
    h.pvpm.find(oid)->connected=false;
    const bool soloMask=h.infectionShapeAction(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,h.pvpm.find(cid)->infection.shape.request+1);
    check("one-versus-one copies own operator instead of the lone human",soloMask&&h.pvpm.find(cid)->infection.shape.target==cid&&h.pvpm.find(cid)->infection.shape.name=="HUMAN_CLIENT");
    h.pvpm.find(oid)->connected=true;h.infectionBroadcastState();drain(300);
    check("self-identity illusion replicates without a new wire format",infectionShapeIllusion(h.pvpm,hid).row==cid&&c.pvpm.find(cid)->infection.shape.target==cid);
    check("human can kill disguised remote player",h.pvpDamage(hid,cid,500,false,h.player.pos,W_M4));drain(250);
    check("death clears disguise and damage protection on all peers",!h.infectionShapeHuman(cid)&&!c.infectionShapeHuman(cid)&&!o.infectionShapeHuman(cid)&&c.infectionShapeControl.savedWeapon<0);
    check("caster death immediately restores real survivor count in the view",!infectionShapeIllusion(h.pvpm,hid));
    advance(3);check("respawn starts as monster",h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->infection.shape.serial==0&&!c.infectionShapeHuman(cid));
    pressG(c);drain(300);const int used=h.pvpm.find(cid)->infection.respawnsUsed;
    c.infectionPreference=INFECTION_TELEPORTER;h.infectionChooseClass(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,INFECTION_TELEPORTER);advance(3);
    check("changing class removes copied hands and disguise without life cost",h.pvpm.find(cid)->infection.kind==INFECTION_TELEPORTER&&!c.infectionShapeHuman(cid)&&c.infectionShapeControl.savedWeapon<0&&h.pvpm.find(cid)->infection.respawnsUsed==used);
    h.pvpStart(PVP_INFECTION);drain(180);bool fresh=true;for(const auto& p:h.pvpm.pl)fresh&=p.infection.shape.serial==0&&p.infection.shape.request==0;
    check("new round resets disguise history",fresh);
    h.pvpStart(PVP_FFA);check("normal PvP has no disguise or attack restrictions",!h.infectionShapeHuman(hid)&&!h.infectionShapePacified(hid)&&h.infectionShapeControl.savedWeapon<0);

    std::ifstream file("assets/extraction/creatures/shape_shifter.bwm",std::ios::binary);std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());std::string error;
    check("authored model passes strict geometry normal and animation parser",extractionValidateAssetBytes(bytes,&error));
    Enemy e;e.creature=XC_CHOIR;e.shifterForm=true;e.alive=true;e.seed=17;
    std::vector<Vertex> idle,walk,cast,dead;std::vector<uint32_t> indices;
    const bool loaded=extractionSampleImported(e,1,idle,&indices);e.animReach=1;e.animSpd=2;e.walkPhase=PI*.6f;extractionSampleImported(e,1.2f,walk);
    e.shifterAge=INFECTION_SHAPE_TRANSITION*.5f;extractionSampleImported(e,1.4f,cast);
    float walking=0,casting=0;bool finite=true;
    if(idle.size()==walk.size()&&walk.size()==cast.size())for(size_t i=0;i<idle.size();++i){walking=std::max(walking,length(idle[i].pos-walk[i].pos));casting=std::max(casting,length(walk[i].pos-cast[i].pos));finite&=std::isfinite(cast[i].pos.x)&&std::isfinite(cast[i].normal.y)&&cast[i].pos.y>=-.002f;}
    check("distinct character fits renderer budget",loaded&&idle.size()>1000&&idle.size()<16384&&indices.size()<98304&&finite);
    check("walking and morphing animate actual body geometry",walking>.1f&&casting>.15f);
    e.alive=false;e.deathTime=1.4f;extractionSampleImported(e,2,dead);float top=0;for(const auto& v:dead)top=std::max(top,v.pos.y);
    check("death animation settles onto floor",!dead.empty()&&top<.8f);
    cleanup();logLine("[infection-shifter] summary %d passed %d failed",passed,failed);return failed;
}
