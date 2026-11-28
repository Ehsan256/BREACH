#include "game.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <psapi.h>

namespace {
const std::array<const char*,4> roles={{"host","client1","client2","client3"}};
struct Lifecycle {
    Game* owner=nullptr;
    bool host=false,impaired=false,started=false,failed=false,reported=false,finish=false;
    int frame=0,firstEpoch=-1,epoch=-1,turn=-1,stage=-1,key=0,stageFrame=0;
    int checks=0,failures=0,results=0,restored=0,reconnectId=-1,leaveId=-1,oldLeaveId=-1;
    int victim=-1,victimLife=0,recoveryLife=0,blackoutCount=0,lastResends=0;
    float recoveryHealth=0;
    bool deathSeen=false,respawnSeen=false,recoverySaved=false,recovered=false,resultSeen=false;
    bool blackout=false,left=false,rejoined=false,rematchSent=false,oldSent=false;
    ULONGLONG blackoutUntil=0,stageSince=0;
    ULONGLONG injuryNext=0,injuryStable=0;
    float injuryObserved=-1;
    std::string role,leavingRole;
    std::map<int,std::string> identity;
    std::map<int,int> shotsBefore,siegeLives;
    std::set<int> firstSantas;
    std::set<std::pair<int,int>> rounds;
    std::vector<std::string> oldPackets;
    size_t warm=0,peak=0,last=0,cells=0;
};
Lifecycle life;
size_t memoryBytes(){
    using Query=BOOL(WINAPI*)(HANDLE,PROCESS_MEMORY_COUNTERS*,DWORD);
    const auto query=(Query)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");
    PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof m;
    return query&&query(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&m,sizeof m)?m.PrivateUsage:0;
}
void verify(const char* name,bool okay){++life.checks;if(!okay){++life.failures;life.failed=true;}logLine("[christmas-lifecycle] %s %s",okay?"PASS":"FAIL",name);}
std::string path(const std::string& role,int key,const std::string& tag){const char* folder=std::getenv("MW4_CHRISTMAS_SOAK_SYNC");return std::string(folder?folder:"")+"/lifecycle-"+role+"-"+std::to_string(key)+"-"+tag;}
bool exists(const std::string& file){return GetFileAttributesA(file.c_str())!=INVALID_FILE_ATTRIBUTES;}
void mark(const std::string& role,int key,const std::string& tag){const auto file=path(role,key,tag);if(!exists(file))if(FILE* f=std::fopen(file.c_str(),"wb")){std::fputs("local observation complete",f);std::fclose(f);}}
bool all(int key,const std::string& tag,const std::string& except={}){for(const char* role:roles)if(role!=except&&!exists(path(role,key,tag)))return false;return true;}
bool sheltersRestored(const ChristmasStructures& pieces){const auto& defs=christmasStructureLayout();for(size_t i=0;i<defs.size()&&i<pieces.items.size();++i)if(defs[i].kind==CHS_NORMAL&&pieces.items[i].health<=0)return false;return true;}
}

// Four real rendered peers. Placements and deadlines are scripted, but guns,
// fatalities, owner vitals, reloads, socket recovery, late joins and PN rematch
// launches execute the production path. Files only coordinate test actions or
// acknowledge state that each peer has already received through UDP.
bool christmasLifecycleProbe(Game& g,float){
    const char* enabled=std::getenv("MW4_CHRISTMAS_LIFECYCLE");
    const char* role=std::getenv("MW4_CHRISTMAS_SOAK");
    if(!enabled||std::atoi(enabled)!=1||!role||!*role||!g.demo)return false;
    if(life.owner!=&g){life=Lifecycle();life.owner=&g;life.role=role;life.host=life.role=="host";}
    ++life.frame;
    const ULONGLONG wall=GetTickCount64();
    if(life.blackout&&wall>=life.blackoutUntil){
        g.net.setTestImpairment(life.impaired?.10f:0,life.impaired?.12f:0,9001+g.pvpLocalId());
        life.blackout=false;mark(life.role,2,"network-restored");
        logLine("[christmas-lifecycle] outgoing transport restored role=%s",role);
    }
    // update() also calls this hook while NET_LOST so a timed transport fault
    // can end. Do not advance game state or inject input during reconnection.
    if(g.net.status()==NET_LOST||g.net.status()==NET_FAILED)return true;
    if(life.frame==1){
        const char* portText=std::getenv("MW4_CHRISTMAS_SOAK_PORT");const int port=portText?std::atoi(portText):26097;
        g.pvpStop();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.demoStatic=true;g.hostilesEnabled=false;g.pvpBotCount=0;
        g.botRoster.clear();g.enemies.clear();g.toSpawn=0;g.freecam=true;g.clearGameplayInput();g.playerName="LIFE_"+life.role;
        g.vm.dbgInit=true;g.vm.dbgFlags=0;
        if(life.host){verify("four-player private host socket",g.net.host(port,false,g.mapIndex,g.playerName));g.net.configureSession(g.mapIndex,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,g.matchApplied);}
        else g.net.beginJoin(port,"127.0.0.1",g.playerName);
        const char* fault=std::getenv("MW4_CHRISTMAS_SOAK_IMPAIRED");life.impaired=fault&&std::atoi(fault)!=0;
        if(life.impaired)g.net.setTestImpairment(.10f,.12f,8100+int(std::find(roles.begin(),roles.end(),life.role)-roles.begin()));
        life.cells=g.christmasStructures.items.size();
    }
    if(life.host&&!life.started&&g.net.peerCount()==4){verify("four UDP participants enter the first match",g.pvpStart(PVP_CHRISTMAS));life.started=true;}
    // This peer intentionally left the lobby and has no current campaign until
    // the host reaches Siege; its fresh join must be an eliminated spectator.
    if(life.left&&!life.rejoined&&exists(path("host",5,"join-siege"))){
        const char* text=std::getenv("MW4_CHRISTMAS_SOAK_PORT");g.net.beginJoin(text?std::atoi(text):26097,"127.0.0.1",g.playerName);life.rejoined=true;
    }
    if(g.christmasOn()&&g.christmas.started){
        auto& s=g.christmas;const int local=g.pvpLocalId();auto* me=s.find(local);
        if(life.firstEpoch<0)life.firstEpoch=s.epoch;
        const bool rematch=s.epoch!=life.firstEpoch;
        const int key=(rematch?100:0)+s.turn;
        for(const auto& p:s.players)if(const auto* record=g.pvpm.find(p.id))if(record->name.rfind("LIFE_",0)==0)life.identity[p.id]=record->name.substr(5);
        std::vector<int> cookies;for(const auto& p:s.players)if(p.connected&&p.id!=s.santaId)cookies.push_back(p.id);std::sort(cookies.begin(),cookies.end());
        if(life.epoch!=s.epoch||life.turn!=s.turn){
            life.epoch=s.epoch;life.turn=s.turn;life.key=key;life.stage=-1;life.rounds.insert({s.epoch,s.turn});
            life.deathSeen=life.respawnSeen=life.resultSeen=false;
            life.victim=cookies.empty()?-1:cookies.front();life.victimLife=life.victim>0?s.find(life.victim)->life:0;
            life.shotsBefore.clear();for(const auto& p:s.players)life.shotsBefore[p.id]=p.gunShot;
            if(!rematch&&s.turn<=4)life.firstSantas.insert(s.santaId);
            if(!rematch&&s.turn==2){for(int id:cookies)if(life.identity[id]!="host"){life.reconnectId=id;break;}}
            if(!rematch&&s.turn==5){for(auto it=cookies.rbegin();it!=cookies.rend();++it)if(life.identity[*it]!="host"){life.leaveId=life.oldLeaveId=*it;life.leavingRole=life.identity[*it];break;}}
            logLine("[christmas-lifecycle] round role=%s epoch=%d turn=%d santa=%d roster=%d",role,s.epoch,s.turn,s.santaId,s.connectedCount());
        }
        if(life.stage!=s.stage){life.stage=s.stage;if(s.stage==CHRISTMAS_SIEGE){life.siegeLives.clear();for(const auto& p:s.players)life.siegeLives[p.id]=p.life;}life.stageFrame=life.frame;life.stageSince=wall;logLine("[christmas-lifecycle] stage role=%s key=%d stage=%d serial=%d",role,key,s.stage,s.stageSerial);}
        const int age=life.frame-life.stageFrame;
        g.clearGameplayInput();g.vm.dbgInit=true;g.vm.dbgFlags=0;g.player.vel={};
        const auto* santa=s.find(s.santaId);
        const Vec3 target=(s.stage==CHRISTMAS_HUNT?s.renderSleigh:santa?santa->pos:Vec3())+Vec3(0,1,0),camera=target+Vec3(11,5,15),look=normalize(target-camera);
        g.freecam=true;g.freecamPos=camera;g.freecamYaw=std::atan2(-look.x,-look.z);g.freecamPitch=std::asin(look.y);
        g.curWeapon=s.stage==CHRISTMAS_KINGDOM?1:0;
        if(life.host){
            if(s.phase==CHRISTMAS_PREPARATION)s.phaseLeft=std::min(s.phaseLeft,.8f);
            if(s.prepLeft>0)s.prepLeft=std::min(s.prepLeft,1.f);
            for(auto& p:g.pvpm.pl)p.protectUntil=0;
            if(s.fighting())s.phaseLeft=s.stage==CHRISTMAS_HUNT?240:s.stage==CHRISTMAS_SIEGE?150:100;
            if(s.stage==CHRISTMAS_HUNT){s.sleighPos=s.renderSleigh={0,28,-450};s.sleighVel={};s.flightTarget=s.sleighPos;s.nextFlight=s.clock+100;}
        }
        std::string skip=(!rematch&&s.turn==5&&life.left&&!life.rejoined)?life.role:"";
        if(!rematch&&s.turn==5&&!exists(path("host",5,"late-ready")))skip=life.leavingRole;
        const std::string stageTag="stage"+std::to_string(s.stage);
        bool ready=g.christmasStructures.ready&&g.christmasStructures.stageSerial==s.stageSerial&&me&&(me->status!=CHRISTMAS_ALIVE||g.pvpAppliedLife==me->life);
        if(ready&&me->status==CHRISTMAS_ALIVE){const auto* body=g.pvpm.find(local);ready=body&&body->alive&&body->life==me->life&&g.player.health>0&&g.state==ST_PLAY;}
        if(ready&&g.christmasRt.teleports[local]==me->teleportSerial)mark(life.role,key,stageTag+"-ready");
        if(life.host&&all(key,stageTag+"-ready",skip)){
            bool ack=true;for(const auto& p:s.players)if(p.connected&&p.status==CHRISTMAS_ALIVE)ack&=!g.christmasRt.teleportPending[p.id];
            if(ack)mark("host",key,stageTag+"-go");
        }
        const bool proceed=exists(path("host",key,stageTag+"-go"));
        if(!proceed&&me)g.player.pos=me->pos;
        if(s.stage==CHRISTMAS_HUNT&&ready&&!exists(path(life.role,key,"fresh"))){
            bool fresh=s.roundWinner==-1&&s.stage==CHRISTMAS_HUNT&&s.balls.empty()&&s.marshmallows.empty()&&s.santaHealth==1000;
            for(const auto& p:s.players)if(p.connected){const auto* body=g.pvpm.find(p.id);fresh&=p.status==CHRISTMAS_ALIVE&&body&&body->alive&&body->life==p.life&&std::fabs(body->health-(p.id==s.santaId?1000.f:100.f))<.1f&&p.cookieOwned==0&&p.lootMask==0;}
            if(fresh){verify("new round restores all four lives health and equipment",true);verify("new round restores shelter collision ownership",sheltersRestored(g.christmasStructures)&&g.christmasStructures.items.size()==life.cells);++life.restored;mark(life.role,key,"fresh");}
        }
        auto aimFire=[&](int id){
            const auto* body=g.pvpm.find(id);if(!body||!body->alive||!me||me->status!=CHRISTMAS_ALIVE)return;
            g.freecam=false;g.player.recoilYaw=g.player.recoilPitch=0;
            const Vec3 eye=g.player.pos+Vec3(0,s.stage==CHRISTMAS_HUNT?1.25f:1.7f,0),d=normalize(body->pos+Vec3(0,1.05f,0)-eye);
            g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::asin(clampf(d.y,-1,1));g.mouseDown[0]=g.mousePressed[0]=true;g.mouseDown[1]=true;
            auto& gun=g.weapons[g.curWeapon];if(gun.mag==0&&!gun.reloading)g.pressed[g_set.key[ACT_RELOAD]]=true;
        };
        if(s.fighting()&&proceed&&s.stage==CHRISTMAS_HUNT){
            if(me&&local!=s.santaId&&me->status==CHRISTMAS_ALIVE)g.player.pos={float(std::find(cookies.begin(),cookies.end(),local)-cookies.begin())*4-4,0,-430};
            if(!rematch&&s.turn==1){
                const auto* victim=s.find(life.victim);const auto* body=g.pvpm.find(life.victim);
                if(local==s.santaId&&victim&&victim->life==life.victimLife&&victim->status==CHRISTMAS_ALIVE)aimFire(life.victim);
                if(victim&&victim->status==CHRISTMAS_RESPAWNING&&body&&!body->alive&&body->health<=0&&(local!=life.victim||g.state==ST_DEAD)&&!life.deathSeen){verify("real Hunt gunfire kills and synchronizes the dead owner",victim->life==life.victimLife);life.deathSeen=true;mark(life.role,key,"hunt-death");}
                if(victim&&victim->life>life.victimLife&&victim->status==CHRISTMAS_ALIVE&&body&&body->alive&&body->health==100&&(local!=life.victim||(g.state==ST_PLAY&&g.player.health==100&&g.pvpAppliedLife==victim->life))&&!life.respawnSeen){verify("Hunt death grants exactly one new life after its respawn",victim->life==life.victimLife+1);life.respawnSeen=true;mark(life.role,key,"hunt-respawn");}
                if(life.host&&all(key,"hunt-death")&&all(key,"hunt-respawn"))s.phaseLeft=.00001f;
            }else if(!rematch&&s.turn==2){
                const auto* cp=s.find(life.reconnectId);const auto* body=g.pvpm.find(life.reconnectId);
                if(local==s.santaId&&body&&body->health>=100&&age>=30&&!exists(path("host",2,"wound"))&&wall>=life.injuryNext){aimFire(life.reconnectId);life.injuryNext=wall+1500;}
                if(life.host&&body&&body->health>0&&body->health<100)mark("host",2,"wound");
                if(body&&body->health!=life.injuryObserved){life.injuryObserved=body->health;life.injuryStable=wall;}
                if(cp&&body&&body->alive&&body->health>0&&body->health<100&&!life.recoverySaved&&exists(path("host",2,"wound"))&&wall-life.injuryStable>=600){life.recoverySaved=true;life.recoveryLife=cp->life;life.recoveryHealth=body->health;mark(life.role,2,"injured");}
                if(local==life.reconnectId&&all(2,"injured")&&life.blackoutCount==0){life.blackoutCount=1;life.blackout=true;life.blackoutUntil=wall+14500;g.net.setTestImpairment(1,0,1);mark(life.role,2,"blackout");logLine("[christmas-lifecycle] genuine outgoing blackout role=%s id=%d life=%d hp=%.1f",role,local,life.recoveryLife,life.recoveryHealth);}
                const auto* peer=g.net.findById(life.reconnectId);
                if(life.host&&peer&&peer->disconnected&&cp&&!exists(path("host",2,"gap"))){verify("real packet blackout reserves the existing campaign identity",cp->life==life.recoveryLife);mark("host",2,"gap");}
                if(exists(path("host",2,"gap"))&&exists(path(life.identity[life.reconnectId],2,"network-restored"))&&cp&&cp->connected&&peer&&!peer->disconnected&&body&&body->alive&&!life.recovered){
                    verify("authenticated recovery preserves identity life and wounded health",cp->life==life.recoveryLife&&std::fabs(body->health-life.recoveryHealth)<.1f&&(local!=life.reconnectId||(g.pvpLocalId()==life.reconnectId&&g.player.health==body->health&&g.pvpAppliedLife==cp->life)));
                    verify("recovery does not duplicate the four-player roster",s.connectedCount()==4&&std::count_if(s.players.begin(),s.players.end(),[&](const auto& p){return p.id==life.reconnectId;})==1);
                    life.recovered=true;mark(life.role,2,"recovered");
                }
                if(life.host&&all(2,"recovered"))s.phaseLeft=.00001f;
            }else if(!rematch&&s.turn==5){
                if(local==life.leaveId&&!life.left&&all(key,"fresh")){
                    life.left=true;mark(life.role,5,"left");g.net.leave();g.pvpStop();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;return true;
                }
                const auto* departed=s.find(life.oldLeaveId);
                if(departed&&!departed->connected&&s.connectedCount()==3){mark(life.role,5,"left-observed");}
                if(life.host&&all(5,"left-observed",life.leavingRole))s.phaseLeft=.00001f;
            }else if(life.host&&all(key,"fresh")&&(!rematch||(all(key,"rematch")&&life.oldSent&&age>=25)))s.phaseLeft=.00001f;
        }
        if(!rematch&&s.turn==5&&s.stage==CHRISTMAS_SIEGE){
            if(life.host)mark("host",5,"join-siege");
            int joined=-1;for(const auto& p:s.players)if(p.connected&&p.id!=life.oldLeaveId&&life.identity[p.id]==life.leavingRole)joined=p.id;
            const auto* cp=s.find(joined);const auto* body=g.pvpm.find(joined);
            if(cp&&body&&s.connectedCount()==4&&g.christmasStructures.ready&&!exists(path(life.role,5,"late-observed"))){
                verify("fresh Siege join remains eliminated without a live spawn",cp->status==CHRISTMAS_ELIMINATED&&!body->alive&&body->health<=0&&(local!=joined||(g.player.health<=0&&g.state==ST_DEAD)));
                verify("fresh join uses a new identity and preserves current Santa",joined!=life.oldLeaveId&&joined!=s.santaId);
                mark(life.role,5,"late-observed");
            }
            if(life.host&&all(5,"late-observed"))mark("host",5,"late-ready");
        }
        if(s.fighting()&&proceed&&s.stage==CHRISTMAS_SIEGE){
            if(me&&local==s.santaId)g.player.pos={0,0,552};
            const bool defeatSanta=!rematch&&s.turn==2;
            if(me&&local!=s.santaId&&me->status==CHRISTMAS_ALIVE){
                const int rank=int(std::find(cookies.begin(),cookies.end(),local)-cookies.begin());
                if(defeatSanta){
                    const auto& pickup=christmasGunPickups()[std::min(rank,2)];
                    if(!me->cookieOwned){g.player.pos=pickup.pos;if(age%6==0&&length(me->pos-pickup.pos)<.6f)g.pressed['F']=true;}
                    else if(!exists(path("host",key,"siege-respawn"))){g.player.pos={float(rank-1)*2,0,548};g.freecam=false;const Vec3 d=normalize(Vec3(0,1.1f,552)-(g.player.pos+Vec3(0,1.4f,0)));g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::asin(d.y);g.mouseDown[0]=g.mousePressed[0]=true;if(me->cookieMag[me->cookieGun-1]==0&&me->gunReload<=0)g.pressed[g_set.key[ACT_RELOAD]]=true;}
                }else g.player.pos={float(rank-1)*2,0,548};
            }
            if(defeatSanta){
                bool fired=true;for(const auto& p:s.players)if(p.connected&&p.id!=s.santaId)fired&=p.cookieGun>0&&p.gunShot>life.shotsBefore[p.id];
                if(fired&&!exists(path(life.role,key,"three-guns"))){verify("all three cookie weapons fire through real controls and UDP",true);mark(life.role,key,"three-guns");}
            }else if((!rematch&&s.turn==1)||rematch){if(local==s.santaId)for(int id:cookies)if(s.alive(id)&&s.find(id)->life==life.siegeLives[id]){aimFire(id);break;}}
            else if(life.host&&(!(!rematch&&s.turn==5)||exists(path("host",5,"late-ready"))))s.phaseLeft=.00001f;
            const bool respawnCase=defeatSanta||(!rematch&&s.turn==1)||rematch;
            if(respawnCase){
                bool respawned=true;
                for(const auto& p:s.players)if(p.connected&&(defeatSanta?p.id==s.santaId:p.id!=s.santaId))respawned&=p.status==CHRISTMAS_ALIVE&&p.life==life.siegeLives[p.id]+1;
                if(respawned&&!exists(path(life.role,key,"siege-respawn"))){verify("Siege kills respawn without ending the timed stage",s.roundWinner==-1&&s.fighting());mark(life.role,key,"siege-respawn");}
                if(life.host&&all(key,"siege-respawn")&&(!defeatSanta||all(key,"three-guns")))s.phaseLeft=.00001f;
            }
        }
        if(s.fighting()&&proceed&&s.stage==CHRISTMAS_KINGDOM){
            if(me&&local==s.santaId)g.player.pos={0,0,552};
            const int escapeId=life.victim;
            if(me&&local!=s.santaId&&me->status==CHRISTMAS_ALIVE){
                if((!rematch&&s.turn==2)||(s.turn==4&&local==escapeId)){g.player.pos={0,0,960};}
                else {const int rank=int(std::find(cookies.begin(),cookies.end(),local)-cookies.begin());g.player.pos={float(rank-1)*2,0,548};}
            }
            if(s.turn==1||s.turn==3||s.turn==4||rematch){if(local==s.santaId)for(int id:cookies)if(s.alive(id)&&(s.turn!=4||id!=escapeId)){aimFire(id);break;}}
            else if(life.host&&s.turn==5)s.phaseLeft=.00001f;
        }
        if(s.phase==CHRISTMAS_INTERMISSION){
            if(!life.resultSeen){
                const int expected=(!rematch&&(s.turn==2||s.turn==4))?0:1;
                verify("all peers agree on the scripted mixed team result",s.roundWinner==expected);
                if(!rematch&&s.turn==2){verify("all three guns and Santa respawn precede Kingdom victory",all(key,"three-guns")&&all(key,"siege-respawn")&&s.escapedCookies()==3);}
                else {verify("no unresolved cookie remains alive after the result",s.liveCookies()==0);if(s.turn==4&&!rematch)verify("one escape and two eliminated cookies still win as a team",s.escapedCookies()==1);else verify("Santa victory has no escaped cookie",s.escapedCookies()==0);}
                if(me&&me->status==CHRISTMAS_ELIMINATED)verify("eliminated local player stays dead through the result",g.state==ST_DEAD&&g.player.health<=0);
                life.resultSeen=true;++life.results;mark(life.role,key,"result");
            }
            if(life.host)s.phaseLeft=all(key,"result")?std::min(s.phaseLeft,.8f):4.f;
        }
        if(!rematch&&s.turn==6&&all(key,"fresh")&&!life.rematchSent&&life.host){
            life.oldPackets=christmasPackets(s);std::vector<NetLobbyPlayer> roster;for(const auto& p:g.net.players())roster.push_back({p.id,false,-1,p.team});
            life.rematchSent=true;verify("actual host rematch launch rebuilds the campaign",g.pvpLaunchRematch(g.mapIndex,PVP_CHRISTMAS,roster));return true;
        }
        if(rematch&&s.turn==1&&ready&&!exists(path(life.role,key,"rematch"))){
            bool clean=s.connectedCount()==4;for(const auto& p:s.players)if(p.connected)clean&=p.score==0&&p.kills==0&&p.deaths==0&&p.cookieOwned==0;
            verify("PN rematch gives every connected peer a clean fresh epoch",s.epoch>life.firstEpoch&&clean);mark(life.role,key,"rematch");
        }
        if(life.host&&rematch&&s.turn==1&&all(key,"rematch")&&!life.oldSent){for(const auto& packet:life.oldPackets)g.net.sendPvp(packet,true);life.oldSent=true;mark("host",key,"old-packets");}
        if(rematch&&s.turn==2&&all(key,"fresh")){
            if(!life.reported){
                verify("four original players each served Santa in the first rotation",life.firstSantas.size()==4);
                verify("mixed lethal results survive a complete second match round",life.results==6&&life.rounds.size()>=8&&s.epoch>life.firstEpoch&&s.roundWinner==-1);
                int points=0,kills=0,deaths=0;for(const auto& p:s.players)if(p.connected){points+=p.score;kills+=p.kills;deaths+=p.deaths;}
                verify("old epoch traffic cannot restore old scores or equipment",s.connectedCount()==4&&s.stage==CHRISTMAS_HUNT&&g.net.status()==NET_READY&&points==160&&kills==6&&deaths==6);
                verify("all four real sockets remain connected after recovery and rematch",g.net.peerCount()==4);
                verify("lifecycle committed memory remains bounded",life.warm>0&&memoryBytes()<life.warm+size_t(512)*1024*1024);
                if(life.impaired)verify("impaired lifecycle used real reliable retransmissions",life.lastResends>0);
                logLine("[christmas-lifecycle] %s final role=%s checks=%d failures=%d rounds=%zu results=%d restored=%d santaRoles=%zu privateMiB=%.1f warmMiB=%.1f peakMiB=%.1f resends=%d",life.failed?"FAIL":"PASS",role,life.checks,life.failures,life.rounds.size(),life.results,life.restored,life.firstSantas.size(),memoryBytes()/1048576.,life.warm/1048576.,life.peak/1048576.,life.lastResends);
                life.reported=true;mark(life.role,0,"done");
            }
            if(all(0,"done")&&!life.finish){g.shotFrame=g.frameNo+30;life.finish=true;}
        }
        if(wall-life.stageSince>90000&&!life.reported){verify("lifecycle stage completes within its bounded test deadline",false);g.running=false;}
        if(life.frame%180==0){logLine("[christmas-lifecycle] progress role=%s key=%d stage=%d phase=%d local=%d life=%d state=%d hp=%.1f SantaHP=%.1f live=%d escaped=%d",role,key,s.stage,s.phase,local,me?me->life:-1,g.state,g.player.health,s.santaHealth,s.liveCookies(),s.escapedCookies());}
    }
    life.lastResends=std::max(life.lastResends,g.net.stats().relResent);life.last=memoryBytes();life.peak=std::max(life.peak,life.last);if(life.frame>=180&&!life.warm)life.warm=life.last;
    if(life.last>size_t(3)*1024*1024*1024){verify("native lifecycle memory safety limit",false);g.running=false;}
    return true;
}
