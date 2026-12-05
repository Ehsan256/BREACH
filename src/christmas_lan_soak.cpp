#include "game.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <cstdio>
#include <sstream>
#include <psapi.h>
bool christmasLifecycleProbe(Game&,float);

namespace {
size_t privateBytes(){
    using Query=BOOL(WINAPI*)(HANDLE,PROCESS_MEMORY_COUNTERS*,DWORD);
    const auto query=(Query)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");
    PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof memory;
    return query&&query(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&memory,sizeof memory)?memory.PrivateUsage:0;
}
struct Soak {
    Game* owner=nullptr;bool host=false,started=false,failed=false,reported=false,finishScheduled=false;
    int frame=0,epoch=-1,turn=-1,stage=-1,stageFrame=0,turnFrame=0,previousSanta=-1;
    int restored=0,damageObserved=0,healthChecks=0,stageChecks=0,results=0,observed=0;
    bool restoredTurn=false,sawDamage=false,hurt=false,hurtSeen=false,stageVerified=false,resultVerified=false,reloadVerified=false;
    bool impaired=false;int resends=0,walks=0,reloads=0;float walked=0;
    std::set<int> santas;std::set<std::pair<int,int>> turns;std::set<std::pair<int,int>> stages;
    std::map<int,int> shotsBefore;
    size_t cells=0,warm=0,peak=0,last=0;
    GLuint gun[VMM_COUNT][3]{};
};
Soak soak;
void check(const char* name,bool okay){logLine("[christmas-soak] %s %s",okay?"PASS":"FAIL",name);soak.failed|=!okay;}
std::string marker(const char* who,int turn,const char* tag){const char* folder=std::getenv("MW4_CHRISTMAS_SOAK_SYNC");return std::string(folder?folder:"")+"/"+who+"-"+std::to_string(turn)+"-"+tag;}
bool exists(const std::string& path){return GetFileAttributesA(path.c_str())!=INVALID_FILE_ATTRIBUTES;}
void mark(const std::string& path){if(!exists(path))if(FILE* f=std::fopen(path.c_str(),"wb")){std::fputs("observed authoritative rendered peer state",f);std::fclose(f);}}
bool everyone(int turn,const char* tag){for(const char* who:{"host","client1","client2"})if(!exists(marker(who,turn,tag)))return false;return true;}
bool damagedShelter(const ChristmasStructures& pieces){const auto& defs=christmasStructureLayout();for(size_t i=0;i<defs.size()&&i<pieces.items.size();++i)if(defs[i].kind==CHS_NORMAL&&pieces.items[i].health<=0)return true;return false;}
}

// Opt-in integration driver. Three independently rendered processes use normal
// UDP ownership, input requests, mode/cover snapshots and health messages. Only
// movement, button presses and phase deadlines are automated. Marker files are
// barriers AFTER each peer observes network state, never a state transport.
bool christmasLanSoakProbe(Game& g,float dt){
    if(christmasLifecycleProbe(g,dt))return true;
    const char* role=std::getenv("MW4_CHRISTMAS_SOAK");if(!role||!*role||!g.demo)return false;
    if(soak.owner!=&g){soak=Soak();soak.owner=&g;soak.host=std::string(role)=="host";}++soak.frame;
    if(soak.frame==1){
        const char* text=std::getenv("MW4_CHRISTMAS_SOAK_PORT");const int port=text?atoi(text):26096;
        g.pvpStop();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.demoStatic=true;g.hostilesEnabled=false;g.pvpBotCount=0;
        g.botRoster.clear();g.enemies.clear();g.toSpawn=0;g.freecam=true;g.clearGameplayInput();g.playerName=std::string("SOAK_")+role;
        if(soak.host){check("private host socket",g.net.host(port,false,g.mapIndex,g.playerName));g.net.configureSession(g.mapIndex,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,g.matchApplied);}
        else g.net.beginJoin(port,"127.0.0.1",g.playerName);
        const char* impaired=std::getenv("MW4_CHRISTMAS_SOAK_IMPAIRED");soak.impaired=impaired&&std::atoi(impaired)!=0;
        if(soak.impaired){g.net.setTestImpairment(.10f,.12f,7120+(soak.host?1:std::string(role)=="client1"?2:3));logLine("[christmas-soak] impairment role=%s outgoingLoss=0.10 outgoingDuplicate=0.12",role);}
        const long long before=gfxMeshBytes;const int weapons[3]={W_M4,W_DEAGLE,W_RPG};
        for(int w=0;w<3;++w)for(int p=0;p<VMM_COUNT;++p)soak.gun[p][w]=g.vmGun[weapons[w]][p].vao;
        for(int repeat=0;repeat<12;++repeat)for(int w:weapons)g.buildWeaponMesh(w);
        bool same=true;for(int w=0;w<3;++w)for(int p=0;p<VMM_COUNT;++p)same&=soak.gun[p][w]==g.vmGun[weapons[w]][p].vao;
        check("repeated gun ensures preserve VAOs and allocate zero bytes",same&&gfxMeshBytes==before);soak.cells=g.christmasStructures.items.size();
    }
    if(soak.host&&!soak.started&&g.net.peerCount()>=3){check("three real UDP participants start mode",g.pvpStart(PVP_CHRISTMAS));soak.started=true;}
    if(g.christmasOn()&&g.christmas.started){
        auto& s=g.christmas;const int local=g.pvpLocalId();auto* me=s.find(local);
        if(s.turn!=soak.turn||s.epoch!=soak.epoch){
            check("Santa changes after every completed round",soak.previousSanta<0||soak.previousSanta!=s.santaId);
            soak.previousSanta=s.santaId;soak.epoch=s.epoch;soak.turn=s.turn;soak.turns.insert({s.epoch,s.turn});if(s.turn<=3)soak.santas.insert(s.santaId);
            soak.stage=-1;soak.turnFrame=soak.frame;soak.restoredTurn=soak.sawDamage=soak.hurt=soak.hurtSeen=soak.resultVerified=soak.reloadVerified=false;
            soak.shotsBefore.clear();for(const auto& cp:s.players)soak.shotsBefore[cp.id]=cp.gunShot;
            logLine("[christmas-soak] round role=%s turn=%d cycle=%d santa=%d peers=%d cells=%zu",role,s.turn,s.cycle,s.santaId,g.net.peerCount(),g.christmasStructures.items.size());
            check("round keeps fixed collider ownership",g.christmasStructures.items.size()==soak.cells);
        }
        if(s.stage!=soak.stage){soak.stage=s.stage;soak.stageFrame=soak.frame;soak.stageVerified=false;soak.stages.insert({s.turn,s.stage});logLine("[christmas-soak] stage role=%s turn=%d stage=%d serial=%d",role,s.turn,s.stage,s.stageSerial);}
        const int age=soak.frame-soak.stageFrame;
        if(g.christmasStructures.ready&&!soak.restoredTurn&&s.stage==CHRISTMAS_HUNT&&age>=4){check("new round restores every valley shelter",!damagedShelter(g.christmasStructures));soak.restoredTurn=true;++soak.restored;mark(marker(role,s.turn,"cover"));}
        if(soak.restoredTurn&&!soak.sawDamage&&damagedShelter(g.christmasStructures)){soak.sawDamage=true;++soak.damageObserved;check("peer observes live destruction through UDP",true);}
        int firstCookie=-1,secondCookie=-1;for(const auto& cp:s.players)if(cp.connected&&cp.id!=s.santaId){if(firstCookie<0)firstCookie=cp.id;else secondCookie=cp.id;}
        auto* hurtBody=g.pvpm.find(firstCookie);
        if(s.santaId!=local)++soak.observed;
        const auto* santa=s.find(s.santaId);const Vec3 target=(s.stage==CHRISTMAS_HUNT?s.renderSleigh:santa?santa->pos:Vec3())+Vec3(0,1,0),eye=target+Vec3(10,4,15),d=normalize(target-eye);
        g.clearGameplayInput();g.freecam=true;g.freecamPos=eye;g.freecamYaw=std::atan2(-d.x,-d.z);g.freecamPitch=std::asin(d.y);g.curWeapon=s.stage==CHRISTMAS_KINGDOM?1:0;
        if(soak.host){
            if(s.phase==CHRISTMAS_PREPARATION)s.phaseLeft=std::min(s.phaseLeft,.35f);
            if(s.prepLeft>0)s.prepLeft=std::min(s.prepLeft,.4f);
            for(auto& cp:g.pvpm.pl)cp.protectUntil=0; // Skip initial safety for deterministic combat probes.
            if(s.fighting())s.phaseLeft=s.stage==CHRISTMAS_HUNT?240:s.stage==CHRISTMAS_SIEGE?150:100;
        }
        bool movementReady=s.stage==CHRISTMAS_HUNT;
        if(s.stage!=CHRISTMAS_HUNT){
            const char* baseline=s.stage==CHRISTMAS_SIEGE?"siege-baseline":"kingdom-baseline";
            const char* proceed=s.stage==CHRISTMAS_SIEGE?"siege-move":"kingdom-move";
            if(g.christmasStructures.ready&&g.christmasStructures.stageSerial==s.stageSerial&&me&&g.christmasRt.teleports[local]==me->teleportSerial)mark(marker(role,s.turn,baseline));
            if(soak.host&&everyone(s.turn,baseline)){
                bool acknowledged=true;for(const auto& cp:s.players)if(cp.connected)acknowledged&=!g.christmasRt.teleportPending[cp.id];
                if(acknowledged)mark(marker("host",s.turn,proceed));
            }
            movementReady=exists(marker("host",s.turn,proceed));
            // Keep publishing the assigned spawn until every actual UDP
            // teleport and collision baseline has been acknowledged.
            if(!movementReady&&me)g.player.pos=me->pos;
        }
        if(s.turn<=3&&s.stage==CHRISTMAS_HUNT&&s.fighting()){
            if(soak.host&&!soak.hurt&&everyone(s.turn,"cover")&&age>=20){
                soak.hurt=true;check("real authoritative attack damages a cookie",g.pvpDamage(s.santaId,firstCookie,22,false,s.sleighPos,W_M4));
                check("cookie health decreases to 78",hurtBody&&std::fabs(hurtBody->health-78)<.1f);
                float hit=100;const Vec3 ro=CHRISTMAS_SHELTERS[0]+Vec3(0,40,0);int tile=g.structureRay(ro,{0,-1,0},100,hit);
                check("normal blast locates destructible cover",tile>=0);if(tile>=0)g.structureBlast(ro+Vec3(0,-std::max(0.f,hit-.04f),0),rpg::config().radius,rpg::config().damage,s.santaId,W_RPG);
                mark(marker("host",s.turn,"hurt"));g.christmasRt.send=0;
            }
            if(exists(marker("host",s.turn,"hurt"))&&hurtBody&&std::fabs(hurtBody->health-78)<.1f){
                if(!soak.hurtSeen){check("health damage reaches rendered host and both clients",true);soak.hurtSeen=true;++soak.healthChecks;}
                // Use ordinary movement inputs for a real stretch from spawn,
                // before skipping the long middle journey for this soak.
                if(local==s.santaId)mark(marker(role,s.turn,"walk"));
                else if(!exists(marker(role,s.turn,"walk"))){
                    g.freecam=false;g.player.yaw=PI;g.player.pitch=0;
                    g.keys[g_set.key[ACT_FORWARD]]=g.keys[g_set.key[ACT_SPRINT]]=true;
                    const float distance=g.player.pos.z-christmasCookieSpawn(local).z;
                    if(distance>=16&&me&&me->pos.z-christmasCookieSpawn(local).z>=15){
                        check("ordinary movement advances cookie and its authoritative body",g.player.onGround&&std::fabs(g.player.pos.x-christmasCookieSpawn(local).x)<2);
                        ++soak.walks;soak.walked+=distance;mark(marker(role,s.turn,"walk"));
                    }
                }
                if(local!=s.santaId&&everyone(s.turn,"walk")){g.player.pos=christmasHouseSpawn(local);g.player.vel={};g.keys[g_set.key[ACT_FORWARD]]=g.keys[g_set.key[ACT_SPRINT]]=false;}
            }
            bool arrived=true;for(const auto& cp:s.players)if(cp.connected&&cp.id!=s.santaId)arrived&=cp.arrived&&cp.status==CHRISTMAS_ALIVE;
            if(arrived&&soak.hurtSeen&&soak.sawDamage&&!soak.stageVerified){check("all arrivals remain living participants",true);soak.stageVerified=true;++soak.stageChecks;mark(marker(role,s.turn,"hunt"));}
            if(soak.host&&everyone(s.turn,"hunt")&&age>=65)s.phaseLeft=.00001f;
        }
        if(s.turn<=3&&s.stage==CHRISTMAS_SIEGE&&s.fighting()&&movementReady){
            if(age>=10&&hurtBody&&std::fabs(hurtBody->health-78)<.1f&&!exists(marker(role,s.turn,"teleport"))){check("siege relocation preserves cookie health and life",true);++soak.healthChecks;mark(marker(role,s.turn,"teleport"));}
            if(me&&local==s.santaId)g.player.pos={0,0,552};
            if(me&&local!=s.santaId){
                const int index=local==firstCookie?0:1;const auto& pickup=christmasGunPickups()[index];
                if(!me->cookieOwned){g.player.pos=pickup.pos;g.player.vel={};if(age%12==0&&length(me->pos-pickup.pos)<.5f)g.pressed['F']=true;}
                else {
                    g.freecam=false; // Render the actual local grip, recoil and complete R reload.
                    const Vec3 shootAt(local==firstCookie?-1.f:1.f,0,548);g.player.pos=shootAt;g.player.vel={};
                    if(me->gunShot==soak.shotsBefore[me->id]&&age%12==0&&length(me->pos-shootAt)<.5f&&santa&&length(santa->pos-Vec3(0,0,552))<.5f){
                        Vec3 direction=local==firstCookie?normalize(santa->pos+Vec3(0,1.2f,0)-(me->pos+Vec3(0,1.4f,0))):normalize(Vec3(0,1,.1f));
                        g.freecam=false;g.player.yaw=std::atan2(-direction.x,-direction.z);g.player.pitch=std::asin(direction.y);g.mousePressed[0]=g.mouseDown[0]=true;
                    }
                    if(everyone(s.turn,"siege")&&me->gunReload<=0&&me->cookieMag[me->cookieGun-1]<christmasGun(me->cookieGun).capacity&&age%12==0)g.pressed['R']=true;
                }
            }
            bool fired=true;for(const auto& cp:s.players)if(cp.connected&&cp.id!=s.santaId)fired&=cp.cookieOwned>0&&cp.cookieGun>0&&cp.gunShot>soak.shotsBefore[cp.id]&&cp.cookieMag[cp.cookieGun-1]<christmasGun(cp.cookieGun).capacity;
            if(fired&&s.santaHealth<1000&&s.santaHealth>=900&&exists(marker(role,s.turn,"teleport"))&&!soak.stageVerified){check("authenticated cookie pickups and gunshots replicate",true);check("host-traced cookie bullet damages ground Santa",true);soak.stageVerified=true;++soak.stageChecks;mark(marker(role,s.turn,"siege"));}
            bool reloaded=everyone(s.turn,"siege");for(const auto& cp:s.players)if(cp.connected&&cp.id!=s.santaId){const auto& def=christmasGun(cp.cookieGun);reloaded&=cp.cookieGun>0&&cp.gunReload<=0&&cp.cookieMag[cp.cookieGun-1]==def.capacity&&cp.cookieReserve[cp.cookieGun-1]<def.reserve;}
            if(reloaded&&!soak.reloadVerified){check("ordinary R reload restores magazines and consumes finite reserve on all peers",true);soak.reloadVerified=true;++soak.reloads;mark(marker(role,s.turn,"reload"));}
            if(soak.host&&everyone(s.turn,"reload")&&age>=85)s.phaseLeft=.00001f;
        }
        if(s.turn<=3&&s.stage==CHRISTMAS_KINGDOM&&s.fighting()&&movementReady){
            bool stripped=true;for(const auto& cp:s.players)if(cp.id!=s.santaId)stripped&=cp.cookieGun==0&&cp.cookieOwned==0;
            if(age>=12&&stripped&&hurtBody&&std::fabs(hurtBody->health-78)<.1f&&s.santaHealth<1000&&!soak.stageVerified){check("Kingdom preserves both teams health and strips cookie firearms",true);soak.stageVerified=true;++soak.stageChecks;++soak.healthChecks;mark(marker(role,s.turn,"kingdom"));}
            if(me&&local==s.santaId)g.player.pos={0,0,900};
            const Vec3 approach(local==firstCookie?-8.f:8.f,0,925.f);
            if(local==s.santaId||(me&&length(me->pos-approach)<1))mark(marker(role,s.turn,"approach"));
            if(soak.host&&everyone(s.turn,"kingdom")&&everyone(s.turn,"approach"))mark(marker("host",s.turn,"escape"));
            if(me&&local!=s.santaId&&me->status==CHRISTMAS_ALIVE){
                if(!exists(marker("host",s.turn,"escape"))){g.player.pos=approach;g.player.vel={};}
                else {g.freecam=false;g.player.yaw=PI;g.player.pitch=0;g.keys[g_set.key[ACT_FORWARD]]=true;}
            }
        }
        if(s.phase==CHRISTMAS_INTERMISSION&&s.turn<=3){
            if(!soak.resultVerified){
                check("all escaped cookies resolve a shared cookie victory",s.roundWinner==0&&s.escapedCookies()==2&&s.liveCookies()==0);
                if(soak.host){const float hp=hurtBody?hurtBody->health:0;check("winner state rejects further damage",!g.pvpDamage(s.santaId,firstCookie,50,false,{},W_DEAGLE)&&hurtBody&&hurtBody->health==hp);}
                soak.resultVerified=true;++soak.results;mark(marker(role,s.turn,"result"));
            }
            if(soak.host)s.phaseLeft=everyone(s.turn,"result")?std::min(s.phaseLeft,.3f):3.f;
        }
    }
    soak.resends=std::max(soak.resends,g.net.stats().relResent);
    const size_t memory=privateBytes();soak.peak=std::max(soak.peak,memory);soak.last=memory;if(soak.frame==180)soak.warm=memory;
    if(soak.frame%120==0)logLine("[christmas-soak] memory role=%s frame=%d privateMiB=%.1f peakMiB=%.1f turns=%zu stages=%zu health=%d",role,soak.frame,memory/1048576.,soak.peak/1048576.,soak.turns.size(),soak.stages.size(),soak.healthChecks);
    if(memory>size_t(3)*1024*1024*1024){check("memory safety limit",false);g.running=false;return true;}
    if(soak.turns.size()>=4&&soak.results>=3&&soak.restored>=4&&soak.frame>=900){
        mark(marker(role,0,"ready"));
        if(everyone(0,"ready")&&!soak.reported){
            check("three full three-stage rounds plus fresh next round",soak.stages.size()>=10&&soak.stageChecks>=9);
            check("every participant serves Santa once before next cycle",soak.santas.size()==3);
            check("each peer observed damage and health preservation in every phase",soak.healthChecks>=9);
            check("every rendered peer sees shelter destruction and restoration",soak.restored>=4&&soak.damageObserved>=3);
            check("all native peers stay connected",g.net.peerCount()==3&&g.net.status()==NET_READY);
            check("cookie clients render sleigh and on-foot Santa",soak.observed>100);
            check("each participant walks as a cookie in two different rounds",soak.walks==2&&soak.walked>=32);
            check("finite ammunition reloads complete across all three rendered rounds",soak.reloads==3);
            if(soak.impaired)check("impaired transport performs real reliable retransmission",soak.resends>0);
            check("post-warmup committed memory is bounded",soak.warm>0&&soak.last<soak.warm+size_t(384)*1024*1024);
            logLine("[christmas-soak] input role=%s walkedMetres=%.1f reloads=%d impaired=%d reliableResends=%d",role,soak.walked,soak.reloads,int(soak.impaired),soak.resends);
            logLine("[christmas-soak] %s final role=%s turns=%zu stages=%zu restored=%d damaged=%d health=%d results=%d privateMiB=%.1f warmMiB=%.1f peakMiB=%.1f",soak.failed?"FAIL":"PASS",role,soak.turns.size(),soak.stages.size(),soak.restored,soak.damageObserved,soak.healthChecks,soak.results,soak.last/1048576.,soak.warm/1048576.,soak.peak/1048576.);
            soak.reported=true;mark(marker(role,0,"done"));
        }
        if(everyone(0,"done")&&!soak.finishScheduled){g.shotFrame=g.frameNo+30;soak.finishScheduled=true;}
    }
    return true;
}
