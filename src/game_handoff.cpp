#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include "shop.h"
extern bool shopHandoffReady();
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>

namespace {
struct StoredGun {bool on=false,deployed=false,overheated=false;float t=0,yaw=0,aimYaw=0,pitch=0,health=360,heat=0;Vec3 pos,anchor;int charges=0,ammo=150,life=0,request=0,sequence=0;};
template<class T> void copyGun(T& to,const StoredGun& g){to.on=g.on;to.deployed=g.deployed;to.overheated=g.overheated;to.pending=false;to.t=g.t;to.yaw=g.yaw;to.aimYaw=g.aimYaw;to.pitch=g.pitch;to.health=g.health;to.heat=g.heat;to.pos=g.pos;to.anchor=g.anchor;to.charges=g.charges;to.ammo=g.ammo;to.life=g.life;to.request=g.request;to.sequence=g.sequence;}
struct Snapshot {
 int mode=0,map=0,wave=0,score=0,kills=0,heads=0,tier=0,diff=0,goal=0,event=0,reward=0,throwEpoch=0,dshkEpoch=0,nextEnemy=1,nextThrowable=1;
 float clearT=0,elapsed=0,eventProgress=0,eventTime=0;Vec3 eventPos;
 pve::State balance;std::string support,tactics,shop;
 std::vector<matchset::BotSlot> roster;std::vector<Enemy> companions;
 std::map<int,UpgLevels> levels;std::map<int,int> airSpent,throwRequests;std::map<int,GunshipLifeUse> usage;std::set<int> disabled;
 std::map<int,AntiAirUnit> launchers;std::map<int,StoredGun> guns;
};
bool finite(float v,float limit=10000000){return std::isfinite(v)&&std::fabs(v)<=limit;}
bool decode(const std::string& line,Snapshot& out) {
 if(line.empty()||line.size()>8192)return false;std::istringstream in(line);std::string tag,plan,extra;Snapshot s;int count;
 if(!(in>>tag>>s.mode>>s.map>>s.wave>>s.score>>s.kills>>s.heads>>s.tier>>s.diff>>s.goal>>s.clearT>>s.elapsed>>s.event>>s.reward>>s.eventProgress>>s.eventTime>>s.eventPos.x>>s.eventPos.y>>s.eventPos.z>>s.throwEpoch>>s.dshkEpoch>>s.nextEnemy>>s.nextThrowable)||tag!="H1"||(s.mode!=MODE_ZOMBIE&&s.mode!=MODE_SURVIVAL)||s.map<0||s.map>=mapDefCount()||s.wave<0||s.wave>100000||s.score<0||s.kills<0||s.heads<0||s.heads>s.kills||s.tier<0||s.tier>zbal::GUN_TIER_CAP||s.diff<0||s.diff>=DIFF_COUNT||s.event<0||s.event>3||s.reward<0||s.throwEpoch<0||s.dshkEpoch<0||s.nextEnemy<1||s.nextThrowable<1||s.nextThrowable>10000000)return false;
 for(float v:{s.clearT,s.elapsed,s.eventProgress,s.eventTime,s.eventPos.x,s.eventPos.y,s.eventPos.z})if(!finite(v))return false;
 if(s.clearT<0||s.clearT>100||s.elapsed<0||s.eventProgress<0||s.eventProgress>1||s.eventTime<0)return false;
 if(!(in>>std::quoted(plan)>>s.balance.result.seconds>>s.balance.result.damage>>s.balance.result.downs>>s.balance.result.budget>>s.balance.result.humans>>std::quoted(s.support)>>std::quoted(s.tactics)>>std::quoted(s.shop)))return false;
 if(s.wave>0){int map,mode;pve::State state;if(!pve::decode(plan,map,mode,state)||map!=s.map||mode!=s.mode||state.wave!=s.wave)return false;static_cast<pve::Plan&>(s.balance)=state;}
 if(!finite(s.balance.result.seconds)||!finite(s.balance.result.damage)||s.balance.result.seconds<0||s.balance.result.damage<0||s.balance.result.downs<0||s.balance.result.downs>10000||s.balance.result.budget<0||s.balance.result.budget>1000||s.balance.result.humans<1||s.balance.result.humans>8)return false;
 auto amount=[&](int maximum){return bool(in>>count)&&count>=0&&count<=maximum;};
 if(!amount(12))return false;for(int i=0;i<count;i++){matchset::BotSlot b;if(!(in>>b.id>>b.team>>b.skill)||b.id<20||b.id>35||b.team<0||b.team>1||b.skill<0||b.skill>=matchset::SKILL_COUNT)return false;for(const auto&o:s.roster)if(o.id==b.id)return false;s.roster.push_back(b);}
 if(!amount(12))return false;for(int i=0;i<count;i++){Enemy e;if(!(in>>e.netId>>e.coopBotId>>e.health>>e.maxHealth>>e.pos.x>>e.pos.y>>e.pos.z>>e.yaw>>e.operatorId>>e.operatorWeapon)||e.netId<1||e.coopBotId<20||e.coopBotId>35||e.health<=0||e.maxHealth<=0||e.health>e.maxHealth||e.maxHealth>1000||e.operatorWeapon<0||e.operatorWeapon>=WEAPON_COUNT)return false;for(float v:{e.health,e.maxHealth,e.pos.x,e.pos.y,e.pos.z,e.yaw})if(!finite(v))return false;for(const auto&o:s.companions)if(o.netId==e.netId||o.coopBotId==e.coopBotId)return false;s.companions.push_back(e);}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id;std::string encoded;if(!(in>>std::quoted(encoded)))return false;UpgLevels levels;if(!upgDecodeLevels(encoded.c_str(),id,levels)||id<1||s.levels.count(id))return false;s.levels[id]=levels;}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id,request;if(!(in>>id>>request)||id<1||request<0||request>10000000||s.throwRequests.count(id))return false;s.throwRequests[id]=request;}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id,life;if(!(in>>id>>life)||id<1||life<0||s.airSpent.count(id))return false;s.airSpent[id]=life;}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id;GunshipLifeUse use;if(!(in>>id>>use.life>>use.used)||id<1||use.life<0||use.used<0||use.used>GUNSHIP_SORTIES||s.usage.count(id))return false;s.usage[id]=use;}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id;if(!(in>>id)||id<1||s.disabled.count(id))return false;s.disabled.insert(id);}
 if(!amount(8))return false;for(int i=0;i<count;i++){AntiAirUnit unit;if(!(in>>unit.owner>>unit.life>>unit.ammo>>unit.request>>unit.seq)||unit.owner<1||unit.life<0||unit.ammo<0||unit.ammo>ANTIAIR_AMMO||unit.request<0||unit.seq<0||s.launchers.count(unit.owner))return false;s.launchers[unit.owner]=unit;}
 if(!amount(8))return false;for(int i=0;i<count;i++){int id,deployed,on,hot;StoredGun gun;if(!(in>>id>>gun.life>>gun.charges>>gun.ammo>>gun.health>>gun.heat>>gun.t>>gun.yaw>>gun.aimYaw>>gun.pitch>>gun.pos.x>>gun.pos.y>>gun.pos.z>>gun.anchor.x>>gun.anchor.y>>gun.anchor.z>>deployed>>on>>hot>>gun.request>>gun.sequence)||id<1||gun.life<0||gun.charges<0||gun.charges>2||gun.ammo<0||gun.ammo>150||gun.health<0||gun.health>360||gun.heat<0||gun.heat>1||gun.t<0||gun.t>30||deployed<0||deployed>1||on<0||on>1||hot<0||hot>1||gun.request<0||gun.sequence<0||s.guns.count(id))return false;for(float v:{gun.health,gun.heat,gun.t,gun.yaw,gun.aimYaw,gun.pitch,gun.pos.x,gun.pos.y,gun.pos.z,gun.anchor.x,gun.anchor.y,gun.anchor.z})if(!finite(v))return false;gun.deployed=deployed;gun.on=on;gun.overheated=hot;s.guns[id]=gun;}
 if(in>>extra)return false;out=s;return true;
}
}

bool Game::hostHandoffReady() {
 if(!net.active()||!net.coop()||pvpOn()||gameMode==MODE_EXTRACTION||upg.pendingT>0||!shopHandoffReady()||!net.evUpg.empty()||!net.evModeIn.empty()||!net.evThrowable.empty()||!net.evDamage.empty()||!net.evRevive.empty()||!net.evPickupGrants.empty())return false;
 if(gameMode!=MODE_ZOMBIE&&gameMode!=MODE_SURVIVAL)return false;
 if(state==ST_MENU)return !net.sessionStarted;
 if((state!=ST_PLAY&&state!=ST_PAUSE)||(gameMode!=MODE_ZOMBIE&&gameMode!=MODE_SURVIVAL)||!waveClear||wave<1||player.health<=0||aliveEnemies()>0||!pendingSpawns.empty()||!grenadesList.empty()||!eProjs.empty()||bossPending)return false;
 for(const auto&p:net.players())if(p.disconnected||!p.alive||p.health<=0)return false;
 for(const auto&r:revive)if(r.downed)return false;
 if(!air.strikes.empty()||!antiAir.missiles.empty()||!throwSmoke.empty()||!smokes.empty())return false;
 for(const auto&f:gunship.flights)if(f.second.active)return false;
 return true;
}
bool Game::hostHandoffSafe() const {
 if(!net.isHost()||net.handoffBusy()||const_cast<Net&>(net).players().size()<2)return false;
 return const_cast<Game*>(this)->hostHandoffReady();
}
std::string Game::hostHandoffEncode() const {
 auto connected=[this](auto map){for(auto it=map.begin();it!=map.end();)if(!net.findById(it->first))it=map.erase(it);else ++it;return map;};
 const auto spent=connected(air.spentLife),requests=connected(throwRequests);const auto usage=connected(gunship.usage);const auto launchers=connected(antiAir.units);auto disabled=gunship.disabled;for(auto it=disabled.begin();it!=disabled.end();)if(!net.findById(*it))it=disabled.erase(it);else ++it;
 std::ostringstream out;out<<std::setprecision(9)<<"H1 "<<gameMode<<' '<<mapIndex<<' '<<wave<<' '<<score<<' '<<kills<<' '<<headshots<<' '<<gunUpgradeTier<<' '<<difficulty<<' '<<killGoal<<' '<<waveClearTimer<<' '<<std::max(0.f,gameTime-hfx.runT0)<<' '<<zombieEvent<<' '<<zombieRewardWave<<' '<<zombieEventProgress<<' '<<zombieEventTime<<' '<<zombieEventPos.x<<' '<<zombieEventPos.y<<' '<<zombieEventPos.z<<' '<<throwEpoch<<' '<<dshkEpoch<<' '<<nextEnemyNetId<<' '<<throwNext;
 pve::State plan=pveBalance;plan.seq=std::max(1,plan.seq);plan.wave=wave;plan.mode=gameMode;
 out<<' '<<std::quoted(pve::encode(mapIndex,gameMode,plan))<<' '<<plan.result.seconds<<' '<<plan.result.damage<<' '<<plan.result.downs<<' '<<plan.result.budget<<' '<<plan.result.humans<<' '<<std::quoted(waveSupportActive()&&waveSupport.placed?waveSupportEncode():"")<<' '<<std::quoted(waveSupportActive()&&coopTactics.epoch>0?coopTacticsEncode():"")<<' '<<std::quoted(shopHandoffEncode(net.myId()));
 out<<' '<<botRoster.size();for(const auto&b:botRoster)out<<' '<<b.id<<' '<<b.team<<' '<<b.skill;
 int companions=0;for(const auto&e:enemies)if(e.alive&&e.coopBotId)companions++;out<<' '<<companions;for(const auto&e:enemies)if(e.alive&&e.coopBotId)out<<' '<<e.netId<<' '<<e.coopBotId<<' '<<e.health<<' '<<e.maxHealth<<' '<<e.pos.x<<' '<<e.pos.y<<' '<<e.pos.z<<' '<<e.yaw<<' '<<e.operatorId<<' '<<e.operatorWeapon;
 auto levels=connected(upg.table);levels[net.myId()]=g_upgLocal;out<<' '<<levels.size();for(const auto&entry:levels)out<<' '<<std::quoted(upgEncodeLevels(entry.first,entry.second));
 out<<' '<<requests.size();for(const auto&entry:requests)out<<' '<<entry.first<<' '<<entry.second;
 out<<' '<<spent.size();for(const auto&entry:spent)out<<' '<<entry.first<<' '<<entry.second;
 out<<' '<<usage.size();for(const auto&entry:usage)out<<' '<<entry.first<<' '<<entry.second.life<<' '<<entry.second.used;
 out<<' '<<disabled.size();for(int id:disabled)out<<' '<<id;
 out<<' '<<launchers.size();for(const auto&entry:launchers){const auto&unit=entry.second;out<<' '<<unit.owner<<' '<<unit.life<<' '<<unit.ammo<<' '<<unit.request<<' '<<unit.seq;}
 auto guns=connected(dshkRemotes);guns[net.myId()]=dshk;out<<' '<<guns.size();for(const auto&entry:guns){const auto&g=entry.second;out<<' '<<entry.first<<' '<<g.life<<' '<<g.charges<<' '<<g.ammo<<' '<<g.health<<' '<<g.heat<<' '<<g.t<<' '<<g.yaw<<' '<<g.aimYaw<<' '<<g.pitch<<' '<<g.pos.x<<' '<<g.pos.y<<' '<<g.pos.z<<' '<<g.anchor.x<<' '<<g.anchor.y<<' '<<g.anchor.z<<' '<<g.deployed<<' '<<g.on<<' '<<g.overheated<<' '<<g.request<<' '<<g.sequence;}
 return out.str();
}
bool Game::hostHandoffValidate(const std::string& payload) {
 Snapshot s;if(!decode(payload,s)||s.map!=mapIndex||(state!=ST_MENU&&s.mode!=gameMode)||!shopHandoffRestore(s.shop,net.myId(),true))return false;
 auto probe=std::make_unique<Game>();probe->gameMode=s.mode;probe->mapIndex=s.map;
 return (s.support.empty()||probe->waveSupportRestore(s.support))&&(s.tactics.empty()||probe->coopTacticsDecode(s.tactics,true));
}
bool Game::hostHandoffBegin(int candidate) {
 if(!hostHandoffSafe()){net.handoffStatus="TRANSFER REQUIRES A CLEARED WAVE AND A LIVING CONNECTED SQUAD";return false;}
 if(!candidate)for(const auto&p:net.players())if(!p.local){candidate=p.id;break;}
 if(!net.evModeIn.empty()||!net.evUpg.empty()||!net.evThrowable.empty()||!net.evRevive.empty()){net.handoffStatus="WAIT FOR PENDING GAME REQUESTS TO SETTLE";return false;}
 const auto payload=hostHandoffEncode();if(!hostHandoffValidate(payload)){net.handoffStatus="TRANSFER STATE COULD NOT BE VALIDATED";return false;}
 return net.beginHandoff(candidate,payload);
}
void Game::hostHandoffAdopt(const std::string& payload) {
 Snapshot s;if(!decode(payload,s))return;
 gameMode=s.mode;mapIndex=s.map;wave=s.wave;score=s.score;kills=s.kills;headshots=s.heads;gunUpgradeTier=s.tier;gunsUpgraded=s.tier>0;difficulty=s.diff;applyDifficulty();killGoal=s.goal;waveClear=wave>0;waveClearTimer=std::max(2.f,s.clearT);toSpawn=0;bossPending=false;hfx.runT0=gameTime-s.elapsed;
 zombieEvent=s.event;zombieEventWave=wave;zombieRewardWave=s.reward;zombieEventProgress=s.eventProgress;zombieEventTime=s.eventTime;zombieEventPos=s.eventPos;
 pveBalance=s.balance;pveBalance.wave=wave;pveBalance.mode=gameMode;pveBalance.seq=std::max(1,pveBalance.seq);pveBalance.seen=0;pveBalance.lastHealth.clear();pveBalance.lastAlive.clear();pveBalance.sync=0;
 if(!s.support.empty())waveSupportRestore(s.support);if(!s.tactics.empty())coopTacticsDecode(s.tactics,true);
 const int epoch=(int)(GetTickCount()&0x3fffffff);waveSupport.epoch=std::max(waveSupport.epoch+1,epoch);waveSupport.sequence=0;waveSupport.seen=0;waveSupport.requests.clear();waveSupport.joined=-1;waveSupport.sync=0;waveSupport.appliedSupply=waveSupport.supply;
 coopTactics.epoch=std::max(coopTactics.epoch+1,epoch);coopTactics.sequence=0;coopTactics.seen=0;coopTactics.requests.clear();coopTactics.rate.clear();coopTactics.joined=-1;coopTactics.sync=0;
 botRoster=s.roster;botRosterCustom=true;enemies=s.companions;nextEnemyNetId=s.nextEnemy;for(auto&e:enemies){e.passive=false;e.reaction=.6f;e.speed=3.8f;e.type=ET_RIFLEMAN;e.scale=1;e.targetId=-2;nextEnemyNetId=std::max(nextEnemyNetId,e.netId+1);}
 shopHandoffRestore(s.shop,net.myId());
 upg.table=s.levels;upg.table.erase(net.myId());upg.table[net.myId()]=g_upgLocal;upg.dirty=true;upg.lastJoined=-1;
 air.spentLife=s.airSpent;gunship.usage=s.usage;gunship.disabled=s.disabled;antiAir.units=s.launchers;
 for(auto it=air.spentLife.begin();it!=air.spentLife.end();)if(!net.findById(it->first))it=air.spentLife.erase(it);else ++it;
 for(auto it=gunship.usage.begin();it!=gunship.usage.end();)if(!net.findById(it->first))it=gunship.usage.erase(it);else ++it;
 auto canonical=s.guns.find(net.myId());if(canonical!=s.guns.end()){const DshkState local=dshk;copyGun(dshk,canonical->second);dshk.ammo=std::min(local.ammo,dshk.ammo);dshk.charges=std::min(local.charges,dshk.charges);dshk.health=std::min(local.health,dshk.health);dshk.t=std::min(local.t,dshk.t);dshk.heat=std::max(local.heat,dshk.heat);dshk.overheated=dshk.overheated||local.overheated;}
 for(auto it=upg.table.begin();it!=upg.table.end();)if(!net.findById(it->first))it=upg.table.erase(it);else ++it;
 for(auto it=antiAir.units.begin();it!=antiAir.units.end();)if(!net.findById(it->first))it=antiAir.units.erase(it);else ++it;
 for(auto it=gunship.disabled.begin();it!=gunship.disabled.end();)if(!net.findById(*it))it=gunship.disabled.erase(it);else ++it;
 dshkRemotes.clear();for(const auto& entry:s.guns)if(entry.first!=net.myId()){DshkState gun;copyGun(gun,entry.second);dshkRemotes[entry.first]=gun;}dshkEpoch=std::max(s.dshkEpoch+1,epoch);dshkSequence=0;dshkAdoptHost();throwEpoch=s.throwEpoch;throwNext=s.nextThrowable;throwRequests=s.throwRequests;throwRate.clear();throwJoined=-1;throwSync=0;sentryRuntime.shooters.clear();
 netChoice=1;netBotT=0;clearGameplayInput();
}
bool Game::hostHandoffTick() {
 net.handoffReady=[this](){return hostHandoffReady();};net.handoffValidate=[this](const std::string&p){return hostHandoffValidate(p);};
 const bool busy=net.handoffBusy();if(busy){net.update(0);}
 if(net.handoffChanged){net.handoffChanged=false;if(net.handoffPromoted){net.handoffPromoted=false;hostHandoffAdopt(net.handoffPayload);}else {netChoice=2;waveSupport.received=false;waveSupport.seen=0;coopTactics.received=false;coopTactics.seen=0;pveBalance.seen=0;runProgress.recapSeen=0;dshkHostChanged();}menuNotice=net.handoffStatus+" / PORT "+std::to_string(net.hostPort());menuNoticeT=8;}
 if(net.handoffRetired){const std::string result=net.handoffStatus;net.handoffRetired=false;sessionEndToMenu(result);return true;}
 if(busy){clearGameplayInput();menuNotice=net.handoffStatus;menuNoticeT=2;return true;}return false;
}

// ------------------------------------------------------------------ the host is gone
// By value: the notice is usually net.statusText(), which net.leave() clears.
void Game::sessionEndToMenu(std::string notice) {
    if (armoryVisible()) armoryClose();
    classEditorDrop();
    pvpStop();
    msScopeReset();                                  // a client adopted the host's match rules
    net.leave();
    pvpm.over = false; pvpm.epoch = 0;               // the next host numbers its matches from its own counter
    ex.result = 0;
    resetGame();
    lobby.close();
    state = ST_MENU;
    netChoice = 0; netAutoDeploy = false;
    sessionEndT = 0;
    mu.operatorChoosing = mu.infectedChoosing = false;
    mu.confirm = 0; mu.pausePage = 0; mu.row = 0; mu.pageT = 0; mu.selY = -1;
    menuGo(PG_MAIN);
    captureMouse(false);
    clearGameplayInput();
    audio.setAmbientVolume(.09f);
    menuNoticeT = notice.empty() ? 0.f : 8.f;
    menuNotice = std::move(notice);
}

int Game::sessionEndLeft() const {
    if (net.status() != NET_FAILED && net.kickedText.empty()) return -1;
    const bool results = (pvpOn() && pvpm.over) || (gameMode == MODE_EXTRACTION && ex.result);
    return std::max(0, (int)std::ceil((results ? 10.f : 4.f) - sessionEndT));   // time to read the final scoreboard
}

// Runs every frame while the link is lost or failed. Nothing else reads input then: update() returns right after it,
// so the results screen must be able to leave from here.
bool Game::sessionLostTick(float dt) {
    if (net.status() == NET_READY) return false;     // recovered in this very frame
    const std::string reason = net.kickedText.empty() ? net.statusText() : net.kickedText;
    if (state == ST_MENU) {
        if (!net.sessionEnded()) return false;       // a failed join stays on its page (updateMenu)
        sessionEndToMenu(reason);
        return true;
    }
    const bool ended = sessionEndLeft() >= 0;
    sessionEndT = ended ? sessionEndT + dt : 0;
    const bool over = pvpOn() && pvpm.over;
    bool leaveNow = false;
    if (over) {
        // No more host packets: end the staged result scenes so the scoreboard and its button are on screen.
        evoReplay.ended = true; evolutionVictoryT = 0; trainRt.resultAge = std::max(trainRt.resultAge, 3.2f);
        captureMouse(false);
        if (pvpPost.loadouts) arsenalFrame(dt);
        else {
            const auto l = pvpPostLayout(width, height);
            POINT pt{};
            GetCursorPos(&pt);
            if (hwnd) ScreenToClient(hwnd, &pt);
            const bool button = clicked && pt.x >= l.x + 20 * l.ui && pt.x < l.x + l.w - 20 * l.ui && pt.y >= l.readyY && pt.y < l.readyY + 43 * l.ui;
            leaveNow = pressed[VK_ESCAPE] || pressed[VK_RETURN] || button;
        }
    } else leaveNow = ended && pressed[VK_RETURN] && !pauseMenuOpen() && !armoryVisible();
    if (leaveNow || (sessionEndLeft() == 0 && !demo)) {   // demo: automated peers finish their own script
        logLine("net: session over (%s), back to the main menu", reason.c_str());
        sessionEndToMenu(reason);
        return true;
    }
    if (over) clearGameplayInput();                  // a pause menu hidden behind the results must not take this input
    return over;
}
