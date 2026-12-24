#include "game.h"
#include "hud_layout.h"
#include "armory_net.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <memory>
// Evolution-only guns never enter a PvE checkpoint. Preserve the v1 on-disk roster.
static constexpr int CHECKPOINT_WEAPONS = W_RPG + 1;
static_assert(CHECKPOINT_WEAPONS == 18, "Update the checkpoint weapon catalog");

namespace {
unsigned checksum(const std::string& text){unsigned h=2166136261u;for(unsigned char c:text){h^=c;h*=16777619u;}return h;}
bool finite(float f,float limit=1000000){return std::isfinite(f)&&std::fabs(f)<=limit;}
bool readCheckpointFile(const std::string& path,std::string& text) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);if(!file)return false;
    const auto bytes=file.tellg();if(bytes<0||bytes>1024*1024)return false;
    text.resize((size_t)bytes);file.seekg(0);if(bytes>0)file.read(&text[0],bytes);return (bool)file;
}
}
std::string runCheckpointPath(){char path[MAX_PATH]{};GetModuleFileNameA(nullptr,path,MAX_PATH);std::string p(path);return p.substr(0,p.find_last_of("/\\")+1)+"run-checkpoint.dat";}
std::string runEncode(const SavedRun& s) {
    std::ostringstream body;body<<std::setprecision(9);
    body<<s.mode<<' '<<s.map<<' '<<s.difficulty<<' '<<s.wave<<' '<<s.score<<' '<<s.kills<<' '<<s.heads<<' '<<s.tier<<' '<<s.weapon<<' '<<s.skin<<' '<<s.elapsed<<' '<<s.health<<' '<<s.armor<<' '<<s.yaw<<' '<<s.pitch<<' '<<s.position.x<<' '<<s.position.y<<' '<<s.position.z<<'\n';
    for(int i=0;i<CHECKPOINT_WEAPONS;i++){const auto& w=s.weapons[i];body<<w.mag<<' '<<w.reserve<<' '<<w.level<<' '<<netArmoryEncode(w.build)<<'\n';}
    for(int g:s.gadgets)body<<g<<' ';body<<'\n';for(int c:s.charges)body<<c<<' ';body<<'\n';
    body<<s.balance.pressure<<' '<<s.balance.hpMul<<' '<<s.balance.damageMul<<' '<<s.balance.countMul<<' '<<s.balance.humans<<' '<<s.balance.bots<<' '<<s.balance.total<<' '<<s.balance.aliveCap<<'\n';
    body<<s.balance.result.seconds<<' '<<s.balance.result.damage<<' '<<s.balance.result.downs<<' '<<s.balance.result.budget<<' '<<s.balance.result.humans<<'\n';
    body<<s.bots.size()<<'\n';for(const auto& b:s.bots)body<<b.id<<' '<<b.team<<' '<<b.skill<<'\n';
    body<<std::quoted(s.support)<<'\n'<<std::quoted(s.tactics)<<'\n'<<std::quoted(s.dshk)<<'\n';
    const auto payload=body.str();std::ostringstream out;out<<"BREACH_RUN 1 "<<std::hex<<checksum(payload)<<'\n'<<payload;return out.str();
}
bool runDecode(const std::string& text,SavedRun& out,std::string& why) {
    if(text.size()>1024*1024){why="CHECKPOINT TOO LARGE";return false;}
    const auto split=text.find('\n');if(split==std::string::npos){why="INCOMPLETE CHECKPOINT";return false;}
    std::istringstream head(text.substr(0,split));std::string magic,extra;int version;unsigned hash;
    if(!(head>>magic>>version>>std::hex>>hash)||magic!="BREACH_RUN"||head>>extra){why="INVALID CHECKPOINT HEADER";return false;}
    if(version!=1){why="CHECKPOINT REQUIRES A DIFFERENT BUILD";return false;}
    const auto payload=text.substr(split+1);if(checksum(payload)!=hash){why="CHECKPOINT CHECKSUM FAILED";return false;}
    std::istringstream in(payload);SavedRun s;
    if(!(in>>s.mode>>s.map>>s.difficulty>>s.wave>>s.score>>s.kills>>s.heads>>s.tier>>s.weapon>>s.skin>>s.elapsed>>s.health>>s.armor>>s.yaw>>s.pitch>>s.position.x>>s.position.y>>s.position.z)){why="TRUNCATED CHECKPOINT";return false;}
    if((s.mode!=MODE_ZOMBIE&&s.mode!=MODE_SURVIVAL)||s.map<0||s.map>=mapDefCount()||s.difficulty<0||s.difficulty>=DIFF_COUNT||s.wave<1||s.wave>100000||s.score<0||s.score>1000000000||s.kills<0||s.heads<0||s.heads>s.kills||s.tier<0||s.tier>zbal::GUN_TIER_CAP||s.weapon<0||s.weapon>=WEAPON_COUNT||s.skin<0||s.skin>=SKIN_COUNT||!finite(s.elapsed,10000000)||s.elapsed<0||!finite(s.health)||s.health<=0||s.health>100||!finite(s.armor)||s.armor<0||s.armor>ARMOR_MAX||!finite(s.yaw)||!finite(s.pitch)||!finite(s.position.x)||!finite(s.position.y)||!finite(s.position.z)){why="CHECKPOINT VALUES OUT OF RANGE";return false;}
    if(isEvolutionOnlyWeapon(s.weapon)){why="EVOLUTION WEAPON IN PVE CHECKPOINT";return false;}
    if(isHiddenWeapon(s.weapon))s.weapon=W_M4;   // the gun was retired after this run was saved
    for(int i=0;i<WEAPON_COUNT;i++)s.weapons[i].build.weapon=i;
    for(int i=0;i<CHECKPOINT_WEAPONS;i++){auto& w=s.weapons[i];std::string token;if(!(in>>w.mag>>w.reserve>>w.level>>token)||w.mag<0||w.mag>10000||w.reserve<0||w.reserve>100000||w.level<0||w.level>UPG_MAX_LEVEL||!netArmoryDecode(token,w.build)||w.build.weapon!=i){why="INVALID SAVED WEAPON";return false;}}
    bool kit[GT_COUNT]{};for(int& g:s.gadgets){if(!(in>>g)||g<0||g>=GT_COUNT||kit[g]||g==GT_DECOY||g==GT_DRONE||g==GT_SENTRY){why="INVALID GADGET KIT";return false;}kit[g]=true;}
    for(int& c:s.charges)if(!(in>>c)||c<0||c>100){why="INVALID GADGET COUNTS";return false;}
    if(!(in>>s.balance.pressure>>s.balance.hpMul>>s.balance.damageMul>>s.balance.countMul>>s.balance.humans>>s.balance.bots>>s.balance.total>>s.balance.aliveCap>>s.balance.result.seconds>>s.balance.result.damage>>s.balance.result.downs>>s.balance.result.budget>>s.balance.result.humans)){why="INVALID DIFFICULTY SNAPSHOT";return false;}
    s.balance.wave=s.wave;s.balance.mode=s.mode;s.balance.seq=1;int map,mode;pve::State valid;
    if(!pve::decode(pve::encode(s.map,s.mode,s.balance),map,mode,valid)||!finite(s.balance.result.seconds,10000000)||s.balance.result.seconds<0||!finite(s.balance.result.damage,100000000)||s.balance.result.damage<0||s.balance.result.downs<0||s.balance.result.downs>10000||s.balance.result.budget<0||s.balance.result.budget>1000||s.balance.result.humans<1||s.balance.result.humans>8){why="INVALID DIFFICULTY VALUES";return false;}
    int count;if(!(in>>count)||count<0||count>12){why="INVALID COMPANION ROSTER";return false;}
    bool ids[16]{};for(int i=0;i<count;i++){matchset::BotSlot b;if(!(in>>b.id>>b.team>>b.skill)||b.id<20||b.id>=36||ids[b.id-20]||b.team<0||b.team>1||b.skill<0||b.skill>3){why="INVALID COMPANION SLOT";return false;}ids[b.id-20]=true;s.bots.push_back(b);}
    if(!(in>>std::quoted(s.support)>>std::quoted(s.tactics)>>std::quoted(s.dshk))||s.support.size()>32768||s.tactics.size()>65536||s.dshk.size()>2048||in>>extra){why="INVALID SUPPORT STATE";return false;}
    out=s;why.clear();return true;
}
bool Game::runCheckpointSafe() const {
    return (state==ST_PLAY||state==ST_PAUSE)&&(gameMode==MODE_ZOMBIE||gameMode==MODE_SURVIVAL)&&!pvpOn()&&waveClear&&wave>0&&player.health>0&&aliveEnemies()==0&&pendingSpawns.empty()&&grenadesList.empty()&&eProjs.empty()&&!gunshipOperator(gunshipLocalId())&&(!net.active()||net.isHost());
}
bool Game::runCheckpointSave(const std::string& path) {
    if(!runCheckpointSafe()){runProgress.message="SAVE AT A CLEARED WAVE INTERMISSION";return false;}
    SavedRun s;s.mode=gameMode;s.map=mapIndex;s.difficulty=difficulty;s.wave=wave;s.score=score;s.kills=kills;s.heads=headshots;s.tier=gunUpgradeTier;s.weapon=curWeapon;s.skin=g_set.skin;s.elapsed=gameTime-hfx.runT0;s.health=player.health;s.armor=player.armor;s.yaw=player.yaw;s.pitch=player.pitch;s.position=player.pos;s.balance=pveBalance;s.bots=botRoster;
    if(s.balance.wave!=wave){static_cast<pve::Plan&>(s.balance)=pve::plan(wave,gameMode==MODE_ZOMBIE,1,(int)botRoster.size(),1,nullptr);s.balance.wave=wave;s.balance.mode=gameMode;}
    for(int i=0;i<WEAPON_COUNT;i++){s.weapons[i].mag=weapons[i].mag;s.weapons[i].reserve=weapons[i].reserve;s.weapons[i].level=g_upgLocal.lvl[i];s.weapons[i].build=armoryAppearance(weapons[i],i);}
    for(int i=0;i<3;i++)s.gadgets[i]=gadgetSlot(i);for(int i=0;i<std::min(16,(int)GT_COUNT);i++)s.charges[i]=grenadeCount(i);
    if(waveSupportActive()&&waveSupport.placed)s.support=waveSupportEncode();if(waveSupportActive()&&coopTactics.epoch>0)s.tactics=coopTacticsEncode();
    s.dshk=dshkCheckpointEncode();
    const auto target=path.empty()?runCheckpointPath():path;
    {std::ifstream old(target,std::ios::binary);if(old){char header[128]{};old.getline(header,sizeof header);if(std::string(header).rfind("BREACH_RUN 1 ",0)!=0){runProgress.message="EXISTING CHECKPOINT VERSION IS PROTECTED";return false;}}}
    const auto bytes=runEncode(s);SavedRun validated;std::string why;
    if(!runDecode(bytes,validated,why)){runProgress.message=why;return false;}
    const auto pending=target+".tmp";{std::ofstream file(pending,std::ios::binary|std::ios::trunc);file.write(bytes.data(),bytes.size());file.flush();if(!file){runProgress.message="COULD NOT WRITE CHECKPOINT";return false;}}
    CopyFileA(target.c_str(),(target+".bak").c_str(),FALSE);
    if(!MoveFileExA(pending.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){runProgress.message="COULD NOT COMMIT CHECKPOINT";return false;}
    runProgress.checked=runProgress.available=true;runProgress.savedWave=wave;runProgress.message="RUN CHECKPOINT SAVED";return true;
}
bool Game::runCheckpointLoad(const std::string& path) {
    if(net.active()){runProgress.message="LEAVE THE CURRENT SESSION BEFORE LOADING A RUN";return false;}
    const auto target=path.empty()?runCheckpointPath():path;SavedRun s;std::string reason;
    {std::ifstream primary(target,std::ios::binary);char line[128]{};primary.getline(line,sizeof line);const std::string header(line);if(header.rfind("BREACH_RUN ",0)==0&&header.rfind("BREACH_RUN 1 ",0)!=0){runProgress.message="CHECKPOINT REQUIRES A DIFFERENT BUILD";return false;}}
    auto read=[&](const std::string& name){std::string bytes;return readCheckpointFile(name,bytes)&&runDecode(bytes,s,reason);};
    if(!read(target)&&!read(target+".bak")){runProgress.message=reason.empty()?"NO VALID RUN CHECKPOINT":reason;return false;}
    // Validate nested extension snapshots before changing the live run.
    {auto probe=std::make_unique<Game>();probe->gameMode=s.mode;probe->mapIndex=s.map;
    if((!s.support.empty()&&!probe->waveSupportRestore(s.support))||(!s.tactics.empty()&&!probe->coopTacticsDecode(s.tactics,true))){runProgress.message="INVALID SAVED SUPPORT STATE";return false;}
    probe->bounds.minX=probe->bounds.minZ=-1000000;probe->bounds.maxX=probe->bounds.maxZ=1000000;if(!s.dshk.empty()&&!probe->dshkCheckpointRestore(s.dshk)){runProgress.message="INVALID SAVED EMPLACEMENT";return false;}}
    gameMode=s.mode;mapIndex=s.map;difficulty=s.difficulty;g_set.skin=s.skin;hostilesEnabled=true;netChoice=0;netAutoDeploy=false;deploy();
    enemies.clear();pendingSpawns.clear();eProjs.clear();grenadesList.clear();wave=s.wave;toSpawn=0;waveClear=true;waveClearTimer=8;bossPending=false;
    score=s.score;kills=s.kills;headshots=s.heads;gunUpgradeTier=s.tier;gunsUpgraded=s.tier>0;hfx.runT0=gameTime-s.elapsed;pveBalance=s.balance;pveBalance.seen=0;pveBalance.seq=0;botRoster=s.bots;botRosterCustom=true;
    player.pos=s.position;if(circleBlocked(player.pos.x,player.pos.z,player.pos.y,.34f,1.8f,0))player.pos=playerSpawn;clampToWorld(player.pos);player.vel={};player.health=s.health;player.armor=s.armor;player.yaw=s.yaw;player.pitch=s.pitch;player.rootT=0;player.mantleT=0;player.launch=rpg::Launch();
    for(int i=0;i<WEAPON_COUNT;i++){g_upgLocal.lvl[i]=s.weapons[i].level;auto& w=weapons[i];w.configuration=s.weapons[i].build;w.armoryConfigured=true;w.reloading=false;w.rl=ReloadState();w.cooldown=w.switchTimer=0;w.mag=std::min(s.weapons[i].mag,weaponMagSize(w,i));w.reserve=std::min(s.weapons[i].reserve,weaponMaxReserve(w,i));}
    for(int i=0;i<3;i++)for(int slot=0;slot<gadgetPoolSize();slot++)if(gadgetPoolSlot(slot)==s.gadgets[i]){gadgetKit[i]=slot;break;}
    grenades=s.charges[GT_FRAG];flashGren=s.charges[GT_FLASH];smokeGren=s.charges[GT_SMOKE];air.charges=s.charges[GT_AIR];dshk.charges=s.charges[GT_DSHK];pvpDroneCharges=s.charges[GT_DRONE];sentryCharges=s.charges[GT_SENTRY];
    const bool blockedEmplacement=!s.dshk.empty()&&!dshkCheckpointRestore(s.dshk);
    if(blockedEmplacement)dshk.on=dshk.deployed=false;
    const int owner=gunshipLocalId(),life=airLife(owner);gunship.charges=s.charges[GT_GUNSHIP];gunship.usage[owner]={life,std::max(0,GUNSHIP_SORTIES-s.charges[GT_GUNSHIP])};
    AntiAirUnit launcher;launcher.owner=owner;launcher.life=life;launcher.ammo=s.charges[GT_ANTIAIR];antiAir.units[owner]=launcher;curWeapon=s.weapon;loadoutGrant(curWeapon);
    if(!s.support.empty())waveSupportRestore(s.support);if(!s.tactics.empty())coopTacticsDecode(s.tactics,true);
    coopTactics.epoch=(int)(GetTickCount()&0x3fffffff);coopTactics.requests.clear();coopTactics.rate.clear();
    runProgress.savedWave=wave;runProgress.checked=runProgress.available=true;runProgress.message=blockedEmplacement?"SAVED EMPLACEMENT WAS BLOCKED / RUN RESTORED":"RUN CHECKPOINT RESTORED";clearGameplayInput();captureMouse(true);return true;
}
bool Game::runCheckpointAvailable() {
    if(!runProgress.checked){runProgress.checked=true;
        auto valid=[&](const std::string& name){std::string bytes;SavedRun saved;std::string why;return readCheckpointFile(name,bytes)&&runDecode(bytes,saved,why);};
        const auto path=runCheckpointPath();std::ifstream primary(path,std::ios::binary);char header[128]{};if(primary)primary.getline(header,sizeof header);
        const bool future=std::string(header).rfind("BREACH_RUN ",0)==0&&std::string(header).rfind("BREACH_RUN 1 ",0)!=0;
        runProgress.available=!future&&(valid(path)||valid(path+".bak"));}
    return runProgress.available;
}
void Game::runProgressTick(float dt) {
    if(!demo&&shotPath.empty()&&!prog::g_profReadOnly&&!runProgress.autoSaved&&runCheckpointSafe()&&runProgress.savedWave!=wave){runProgress.autoSaved=true;runCheckpointSave("");}
    if(!net.active())return;
    for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();) {
        if(it->rfind("XRC ",0)!=0){++it;continue;}
        WaveRecap recap;int sequence;
        if(!net.isHost()&&recapDecode(*it,recap,sequence)&&sequence>runProgress.recapSeen){runProgress.last=recap;runProgress.recapSeen=sequence;auto& s=hfx.sum;s.zombie=gameMode==MODE_ZOMBIE;s.wave=recap.wave;s.kills=recap.kills;s.accuracy=recap.shots?clampInt(recap.hits*100/recap.shots,0,100):-1;s.time=recap.seconds;s.score=recap.score;s.maxT=s.t=std::max(3.f,waveClearTimer);}
        it=net.evExtraction.erase(it);
    }
}
void Game::runRecapClear() {
    if(gameMode!=MODE_ZOMBIE&&gameMode!=MODE_SURVIVAL)return;
    auto& r=runProgress.last;r.wave=wave;r.kills=hfx.sum.kills;r.shots=std::max(0,hfx.stats.shotsFired-hfx.snap.shots);r.hits=std::max(0,hfx.stats.shotsHit-hfx.snap.hits);r.seconds=hfx.sum.time;r.damage=runProgress.waveDamage;r.taken=pveBalance.result.damage;r.downs=pveBalance.result.downs;r.rescues=runProgress.waveRescues;r.humans=pveBalance.humans;r.score=hfx.sum.score;r.pressure=pveBalance.pressure;
    if(net.isHost())for(const auto& peer:net.players())if(!peer.local&&runProgress.startShots.count(peer.id)){r.shots+=std::max(0,peer.shots-runProgress.startShots[peer.id]);r.hits+=std::max(0,peer.hits-runProgress.startHits[peer.id]);}
    r.nextPressure=pve::plan(wave+1,gameMode==MODE_ZOMBIE,r.humans,msBotCount(),r.pressure,&pveBalance.result).pressure;
    if(net.isHost())net.sendExtraction(recapEncode(r,++runProgress.recapSequence),true);
}
void Game::runRecapStart(){runProgress.autoSaved=false;runProgress.waveDamage=0;runProgress.waveRescues=0;runProgress.startShots.clear();runProgress.startHits.clear();for(const auto& peer:net.players()){runProgress.startShots[peer.id]=peer.shots;runProgress.startHits[peer.id]=peer.hits;}}
std::string recapEncode(const WaveRecap& r,int sequence){std::ostringstream o;o<<"XRC "<<sequence<<' '<<r.wave<<' '<<r.kills<<' '<<r.shots<<' '<<r.hits<<' '<<r.downs<<' '<<r.rescues<<' '<<r.humans<<' '<<r.score<<' '<<r.seconds<<' '<<r.damage<<' '<<r.taken<<' '<<r.pressure<<' '<<r.nextPressure;return o.str();}
bool recapDecode(const std::string& line,WaveRecap& out,int& sequence){std::istringstream in(line);std::string tag,extra;WaveRecap r;int seq;if(!(in>>tag>>seq>>r.wave>>r.kills>>r.shots>>r.hits>>r.downs>>r.rescues>>r.humans>>r.score>>r.seconds>>r.damage>>r.taken>>r.pressure>>r.nextPressure)||tag!="XRC"||in>>extra||seq<1||r.wave<1||r.wave>100000||r.kills<0||r.shots<0||r.hits<0||r.hits>r.shots||r.downs<0||r.rescues<0||r.humans<1||r.humans>8||!finite(r.seconds)||r.seconds<0||!finite(r.damage,1.e12f)||r.damage<0||!finite(r.taken,1.e9f)||r.taken<0||!finite(r.pressure)||r.pressure<.7f||r.pressure>1.2f||!finite(r.nextPressure)||r.nextPressure<.7f||r.nextPressure>1.2f)return false;out=r;sequence=seq;return true;}
