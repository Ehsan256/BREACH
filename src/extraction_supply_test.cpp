#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace {
void emptyWeapons(WeaponState (&weapons)[WEAPON_COUNT]) {for(auto& w:weapons){w.mag=0;w.reserve=0;}}
void exhaustOrdinaryLoot(ExtractionState& ex,ExAmmoState& ammo) {
    ex.lootMask=1023;ammo.used=8;ammo.rollT=999;
    for(auto& pair:ammo.accounts)if(pair.first>0) {
        auto& a=pair.second;a.caches=ex.lootMask;a.bosses=ex.bosses;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)a.granted[w]=ammo.rules.weapon[w].budget;
    }
}
ExSupply* activeEmergency(ExAmmoState& ammo) {for(auto& c:ammo.supplies)if(c.active&&c.emergency)return &c;return nullptr;}
int emergencyCount(const ExAmmoState& ammo) {int n=0;for(const auto& c:ammo.supplies)n+=c.emergency;return n;}
}

int runExtractionSupplyTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){ok?passed++:failed++;logLine("[supplytest] %s %s",ok?"PASS":"FAIL",label);};
    logLine("[supplytest] context-aware ammunition begin");
    auto rules=exAmmoDefaultLootRules();ExAmmoAccount a;exAmmoIssue(a,W_M4,W_SPECTRE);
    ExSupplyContext ctx;ctx.currentWeapon=W_MP7;ctx.enemyHealth=4000;
    check("issued loaded and reserve rounds defer assistance under heavy pressure",exAmmoAssistance(a,rules,ctx).amount==0);
    a.total.fill(0);a.total[W_M4]=30;
    check("a full magazine alone is a viable resource",exAmmoAssistance(a,rules,ctx).amount==0);
    a.total.fill(0);a.total[W_MP7]=50;
    check("ammunition in a different usable firearm prevents a false shortage",exAmmoAssistance(a,rules,ctx).amount==0);
    a.total.fill(0);a.total[W_SPECTRE]=20;
    check("usable signature ammunition also counts toward the combat budget",exAmmoAssistance(a,rules,ctx).amount==0);
    a.total.fill(0);a.total[W_BASTION]=80;
    auto decision=exAmmoAssistance(a,rules,ctx);
    check("foreign signature rounds cannot conceal a genuine shortage",decision.weapon==W_MP7&&decision.amount==40);
    a.total.fill(0);ctx.currentWeapon=W_M24;decision=exAmmoAssistance(a,rules,ctx);
    check("empty sniper falls back to a practical issued rifle instead of rare refills",decision.weapon==W_M4&&decision.amount==30);
    bool compatible=true;
    for(int op=0;op<4;op++)for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
        ExAmmoAccount b;exAmmoIssue(b,W_M4,W_SPECTRE+op);b.total.fill(0);ctx.currentWeapon=w;
        auto d=exAmmoAssistance(b,rules,ctx);
        compatible&=d.amount>0&&exAmmoCompatible(b,d.weapon)&&!EX_AMMO[d.weapon].rare&&d.amount<=EX_AMMO[d.weapon].pickup;
        if(exAmmoCompatible(b,w)&&!EX_AMMO[w].rare)compatible&=d.weapon==w;
    }
    check("all operators prefer their current ordinary firearm and never request invalid or rare ammo",compatible);
    ctx.currentWeapon=W_M4;a.reportAge=2.1f;
    check("stale remote inventories cannot allocate supplies",exAmmoAssistance(a,rules,ctx).amount==0);
    a.reportAge=0;a.pickupAge=1;
    check("recent pickup suppresses immediate repeated emergency allocations",exAmmoAssistance(a,rules,ctx).amount==0);
    a.pickupAge=100;ctx.nearbyLoot=true;a.shortageTime=5;
    check("reachable unopened loot gets an initial collection opportunity",exAmmoAssistance(a,rules,ctx).amount==0);
    a.shortageTime=12;
    check("nearby loot cannot indefinitely veto an operator still unable to fight",exAmmoAssistance(a,rules,ctx).amount>0);
    ctx.nearbyLoot=false;ctx.enemyHealth=0;ctx.objectivesRemain=false;
    check("completed combat with no objectives does not request assistance",exAmmoAssistance(a,rules,ctx).amount==0);
    ctx.objectivesRemain=true;ctx.enemyHealth=1000;ctx.livingPlayers=2;ctx.teamCombatPower=5000;a.total[W_M4]=1;
    check("healthy teammate resources defer a modest shortage",exAmmoAssistance(a,rules,ctx).amount==0);
    a.total[W_M4]=0;
    check("an empty teammate still gets a bounded route back into combat",exAmmoAssistance(a,rules,ctx).amount>0);
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)a.granted[w]=rules.weapon[w].budget;
    int originalBudget=a.granted[W_M4];int granted=exAmmoApplyEmergencyGrant(a,rules,W_M4,30);
    check("emergency grants bypass exhausted normal budgets without renewing those budgets",granted==30&&a.granted[W_M4]==originalBudget&&a.emergencyGranted[W_M4]==30&&a.emergencyClaims==1);
    bool scarce=true;for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(EX_AMMO[w].rare)scarce&=exAmmoApplyEmergencyGrant(a,rules,w,1)==0;
    check("emergency allocations reject every rare weapon and melee",scarce);
    for(int claim=1;claim<rules.emergencyPerPlayer;claim++){a.total[W_M4]=0;exAmmoApplyEmergencyGrant(a,rules,W_M4,30);}
    a.total[W_M4]=0;
    check("emptying granted rounds cannot regenerate the personal emergency allowance",a.emergencyClaims==8&&exAmmoApplyEmergencyGrant(a,rules,W_M4,30)==0&&a.emergencyGranted[W_M4]==240);
    check("team allowance scales sublinearly and has a hard cap",exAmmoEmergencyTeamLimit(rules,1)==12&&exAmmoEmergencyTeamLimit(rules,2)==14&&exAmmoEmergencyTeamLimit(rules,8)==24);
    auto configured=rules;
    check("bounded emergency policy can be configured by the host",exAmmoLootConfigLine(configured,"emergency 6 10 1 20 9 4")&&configured.emergencyPerPlayer==6&&configured.emergencyCooldown==20);
    bool rejects=true;for(const char* row:{"emergency 0 10 1 20 9 4","emergency 6 99 1 20 9 4","emergency 6 10 9 20 9 4","emergency 6 10 1 0 9 4","emergency 6 10 1 20 0 4","emergency 6 10 1 20 9 0","emergency 6 10 1 nan 9 4"})rejects&=!exAmmoLootConfigLine(configured,row);
    check("invalid emergency policy rows leave previous configuration intact",rejects&&configured.emergencyPerPlayer==6&&configured.emergencyCooldown==20&&configured.emergencyDwell==4);

    int oldMode=g.gameMode,oldMap=g.mapIndex;g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;
    g.demo=false;g.state=ST_PLAY;g.difficulty=DIFF_REGULAR;g.applyDifficulty();g.pvpStop();g.buildLevel();g.resetGame();g.curWeapon=W_M4;g.extractionStart();g.clearGameplayInput();
    const std::string prefix="XC "+std::to_string(g.ex.epoch)+" ";
    g.extractionAmmoLine(prefix+"9 0 30 0 35 1 1.25 1 1");
    check("extended cache snapshot preserves valid entrance position floor height and claimant",g.exAmmo.supplies.size()==1&&g.exAmmo.supplies[0].pos.z==35&&g.exAmmo.supplies[0].pos.y==1.25f&&g.exAmmo.supplies[0].claimant==1);
    for(const char* row:{"10 3 2 0 25 1 0 1 1","10 0 30 0 25 1 nan 1 1","33 0 30 0 25 1 0 1 1","10 0 30 0 25 1","10 0 30 0 25 1 0 1 -1","10 0 30 0 45 1 0 1 1"})g.extractionAmmoLine(prefix+row);
    check("malformed emergency snapshots cannot insert rare or unbounded supplies",g.exAmmo.supplies.size()==1);
    g.extractionAmmoLine(prefix+"9 0 30 0 35 0 1.25 1 1");g.extractionAmmoLine(prefix+"9 0 30 0 35 1 1.25 1 1");
    check("extended emergency cache tombstone rejects a delayed live snapshot",g.exAmmo.supplies.size()==1&&!g.exAmmo.supplies[0].active);
    g.exAmmo.supplies.clear();
    g.player.pos={0,0,27};g.player.yaw=PI*.5f;emptyWeapons(g.weapons);exhaustOrdinaryLoot(g.ex,g.exAmmo);
    g.extractionHazard({-5,0,27},1.5f,13,2,10,0);
    for(int frame=0;frame<45;frame++)g.extractionAmmoUpdate(.1f);
    const auto* safe=activeEmergency(g.exAmmo);bool clearHazard=safe&&!g.exHazards.empty();
    if(safe)for(const auto& h:g.exHazards)clearHazard&=length(safe->pos-h.pos)>=h.radius+.8f;
    check("actual emergency placement rejects a telegraphed toxic zone on otherwise walkable floor",clearHazard);
    check("a quarter-turn view places reachable relief in the real camera forward hemisphere",safe&&dot(normalize(safe->pos-g.player.pos),Vec3(-1,0,0))>.5f&&g.nav.los(g.player.pos,safe->pos)&&g.lineOfSight(g.player.pos+Vec3(0,1.4f,0),safe->pos+Vec3(0,.5f,0)));
    g.extractionStart();g.player.yaw=0;
    g.player.pos={0,0,27};g.curWeapon=W_MP7;emptyWeapons(g.weapons);exhaustOrdinaryLoot(g.ex,g.exAmmo);
    auto tick=[&](int n){for(int i=0;i<n;i++)g.extractionAmmoUpdate(.1f);};
    tick(45);auto* supply=activeEmergency(g.exAmmo);
    check("actual campaign supplies an empty operator with zero kills and every ordinary source exhausted",supply&&supply->weapon==W_MP7&&supply->amount==40&&g.ex.slain==0&&g.exAmmo.used==8);
    if(supply) {
        const ExSupply first=*supply;float distance=length(first.pos-g.player.pos);
        check("emergency pickup is visible and traversable on the unlocked side of the map",distance>=3&&distance<=8&&first.pos.z>=g.ex.gate()&&g.nav.los(g.player.pos,first.pos)&&g.lineOfSight(g.player.pos+Vec3(0,1.4f,0),first.pos+Vec3(0,.5f,0))&&!g.circleBlocked(first.pos.x,first.pos.z,first.pos.y,.5f,1.8f,STEP_HEIGHT));
        check("creating a pickup never secretly inserts inventory rounds",g.weapons[W_MP7].mag==0&&g.weapons[W_MP7].reserve==0);
        tick(100);check("an unclaimed emergency allocation does not multiply while the player remains empty",emergencyCount(g.exAmmo)==1);
        g.player.pos=first.pos;g.keys['E']=true;tick(1);g.keys['E']=false;
        int total=g.weapons[W_MP7].mag+g.weapons[W_MP7].reserve,grant=g.exAmmo.accounts[1].grant;
        g.keys['E']=true;tick(5);g.keys['E']=false;
        check("actual interaction claims exactly once into reserve and leaves a tombstone",total==40&&g.weapons[W_MP7].reserve==40&&!g.exAmmo.supplies[0].active&&g.exAmmo.accounts[1].grant==grant);
        g.startReload();for(int i=0;i<65;i++)g.updateWeapons(.1f);
        int loaded=g.weapons[W_MP7].mag;g.tryFire();
        check("emergency rounds reload and fire through the real weapon path",loaded==40&&g.weapons[W_MP7].mag==39);
        emptyWeapons(g.weapons);tick(100);
        check("expenditure during the shared cooldown cannot produce another allocation",emergencyCount(g.exAmmo)==1);
        tick(90);check("unchanged stage and kill count do not block later genuine shortage",activeEmergency(g.exAmmo)!=nullptr&&g.ex.slain==0&&g.ex.stage==0);
        bool bounded=true;
        for(int claim=1;claim<rules.emergencyPerPlayer;claim++) {
            auto* next=activeEmergency(g.exAmmo);if(!next){bounded=false;break;}
            g.player.pos=next->pos;g.keys['E']=true;tick(1);g.keys['E']=false;emptyWeapons(g.weapons);tick(200);
        }
        check("actual repeated collect-and-spend loop stops at eight personal allocations",bounded&&g.exAmmo.accounts[1].emergencyClaims==8&&!activeEmergency(g.exAmmo)&&emergencyCount(g.exAmmo)==8);
    }
    g.extractionStart();g.clearGameplayInput();emptyWeapons(g.weapons);exhaustOrdinaryLoot(g.ex,g.exAmmo);g.player.pos={0,0,27};tick(45);
    int originalId=activeEmergency(g.exAmmo)?activeEmergency(g.exAmmo)->id:0;
    g.ex.stage=2;g.player.pos={0,0,-74};tick(45);auto* moved=activeEmergency(g.exAmmo);
    check("leaving a rescue allocation behind cannot permanently block the director",originalId&&moved&&moved->id!=originalId&&length(moved->pos-g.player.pos)<8&&g.exAmmo.emergencyUsed==2);
    g.exAmmo.accounts[1].granted[W_M4]=0;g.extractionAmmoGrant(1,W_M4,90);tick(10);
    check("restored combat resources retire an unnecessary reservation without refunding its shared budget",!activeEmergency(g.exAmmo)&&g.exAmmo.emergencyUsed==2&&g.weapons[W_M4].reserve==90);
    g.extractionStart();g.clearGameplayInput();emptyWeapons(g.weapons);exhaustOrdinaryLoot(g.ex,g.exAmmo);g.ex.stage=6;g.exSeenStage=6;g.player.pos={0,0,-305};g.curWeapon=W_M4;
    for(int i=0;i<16;i++)g.extractionSpawn(i%3,{float((i%4)*3-5),0,-280-float(i/4)*3});
    tick(45);check("late-game pressure with many live enemies still yields relief after all loot is exhausted",g.enemies.size()>=10&&activeEmergency(g.exAmmo)&&activeEmergency(g.exAmmo)->weapon==W_M4);
    g.exAmmo.supplies.clear();g.exAmmo.emergencyUsed=13;g.ex.peakPlayers=4;g.exAmmo.emergencyCooldown=0;tick(45);
    check("losing teammates does not shrink the earned shared emergency allowance",activeEmergency(g.exAmmo)&&g.exAmmo.emergencyUsed==14);
    g.exAmmo.supplies.clear();g.exAmmo.emergencyUsed=EX_EMERGENCY_MAX;g.exAmmo.emergencyCooldown=0;tick(100);
    check("shared emergency exhaustion remains finite even with live enemies and empty guns",g.exAmmo.supplies.empty()&&g.exAmmo.emergencyUsed==EX_EMERGENCY_MAX);
    g.clearGameplayInput();g.net.leave();g.gameMode=oldMode;g.mapIndex=oldMap;g.resetGame();g.ex=ExtractionState();
    logLine("[supplytest] end: %d pass, %d fail",passed,failed);return failed;
}

int runExtractionSupplyNetTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){ok?passed++:failed++;logLine("[supplynet] %s %s",ok?"PASS":"FAIL",label);};
    logLine("[supplynet] real UDP emergency supply begin");
    auto client=std::make_unique<Game>();Game& c=*client;
    g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;g.demo=false;g.buildLevel();g.resetGame();g.curWeapon=W_M4;g.state=ST_PLAY;g.clearGameplayInput();
    constexpr int port=25943;
    if(!g.net.host(port,true,g.mapIndex,"SUPPLY_HOST")){check("bind supply integration host",false);return failed;}
    g.extractionStart();check("supply host installs campaign authority after transport startup",bool(g.net.damageAuthority));
    g.net.setZombieMode(2);c.net.beginJoin(port,"127.0.0.1","SUPPLY_CLIENT");
    auto pump=[&](int ms){DWORD until=GetTickCount()+ms;while((int)(until-GetTickCount())>0){g.net.update(0);c.net.update(0);Sleep(2);}};
    pump(700);check("actual LAN handshake establishes the supply recipient",c.net.status()==NET_READY);
    if(c.net.status()!=NET_READY){g.net.leave();c.net.leave();return failed;}
    c.gameMode=MODE_EXTRACTION;c.mapIndex=g.mapIndex;c.resetGame();c.curWeapon=W_M4;c.state=ST_PLAY;c.extractionStart();c.clearGameplayInput();
    g.frameTime=c.frameTime=.1f;
    auto tick=[&](int n){for(int i=0;i<n;i++){g.gameTime+=.1f;c.gameTime+=.1f;g.netPushLocal();c.netPushLocal();pump(8);g.netHandleEvents();c.netHandleEvents();g.extractionUpdate(.1f);pump(5);c.extractionUpdate(.1f);}};
    tick(35);int hid=g.net.myId(),cid=c.net.myId();
    check("host campaign and life state reach the real client",c.exReceived&&c.ex.epoch==g.ex.epoch&&g.extractionActive(cid));
    g.player.pos={-8,0,27};c.player.pos={0,0,27};c.curWeapon=W_MP7;emptyWeapons(c.weapons);exhaustOrdinaryLoot(g.ex,g.exAmmo);c.ex.lootMask=1023;
    tick(60);auto* supply=activeEmergency(g.exAmmo);
    check("fresh remote consumption reports trigger one host-owned current-weapon pickup",supply&&supply->claimant==cid&&supply->weapon==W_MP7&&supply->amount==40&&g.exAmmo.emergencyUsed==1);
    if(supply) {
        ExSupply initial=*supply;auto* remote=activeEmergency(c.exAmmo);
        check("client receives the physical pickup position quantity and reservation",remote&&remote->id==initial.id&&remote->claimant==cid&&remote->amount==40&&length(remote->pos-initial.pos)<.001f&&c.weapons[W_MP7].reserve==0);
        g.player.pos=c.player.pos=initial.pos;g.keys['E']=c.keys['E']=true;
        g.net.setTestImpairment(.12f,.3f,1843);c.net.setTestImpairment(.10f,.3f,239);
        tick(80);g.keys['E']=c.keys['E']=false;g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
        int total=c.weapons[W_MP7].mag+c.weapons[W_MP7].reserve;
        check("simultaneous claims with real UDP loss and duplicates grant the reserved operator exactly once",total==40&&g.exAmmo.accounts[cid].total[W_MP7]==40&&g.exAmmo.accounts[cid].emergencyClaims==1&&g.exAmmo.accounts[hid].emergencyClaims==0);
        check("collection tombstone converges on the receiving client",!activeEmergency(g.exAmmo)&&!activeEmergency(c.exAmmo));
        std::string replay="XC "+std::to_string(g.ex.epoch)+" "+std::to_string(initial.id)+" 7 40 "+std::to_string(initial.pos.x)+" "+std::to_string(initial.pos.z)+" 1 "+std::to_string(initial.pos.y)+" 1 "+std::to_string(cid);
        g.net.sendExtraction(replay,true);tick(20);
        check("delayed live snapshot cannot resurrect the collected emergency crate",!activeEmergency(c.exAmmo)&&c.weapons[W_MP7].reserve==40);
        c.startReload();for(int i=0;i<65;i++)c.updateWeapons(.1f);int loaded=c.weapons[W_MP7].mag;c.tryFire();tick(25);
        check("client emergency ammo reloads fires and reports authoritative totals",loaded==40&&c.weapons[W_MP7].mag==39&&g.exAmmo.accounts[cid].total[W_MP7]==39);
        emptyWeapons(g.weapons);emptyWeapons(c.weapons);g.exAmmo.emergencyCooldown=0;tick(60);auto* teamSupply=activeEmergency(g.exAmmo);
        check("entire empty team receives only one next allocation with fair claimant selection",teamSupply&&teamSupply->claimant==hid&&g.exAmmo.emergencyUsed==2&&emergencyCount(c.exAmmo)==2);
        if(teamSupply){g.player.pos=teamSupply->pos;g.keys['E']=true;tick(15);g.keys['E']=false;}
        g.exAmmo.emergencyUsed=exAmmoEmergencyTeamLimit(g.exAmmo.rules,2);g.exAmmo.emergencyCooldown=0;emptyWeapons(g.weapons);emptyWeapons(c.weapons);tick(100);
        check("team emergency budget cannot be bypassed by simultaneous fresh empty reports",!activeEmergency(g.exAmmo)&&g.exAmmo.emergencyUsed==14);
    }
    c.net.leave();g.net.leave();g.clearGameplayInput();g.resetGame();g.ex=ExtractionState();g.gameMode=MODE_SURVIVAL;
    logLine("[supplynet] end: %d pass, %d fail",passed,failed);return failed;
}
