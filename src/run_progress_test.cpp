#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <fstream>
#include <functional>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"

namespace {
void writeRunFile(const std::string& path,const std::string& text){std::ofstream out(path,std::ios::binary|std::ios::trunc);out.write(text.data(),text.size());}
std::string readRunFile(const std::string& path){std::ifstream in(path,std::ios::binary);std::ostringstream out;out<<in.rdbuf();return out.str();}
SavedRun sampleRun() {
    SavedRun s;s.mode=MODE_ZOMBIE;s.map=0;s.wave=6;s.score=1400;s.kills=23;s.heads=7;s.health=73;s.armor=18;s.weapon=W_M4;
    s.elapsed=119.5f;s.position={0,0,18};s.pitch=.2f;s.yaw=.4f;
    static_cast<pve::Plan&>(s.balance)=pve::plan(s.wave,true,1,0,.94f,nullptr);
    s.balance.wave=s.wave;s.balance.mode=s.mode;s.balance.seq=1;s.balance.result.seconds=42;s.balance.result.damage=37;s.balance.result.budget=s.balance.total;
    for(int i=0;i<WEAPON_COUNT;i++){s.weapons[i].build.weapon=i;s.weapons[i].mag=std::min(3,WEAPONS[i].magSize);s.weapons[i].reserve=4;}
    s.weapons[W_M4].mag=7;s.weapons[W_M4].reserve=43;s.weapons[W_M4].level=3;s.gadgets={{GT_DSHK,GT_SMOKE,GT_FRAG}};s.charges[GT_DSHK]=1;s.charges[GT_FRAG]=1;s.charges[GT_FLASH]=2;
    return s;
}
}
int runProgressTests(Game&) {
    int passed=0,failed=0;auto check=[&](bool ok,const char* name){(ok?passed:failed)++;logLine("[run-progress-test] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;const auto upgrades=g_upgLocal;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;g_set.skin=0;
    char folder[MAX_PATH]{};GetTempPathA(MAX_PATH,folder);
    const std::string path=std::string(folder)+"breach-run-progress-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount())+".dat";
    const std::string invalidPath=path+".invalid";
    auto cleanup=[&](){for(const auto& file:{path,path+".bak",path+".tmp",invalidPath,invalidPath+".bak",invalidPath+".tmp"})DeleteFileA(file.c_str());g_set=settings;prog::g_prof=profile;g_upgLocal=upgrades;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    SavedRun sample=sampleRun(),decoded;std::string why;
    const auto wire=runEncode(sample);
    check(runDecode(wire,decoded,why)&&decoded.wave==6&&decoded.weapons[W_M4].mag==7&&decoded.weapons[W_M4].reserve==43&&decoded.gadgets==sample.gadgets,"checkpoint codec preserves weapon ammunition upgrades and stable gadget ids");
    check(runEncode(decoded)==wire,"valid checkpoint round-trip has stable serialized content");
    bool cleanEvolution=true;for(int w=W_KESTREL;w<WEAPON_COUNT;++w)cleanEvolution &= decoded.weapons[w].build.weapon==w && decoded.weapons[w].mag==0 && decoded.weapons[w].reserve==0;
    check(cleanEvolution && wire.find("BREACH_RUN 1 ")==0,"existing v1 PvE checkpoint roster stays compatible without Evolution ammunition");
    std::string corrupt=wire;corrupt.back()=corrupt.back()=='0'?'1':'0';SavedRun sentinel;sentinel.score=765432;
    check(!runDecode(corrupt,sentinel,why)&&sentinel.score==765432&&!why.empty(),"checksum corruption fails atomically with a useful reason");
    check(!runDecode(wire.substr(0,wire.size()/2),sentinel,why)&&sentinel.score==765432,"truncated checkpoint cannot partially replace destination state");
    auto invalid=[&](const SavedRun& bad){SavedRun out;out.score=765432;return !runDecode(runEncode(bad),out,why)&&out.score==765432;};
    auto evolutionRun=sample;evolutionRun.weapon=W_COACH;check(invalid(evolutionRun),"Evolution-only gun cannot be selected by a PvE checkpoint");
    auto bad=sample;bad.health=std::numeric_limits<float>::infinity();check(invalid(bad),"nonfinite player health is rejected even with a valid checksum");
    bad=sample;bad.position.x=10000001;check(invalid(bad),"extreme saved world positions are rejected");
    bad=sample;bad.health=0;check(invalid(bad),"dead-player checkpoint values cannot be restored as a playable run");
    bad=sample;bad.weapons[W_M4].reserve=100001;check(invalid(bad),"out-of-bounds saved weapon reserves are rejected");
    bad=sample;bad.weapons[W_KATANA].level=UPG_MAX_LEVEL+1;check(invalid(bad),"invalid upgrade levels are rejected");
    bad=sample;bad.weapons[W_M24].build.weapon=W_M4;check(invalid(bad),"weapon configuration cannot impersonate another weapon slot");
    bad=sample;bad.gadgets={{GT_FRAG,GT_FRAG,GT_SMOKE}};check(invalid(bad),"duplicated gadget kit ids cannot produce a malformed restored kit");
    bad=sample;bad.gadgets[0]=GT_DRONE;check(invalid(bad),"PvP-only drone equipment is rejected from a PvE checkpoint");
    bad=sample;bad.map=mapDefCount();check(invalid(bad),"map ids outside the complete registry are rejected");
    bool expanded=false;for(int id=MAP_COUNT;id<mapDefCount();id++){bad=sample;bad.map=id;SavedRun out;if(runDecode(runEncode(bad),out,why)&&out.map==id)expanded=true;}
    check(expanded,"registered maps beyond the five legacy map enum entries remain loadable");
    std::string future=wire;future.replace(0,future.find('\n'),"BREACH_RUN 99 0");
    check(!runDecode(future,sentinel,why)&&sentinel.score==765432,"future checkpoint format is rejected without changing the destination");
    WaveRecap recap;recap.wave=6;recap.kills=12;recap.shots=30;recap.hits=21;recap.downs=1;recap.rescues=1;recap.humans=2;recap.score=900;recap.seconds=45;recap.damage=3200;recap.taken=130;recap.pressure=.94f;recap.nextPressure=.90f;
    WaveRecap recapOut;int seq=0;
    check(recapDecode(recapEncode(recap,4),recapOut,seq)&&seq==4&&recapOut.hits==21&&recapOut.rescues==1,"wave recap codec preserves cooperative combat and rescue statistics");
    recapOut.wave=987;seq=765;
    check(!recapDecode(recapEncode(recap,4)+" extra",recapOut,seq)&&recapOut.wave==987&&seq==765,"invalid recap fails atomically including its caller sequence");
    recap.hits=31;check(!recapDecode(recapEncode(recap,4),recapOut,seq),"recap hit count cannot exceed shots fired");

    auto ptr=std::make_unique<Game>();Game& g=*ptr;
    g.gameMode=MODE_ZOMBIE;g.mapIndex=MAP_STREET;g.difficulty=DIFF_REGULAR;g.state=ST_PLAY;g.wave=6;g.waveClear=true;g.toSpawn=0;g.hostilesEnabled=false;
    g.player.pos={0,0,18};g.player.health=73;g.player.armor=18;g.player.yaw=.4f;g.player.pitch=.2f;g.score=1400;g.kills=23;g.headshots=7;g.gameTime=125.5f;g.hfx.runT0=6;g.curWeapon=W_M4;
    g.enemies.clear();g.pendingSpawns.clear();g.eProjs.clear();g.grenadesList.clear();g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();
    g.weapons[W_M4].configuration.weapon=W_M4;g.weapons[W_M4].configuration.skin=2;g.weapons[W_M4].configuration.attachments[armory::MUZZLE]=armory::SUPPRESSOR;g.weapons[W_M4].armoryConfigured=true;g.weapons[W_M4].mag=7;g.weapons[W_M4].reserve=43;g_upgLocal.lvl[W_M4]=3;
    const int kit[]={GT_DSHK,GT_SMOKE,GT_FRAG};bool found=true;
    for(int i=0;i<3;i++){bool slotFound=false;for(int slot=0;slot<g.gadgetPoolSize();slot++)if(g.gadgetPoolSlot(slot)==kit[i]){g.gadgetKit[i]=slot;slotFound=true;break;}found&=slotFound;}
    g.grenades=1;g.flashGren=2;g.smokeGren=0;g.dshk.charges=1;g.waveSupport.placed=false;g.coopTactics.epoch=0;
    check(found&&g.runCheckpointSafe(),"cleared-wave fixture has a complete kit and is eligible for a safe checkpoint");
    g.waveClear=false;check(!g.runCheckpointSave(path)&&GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES,"mid-wave save is refused without creating a file");g.waveClear=true;
    g.state=ST_MENU;check(!g.runCheckpointSafe(),"menu state cannot silently save a stale cleared run");g.state=ST_PLAY;
    g.pendingSpawns.push_back(PendingZombie());check(!g.runCheckpointSafe(),"queued enemies prevent an unsafe checkpoint");g.pendingSpawns.clear();
    g.grenadesList.push_back(Grenade());check(!g.runCheckpointSafe(),"in-flight explosives prevent saving an unstable intermission");g.grenadesList.clear();
    check(g.runCheckpointSave(path),"real checkpoint write succeeds at the explicitly named temporary path");
    const std::string saved=readRunFile(path);SavedRun actual;
    check(runDecode(saved,actual,why)&&actual.gadgets[0]==GT_DSHK&&actual.weapons[W_M4].level==3&&actual.charges[GT_FRAG]==1&&actual.charges[GT_DSHK]==1,"actual saved file stores stable gadget ids and current resource counts");
    g.weapons[W_M4].mag=0;g.weapons[W_M4].reserve=0;g_upgLocal.lvl[W_M4]=0;g.player.health=10;g.grenades=0;g.dshk.charges=0;g.score=0;
    check(g.runCheckpointLoad(path)&&g.waveClear&&g.wave==6&&g.score==1400&&g.player.health==73&&g.player.armor==18&&g.weapons[W_M4].mag==7&&g.weapons[W_M4].reserve==43&&g_upgLocal.lvl[W_M4]==3,"actual load preserves depleted ammunition upgrades health armor and intermission progress");
    check(g.gadgetSlot(0)==GT_DSHK&&g.gadgetSlot(1)==GT_SMOKE&&g.gadgetSlot(2)==GT_FRAG&&g.grenades==1&&g.flashGren==2&&g.smokeGren==0&&g.dshk.charges==1,"actual load maps stable kit ids into the current pool without refilling grenade or DShK charges");
    check(g.weapons[W_M4].configuration.skin==2&&g.weapons[W_M4].configuration.attachments[armory::MUZZLE]==armory::SUPPRESSOR,"saved first-person weapon finish and attachment configuration survive deployment restore");
    // Exercise an actual deployed body on the rebuilt map. An undeployed gun
    // would not test the nested restore's map-bound and collision validation.
    bool placed=false;
    for(float z=g.bounds.minZ+4;z<g.bounds.maxZ-4&&!placed;z+=4)
    for(float x=g.bounds.minX+4;x<g.bounds.maxX-4&&!placed;x+=4) {
        Vec3 anchor(x,g.groundHeightAt(x,z,.35f,g.playerSpawn.y+.5f),z);
        if(g.circleBlocked(anchor.x,anchor.z,anchor.y,.36f,1.8f,0))continue;
        for(float yaw:{0.f,PI*.5f,PI,-PI*.5f})if(g.dshkPlace(g.dshk,anchor,yaw)){placed=true;break;}
    }
    check(placed,"rebuilt real map provides a grounded stable deployment for checkpoint regression");
    if(placed) {
        g.player.pos=g.dshk.anchor;g.player.onGround=true;g.dshk.charges=0;g.dshk.ammo=19;g.dshk.health=117;g.dshk.heat=.62f;g.dshk.t=9.5f;
        g.dshk.aimYaw=g.dshk.yaw+.14f;g.dshk.pitch=.22f;g.dshk.overheated=true;
        const Vec3 body=g.dshk.pos;
        check(g.runCheckpointSave(path),"actual checkpoint accepts a damaged mounted DShK during a cleared-wave intermission");
        g.dshk.on=g.dshk.deployed=false;g.dshk.ammo=150;g.dshk.health=360;g.dshk.charges=2;
        check(g.runCheckpointLoad(path)&&g.dshk.deployed&&!g.dshk.on&&g.dshk.ammo==19&&g.dshk.charges==0&&g.dshk.health==117&&
              std::fabs(g.dshk.heat-.62f)<.001f&&std::fabs(g.dshk.t-9.5f)<.001f&&length(g.dshk.pos-body)<.02f,
              "actual deployed DShK load preserves body belt durability heat duration and spent charges while dismounting");
    }
    bad=sample;bad.support="ZW S invalid";writeRunFile(invalidPath,runEncode(bad));const int beforeWave=g.wave;const float beforeHealth=g.player.health;
    check(!g.runCheckpointLoad(invalidPath)&&g.wave==beforeWave&&g.player.health==beforeHealth,"malformed nested support state is rejected before changing the live run");
    writeRunFile(path+".bak",saved);writeRunFile(path,future);
    check(!g.runCheckpointSave(path)&&readRunFile(path)==future,"saving never overwrites an existing unsupported future-format checkpoint");
    check(!g.runCheckpointLoad(path)&&g.wave==beforeWave&&g.player.health==beforeHealth&&readRunFile(path)==future,"future primary checkpoint stays protected even when an older valid backup exists");
    g.net.beginJoin(26998,"127.0.0.1","CHECKPOINT CLIENT");
    check(g.net.role()==NET_CLIENT&&!g.runCheckpointSafe()&&!g.runCheckpointSave(invalidPath),"a multiplayer client cannot save its local replica as authoritative run state");
    check(!g.runCheckpointLoad(invalidPath),"loading a run while connected or joining is refused");g.net.leave();
    cleanup();logLine("[run-progress-test] ---- %d pass, %d fail ----",passed,failed);return failed;
}
