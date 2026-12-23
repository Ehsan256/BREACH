#include <fstream>
#include "game.h"
#include "mapdef.h"
#include "models.h"
#include "viewhand.h"
#include "weapon_logic.h"
#include "extraction_animation.h"
#include "extraction_assets.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <chrono>
#include <limits>

namespace {
int passed=0,failed=0;
void check(const char* name,bool ok){if(ok)passed++;else failed++;logLine("[extractiontest] %s %s",ok?"PASS":"FAIL",name);}
void advance(ExtractionState& s,std::vector<ExtractParticipant>& team,float seconds){for(int i=0;i<(int)(seconds*20);i++)s.tick(.05f,team);}
}
int runExtractionTests(Game& g) {
    passed=failed=0;logLine("[extractiontest] begin");
    ExLifeRules lifeRules;ExLifeSlot injured;injured.present=true;injured.status=XL_DOWN;injured.deadline=20;injured.bleed=20;
    auto initial=injured;
    check("downed remains recoverable just before twenty seconds",exLifeTick(injured,lifeRules,19.999,.01f,-1)==0&&injured.status==XL_DOWN);
    check("permanent elimination happens at exactly twenty seconds",exLifeTick(injured,lifeRules,20,0,-1)==2&&injured.status==XL_ELIMINATED);
    check("elimination is idempotent and cannot be revived",exLifeTick(injured,lifeRules,21,4,2)==0&&injured.status==XL_ELIMINATED);
    injured=initial;for(int i=1;i<=80;i++)exLifeTick(injured,lifeRules,i*.05,.05f,2);
    check("four-second rescue restores configured health and increments the life generation",injured.status==XL_ACTIVE&&injured.health==40&&injured.life==2&&injured.shield<=1);
    injured=initial;exLifeTick(injured,lifeRules,2,2,2);exLifeTick(injured,lifeRules,2.1,.1f,-1);
    check("interrupted rescue resumes the saved remaining time",injured.progress==0&&injured.deadline==22&&std::fabs(injured.bleed-19.9f)<.001f);
    exLifeTick(injured,lifeRules,4,1.9f,2);exLifeTick(injured,lifeRules,4.1,.1f,3);
    check("switching rescuers cannot inherit another player's progress",injured.progress<.03f&&injured.reviver==3);
    injured=initial;injured.progress=.99f;
    check("a rescue cannot begin after the timer has already expired",exLifeTick(injured,lifeRules,20.2,.1f,2)==2);
    injured=initial;exLifeTick(injured,lifeRules,19,19,-1);
    for(int i=1;i<=30;i++)exLifeTick(injured,lifeRules,19+i*.1,.1f,2);
    check("valid rescue holds the final second beyond the original deadline",std::fabs(injured.bleed-1)<.001f&&injured.status==XL_DOWN);
    exLifeTick(injured,lifeRules,22.5,.5f,-1);
    check("cancelling a late rescue resumes without refilling the timer",std::fabs(injured.bleed-.5f)<.001f&&injured.progress==0);
    exLifeTick(injured,lifeRules,23.01,.51f,-1);
    check("interrupted late rescue eventually bleeds out",injured.status==XL_ELIMINATED);
    injured=initial;exLifeTick(injured,lifeRules,19,19,-1);
    for(int i=1;i<=80;i++)exLifeTick(injured,lifeRules,19+i*.05,.05f,2);
    check("late continuous rescue completes after the original deadline",injured.status==XL_ACTIVE&&injured.health==lifeRules.reviveHealth);
    {
        auto revivedFixture=std::make_unique<Game>();Game& revived=*revivedFixture;
        revived.mute=true;revived.gameMode=MODE_EXTRACTION;revived.state=ST_DEAD;revived.ex.reset(500);revived.exReceived=true;
        revived.colliders.clear();revived.ramps.clear();revived.buildCollisionGrid();revived.extractionLifeReset();
        auto& self=revived.exLife.slots[1];self.present=true;self.life=2;self.status=XL_ACTIVE;
        self.health=40;self.armor=0;self.recovery=1.1f;self.pos={0,0,0};revived.exLife.appliedLife=1;
        revived.player.rootT=9;revived.player.mantleT=.4f;revived.player.launch.active=true;
        revived.wpnMenuOpen=revived.wpnMenuSticky=revived.upg.open=revived.cooking=true;
        revived.weapons[W_M4].mag=3;revived.weapons[W_M4].reserve=5;revived.curWeapon=W_M4;
        revived.extractionLifeApply();
        check("a new rescue life clears dead menus, launch and mantle without issuing ammunition",revived.state==ST_PLAY&&!revived.wpnMenuOpen&&!revived.upg.open&&!revived.cooking&&!revived.player.launch.active&&revived.player.mantleT==0&&revived.weapons[W_M4].mag==3&&revived.weapons[W_M4].reserve==5);
        const Vec3 before=revived.player.pos;
        revived.keys[g_set.key[ACT_FORWARD]]=true;
        for(int frame=0;frame<30;frame++){revived.extractionLifeUpdate(.1f);revived.updatePlayer(.1f);}
        revived.keys[g_set.key[ACT_FORWARD]]=false;
        check("rescue recovery expires and restores real movement rather than permanently rooting the operator",self.recovery==0&&revived.player.rootT==0&&length(revived.player.pos-before)>.4f&&revived.state==ST_PLAY);
        revived.weapons[W_M4].switchTimer=revived.weapons[W_M4].cooldown=0;revived.player.sprinting=false;
        revived.tryFire();
        check("a recovered operator can fire its preserved loaded weapon",revived.weapons[W_M4].mag==2&&revived.weapons[W_M4].reserve==5);
        revived.extractionLifeLine("XV 500 100 1 1 1 0 0 10 0 -1 0 0 2 0 0 0 0 0 0 0");
        check("a newer packet cannot regress the operator to an earlier dead life",self.life==2&&self.status==XL_ACTIVE&&revived.state==ST_PLAY);
    }
    ExAmmoAccount account;exAmmoIssue(account,W_M4,W_SPECTRE);
    check("issue loadout contains only primary, sidearm and a small signature allocation",account.total[W_M4]==90&&account.total[W_DEAGLE]==21&&account.total[W_SPECTRE]==12&&account.total[W_M24]==0&&account.total[W_M320]==0);
    auto totals=account.total;totals[W_M4]-=30;
    check("host accepts consumption once and rejects stale duplicate reports",exAmmoReport(account,1,0,totals)&&!exAmmoReport(account,1,0,totals)&&account.spent==30);
    totals[W_M4]++;check("client cannot manufacture rounds in an ammo report",!exAmmoReport(account,2,0,totals));totals[W_M4]--;
    check("reports cannot consume an unacknowledged grant",!exAmmoReport(account,2,1,totals));
    totals[W_M4]=totals[W_DEAGLE]=0;exAmmoReport(account,3,0,totals);
    check("support requires depleted ordinary ammunition and real campaign progress",exAmmoNeedy(account,3,4)&&!exAmmoNeedy(account,0,4)&&!exAmmoNeedy(account,3,0));
    for(int w:std::initializer_list<int>{W_M134,W_M24,W_M320,W_SPECTRE,W_BASTION,W_THUNDER,W_SANDSTORM})check("rare weapons begin with a deliberately small ammunition allocation",EX_AMMO[w].rare&&EX_AMMO[w].reserve<=2);
    const auto lootRules=exAmmoDefaultLootRules();
    for(int op=0;op<SIGNATURE_COUNT;op++) {
        unsigned expected=0,available=0;int commonSupport=0,rareSupport=0;
        bool valid=true,repeatable=true,coverage=true,bounded=true,finite=true;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(operatorCanUseWeapon(w,op)&&WEAPONS[w].kind!=1)expected|=1u<<w;
        for(unsigned seed=1;seed<=256;seed++) {
            for(int context=0;context<EX_LOOT_CONTEXT_COUNT;context++) {
                ExAmmoAccount a;exAmmoIssue(a,W_M4,signatureWeapon(op));a.total.fill(0);
                auto twin=a;unsigned random=seed,again=seed;
                auto drops=exAmmoRollLoot(a,lootRules,(ExLootContext)context,random);
                auto repeated=exAmmoRollLoot(twin,lootRules,(ExLootContext)context,again);
                repeatable&=random==again&&a.lootBag==twin.lootBag&&drops.size()==repeated.size();
                valid&=!drops.empty()&&drops.size()<=(size_t)lootRules.draws[context];
                for(size_t i=0;i<drops.size();i++) {
                    auto drop=drops[i];bool compatible=drop.weapon>=0&&drop.weapon<MODERN_WEAPON_COUNT&&(expected&(1u<<drop.weapon));
                    valid&=compatible;
                    if(!compatible)continue;
                    const auto& rule=lootRules.weapon[drop.weapon];
                    valid&=drop.amount>=rule.minimum&&drop.amount<=rule.maximum&&rule.weight[context]>0;
                    if(i<repeated.size())repeatable&=drop.weapon==repeated[i].weapon&&drop.amount==repeated[i].amount;
                    available|=1u<<drop.weapon;
                    if(context==EX_LOOT_SUPPORT)(EX_AMMO[drop.weapon].rare?rareSupport:commonSupport)++;
                }
            }
            ExAmmoAccount campaign;exAmmoIssue(campaign,W_M4,signatureWeapon(op));
            unsigned seen=campaign.discovered,random=seed;
            for(int event=0;event<40;event++) {
                // Empty inventories represent actual expenditure. Keep the
                // campaign grant ledger intact so a reload cannot reset scarcity.
                campaign.total.fill(0);
                auto drops=exAmmoRollLoot(campaign,lootRules,EX_LOOT_CACHE,random);
                for(auto drop:drops) {
                    int granted=exAmmoApplyGrant(campaign,lootRules,drop.weapon,drop.amount);
                    if(granted>0){seen|=1u<<drop.weapon;available|=1u<<drop.weapon;}
                }
                for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
                    bounded&=campaign.total[w]>=0&&campaign.total[w]<=EX_AMMO[w].cap;
                    finite&=campaign.granted[w]>=0&&campaign.granted[w]<=lootRules.weapon[w].budget;
                    if(!(expected&(1u<<w)))finite&=campaign.total[w]==0&&campaign.granted[w]==0;
                }
                if(event==3)coverage&=(seen&expected)==expected;
            }
        }
        logLine("[extractiontest] loot operator=%d available=%x expected=%x support common=%d rare=%d",op,available,expected,commonSupport,rareSupport);
        check("seeded loot uses only real operator-compatible firearms and configured quantities",valid&&available==expected);
        check("identical loot seeds and inventories reproduce the same choices",repeatable);
        check("depleted campaign loadouts discover every usable ammunition type within four caches",coverage);
        check("repeated expenditure cannot bypass campaign grant budgets or carry caps",bounded&&finite);
        check("repeatable support assistance preserves scarce ammunition for finite campaign rewards",rareSupport==0&&commonSupport>0);
    }
    ExAmmoAccount limited;exAmmoIssue(limited,W_M4,W_SPECTRE);limited.total.fill(0);
    check("ammo grant rejects invalid IDs, melee, another operator's signature and negative counts",
        !exAmmoApplyGrant(limited,lootRules,-1,4)&&!exAmmoApplyGrant(limited,lootRules,MODERN_WEAPON_COUNT,4)&&
        !exAmmoApplyGrant(limited,lootRules,W_KATANA,4)&&!exAmmoApplyGrant(limited,lootRules,W_BASTION,4)&&!exAmmoApplyGrant(limited,lootRules,W_M4,-1));
    bool budgetExact=true;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(exAmmoCompatible(limited,w)) {
        for(int event=0;event<100;event++) {limited.total[w]=0;exAmmoApplyGrant(limited,lootRules,w,10000);}
        limited.total[w]=0;
        budgetExact&=limited.granted[w]==lootRules.weapon[w].budget&&exAmmoApplyGrant(limited,lootRules,w,1)==0;
    }
    check("even oversized grants stop at each weapon's finite campaign supply budget",budgetExact);
    {
        std::ifstream shipped("assets/extraction/ammo_loot.cfg");if(!shipped)shipped.open("../assets/extraction/ammo_loot.cfg");
        int weaponRows=0,accepted=0;for(std::string line;std::getline(shipped,line);)if(line.rfind("weapon ",0)==0){ExLootRules probe=exAmmoDefaultLootRules();weaponRows++;accepted+=exAmmoLootConfigLine(probe,line);}
        check("every weapon row of the shipped loot file names a gun it can be applied to",weaponRows==MODERN_WEAPON_COUNT-1&&accepted==weaponRows);
    }
    auto configured=lootRules;
    check("loot configuration accepts explicit weapon budgets and event draw counts",
        exAmmoLootConfigLine(configured,"weapon 2 1 2 8 3 9 8 0")&&configured.weapon[W_M24].minimum==1&&configured.weapon[W_M24].maximum==2&&configured.weapon[W_M24].budget==8&&configured.weapon[W_M24].weight[EX_LOOT_ARMORY]==9&&
        exAmmoLootConfigLine(configured,"draws cache 2")&&configured.draws[EX_LOOT_CACHE]==2);
    const auto originalRule=configured.weapon[W_M24];
    bool rejected=true;
    for(const char* line:{"weapon 2 1 2 8 3 9 8 1","weapon 2 2 1 8 3 9 8 0","weapon 2 1 2 999999 3 9 8 0","weapon 2 1 2 8 -1 9 8 0","weapon 13 1 1 1 1 1 1 0","weapon 3 1 1 1 1 1 1 0","draws cache 0","draws cache 100"})
        rejected&=!exAmmoLootConfigLine(configured,line);
    check("invalid loot rules are rejected without partially modifying prior configuration",rejected&&configured.weapon[W_M24].minimum==originalRule.minimum&&configured.weapon[W_M24].maximum==originalRule.maximum&&configured.weapon[W_M24].budget==originalRule.budget&&configured.weapon[W_M24].weight==originalRule.weight&&configured.draws[EX_LOOT_CACHE]==2);
    bool joints=true;
    for(int side=0;side<2;side++)for(float x:{-.6f,0.f,.6f})for(float y:{-.7f,-.15f,.1f})for(float z:{-1.1f,-.4f,.1f}) {
        Mat4 hand=Mat4::translation({x,y,z})*Mat4::rotationX(.7f);auto r=solveViewArm(side,hand);
        joints &= std::fabs(length(r.elbow-r.shoulder)-r.upper)<.001f&&std::fabs(length(r.wrist-r.elbow)-r.forearm)<.001f&&std::isfinite(r.elbow.x+r.elbow.y+r.elbow.z);
    }
    check("arm IK preserves anatomical segment lengths across 54 camera poses",joints);
    ExtractionState s;s.reset(100);std::vector<ExtractParticipant> team={{1,s.objective(),true,true}};
    advance(s,team,2.1f);check("radio launches a solo campaign",s.stage==1);
    for(int chapter=1;chapter<7;chapter++) {
        team[0].pos=s.objective();
        if(chapter>=3&&chapter<=5){advance(s,team,4);check("boss terminal stays locked before kill",s.stage==chapter);s.bossDefeated=true;s.bosses++;}
        advance(s,team,chapter==6?5.1f:3.1f);check("objective advances exactly one chapter",s.stage==chapter+1);
    }
    check("rescue defense has a real countdown",s.stage==7&&s.timer>80);
    team[0].use=false;advance(s,team,100);check("helicopter reaches boarding phase",s.stage==8&&s.result==0);
    team[0].pos=s.objective();advance(s,team,2.1f);check("solo survivor boards and wins",s.result==1&&s.boarded==1);
    s.reset(101);s.stage=8;s.timer=1;team[0].pos={0,0,0};advance(s,team,2);check("missing the flight fails the mission",s.result==2&&s.reason==2);
    s.reset(102);team[0].alive=false;advance(s,team,3);check("solo death ends the run",s.result==2&&s.reason==1);
    s.reset(103);team={{1,s.objective(),true,true},{2,{0,0,-30},true,true}};advance(s,team,3);check("insertion waits for team rally",s.stage==0);
    team[1].pos=team[0].pos;advance(s,team,2.1f);check("co-op team starts together",s.stage==1&&s.participants==2);
    s.stage=8;s.timer=20;s.hold=0;team[0].pos=s.objective();team[1].pos={0,0,-290};advance(s,team,3);check("boarding waits for every living teammate",s.result==0);
    team.pop_back();advance(s,team,2.1f);check("disconnected teammate cannot block boarding",s.result==1);
    s.reset(104);s.stage=8;s.timer=20;team={{1,s.objective(),true,false},{2,{0,0,-290},false,false}};advance(s,team,2.1f);check("surviving team can extract a failed rescue",s.result==1&&s.boarded==1);
    check("solo has lowest enemy health and count",extractionHpScale(1,true)==1&&extractionHpScale(4,true)>2&&extractionEncounterCount(3,1)<extractionEncounterCount(3,4));
    check("co-op damage grows gently and concurrent encounters are capped",extractionDamageScale(8)<1.2f&&extractionActiveCap(8,8)<=28&&extractionEncounterCount(8,8)<=96);
    s.reset(200);s.seq=7;s.stage=4;s.lootMask=5;s.intel=1;s.timer=18;s.bossStarted=true;s.bossId=71;
    ExtractionState copy;check("campaign packet round-trips",extractionDecode(extractionEncode(s).c_str(),copy)&&copy.stage==4&&copy.lootMask==5&&copy.bossId==71);
    check("duplicate and stale snapshots rejected",!extractionDecode(extractionEncode(s).c_str(),copy));
    auto before=extractionEncode(copy);check("truncated snapshot rejected atomically",!extractionDecode("XR 200 8 5",copy)&&extractionEncode(copy)==before);
    s.seq++;s.timer=std::numeric_limits<float>::quiet_NaN();check("nonfinite clock rejected",!extractionDecode(extractionEncode(s).c_str(),copy));
    std::vector<ExtractHazard> hz(12);for(int i=0;i<12;i++){hz[i].id=i+1;hz[i].pos={float(i),0,-123};}
    auto line=extractionHazardsEncode(200,9,hz);std::vector<ExtractHazard> out;int hs=0;
    check("maximum hazard snapshot fits a single datagram",line.size()<1000);
    check("hazard state round-trips and rejects other run",extractionHazardsDecode(line.c_str(),200,hs,out)&&out.size()==12&&!extractionHazardsDecode(line.c_str(),201,hs,out));
    NetBot wire;wire.id=91;wire.creature=XC_HARROW;wire.phase=2;wire.attack=6;wire.hp=940;wire.maxhp=17000;wire.tx=12;wire.tz=-251;wire.recover=2;wire.armor=80;wire.charge=.7f;
    NetBotRepl replica;bool decoded=replica.onLine(netEncodeB(wire).c_str(),1);
    check("boss combat snapshot preserves phase, aim, armor and charge",decoded&&replica.bots[0].phase==2&&replica.bots[0].attack==6&&replica.bots[0].maxhp==17000&&replica.bots[0].tz==-251&&replica.bots[0].armor==80&&replica.bots[0].charge==.7f);
    NetBot old;old.id=92;old.alive=false;old.hp=-20;
    check("ordinary-mode overkill death snapshots still parse",replica.onLine(netEncodeB(old).c_str(),1)&&!replica.bots.back().alive);
    for(int k=0;k<XC_COUNT;k++) {
        bool finite=true;size_t verts=0;for(int p=0;p<8;p++){MeshBuilder b;extractionBuildMesh(k,p,b);verts+=b.vertices.size();for(auto& v:b.vertices)finite &= std::isfinite(v.pos.x)&&std::isfinite(v.normal.y)&&length(v.normal)>.8f;for(auto i:b.indices)finite &= i<b.vertices.size();}
        check(EX_CREATURES[k].name,finite&&verts>2500);
        Enemy e;e.creature=k;e.scale=EX_CREATURES[k].scale;float t=0,m=0;
        Vec3 eye={0,(k==XC_STALKER||k==XC_LURKER?.78f:1.72f)*e.scale,-10};
        check("custom creature hit volume matches head height",extractionRay(e,eye,{0,0,1},20,t,m)&&t>0&&m>1);
        int parts=0;bool poseOk=true;extractionEmitParts(e,1,[&](const Mat4& a,int id){parts++;for(float v:a.m)poseOk &= std::isfinite(v);poseOk &= id>=EXTRACTION_MESH_ID;});
        check("articulated creature pose is finite",parts>=15&&poseOk);
    }
    check("creature animation continuity and grounded limbs",runExtractionAnimationTests()==0);
    check("authored creature assets validate and animate across the full roster",runExtractionAssetTests()==0);
    int oldMode=g.gameMode,oldMap=g.mapIndex;g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;
    g.demo=false;g.state=ST_PLAY;g.difficulty=DIFF_REGULAR;g.applyDifficulty();g.pvpStop();g.buildLevel();g.resetGame();g.curWeapon=W_M4;g.extractionStart();g.spawnShield=0;
    check("campaign world is substantially longer than arena maps",g.bounds.depth()>=380&&g.colliders.size()>250);
    Vec3 prev=g.playerSpawn;bool paths=true;
    for(auto& c:EX_CHAPTERS){Vec3 next=c.terminal+Vec3(0,0,2.2f);std::vector<Vec3> p;bool ok=g.nav.findPath(prev,next,p)&&!g.nav.lastPathPartial();check(c.name,ok);paths &= ok;prev=next;}
    for(auto& c:EX_CACHES){Vec3 next=c.pos+Vec3(0,0,1.5f);std::vector<Vec3> p;check(c.name,g.nav.findPath(g.playerSpawn,next,p)&&!g.nav.lastPathPartial());}
    // Exercise the real deployment/update path with no manual invulnerability
    // override. Rule-only fixtures cannot catch a timer skipped by a game mode.
    g.netChoice=0;g.startWeapon=W_M4;g.deploy();g.clearGameplayInput();
    auto playFor=[&](int frames){for(int i=0;i<frames;i++){g.frameTime=.05f;g.update(.05f);}};
    check("real deployment issues temporary spawn protection",g.spawnShield>4.9f&&g.player.health==100);
    playFor(96);g.damagePlayer(20,g.player.pos);
    check("spawn protection blocks damage before its five-second deadline",g.player.health==100&&g.spawnShield>0);
    float pausedShield=g.spawnShield;g.state=ST_PAUSE;playFor(12);
    check("solo pause preserves the remaining spawn protection",std::fabs(g.spawnShield-pausedShield)<.001f);
    g.state=ST_PLAY;playFor(8);
    check("actual Extraction update expires deployment protection",g.spawnShield<=.001f&&g.exLife.slots[1].shield<=.001f);
    auto combatReset=[&](){
        g.enemies.clear();g.exHazards.clear();g.exCombat.reset();g.clearGameplayInput();g.state=ST_PLAY;
        g.player.pos={0,0,27};g.player.vel=Vec3();g.player.health=100;g.player.armor=0;
        auto& life=g.exLife.slots[1];life.status=XL_ACTIVE;life.health=100;life.armor=0;life.recovery=0;life.quiet=0;
        // Deliberately leave both protection clocks untouched after expiry.
        g.flashOn=false;
    };
    auto meleeWindup=[&](){combatReset();g.extractionSpawn(XC_HUNTER,g.player.pos+Vec3(0,0,-2));if(!g.enemies.empty())g.enemies[0].atkCd=0;playFor(1);};
    meleeWindup();bool meleeStarted=!g.enemies.empty()&&g.enemies[0].tele>0;playFor(19);
    check("actual Hunter attack warns before damaging the deployed player",meleeStarted&&g.player.health==100);
    playFor(3);float meleeHealth=g.player.health;playFor(6);
    check("actual melee reduces health once per completed strike",std::fabs(meleeHealth-64)<.01f&&g.player.health==meleeHealth);
    meleeWindup();g.colliders.push_back({{-2,0,25.8f},{2,3,26.2f}});g.buildCollisionGrid();playFor(24);
    check("solid cover between a winding-up attacker and the operator blocks melee",g.player.health==100);
    g.colliders.pop_back();g.buildCollisionGrid();
    meleeWindup();if(!g.enemies.empty())g.enemies[0].pos={0,0,7};playFor(24);
    check("an interrupted melee attacker cannot damage its old target from outside reach",g.player.health==100);
    combatReset();g.extractionSpawn(XC_SPITTER,{5,0,14});if(!g.enemies.empty())g.enemies[0].atkCd=0;playFor(1);
    bool spitStarted=!g.enemies.empty()&&g.enemies[0].tele>0;playFor(32);
    check("actual ranged attack creates a delayed warning before acid damage",spitStarted&&!g.exCombat.projectiles.empty()&&g.exHazards.empty()&&g.player.health==100);
    for(int n=0;n<40&&g.player.health==100;n++)playFor(1);float acidHealth=g.player.health;playFor(4);
    check("actual acid damages an exposed operator at its tick interval",std::fabs(acidHealth-87)<.01f&&g.player.health==acidHealth);
    combatReset();g.extractionSpawn(XC_SPITTER,{5,0,14});if(!g.enemies.empty())g.enemies[0].atkCd=0;playFor(1);
    g.colliders.push_back({{-4,0,20},{6,4,21}});g.buildCollisionGrid();playFor(32);
    check("solid cover interrupts a ranged cast instead of creating acid through the wall",g.exHazards.empty()&&g.player.health==100);
    g.colliders.pop_back();g.buildCollisionGrid();
    meleeWindup();g.player.health=g.exLife.slots[1].health=35;playFor(23);
    check("real enemy damage enters the downed lifecycle and preserves the rescue window",g.player.health==0&&g.state==ST_DEAD&&g.exLife.slots[1].status==XL_DOWN&&g.exLife.slots[1].bleed>19&&!g.ex.result);
    g.resetGame();g.curWeapon=W_M4;g.state=ST_PLAY;g.extractionStart();
    g.ex.stage=3;g.ex.participants=1;g.enemies.clear();g.extractionSpawn(XC_WARDEN,{0,0,-135});
    check("furnace boss spawns with dedicated geometry and armor",!g.enemies.empty()&&g.enemies[0].creature==XC_WARDEN&&g.enemies[0].exArmor>0);
    if(!g.enemies.empty()){
        Enemy& e=g.enemies[0];float hp=e.health;g.extractionDamage(e,100,false,e.pos);float plated=hp-e.health;e.exRecover=2;hp=e.health;g.extractionDamage(e,100,false,e.pos);
        check("exposed core receives more damage than shell",hp-e.health>plated*3);
        g.player.pos={0,0,-129};e.atkCd=0;e.exRecover=0;g.extractionEnemies(.05f);check("boss winds up before dealing damage",e.tele>0&&g.player.health==100);
        Vec3 locked=e.atkAim;g.player.pos.x+=5;g.extractionEnemies(.05f);
        Vec3 face(-std::sin(e.yaw),0,-std::cos(e.yaw));
        check("windup facing stays aligned with the marked strike when the target dodges",length(e.atkAim-locked)<.001f&&dot(face,normalize(locked-e.pos))>.999f);
        e.health=e.maxHealth*.30f;g.extractionEnemies(.05f);
        // Phase transitions append summons and may reallocate the enemy vector.
        check("boss enters its final phase on damage",g.enemies[0].exPhase==2);
        check("a phase-break exposure cancels the previous strike",g.enemies[0].atkT==0&&g.enemies[0].tele==0&&g.enemies[0].chargeT==0&&g.enemies[0].exRecover>1.8f);
        g.extractionDamage(g.enemies[0],100000,true,g.enemies[0].pos);check("boss kill unlocks the actual mission terminal",g.ex.bossDefeated&&g.ex.bosses==1);
    }
    g.enemies.clear();g.extractionSpawn(XC_WARDEN,{0,0,-135});
    if(!g.enemies.empty()) {
        auto& e=g.enemies[0];e.exArmor=1;e.chargeT=.8f;e.chargeDir={0,0,-1};e.atkT=.3f;e.tele=.6f;
        g.extractionDamage(e,10,false,e.pos);
        check("breaking the shell interrupts an active rush for the exposed-core window",e.exArmor==0&&e.chargeT==0&&e.atkT==0&&e.tele==0&&e.exRecover>=3.5f);
        Vec3 at=e.pos;g.extractionEnemies(.05f);
        check("exposed recovery keeps the creature stationary",length(e.pos-at)<.001f&&e.exRecover>3);
        e.pos={0,0,-130};e.exRecover=0;e.atkCd=99;e.chargeT=.8f;e.chargeDir={0,0,-1};e.chargeHit=false;
        g.player.pos={3,0,-132};g.player.health=100;g.exLife.slots[1].health=100;g.exLife.slots[1].armor=0;
        g.extractionEnemies(.1f);
        check("a lateral dodge outside the charge corridor avoids invisible boss damage",g.player.health==100&&!e.chargeHit);
        g.player.pos={0,0,-133};g.extractionEnemies(.1f);
        check("a player remaining in the charge corridor still takes damage",g.player.health<100&&e.chargeHit);
        e.chargeT=.8f;e.blindT=.8f;at=e.pos;g.extractionEnemies(.05f);
        check("a flash interrupts an already moving creature instead of leaving its rush active",e.chargeT==0&&e.atkT==0&&length(e.pos-at)<.001f);
        for(int kind:{XC_WARDEN,XC_HARROW}) {
            e.creature=kind;e.scale=EX_CREATURES[kind].scale;e.pos={0,0,-130};
            e.blindT=e.exRecover=0;e.chargeT=.01f;e.chargeDir={0,0,-1};e.chargeHit=false;
            g.player.pos={5,0,-138};at=e.pos;g.extractionEnemies(.1f);
            float moved=length(e.pos-at),limit=kind==XC_HARROW?.15f:.12f;
            check(kind==XC_HARROW?"Harrow's final charge frame cannot overshoot the marked corridor":"Warden's final charge frame cannot overshoot the marked corridor",
                  moved>limit-.002f&&moved<=limit+.002f&&e.chargeT==0&&e.exRecover>2.7f);
        }
    }
    g.enemies.clear();g.extractionStart();g.state=ST_PLAY;g.player.pos=EX_CHAPTERS[0].terminal+Vec3(0,0,1.7f);g.keys['E']=true;
    Vec3 radio=EX_CHAPTERS[0].terminal;g.colliders.push_back({radio+Vec3(-2,0,.7f),radio+Vec3(2,3,.9f)});g.buildCollisionGrid();
    for(int i=0;i<60;i++)g.extractionUpdate(.05f);
    check("mission terminals cannot be operated through solid cover",g.ex.stage==0&&g.ex.hold==0);
    g.colliders.pop_back();g.buildCollisionGrid();
    for(int i=0;i<43;i++)g.extractionUpdate(.05f);
    check("an unobstructed terminal still advances the campaign",g.ex.stage==1);
    g.keys['E']=false;g.extractionStart();g.state=ST_PLAY;
    g.player.health=100;g.state=ST_PLAY;g.player.armor=0;g.exHazards.clear();g.extractionHazard(g.player.pos,3,15,1,3,0);g.extractionUpdate(.05f);check("acid warning causes no early damage",g.player.health==100);
    for(int i=0;i<25;i++)g.extractionUpdate(.05f);check("acid activates after the visible warning",g.player.health<100);
    g.exHazards.clear();float coveredHealth=g.player.health;Vec3 hazardAnchor=g.player.pos;
    g.colliders.push_back({hazardAnchor+Vec3(1,0,-.5f),hazardAnchor+Vec3(2,3,.5f)});g.buildCollisionGrid();
    g.extractionHazard(hazardAnchor+Vec3(1.5f,0,0),3,90,0,3,1);
    for(int i=0;i<10;i++)g.extractionUpdate(.05f);
    check("a boss hazard centered inside solid cover cannot damage an adjacent operator",g.exHazards.empty()&&g.player.health==coveredHealth);
    g.colliders.pop_back();
    g.colliders.push_back({hazardAnchor+Vec3(-1,1.5f,-1),hazardAnchor+Vec3(1,2,1)});g.buildCollisionGrid();
    g.extractionHazard(hazardAnchor+Vec3(0,2,0),3,15,1,3,0);
    check("a valid elevated hazard retains the floor height instead of moving to ground level",g.exHazards.size()==1&&std::fabs(g.exHazards[0].pos.y-hazardAnchor.y-2.04f)<.001f);
    g.exHazards.clear();g.colliders.pop_back();g.buildCollisionGrid();
    g.ex.result=1;float protectedHealth=g.player.health;g.damagePlayer(50,g.player.pos);
    check("completed mission ignores delayed damage",g.player.health==protectedHealth);g.ex.result=0;
    g.curWeapon=W_M4;g.extractionStart();g.state=ST_PLAY;
    UpgLevels boosted;for(int& level:boosted.lvl)level=5;
    g.upgApplyLevels(boosted);g.gunUpgradeTier=20;g.wave=100;g.difficultyGun=9;
    g.activatePowerupImpl(PU_DOUBLE_DAMAGE);g.activatePowerupImpl(PU_MAX_AMMO);
    int ammo=g.weapons[W_M4].reserve;g.upgGrant(UK_AMMO);g.upgUpdate(.05f);
    check("Extraction rejects levels, damage powerups, ammo perks and hidden wave multipliers",g.gunDamageMul()==1&&g.powerupDamageMul()==1&&upgMagSize(W_M4)==WEAPONS[W_M4].magSize&&g.weapons[W_M4].reserve==ammo);
    g.toggleGrip();g.toggleSuppressor();
    check("field attachment controls cannot change Extraction handling or damage",!g.weapons[W_M4].grip&&!g.weapons[W_M4].suppressor);
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(WEAPONS[w].kind!=1) {
        WeaponState state;state.mag=0;state.reserve=std::min(3,EX_AMMO[w].cap);int before=state.reserve;
        reloadStart(state,w);for(int n=0;n<700;n++)reloadAdvance(state,w,.02f);
        check("scarce reload conserves rounds without negatives",state.mag+state.reserve==before&&state.mag>=0&&state.reserve>=0&&state.mag<=WEAPONS[w].magSize);
    }
    int ammoSkin=g_set.skin;
    g.enemies.clear();g.exHazards.clear();g.clearGameplayInput();g.wpnMenuOpen=false;g.upg.open=false;g.player.sprinting=false;
    for(int op=0;op<SIGNATURE_COUNT;op++) {
        g_set.skin=op;bool grants=true,reloads=true,shots=true,reported=true;int exercised=0;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(operatorCanUseWeapon(w,op)&&WEAPONS[w].kind!=1) {
            g.curWeapon=W_M4;g.extractionAmmoReset();g.exAmmo.accounts[1].total.fill(0);
            for(auto& gun:g.weapons)gun=WeaponState();
            g.curWeapon=w;g.throwTimer=g.meleeTimer=0;g.actQueue=ActionQueue();
            g.extractionAmmoGrant(1,w,std::min(3,EX_AMMO[w].cap));
            int granted=g.exAmmo.accounts[1].total[w];
            grants&=granted>0&&g.weapons[w].mag==0&&g.weapons[w].reserve==granted;
            g.startReload();for(int frame=0;frame<700&&g.weapons[w].reloading;frame++)g.updateWeapons(.02f);
            reloads&=!g.weapons[w].reloading&&g.weapons[w].mag>0&&g.weapons[w].mag+g.weapons[w].reserve==granted;
            g.tryFire();shots&=g.weapons[w].mag+g.weapons[w].reserve==granted-1;
            g.extractionAmmoUpdate(.05f);reported&=g.exAmmo.accounts[1].total[w]==granted-1;
            g.grenadesList.clear();exercised++;
        }
        logLine("[extractiontest] operator=%d actual grant/reload/fire paths=%d",op,exercised);
        check("every compatible firearm receives usable ammunition in the actual HUD inventory",exercised==9&&grants);
        check("actual weapon reloads conserve each newly discovered ammunition type",reloads);
        check("every compatible actual firearm consumes exactly one round per trigger pull",shots);
        check("actual fired rounds reconcile with the host ammunition ledger",reported);
    }
    g_set.skin=ammoSkin;g.curWeapon=W_M4;g.extractionAmmoReset();
    auto inventory=[&](){std::array<int,MODERN_WEAPON_COUNT> result{};for(int w=0;w<MODERN_WEAPON_COUNT;w++)result[w]=g.weapons[w].mag+g.weapons[w].reserve;return result;};
    auto beforeCache=inventory();g.ex.lootMask=1;g.extractionAmmoUpdate(.05f);auto gainedCache=inventory();
    auto cacheGrant=g.exAmmo.accounts[-1].total;g.extractionAmmoUpdate(.05f);bool cacheCorrect=gainedCache!=beforeCache;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)cacheCorrect&=gainedCache[w]==beforeCache[w]+cacheGrant[w]&&gainedCache[w]==g.exAmmo.accounts[1].total[w]&&gainedCache[w]<=EX_AMMO[w].cap;
    check("randomized shared cache grants match the real inventory ledger and apply only once",cacheCorrect&&inventory()==gainedCache);
    g.weapons[W_M4].mag=0;g.weapons[W_M4].reserve=0;g.extractionAmmoUpdate(.05f);
    g.player.pos=g.playerSpawn;g.player.health=100;g.wpnMenuOpen=false;g.upg.open=false;
    ExSupply cache;cache.id=1;cache.weapon=W_M4;cache.amount=25;cache.pos=g.player.pos;g.exAmmo.supplies.push_back(cache);g.keys['E']=true;
    g.extractionAmmoUpdate(.05f);g.extractionAmmoUpdate(.05f);
    check("support cache is consumed atomically and cannot be reclaimed",!g.exAmmo.supplies[0].active&&g.weapons[W_M4].reserve==25);
    g.exAmmo.emergencyUsed=EX_EMERGENCY_MAX; // isolate legacy hidden-support budget
    g.exAmmo.used=8;g.ex.stage=3;g.ex.slain=50;g.exAmmo.cooldown=0;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(!EX_AMMO[w].rare)g.weapons[w].mag=g.weapons[w].reserve=0;
    for(int n=0;n<4000;n++)g.extractionAmmoUpdate(.1f);
    check("campaign support budget stays exhausted despite empty guns and repeated rolls",g.exAmmo.supplies.size()==1&&g.exAmmo.used==8);
    g.exAmmo.used=0;g.exAmmo.lastStage=-1;g.exAmmo.lastKills=0;g.exAmmo.supplies.clear();g.exAmmo.cooldown=0;
    g.player.pos=EX_CHAPTERS[3].terminal+Vec3(0,0,5);g.keys['E']=false;
    for(int n=0;n<200&&g.exAmmo.supplies.empty();n++) {g.exAmmo.rollT=0;g.extractionAmmoUpdate(.05f);}
    check("low-ammo director creates an offscreen ordinary cache in the actual campaign map",!g.exAmmo.supplies.empty()&&!EX_AMMO[g.exAmmo.supplies[0].weapon].rare&&length(g.exAmmo.supplies[0].pos-g.player.pos)>=12&&!g.lineOfSight(g.player.pos+Vec3(0,1.7f,0),g.exAmmo.supplies[0].pos+Vec3(0,.4f,0)));
    auto supplyCount=g.exAmmo.supplies.size();for(int n=0;n<200;n++){g.exAmmo.rollT=0;g.extractionAmmoUpdate(.05f);}
    check("an outstanding cache blocks further low-ammo rolls",g.exAmmo.supplies.size()==supplyCount);
    g.applyDifficulty();g.gunUpgradeTier=0;
    g.extractionStart();g.state=ST_PLAY;g.spawnShield=0;g.player.pos=g.playerSpawn;g.damagePlayer(1000,g.player.pos);
    for(int n=0;n<199;n++)g.extractionUpdate(.1f);
    check("solo downing keeps the actual campaign alive until the deadline",g.state==ST_DEAD&&!g.ex.result&&g.exLife.slots[1].status==XL_DOWN);
    g.extractionUpdate(.1f);g.respawnPlayer();
    check("solo expires at twenty seconds and cannot respawn",g.ex.result==2&&g.exLife.slots[1].status==XL_ELIMINATED&&g.state==ST_DEAD);
    bool poseFinite=true;
    for(int op=0;op<4;op++)for(int frame=0;frame<=20;frame++) {
        Enemy actor;actor.operatorId=op;actor.rescuePose=frame/20.f;actor.rescueHelp=1-actor.rescuePose;actor.animCrouch=actor.rescueHelp;
        int parts=0;enemyEmitParts(actor,1,true,[&](const Mat4& m,int){parts++;for(float f:m.m)poseFinite&=std::isfinite(f);});poseFinite&=parts>15;
    }
    check("collapse recovery and helping poses remain finite across all four rigs",poseFinite);

    g.enemies.clear();g.exHazards.clear();g.extractionStart();g.state=ST_PLAY;g.keys['E']=true;
    // Assisted combat exercises the real director through the entire mission.
    // It is a state-machine/AI regression run, not a claim of human difficulty tuning.
    int stages=0;float sim=0;auto start=std::chrono::steady_clock::now();
    while(!g.ex.result&&sim<240) {
        g.player.pos=g.ex.objective()+Vec3(0,0,1.7f);g.player.health=100;g.spawnShield=1;g.exLife.slots[1].health=100;g.exLife.slots[1].shield=1;g.state=ST_PLAY;
        g.frameTime=.05f;g.update(.05f);
        for(auto& e:g.enemies)if(e.alive)g.extractionDamage(e,450,false,e.pos+Vec3(0,1,0));
        stages|=1<<g.ex.stage;sim+=.05f;
    }
    check("actual solo director completes all chapters and extraction",g.ex.result==1&&g.ex.bosses==3&&(stages&0x1fe)==0x1fe);
    double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();logLine("[extractiontest] scripted campaign %.1f simulated seconds / %.2f wall seconds; assisted combat, no rendering",sim,secs);
    check("paced director uses safe reachable encounters throughout the campaign",runExtractionDirectorTests(g)==0);
    check("context-aware finite emergency supply and inventory paths",runExtractionSupplyTests(g)==0);
    check("projectile collision telegraphs and authoritative combat",runExtractionCombatTests(g)==0);
    check("bounded attack effects and presentation cannot cause damage",runExtractionEffectsTests(g)==0);
    g.keys['E']=false;g.net.leave();g.gameMode=oldMode;g.mapIndex=oldMap;g.resetGame();g.ex=ExtractionState();
    logLine("[extractiontest] end: %d pass, %d fail",passed,failed);return failed;
}

int runExtractionNetTests(Game& g) {
    passed=failed=0;logLine("[extractiontest] real UDP loopback host/client begin");
    auto client=std::make_unique<Game>();Game& c=*client;auto third=std::make_unique<Game>();Game& d=*third;
    g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;g.difficulty=DIFF_REGULAR;g.demo=false;
    g.buildLevel();g.resetGame();g.curWeapon=W_M4;g.state=ST_PLAY;
    constexpr int port=25938;
    if(!g.net.host(port,true,g.mapIndex,"EX_HOST")){check("bind extraction loopback host",false);return failed;}
    // Starting transport clears prior-session hooks, as in the real deploy path.
    g.extractionStart();check("host deployment installs extraction damage authority after network startup",bool(g.net.damageAuthority));
    g.net.setZombieMode(2);c.net.beginJoin(port,"127.0.0.1","EX_CLIENT");
    auto pump=[&](int ms){DWORD until=GetTickCount()+ms;while((int)(until-GetTickCount())>0){g.net.update(0);c.net.update(0);if(d.net.active())d.net.update(0);Sleep(2);}};
    pump(700);check("LAN handshake preserves extraction mode and registry map",c.net.status()==NET_READY&&c.net.zombieMode()==2&&c.net.netMap()==g.mapIndex);
    if(c.net.status()!=NET_READY){g.net.leave();c.net.leave();return failed;}
    c.gameMode=MODE_EXTRACTION;c.mapIndex=g.mapIndex;c.state=ST_PLAY;c.resetGame();c.curWeapon=W_M4;c.extractionStart();
    g.frameTime=c.frameTime=.05f;g.netPushLocal();c.netPushLocal();
    auto tick=[&](){
        g.gameTime+=.05f;c.gameTime+=.05f;g.netPushLocal();c.netPushLocal();if(d.net.active())d.netPushLocal();pump(6);
        g.netHandleEvents();c.netHandleEvents();g.extractionUpdate(.05f);g.extractionEnemies(.05f);g.netSendBots();
        pump(3);c.syncNetBots();c.extractionUpdate(.05f);c.extractionEnemies(.05f);if(d.net.active()){d.netHandleEvents();d.extractionUpdate(.05f);}
    };
    for(int i=0;i<25;i++)tick();check("client applies initial host campaign snapshot",c.exReceived&&c.ex.epoch==g.ex.epoch);
    // Deploy both real peers and advance their complete update loops. This
    // catches immunity timers bypassed by the lower-level network fixture.
    g.deploy();c.deploy();g.clearGameplayInput();c.clearGameplayInput();
    auto playTick=[&](){g.frameTime=c.frameTime=.05f;g.update(.05f);pump(6);c.update(.05f);pump(3);};
    for(int i=0;i<130;i++)playTick();
    int deployedHost=g.net.myId(),deployedClient=c.net.myId();
    check("real LAN deployment protection expires on host and remote authority",g.spawnShield<=.001f&&c.spawnShield<=.001f&&g.exLife.slots[deployedHost].shield<=.001f&&g.exLife.slots[deployedClient].shield<=.001f);
    auto placeCombatPeers=[&](bool attackClient){
        g.enemies.clear();g.exHazards.clear();g.clearGameplayInput();c.clearGameplayInput();
        g.player.pos={attackClient?8.f:0.f,0,27};c.player.pos={attackClient?0.f:8.f,0,27};
        g.player.vel=c.player.vel=Vec3();g.flashOn=c.flashOn=false;
        for(int id:{deployedHost,deployedClient}){g.exLife.slots[id].health=100;g.exLife.slots[id].armor=0;g.exLife.slots[id].quiet=0;}
        g.exLife.dirty=true;for(int i=0;i<12;i++)playTick();
        g.extractionSpawn(XC_HUNTER,{0,0,25});if(!g.enemies.empty())g.enemies[0].atkCd=0;
    };
    const float expectedMeleeHealth=100-EX_CREATURES[XC_HUNTER].damage*extractionDamageScale(2);
    auto logCombat=[&](const char* target){logLine("[extractiontest] AI target=%s hostHP=%.4f hostAuth=%.4f clientHP=%.4f clientAuth=%.4f expected=%.4f host=(%.2f,%.2f) client=(%.2f,%.2f) creatures=%d shield=%.3f/%.3f",
        target,g.player.health,g.exLife.slots[deployedHost].health,c.player.health,g.exLife.slots[deployedClient].health,expectedMeleeHealth,
        g.player.pos.x,g.player.pos.z,c.player.pos.x,c.player.pos.z,(int)g.enemies.size(),g.exLife.slots[deployedHost].shield,g.exLife.slots[deployedClient].shield);};
    placeCombatPeers(false);for(int i=0;i<35;i++)playTick();
    logCombat("host");
    check("actual LAN enemy AI damages the host after natural immunity expiry",std::fabs(g.player.health-expectedMeleeHealth)<.01f&&std::fabs(g.exLife.slots[deployedHost].health-expectedMeleeHealth)<.01f&&c.player.health==100);
    placeCombatPeers(true);for(int i=0;i<35;i++)playTick();
    logCombat("client");
    check("actual LAN enemy AI damages the remote operator through host vitals",std::fabs(g.exLife.slots[deployedClient].health-expectedMeleeHealth)<.01f&&std::fabs(c.player.health-expectedMeleeHealth)<.01f&&g.player.health==100);
    float remoteHealth=c.player.health;for(int i=0;i<6;i++)playTick();
    check("replicated AI damage is not applied again by the remote client",std::fabs(c.player.health-remoteHealth)<.01f&&std::fabs(g.exLife.slots[deployedClient].health-remoteHealth)<.01f);
    g.enemies.clear();g.exHazards.clear();
    g.player.pos={-12,0,27};c.player.pos={0,0,27};g.player.vel=c.player.vel=Vec3();
    for(int id:{deployedHost,deployedClient}){g.exLife.slots[id].health=100;g.exLife.slots[id].armor=0;g.exLife.slots[id].quiet=0;}
    g.exLife.dirty=true;for(int i=0;i<12;i++)playTick();
    g.extractionSpawn(XC_SPITTER,{5,0,14});if(!g.enemies.empty())g.enemies[0].atkCd=0;
    playTick();bool remoteSpitStarted=!g.enemies.empty()&&g.enemies[0].tele>0&&g.enemies[0].targetId==deployedClient;
    for(int i=0;i<32;i++)playTick();
    check("actual LAN ranged attack warns the remote operator before damage",remoteSpitStarted&&!g.exCombat.projectiles.empty()&&!c.exCombat.projectiles.empty()&&g.exLife.slots[deployedClient].health==100&&c.player.health==100);
    for(int i=0;i<40&&g.exLife.slots[deployedClient].health==100;i++)playTick();
    for(int i=0;i<2;i++)playTick();
    const float expectedAcidHealth=100-EX_CREATURES[XC_SPITTER].damage*extractionDamageScale(2);
    logLine("[extractiontest] ranged AI hostHP=%.4f clientHP=%.4f clientAuth=%.4f expected=%.4f hazards=%d/%d",g.player.health,c.player.health,g.exLife.slots[deployedClient].health,expectedAcidHealth,(int)g.exHazards.size(),(int)c.exHazards.size());
    check("actual LAN ranged damage reaches the remote operator through host vitals",std::fabs(g.exLife.slots[deployedClient].health-expectedAcidHealth)<.01f&&std::fabs(c.player.health-expectedAcidHealth)<.01f&&g.player.health==100);
    for(int i=0;i<4;i++)playTick();
    check("ranged damage replication cannot duplicate an acid tick",std::fabs(c.player.health-expectedAcidHealth)<.01f&&std::fabs(g.exLife.slots[deployedClient].health-expectedAcidHealth)<.01f);
    g.enemies.clear();g.exHazards.clear();
    for(int id:{deployedHost,deployedClient}){g.exLife.slots[id].health=100;g.exLife.slots[id].armor=25;g.exLife.slots[id].quiet=0;}
    g.exLife.dirty=true;for(int i=0;i<12;i++)playTick();
    if(getenv("MW4_EX_DAMAGE_ONLY")) {
        c.net.leave();g.net.leave();g.clearGameplayInput();g.resetGame();g.ex=ExtractionState();g.gameMode=MODE_SURVIVAL;
        logLine("[extractiontest] real UDP damage-only end: %d pass, %d fail",passed,failed);return failed;
    }
    g.ex.stage=3;g.exSeenStage=3;g.exBudget=0;g.player.pos={0,0,-129};c.player.pos={2,0,-129};g.extractionSpawn(XC_WARDEN,{0,0,-138});
    int wardenId=g.enemies.empty()?-1:g.enemies[0].netId;
    auto replicatedWarden=[&]()->const Enemy*{for(const auto& e:c.enemies)if(e.netId==wardenId)return &e;return nullptr;};
    for(int i=0;i<30;i++)tick();
    const Enemy* remoteWarden=replicatedWarden();
    check("creature identity, max health and phases replicate",remoteWarden&&remoteWarden->creature==XC_WARDEN&&std::fabs(remoteWarden->maxHealth-g.enemies[0].maxHealth)<1);
    if(remoteWarden){
        float hp=g.enemies[0].health;int id=g.enemies[0].netId;c.net.hitBot(id,100,false);for(int i=0;i<20;i++)tick();
        check("remote weapon damage changes host enemy health",g.enemies[0].health<hp);
        remoteWarden=replicatedWarden();
        check("remote hit converges to authoritative health",remoteWarden&&std::fabs(remoteWarden->health-g.enemies[0].health)<1);
    }
    g.extractionHazard({5,0,-130},3,12,2,8,0);for(int i=0;i<15;i++)tick();check("hazard telegraph and radius replicate",!c.exHazards.empty()&&c.exHazards[0].radius==3);
    g.enemies.clear();g.exHazards.clear();g.exBudget=0;g.exSpawnT=100;
    c.player.health=100;c.player.armor=0;c.spawnShield=0;c.state=ST_PAUSE;
    g.extractionHitTeam(c.player.pos,2,11,false);for(int i=0;i<15;i++)tick();
    check("host creature damage reaches a paused remote player",c.player.health<100&&c.player.health>0);c.state=ST_PLAY;
    // The director's >90 diagnostic sentinel counts down; leave enough room
    // for the complete ammo sequence rather than only ten simulated seconds.
    g.ex.stage=1;g.exSeenStage=1;g.exBudget=0;g.exSpawnT=999;
    auto netInventory=[](const Game& game){std::array<int,MODERN_WEAPON_COUNT> result{};for(int w=0;w<MODERN_WEAPON_COUNT;w++)result[w]=game.weapons[w].mag+game.weapons[w].reserve;return result;};
    int hidAmmo=g.net.myId(),cidAmmo=c.net.myId();
    auto hostCacheBefore=netInventory(g),clientCacheBefore=netInventory(c);
    auto hostGrantBefore=g.exAmmo.accounts[-hidAmmo].total,clientGrantBefore=g.exAmmo.accounts[-cidAmmo].total;
    c.player.pos=EX_CACHES[0].pos+Vec3(0,0,1);c.keys['E']=true;
    for(int i=0;i<25;i++)tick();c.keys['E']=false;
    auto hostCacheAfter=netInventory(g),clientCacheAfter=netInventory(c);bool sharedGrant=hostCacheAfter!=hostCacheBefore&&clientCacheAfter!=clientCacheBefore;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)sharedGrant&=
        hostCacheAfter[w]==hostCacheBefore[w]+g.exAmmo.accounts[-hidAmmo].total[w]-hostGrantBefore[w]&&
        clientCacheAfter[w]==clientCacheBefore[w]+g.exAmmo.accounts[-cidAmmo].total[w]-clientGrantBefore[w]&&
        hostCacheAfter[w]==g.exAmmo.accounts[hidAmmo].total[w]&&clientCacheAfter[w]==g.exAmmo.accounts[cidAmmo].total[w];
    check("remote randomized cache grants exactly the authoritative rounds to both HUD inventories",g.ex.lootMask==1&&c.ex.lootMask==1&&g.ex.caches==1&&sharedGrant);
    for(int i=0;i<15;i++)tick();
    check("replicated cache state cannot grant the same randomized pack twice",netInventory(g)==hostCacheAfter&&netInventory(c)==clientCacheAfter);
    g.net.setTestImpairment(.08f,.04f,871);c.net.setTestImpairment(.06f,.03f,872);
    c.weapons[W_M4].mag=0;c.weapons[W_M4].reserve=0;for(int i=0;i<20;i++)tick();
    check("LAN host ledger observes magazine and reserve consumption",g.exAmmo.accounts[cidAmmo].total[W_M4]==0);
    ExSupply supply;supply.id=1;supply.weapon=W_M4;supply.amount=24;supply.pos=c.player.pos;
    g.exAmmo.supplies.push_back(supply);g.exAmmo.used=1;g.exAmmo.syncT=0;
    c.keys['E']=true;for(int i=0;i<35;i++)tick();c.keys['E']=false;
    check("LAN support cache grants ammo and retires on both peers",c.weapons[W_M4].reserve==24&&!g.exAmmo.supplies[0].active&&!c.exAmmo.supplies.empty()&&!c.exAmmo.supplies[0].active);
    int grant=g.exAmmo.accounts[cidAmmo].grant;
    std::string replay="XG "+std::to_string(g.ex.epoch)+" "+std::to_string(grant);
    for(int n:g.exAmmo.accounts[-cidAmmo].total)replay+=" "+std::to_string(n);
    g.net.sendToPlayer(cidAmmo,replay);
    for(int i=0;i<20;i++)tick();
    check("replayed reliable ammo grant cannot duplicate ammunition",c.weapons[W_M4].reserve==24&&g.exAmmo.accounts[cidAmmo].total[W_M4]==24);
    c.weapons[W_M4].reserve+=9;for(int i=0;i<40;i++)tick();
    check("host rejects manufactured reserve rounds and corrects the client",c.weapons[W_M4].reserve==24&&g.exAmmo.accounts[cidAmmo].total[W_M4]==24);
    g.player.pos=c.player.pos;g.weapons[W_M4].mag=g.weapons[W_M4].reserve=c.weapons[W_M4].mag=c.weapons[W_M4].reserve=0;
    for(int i=0;i<25;i++)tick();
    supply.id=2;g.exAmmo.supplies.push_back(supply);g.exAmmo.used=2;g.keys['E']=c.keys['E']=true;
    for(int i=0;i<40;i++)tick();g.keys['E']=c.keys['E']=false;
    check("simultaneous LAN claims consume a support cache once for one owner",!g.exAmmo.supplies[1].active&&g.weapons[W_M4].reserve+c.weapons[W_M4].reserve==24);
    g.clearGameplayInput();c.clearGameplayInput();g.player.sprinting=c.player.sprinting=false;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)g.weapons[w].mag=g.weapons[w].reserve=c.weapons[w].mag=c.weapons[w].reserve=0;
    for(int i=0;i<25;i++)tick();
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(exAmmoCompatible(g.exAmmo.accounts[cidAmmo],w)) {
        int rounds=std::min(3,EX_AMMO[w].cap);g.extractionAmmoGrant(hidAmmo,w,rounds);g.extractionAmmoGrant(cidAmmo,w,rounds);
    }
    for(int i=0;i<35;i++)tick();
    int usable=0;for(int w=0;w<STANDARD_WEAPON_COUNT;w++)usable+=WEAPONS[w].kind!=1&&!isRemovedWeapon(w);
    if(g.exAmmo.accounts[cidAmmo].special>=STANDARD_WEAPON_COUNT)usable++;
    bool networkInventory=true,networkReload=true,networkFire=true;int networkWeapons=0;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
        bool compatible=exAmmoCompatible(g.exAmmo.accounts[cidAmmo],w);
        int hostRounds=g.weapons[w].mag+g.weapons[w].reserve,clientRounds=c.weapons[w].mag+c.weapons[w].reserve;
        networkInventory&=hostRounds==g.exAmmo.accounts[hidAmmo].total[w]&&clientRounds==g.exAmmo.accounts[cidAmmo].total[w]&&
            (compatible?(hostRounds>0&&clientRounds>0):(hostRounds==0&&clientRounds==0));
        if(!compatible)continue;
        g.curWeapon=c.curWeapon=w;g.throwTimer=g.meleeTimer=c.throwTimer=c.meleeTimer=0;
        g.weapons[w].switchTimer=c.weapons[w].switchTimer=0;
        g.startReload();c.startReload();
        for(int frame=0;frame<700&&(g.weapons[w].reloading||c.weapons[w].reloading);frame++) {
            g.updateWeapons(.02f);c.updateWeapons(.02f);
        }
        networkReload&=!g.weapons[w].reloading&&!c.weapons[w].reloading&&g.weapons[w].mag>0&&c.weapons[w].mag>0&&
            g.weapons[w].mag+g.weapons[w].reserve==hostRounds&&c.weapons[w].mag+c.weapons[w].reserve==clientRounds;
        g.tryFire();c.tryFire();networkFire&=g.weapons[w].mag+g.weapons[w].reserve==hostRounds-1&&c.weapons[w].mag+c.weapons[w].reserve==clientRounds-1;
        g.grenadesList.clear();c.grenadesList.clear();networkWeapons++;
    }
    check("every usable LAN ammunition type reaches the host and client HUD inventories",networkWeapons==usable&&usable>=9&&networkInventory);
    check("host and remote reloads preserve every granted weapon's total rounds",networkReload);
    check("host and remote actual firearms each consume one round after a granted reload",networkFire);
    for(int i=0;i<35;i++)tick();
    check("all weapon totals converge after real LAN reloads and firing under packet loss",netInventory(g)==g.exAmmo.accounts[hidAmmo].total&&netInventory(c)==g.exAmmo.accounts[cidAmmo].total);
    auto remoteSupply=[&](int id)->const ExSupply*{for(const auto& item:c.exAmmo.supplies)if(item.id==id)return &item;return nullptr;};
    g.weapons[W_M24].mag=g.weapons[W_M24].reserve=c.weapons[W_M24].mag=c.weapons[W_M24].reserve=0;
    for(int i=0;i<25;i++)tick();
    supply.id=3;supply.weapon=W_M24;supply.amount=2;g.exAmmo.supplies.push_back(supply);g.exAmmo.used=3;g.exAmmo.syncT=0;
    c.keys['E']=true;for(int i=0;i<35;i++)tick();c.keys['E']=false;
    const ExSupply* remoteRare=remoteSupply(3);
    check("rare ammunition pickups replicate and grant usable sniper rounds to the remote player",c.weapons[W_M24].reserve==2&&g.exAmmo.accounts[cidAmmo].total[W_M24]==2&&!g.exAmmo.supplies[2].active&&remoteRare&&remoteRare->weapon==W_M24&&!remoteRare->active);
    auto beforeRareReplay=netInventory(c);
    replay="XG "+std::to_string(g.ex.epoch)+" "+std::to_string(g.exAmmo.accounts[cidAmmo].grant);
    for(int n:g.exAmmo.accounts[-cidAmmo].total)replay+=" "+std::to_string(n);
    g.net.sendToPlayer(cidAmmo,replay);g.net.sendToPlayer(cidAmmo,replay);for(int i=0;i<25;i++)tick();
    check("duplicate rare grant packets cannot manufacture any ammunition type",netInventory(c)==beforeRareReplay&&netInventory(c)==g.exAmmo.accounts[cidAmmo].total);
    c.weapons[W_M24].mag=c.weapons[W_M24].reserve=0;for(int i=0;i<25;i++)tick();
    check("isolated rare pickup race retains two living participants",g.extractionActive(hidAmmo)&&g.extractionActive(cidAmmo)&&g.state==ST_PLAY&&c.state==ST_PLAY);
    supply.id=4;g.exAmmo.supplies.push_back(supply);g.exAmmo.used=4;g.exAmmo.syncT=0;g.keys['E']=c.keys['E']=true;
    for(int i=0;i<40;i++)tick();g.keys['E']=c.keys['E']=false;
    remoteRare=remoteSupply(4);
    check("simultaneous rare pickup claims retire once and grant exactly one scarce allocation",!g.exAmmo.supplies[3].active&&remoteRare&&!remoteRare->active&&
        g.weapons[W_M24].mag+g.weapons[W_M24].reserve+c.weapons[W_M24].mag+c.weapons[W_M24].reserve==2&&
        g.exAmmo.accounts[hidAmmo].total[W_M24]+g.exAmmo.accounts[cidAmmo].total[W_M24]==2);
    supply.id=5;supply.weapon=W_SPECTRE+(g.exAmmo.accounts[cidAmmo].special-W_SPECTRE+1)%SIGNATURE_COUNT;supply.amount=1;
    g.exAmmo.supplies.push_back(supply);g.exAmmo.used=5;g.exAmmo.syncT=0;g.keys['E']=c.keys['E']=true;
    for(int i=0;i<35;i++)tick();g.keys['E']=c.keys['E']=false;
    const ExSupply* foreignSupply=remoteSupply(5);
    check("incompatible operators leave another signature's supply available on both peers",g.exAmmo.supplies[4].active&&foreignSupply&&foreignSupply->active&&
        g.weapons[supply.weapon].mag+g.weapons[supply.weapon].reserve+c.weapons[supply.weapon].mag+c.weapons[supply.weapon].reserve==0);
    if(getenv("MW4_EX_AMMO_ONLY")) {
        c.net.leave();g.net.leave();g.clearGameplayInput();g.resetGame();g.ex=ExtractionState();g.gameMode=MODE_SURVIVAL;
        logLine("[extractiontest] real UDP ammo-only end: %d pass, %d fail",passed,failed);return failed;
    }
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
    g.enemies.clear();g.exHazards.clear();g.extractionStart();g.exSpawnT=100;g.keys['E']=c.keys['E']=true;
    // Real sockets with packet loss/duplication, real Game damage/revive/snapshot glue.
    g.net.setTestImpairment(.08f,.04f,771);c.net.setTestImpairment(.06f,.03f,772);
    int chapters=0;float sim=0;
    while(!g.ex.result&&sim<260) {
        Vec3 at=g.ex.objective()+Vec3(0,0,1.8f);g.player.pos=at;c.player.pos=at+Vec3(1,0,0);
        g.player.health=c.player.health=100;g.state=c.state=ST_PLAY;g.spawnShield=c.spawnShield=1;g.exLife.slots[g.net.myId()].health=g.exLife.slots[c.net.myId()].health=100;g.exLife.slots[c.net.myId()].shield=1;
        tick();for(auto& e:g.enemies)if(e.alive)g.extractionDamage(e,700,false,e.pos);
        chapters|=1<<g.ex.stage;sim+=.05f;
    }
    for(int i=0;i<50;i++)tick();
    check("co-op host completes the entire campaign",g.ex.result==1&&g.ex.bosses==3&&(chapters&0x1fe)==0x1fe);
    check("client shares victory, bosses and mission progress under loss",c.ex.result==g.ex.result&&c.ex.bosses==3&&c.ex.stage==g.ex.stage&&c.ex.epoch==g.ex.epoch);
    check("both living operators board before shared victory",g.ex.boarded==2&&c.ex.boarded==2);
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
    // Dead players cannot use free respawn; the existing F revive can restore them.
    g.extractionStart();c.exReceived=false;g.keys['E']=c.keys['E']=false;g.player.pos={0,0,25};c.player.pos={1,0,25};g.state=c.state=ST_PLAY;g.player.health=c.player.health=100;
    for(int i=0;i<30;i++)tick();
    g.net.setTestImpairment(.12f,.06f,145);c.net.setTestImpairment(.12f,.06f,146);
    c.weapons[W_M4].mag=3;c.weapons[W_M4].reserve=5;
    // These are isolated rescue tests. Natural deployment immunity is exercised
    // above through both complete game loops, rather than bypassed there.
    g.exLife.slots[c.net.myId()].shield=0;
    c.spawnShield=0;c.player.armor=0;c.damagePlayer(500,c.player.pos);for(int i=0;i<30;i++)tick();
    int cid=c.net.myId();check("co-op death creates an authoritative downed slot",cid<REVIVE_SLOTS&&g.revive[cid].downed&&c.state==ST_DEAD);
    g.player.pos=c.player.pos+Vec3(.8f,0,0);g.keys['F']=true;
    for(int i=0;i<140;i++){g.updateRevive(.05f);tick();}
    check("existing teammate revive restores the remote operator",c.player.health>0&&c.state==ST_PLAY);
    check("co-op revive preserves scarce ammunition",c.weapons[W_M4].mag==3&&c.weapons[W_M4].reserve==5);
    g.keys['F']=false;g.enemies.clear();g.exHazards.clear();g.exSpawnT=999;g.exBudget=0;
    c.clearGameplayInput();const Vec3 recoveredAt=c.player.pos;
    c.inputKey(g_set.key[ACT_FORWARD],true,false);
    for(int frame=0;frame<45;frame++)playTick();
    c.inputKey(g_set.key[ACT_FORWARD],false,false);c.pressed[g_set.key[ACT_FORWARD]]=false;
    check("a remotely revived operator moves again through the complete game loop",c.state==ST_PLAY&&c.exLife.slots[cid].recovery==0&&c.player.rootT==0&&length(c.player.pos-recoveredAt)>.4f);
    c.curWeapon=W_M4;c.weapons[W_M4].switchTimer=c.weapons[W_M4].cooldown=0;c.player.sprinting=false;const int recoveredRounds=c.weapons[W_M4].mag;
    c.tryFire();check("a remotely revived operator can shoot after recovery",recoveredRounds>0&&c.weapons[W_M4].mag==recoveredRounds-1);
    float revivedHp=c.player.health;
    c.net.sendModeInput("MI D "+std::to_string(g.ex.epoch)+" 1 999999 1000");for(int i=0;i<15;i++)tick();
    check("stale damage from an earlier life cannot re-down a revived client",c.player.health==revivedHp&&g.exLife.slots[cid].status==XL_ACTIVE);
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
    g.keys['F']=false;
    auto restart=[&](){g.player.pos={0,0,25};c.player.pos={1,0,25};g.keys['F']=c.keys['F']=g.keys['H']=c.keys['H']=g.keys['E']=c.keys['E']=false;g.extractionStart();g.exSpawnT=999;g.exBudget=0;g.spawnShield=c.spawnShield=0;for(int i=0;i<30;i++)tick();g.exLife.slots[g.net.myId()].shield=g.exLife.slots[c.net.myId()].shield=0;};
    restart();int hid=g.net.myId();
    d.gameMode=MODE_EXTRACTION;d.mapIndex=g.mapIndex;d.state=ST_PLAY;d.resetGame();d.net.beginJoin(port,"127.0.0.1","EX_HELPER");pump(700);d.extractionStart();d.frameTime=.05f;
    for(int i=0;i<35;i++)tick();int did=d.net.myId();
    check("third operator joins the existing LAN campaign",did>0&&d.exReceived&&g.exLife.slots[did].present);
    g.extractionLifeDamage(cid,1000,c.player.pos);g.player.pos=c.player.pos+Vec3(.8f,0,0);d.player.pos=c.player.pos+Vec3(0,0,.8f);g.keys['F']=d.keys['F']=true;
    for(int i=0;i<30;i++)tick();
    check("two simultaneous rescuers produce one stable owner",g.exLife.slots[cid].reviver==hid&&c.exLife.slots[cid].reviver==hid&&d.exLife.slots[cid].reviver==hid);
    g.keys['F']=false;g.player.pos+=Vec3(5,0,0);for(int i=0;i<10;i++)tick();
    check("replacement rescuer starts a new hold rather than inheriting progress",g.exLife.slots[cid].reviver==did&&g.exLife.slots[cid].progress<.2f);
    d.net.leave();for(int i=0;i<20;i++)tick();
    check("rescuer disconnect cancels rescue and removes markers",g.exLife.slots[cid].progress==0&&!g.exLife.slots[did].present&&!c.exLife.slots[did].present);
    restart();g.extractionLifeDamage(cid,1000,c.player.pos);g.keys['F']=true;for(int i=0;i<20;i++)tick();g.damagePlayer(1000,g.player.pos);for(int i=0;i<8;i++)tick();
    check("rescuer becoming downed cancels the active rescue",g.exLife.slots[cid].progress==0&&g.exLife.slots[hid].status==XL_DOWN);
    restart();g.net.blastHit(0,cid,1000,c.player.pos.x,c.player.pos.z);for(int i=0;i<12;i++)tick();
    check("host-owned explosive damage enters the same downed lifecycle",g.exLife.slots[cid].status==XL_DOWN&&c.exLife.slots[cid].status==XL_DOWN);
    restart();g.player.pos=c.player.pos;g.extractionHitTeam(c.player.pos,2,1000,false);for(int i=0;i<12;i++)tick();
    check("boss area damage downs all hit operators consistently",g.exLife.slots[hid].status==XL_DOWN&&g.exLife.slots[cid].status==XL_DOWN&&c.exLife.slots[hid].status==XL_DOWN);
    restart();
    g.damagePlayer(1000,g.player.pos);for(int i=0;i<10;i++)tick();
    check("host lethal damage is downed on both peers",g.exLife.slots[hid].status==XL_DOWN&&c.exLife.slots[hid].status==XL_DOWN&&g.state==ST_DEAD);
    c.player.pos=g.player.pos+Vec3(.8f,0,0);c.keys['F']=true;for(int i=0;i<25;i++)tick();
    check("client rescue progress is visible on host and client",g.exLife.slots[hid].progress>.1f&&c.exLife.slots[hid].progress>.1f);
    c.player.pos+=Vec3(5,0,0);for(int i=0;i<15;i++)tick();
    check("moving out of rescue range cancels the attempt",g.exLife.slots[hid].progress==0);
    c.player.pos=g.player.pos+Vec3(.8f,0,0);for(int i=0;i<105;i++)tick();c.keys['F']=false;
    check("client can revive the host and all peers converge",g.exLife.slots[hid].status==XL_ACTIVE&&g.state==ST_PLAY&&c.exLife.slots[hid].life==g.exLife.slots[hid].life);
    restart();g.extractionLifeDamage(cid,1000,c.player.pos);for(int i=0;i<370;i++)tick();
    check("remote operator remains downed before deadline",g.exLife.slots[cid].status==XL_DOWN&&!g.ex.result);
    g.player.pos=c.player.pos+Vec3(.8f,0,0);g.keys['F']=true;for(int i=0;i<45;i++)tick();
    check("late rescue pauses the authoritative and client countdown past twenty seconds",g.exLife.slots[cid].status==XL_DOWN&&c.exLife.slots[cid].status==XL_DOWN&&g.exLife.slots[cid].bleed>1&&std::fabs(g.exLife.slots[cid].bleed-c.exLife.slots[cid].bleed)<.15f);
    g.keys['F']=false;for(int i=0;i<10;i++)tick();
    check("cancelled LAN rescue resumes countdown and clears progress",g.exLife.slots[cid].progress==0&&g.exLife.slots[cid].bleed<1.2f&&g.exLife.slots[cid].status==XL_DOWN);
    for(int i=0;i<30;i++)tick();c.extractionLifeCamera(.05f);
    check("remaining bleed-out expiration eliminates remote operator and activates spectator",g.exLife.slots[cid].status==XL_ELIMINATED&&c.exLife.slots[cid].status==XL_ELIMINATED&&c.prt.camOn);
    c.respawnPlayer();c.net.sendReviveHold(cid,true);for(int i=0;i<15;i++)tick();
    check("respawn and legacy revive cannot resurrect an eliminated operator",c.state==ST_DEAD&&c.player.health==0&&g.exLife.slots[cid].status==XL_ELIMINATED);
    g.extractionSpawn(XC_STALKER,g.player.pos+Vec3(0,0,-15));
    if(!g.enemies.empty()){g.enemies.back().passive=true;float hp=g.enemies.back().health;c.net.hitBot(g.enemies.back().netId,100,true);for(int i=0;i<10;i++)tick();check("spectator hit requests cannot damage enemies",g.enemies.back().health==hp);}
    restart();g.ex.stage=1;g.exSeenStage=1;g.exBudget=0;g.exSpawnT=999;
    g.player.pos=c.player.pos=EX_MEDICINE[1];g.exLife.medicine[1]=1;g.exLife.dirty=true;g.keys['E']=c.keys['E']=true;
    for(int i=0;i<30;i++)tick();g.keys['E']=c.keys['E']=false;
    check("simultaneous medical pickup grants exactly one remaining pack",g.exLife.medicine[1]==0&&g.exLife.slots[hid].kits+g.exLife.slots[cid].kits==1&&c.exLife.medicine[1]==0);
    int owner=g.exLife.slots[hid].kits?hid:cid;Game& patient=owner==hid?g:c;
    g.exLife.slots[owner].health=40;g.exLife.slots[owner].quiet=1;g.exLife.dirty=true;
    for(int i=0;i<10;i++)tick();patient.keys['H']=true;for(int i=0;i<15;i++)tick();patient.keys['H']=false;for(int i=0;i<12;i++)tick();
    check("interrupted treatment preserves the medical pack",g.exLife.slots[owner].kits==1&&g.exLife.slots[owner].health==40&&g.exLife.slots[owner].heal==0);
    patient.keys['H']=true;for(int i=0;i<15;i++)tick();g.extractionLifeDamage(owner,5,patient.player.pos);tick();
    check("incoming damage cancels treatment without consuming a pack",g.exLife.slots[owner].kits==1&&g.exLife.slots[owner].heal==0);
    g.exLife.slots[owner].health=40;g.exLife.slots[owner].quiet=1;
    patient.keys['H']=true;for(int i=0;i<65;i++)tick();patient.keys['H']=false;
    check("completed treatment consumes one pack for configured health",g.exLife.slots[owner].kits==0&&g.exLife.slots[owner].health==75);
    for(int i=0;i<25;i++)tick();check("healing health and inventory converge on the recipient",patient.player.health==75&&patient.exLife.slots[owner].kits==0);
    restart();g.damagePlayer(1000,g.player.pos);g.extractionLifeDamage(cid,1000,c.player.pos);
    for(int i=0;i<80;i++)tick();check("simultaneous downings retain the full rescue window",!g.ex.result&&g.exLife.slots[hid].status==XL_DOWN&&g.exLife.slots[cid].status==XL_DOWN);
    for(int i=0;i<345;i++)tick();check("all eliminated operators produce one shared team defeat",g.ex.result==2&&c.ex.result==2&&g.ex.reason==1&&c.ex.reason==1);
    restart();
    g.exLife.slots[cid].health=57;g.exLife.slots[cid].shield=0;g.exLife.slots[cid].quiet=0;g.exLife.slots[cid].kits=1;g.exLife.dirty=true;
    for(int i=0;i<10;i++)tick();
    c.weapons[W_M4].mag=3;c.weapons[W_M4].reserve=5;
    const int reconnectEpoch=g.ex.epoch,reconnectLife=g.exLife.slots[cid].life;
    auto* reconnectBody=g.net.findById(cid);reconnectBody->disconnected=true;reconnectBody->lastHeard-=3.f;
    check("Extraction transport can reconnect in place without a fresh deployment",c.net.reconnectTransport());c.net.m_reconnectNext=0;
    for(int i=0;i<80;i++)tick();
    check("short grace keeps Extraction identity campaign and carried equipment",c.net.status()==NET_READY&&c.net.myId()==cid&&g.ex.epoch==reconnectEpoch&&c.ex.epoch==reconnectEpoch&&g.exLife.slots[cid].life==reconnectLife&&
        g.exLife.slots[cid].status==XL_ACTIVE&&c.state==ST_PLAY&&c.player.health==57&&c.weapons[W_M4].mag==3&&c.weapons[W_M4].reserve==5&&c.exLife.slots[cid].kits==1);
    g.extractionLifeDamage(cid,1000,c.player.pos);for(int i=0;i<10;i++)tick();
    g.keys['F']=false;c.net.leave();for(int i=0;i<30;i++){g.net.update(0);g.extractionUpdate(.05f);Sleep(2);}
    check("downed disconnect updates participant count and clears revive markers",g.ex.participants==1&&!g.exLife.slots[cid].present&&!g.revive[cid].downed);
    g.ex.stage=4;g.exSeenStage=4;g.exBudget=0;g.ex.lootMask=1;g.ex.caches=1;g.player.pos={0,0,-190};
    c.net.beginJoin(port,"127.0.0.1","EX_REJOIN");pump(700);c.exReceived=false;c.ex.epoch=0;
    for(int i=0;i<30;i++)tick();
    check("rejoining a used slot cannot bypass permanent elimination",c.exReceived&&c.ex.stage==4&&c.ex.epoch==g.ex.epoch&&c.exLife.slots[c.net.myId()].status==XL_ELIMINATED);
    check("late join preserves claimed cache state without duplicate reward",c.ex.lootMask==1&&c.exLootSeen==1&&c.weapons[W_M4].reserve==EX_AMMO[W_M4].reserve);
    g.ex.stage=8;g.ex.timer=.1f;g.ex.hold=0;g.player.pos={0,0,-290};c.player.pos=g.player.pos;
    for(int i=0;i<25;i++)tick();
    check("missed flight failure reaches both peers",g.ex.result==2&&g.ex.reason==2&&c.ex.result==2&&c.ex.reason==2);
    int previous=g.ex.epoch;g.extractionStart();g.player.pos={0,0,25};
    for(int i=0;i<25;i++)tick();
    check("host restart resets the client after failure",g.ex.epoch>previous&&c.ex.epoch==g.ex.epoch&&!c.ex.result&&c.state==ST_PLAY);
    g.net.setTestImpairment(1,0);g.net.leave();g.net.setTestImpairment(0,0); // a crash: no goodbye reaches the client
    c.net.update(0);c.net.m_lastHost-=NET_HOST_SILENCE+.1f;c.net.update(0);c.extractionUpdate(.05f);
    check("temporary host loss preserves mission while reconnect grace remains",c.net.status()==NET_LOST&&!c.ex.result);
    c.net.m_reconnectStarted-=20.1f;c.net.update(0);c.extractionUpdate(.05f);
    check("host loss ends the client mission explicitly",c.ex.result==2&&c.ex.reason==3);
    c.net.leave();g.keys['E']=false;g.resetGame();g.ex=ExtractionState();g.gameMode=MODE_SURVIVAL;
    check("emergency supplies replicate and claim atomically under packet loss",runExtractionSupplyNetTests(g)==0);
    check("toxic flights impacts and effects share host authority",runExtractionCombatNetTests(g)==0);
    logLine("[extractiontest] real UDP end: %d pass, %d fail",passed,failed);return failed;
}
