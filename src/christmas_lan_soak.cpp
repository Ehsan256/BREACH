#include "game.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <cstdio>
#include <sstream>
#include <psapi.h>

namespace {
size_t privateBytes(){
    using Query=BOOL(WINAPI*)(HANDLE,PROCESS_MEMORY_COUNTERS*,DWORD);
    const auto query=(Query)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");
    PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof memory;
    return query&&query(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&memory,sizeof memory)?memory.PrivateUsage:0;
}
struct Soak {
    Game* owner=nullptr;bool host=false,started=false,failed=false,readySent=false;
    int frame=0,epoch=-1,turn=-1,turnFrame=0,readyEpoch=-1,observed=0,restored=0,allReadyFrame=-1;
    bool restoredTurn=false,damagedTurn=false,sawDamage=false,reported=false,finishScheduled=false;
    int damageObserved=0;
    std::set<int> epochs;std::set<std::pair<int,int>> turns;
    size_t cells=0,warm=0,peak=0,last=0;long long checkedUploads=0;
    GLuint gun[VMM_COUNT][3]{};
};
Soak soak;
void check(const char* name,bool okay){logLine("[christmas-soak] %s %s",okay?"PASS":"FAIL",name);soak.failed|=!okay;}
}

// Opt-in integration fixture: every process uses its own real OpenGL context,
// UDP peer and normal Game::update. Only the turn deadlines and ready button
// are accelerated; received mode/cover state and rematches are never injected.
bool christmasLanSoakProbe(Game& g,float){
    const char* role=std::getenv("MW4_CHRISTMAS_SOAK");if(!role||!*role||!g.demo)return false;
    if(soak.owner!=&g){soak=Soak();soak.owner=&g;soak.host=std::string(role)=="host";}++soak.frame;
    if(soak.frame==1){
        const char* text=std::getenv("MW4_CHRISTMAS_SOAK_PORT");const int port=text?atoi(text):26096;
        g.pvpStop();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.demoStatic=true;g.hostilesEnabled=false;g.pvpBotCount=0;
        g.botRoster.clear();g.enemies.clear();g.toSpawn=0;g.freecam=true;g.clearGameplayInput();
        g.playerName=std::string("SOAK_")+role;
        if(soak.host){
            check("private host socket",g.net.host(port,false,g.mapIndex,g.playerName));
            g.net.configureSession(g.mapIndex,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,g.matchApplied);
        }else g.net.beginJoin(port,"127.0.0.1",g.playerName);
        // This directly catches the old rendering ensure leak without needing
        // to allocate gigabytes. All startup weapon meshes are already built.
        const long long before=gfxMeshBytes;
        const int weapons[3]={0,1,W_RPG};
        for(int w=0;w<3;w++)for(int p=0;p<VMM_COUNT;p++)soak.gun[p][w]=g.vmGun[weapons[w]][p].vao;
        for(int repeat=0;repeat<12;repeat++)for(int w:weapons)g.buildWeaponMesh(w);
        bool same=true;for(int w=0;w<3;w++)for(int p=0;p<VMM_COUNT;p++)same&=soak.gun[p][w]==g.vmGun[weapons[w]][p].vao;
        check("repeated gun ensures preserve live VAOs and upload zero bytes",same&&gfxMeshBytes==before);
        soak.checkedUploads=gfxMeshBytes;soak.cells=g.christmasStructures.items.size();
    }
    if(soak.host&&!soak.started&&g.net.peerCount()>=3){
        check("three real UDP participants start the mode",g.pvpStart(PVP_CHRISTMAS));soak.started=true;
    }
    if(g.christmasOn()&&g.christmas.started){
        const auto key=std::make_pair(g.christmas.epoch,g.christmas.turn);
        if(soak.turns.insert(key).second){
            soak.epochs.insert(key.first);soak.epoch=key.first;soak.turn=key.second;soak.turnFrame=soak.frame;soak.restoredTurn=soak.damagedTurn=soak.sawDamage=false;soak.allReadyFrame=-1;
            logLine("[christmas-soak] transition role=%s epoch=%d turn=%d santa=%d peers=%d cells=%zu",role,key.first,key.second,g.christmas.santaId,g.net.peerCount(),g.christmasStructures.items.size());
            check("turn keeps fixed collider ownership",g.christmasStructures.items.size()==soak.cells);
        }
        if(g.christmasStructures.ready&&!soak.restoredTurn&&soak.frame-soak.turnFrame>=4){
            const auto broken=std::count_if(g.christmasStructures.items.begin(),g.christmasStructures.items.end(),[](const auto& p){return p.health<=0;});
            check("new turn restores every shelter before new attacks",broken==0);++soak.restored;soak.restoredTurn=true;
        }
        const char* sync=std::getenv("MW4_CHRISTMAS_SOAK_SYNC");
        if(sync&&soak.restoredTurn){
            const std::string suffix="-"+std::to_string(key.first)+"-"+std::to_string(key.second)+".cover";
            const std::string path=std::string(sync)+"/"+role+suffix;
            if(GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES)if(FILE* f=std::fopen(path.c_str(),"wb")){std::fputs("received actual UDP building baseline",f);std::fclose(f);}
            if(soak.host&&soak.allReadyFrame<0){
                bool all=true;for(const char* who:{"client1","client2"})all&=GetFileAttributesA((std::string(sync)+"/"+who+suffix).c_str())!=INVALID_FILE_ATTRIBUTES;
                if(all)soak.allReadyFrame=soak.frame;
            }
        }
        if(soak.restoredTurn&&!soak.sawDamage&&std::any_of(g.christmasStructures.items.begin(),g.christmasStructures.items.end(),[](const auto& p){return p.health<=0;})){
            soak.sawDamage=true;++soak.damageObserved;check("rendered peer receives live shelter damage",true);
        }
        if(g.christmas.santaId!=g.pvpLocalId())++soak.observed;
        // Always render Santa and his gun, including while the local role is
        // Santa: this is the former per-frame allocation trigger.
        const Vec3 target=g.christmas.renderSleigh+Vec3(0,1,0),eye=target+Vec3(13,5,20),d=normalize(target-eye);
        g.freecam=true;g.freecamPos=eye;g.freecamYaw=std::atan2(-d.x,-d.z);g.freecamPitch=std::asin(d.y);
        g.curWeapon=g.christmas.turn%2?0:W_RPG;
        if(soak.host){
            const bool keepLast=soak.epochs.size()>=3&&g.christmas.turn>=3;
            if(g.christmas.phase==CHRISTMAS_PREPARATION||g.christmas.phase==CHRISTMAS_INTERMISSION)g.christmas.phaseLeft=std::min(g.christmas.phaseLeft,.35f);
            if(g.christmas.fighting()){
                const int age=soak.allReadyFrame>=0?soak.frame-soak.allReadyFrame:-1;
                if(age>=20&&!soak.damagedTurn){
                    soak.damagedTurn=true;
                    float hit=100;const Vec3 ro=CHRISTMAS_SHELTERS[0]+Vec3(0,40,0);
                    const int tile=g.structureRay(ro,{0,-1,0},100,hit);
                    check("live turn finds destructible cover",tile>=0);
                    if(tile>=0)g.structureBlast(ro+Vec3(0,-std::max(0.f,hit-.04f),0),rpg::config().radius,rpg::config().damage,g.christmas.santaId,W_RPG);
                    check("live blast changes physical shelter cells",std::any_of(g.christmasStructures.items.begin(),g.christmasStructures.items.end(),[](const auto& p){return p.health<=0;}));
                }
                if(age>=100&&!keepLast)g.christmas.phaseLeft=std::min(g.christmas.phaseLeft,.1f);
            }
        }
        if(g.pvpm.over&&g.pvpPost.open&&soak.readyEpoch!=g.pvpm.epoch){
            g.pvpPostAction(0,1);soak.readyEpoch=g.pvpm.epoch;
        }
    }
    const size_t memory=privateBytes();soak.peak=std::max(soak.peak,memory);soak.last=memory;
    if(soak.frame==180)soak.warm=memory;
    if(soak.frame%120==0)logLine("[christmas-soak] memory role=%s frame=%d privateMiB=%.1f peakMiB=%.1f epochs=%zu turns=%zu uploadMiB=%.1f",role,soak.frame,memory/1048576.,soak.peak/1048576.,soak.epochs.size(),soak.turns.size(),gfxMeshBytes/1048576.);
    if(memory>size_t(3)*1024*1024*1024){check("memory safety limit",false);g.running=false;return true;}
    const char* sync=std::getenv("MW4_CHRISTMAS_SOAK_SYNC");
    if(sync&&soak.epochs.size()>=3&&soak.turns.size()>=9&&soak.damageObserved>=9&&soak.frame>=1200){
        const std::string path=std::string(sync)+"/"+role+".ready";
        if(GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES)if(FILE* f=std::fopen(path.c_str(),"wb")){std::fputs("ready",f);std::fclose(f);}
        bool all=true;for(const char* who:{"host","client1","client2"})all&=GetFileAttributesA((std::string(sync)+"/"+who+".ready").c_str())!=INVALID_FILE_ATTRIBUTES;
        if(all&&!soak.reported){
            check("three LAN rotations including two real rematches",soak.epochs.size()>=3&&soak.turns.size()>=9);
            check("cookie observer renders Santa throughout the soak",soak.observed>100);
            check("every rendered peer sees destruction and restoration",soak.restored>=9&&soak.damageObserved>=9);
            check("all native peers remain connected",g.net.peerCount()==3&&g.net.status()==NET_READY);
            check("post-warmup committed memory remains bounded",soak.warm>0&&soak.last<soak.warm+size_t(384)*1024*1024);
            logLine("[christmas-soak] %s final role=%s epochs=%zu turns=%zu restored=%d damaged=%d privateMiB=%.1f warmMiB=%.1f peakMiB=%.1f",soak.failed?"FAIL":"PASS",role,soak.epochs.size(),soak.turns.size(),soak.restored,soak.damageObserved,soak.last/1048576.,soak.warm/1048576.,soak.peak/1048576.);
            soak.reported=true;
            if(FILE* f=std::fopen((std::string(sync)+"/"+role+".done").c_str(),"wb")){std::fputs("reported",f);std::fclose(f);}
        }
        bool done=all;for(const char* who:{"host","client1","client2"})done&=GetFileAttributesA((std::string(sync)+"/"+who+".done").c_str())!=INVALID_FILE_ATTRIBUTES;
        if(done&&!soak.finishScheduled){g.shotFrame=g.frameNo+30;soak.finishScheduled=true;}
    }
    return true;
}
