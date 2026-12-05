#include "game.h"
#include <sstream>
#include <fstream>
#include <algorithm>
#include <cmath>

const ExAmmoProfile EX_AMMO[MODERN_WEAPON_COUNT]={
    {30,60,120,45,false}, {50,0,100,40,true},
    {3,2,6,2,true}, {0,0,0,0,true}, {6,6,18,6,false}, {1,1,2,1,true},
    {40,60,140,50,false}, {30,45,105,40,false}, {7,14,28,7,false},
    {12,0,30,8,true}, {25,0,60,18,true}, {4,0,8,3,true}, {2,0,4,1,true}
};
static_assert(MODERN_WEAPON_COUNT==13,"Update Extraction ammunition tables when the weapon registry changes");
static float ammoRoll(unsigned& s) { s=s*1664525u+1013904223u; return float(s>>8)/16777216.f; }
bool exAmmoCompatible(const ExAmmoAccount& a,int weapon) {
    return weapon>=0&&weapon<MODERN_WEAPON_COUNT&&WEAPONS[weapon].kind!=1&&!isRemovedWeapon(weapon)&&
           (weapon<STANDARD_WEAPON_COUNT||weapon==a.special);
}
ExLootRules exAmmoDefaultLootRules() {
    ExLootRules rules;
    // min/max rounds, total loot budget, then cache / armory / boss / support weights.
    // The initial issue is separate; none of these budgets regenerate with time or kills.
    rules.weapon={{
        {30,45,360,{{12,8,10,16}}},
        {24,40,120,{{2,8,8,0}}}, {1,2,10,{{3,9,8,0}}}, {0,0,0,{{0,0,0,0}}},
        {3,6,42,{{8,8,8,10}}}, {1,1,4,{{2,9,9,0}}},
        {34,50,420,{{12,8,10,16}}}, {26,40,315,{{11,8,10,15}}},
        {4,7,56,{{7,7,6,8}}}, {5,8,40,{{3,10,10,0}}},
        {12,18,80,{{3,10,10,0}}}, {2,3,12,{{3,10,10,0}}}, {1,1,6,{{3,10,10,0}}}
    }};
    return rules;
}
bool exAmmoLootConfigLine(ExLootRules& rules,const std::string& line) {
    std::istringstream in(line);std::string kind;if(!(in>>kind)||kind[0]=='#')return false;
    if(kind=="weapon") {
        int w;ExLootRule r;
        if(!(in>>w>>r.minimum>>r.maximum>>r.budget)||w<0||w>=MODERN_WEAPON_COUNT||WEAPONS[w].kind==1)return false;
        for(int& n:r.weight)if(!(in>>n)||n<0||n>1000)return false;
        int budgetCeiling=EX_AMMO[w].cap*(EX_AMMO[w].rare?2:3);
        if(r.minimum<1||r.maximum<r.minimum||r.maximum>EX_AMMO[w].pickup||r.budget<0||r.budget>budgetCeiling)return false;
        // Emergency assistance never creates specialist ammunition, even with a custom table.
        if(EX_AMMO[w].rare&&r.weight[EX_LOOT_SUPPORT]!=0)return false;
        std::string trailing;if(in>>trailing&&trailing[0]!='#')return false;
        rules.weapon[w]=r;return true;
    }
    if(kind=="draws") {
        std::string context;int n;if(!(in>>context>>n))return false;
        int c=context=="cache"?EX_LOOT_CACHE:context=="armory"?EX_LOOT_ARMORY:context=="boss"?EX_LOOT_BOSS:-1;
        if(c<0||n<2||n>3)return false;
        std::string trailing;if(in>>trailing&&trailing[0]!='#')return false;
        rules.draws[c]=n;return true;
    }
    if(kind=="emergency") {
        int personal,team,extra;float cooldown,grace,dwell;
        if(!(in>>personal>>team>>extra>>cooldown>>grace>>dwell)||personal<1||personal>12||team<1||team>EX_EMERGENCY_MAX||extra<0||extra>3||
           !std::isfinite(cooldown)||cooldown<10||cooldown>90||!std::isfinite(grace)||grace<3||grace>20||!std::isfinite(dwell)||dwell<2||dwell>10)return false;
        std::string trailing;if(in>>trailing&&trailing[0]!='#')return false;
        rules.emergencyPerPlayer=personal;rules.emergencyTeamBase=team;rules.emergencyPerExtraPlayer=extra;
        rules.emergencyCooldown=cooldown;rules.emergencyPickupGrace=grace;rules.emergencyDwell=dwell;return true;
    }
    return false;
}
static int ammoGrantRoom(const ExAmmoAccount& a,const ExLootRules& rules,int w) {
    if(!a.ready||!exAmmoCompatible(a,w))return 0;
    return std::max(0,std::min(EX_AMMO[w].cap-a.total[w],rules.weapon[w].budget-a.granted[w]));
}
int exAmmoApplyGrant(ExAmmoAccount& a,const ExLootRules& rules,int weapon,int requested) {
    if(requested<=0)return 0;
    int n=std::min(requested,ammoGrantRoom(a,rules,weapon));
    if(n<=0)return 0;
    a.total[weapon]+=n;a.granted[weapon]+=n;a.discovered|=1u<<weapon;a.grant++;a.pickupAge=0;
    return n;
}
int exAmmoApplyEmergencyGrant(ExAmmoAccount& a,const ExLootRules& rules,int weapon,int requested) {
    if(!a.ready||!exAmmoCompatible(a,weapon)||EX_AMMO[weapon].rare||requested<=0||a.emergencyClaims>=rules.emergencyPerPlayer)return 0;
    int n=std::max(0,std::min({requested,EX_AMMO[weapon].pickup,EX_AMMO[weapon].cap-a.total[weapon]}));
    if(!n)return 0;
    a.total[weapon]+=n;a.emergencyGranted[weapon]+=n;a.emergencyClaims++;a.discovered|=1u<<weapon;a.grant++;a.pickupAge=0;
    return n;
}
float exAmmoCombatPower(const ExAmmoAccount& a) {
    if(!a.ready)return 0;
    float power=0;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(exAmmoCompatible(a,w)&&a.total[w]>0) {
        // Expected body damage, allowing misses/armor. Launcher damage lives in its blast,
        // and shotgun pellets are deliberately discounted rather than counted as all hits.
        float damage=w==W_M320?140.f:WEAPONS[w].damage*std::max(1,WEAPONS[w].pellets)*.55f;
        power+=a.total[w]*damage;
    }
    return power;
}
int exAmmoEmergencyTeamLimit(const ExLootRules& rules,int participants) {
    return clampInt(rules.emergencyTeamBase+rules.emergencyPerExtraPlayer*(clampInt(participants,1,NET_MAX_PLAYERS)-1),1,EX_EMERGENCY_MAX);
}
ExSupplyDecision exAmmoAssistance(const ExAmmoAccount& a,const ExLootRules& rules,const ExSupplyContext& context) {
    ExSupplyDecision result;
    if(!a.ready||a.reportAge>2||a.emergencyClaims>=rules.emergencyPerPlayer||(!context.objectivesRemain&&context.enemyHealth<=0))return result;
    float power=exAmmoCombatPower(a);
    // One practical magazine is enough to defer assistance. Nearby threats raise the
    // threshold only to a bounded skirmish budget, never a request to refill every gun.
    float target=clampf(context.enemyHealth/std::max(1,context.livingPlayers)*.40f,120.f,400.f);
    bool empty=power<1;
    if(power>=target||a.pickupAge<(empty?2.f:rules.emergencyPickupGrace))return result;
    if(context.nearbyLoot&&a.shortageTime<12)return result;
    // A capable team can cover a low operator; a completely empty operator still
    // receives a route back into the fight instead of depending on teammate charity.
    if(!empty&&context.livingPlayers>1&&context.teamCombatPower>target*context.livingPlayers*2)return result;
    int w=context.currentWeapon;
    auto ordinary=[&](int gun){return exAmmoCompatible(a,gun)&&!EX_AMMO[gun].rare&&a.total[gun]<EX_AMMO[gun].cap;};
    if(!ordinary(w))w=ordinary(a.primary)?a.primary:W_M4;
    if(!ordinary(w))w=1;
    if(!ordinary(w))return result;
    constexpr int portions[MODERN_WEAPON_COUNT]={30,0,0,0,4,0,40,30,7,0,0,0,0};
    result.weapon=w;result.amount=std::min(portions[w],EX_AMMO[w].cap-a.total[w]);
    result.urgency=empty?2.f:1.f-power/target;
    return result;
}
std::vector<ExAmmoDrop> exAmmoRollLoot(ExAmmoAccount& a,const ExLootRules& rules,ExLootContext context,unsigned& random) {
    std::vector<ExAmmoDrop> drops;
    if(!a.ready||context<0||context>=EX_LOOT_CONTEXT_COUNT)return drops;
    unsigned selected=0;
    auto eligible=[&](int w) {
        return !(selected&(1u<<w))&&exAmmoCompatible(a,w)&&rules.weapon[w].weight[context]>0&&
               rules.weapon[w].minimum>0&&rules.weapon[w].maximum>=rules.weapon[w].minimum&&
               ammoGrantRoom(a,rules,w)>0&&(context!=EX_LOOT_SUPPORT||!EX_AMMO[w].rare);
    };
    auto choose=[&](bool ordinaryOnly) {
        unsigned candidates=0;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(eligible(w)&&(!ordinaryOnly||!EX_AMMO[w].rare))candidates|=1u<<w;
        if(!candidates)return -1;
        // Every enabled compatible type becomes usable before repeats consume the finite caches.
        unsigned unseen=candidates&~a.discovered;
        if(unseen)candidates=unseen;
        else if(candidates&~a.lootBag)candidates&=~a.lootBag;
        else a.lootBag&=~candidates;
        float sum=0;float weights[MODERN_WEAPON_COUNT]={};
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(candidates&(1u<<w)) {
            float missing=1-clampf(float(a.total[w])/std::max(1,EX_AMMO[w].cap),0,1);
            weights[w]=rules.weapon[w].weight[context]*(1+missing*2);sum+=weights[w];
        }
        float roll=ammoRoll(random)*sum;int last=-1;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(weights[w]>0){last=w;if(roll<weights[w])return w;roll-=weights[w];}
        return last;
    };
    int count=context==EX_LOOT_SUPPORT?1:clampInt(rules.draws[context],2,3);
    for(int slot=0;slot<count;slot++) {
        int w=-1;
        if(slot==0) {
            // Keep one usable ordinary allocation without allowing the primary to monopolize loot.
            int primary=a.primary>=0&&a.primary<STANDARD_WEAPON_COUNT?a.primary:W_M4;
            int preferred=EX_AMMO[primary].rare?W_M4:primary;
            if(context!=EX_LOOT_SUPPORT&&eligible(preferred)&&!EX_AMMO[preferred].rare)w=preferred;
            else w=choose(true);
        }
        if(w<0)w=choose(false);
        if(w<0)break;
        const auto& r=rules.weapon[w];
        int amount=r.minimum+(int)(ammoRoll(random)*(r.maximum-r.minimum+1));
        amount=std::min(amount,ammoGrantRoom(a,rules,w));
        if(amount<=0)continue;
        selected|=1u<<w;a.lootBag|=1u<<w;drops.push_back({w,amount});
    }
    return drops;
}
void exAmmoIssue(ExAmmoAccount& a,int primary,int special) {
    a=ExAmmoAccount(); a.ready=true;
    a.primary=primary>=0&&primary<STANDARD_WEAPON_COUNT&&primary!=W_KATANA&&!isRemovedWeapon(primary)?primary:W_M4;
    a.special=special>=W_SPECTRE&&special<MODERN_WEAPON_COUNT?special:W_SPECTRE;
    // The G22 is retired: the DEAGLE .50 (9) is the issued sidearm.
    for(int w:{a.primary,(int)W_DEAGLE,a.special})a.total[w]=EX_AMMO[w].loaded+EX_AMMO[w].reserve;
    if(EX_AMMO[a.primary].rare)a.total[W_M4]=EX_AMMO[W_M4].loaded+EX_AMMO[W_M4].reserve; // rare primary needs a sustainable fallback
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(a.total[w]>0)a.discovered|=1u<<w;
}
bool exAmmoReport(ExAmmoAccount& a,int seq,int ack,const std::array<int,MODERN_WEAPON_COUNT>& totals) {
    if(!a.ready||seq<=a.seq||ack!=a.grant)return false;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(totals[w]<0||totals[w]>a.total[w])return false;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)a.spent+=a.total[w]-totals[w];
    a.total=totals;a.seq=seq;a.reportAge=0;return true;
}
bool exAmmoNeedy(const ExAmmoAccount& a,int stage,int kills) {
    if(!a.ready||stage<1||kills<2||a.spent<30)return false;
    // Switching to an empty rare weapon cannot request more ammunition.
    float ordinary=0;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(!EX_AMMO[w].rare)
        ordinary+=float(a.total[w])/std::max(1,EX_AMMO[w].pickup);
    return ordinary < (stage>=3?1.1f:.8f);
}
static std::string ammoGrantLine(int epoch,int id,const ExAmmoAccount& cumulative) {
    std::string line="XG "+std::to_string(epoch)+" "+std::to_string(id);
    for(int n:cumulative.total)line+=" "+std::to_string(n);
    return line;
}
void Game::extractionAmmoReset() {
    exAmmo=ExAmmoState();exAmmo.random=(unsigned)ex.epoch^0x58414d4du;
    exAmmo.rules=exAmmoDefaultLootRules();
    if(!net.active()||net.isHost()) {
        std::ifstream file("assets/extraction/ammo_loot.cfg");if(!file)file.open("../assets/extraction/ammo_loot.cfg");
        std::string line;while(std::getline(file,line))exAmmoLootConfigLine(exAmmo.rules,line);
    }
    ExAmmoAccount a;exAmmoIssue(a,curWeapon,signatureWeapon(g_set.skin));
    exAmmo.primary=a.primary;exAmmo.special=a.special;curWeapon=a.primary;
    for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
        weapons[w].mag=std::min(a.total[w],EX_AMMO[w].loaded);
        weapons[w].reserve=a.total[w]-weapons[w].mag;
        weapons[w].grip=false; weapons[w].suppressor=false;
        if(weapons[w].armoryConfigured) {
            auto& config=weapons[w].configuration;
            const auto stickers=config.stickers;
            config=armory::fromLegacy(w,weapons[w].optic,false,false,config.skin,config.charm);
            config.stickers=stickers; // Extraction retains appearance and sights, with its own fixed ammunition budget.
        }
    }
    exAmmo.accounts[net.active()?net.myId():1]=a;
    g_upgLocal=UpgLevels();activePowerups.clear();
}
void Game::extractionAmmoGrant(int pid,int weapon,int amount,bool emergency) {
    auto it=exAmmo.accounts.find(pid);
    if(it==exAmmo.accounts.end()||!it->second.ready||weapon<0||weapon>=MODERN_WEAPON_COUNT||amount<=0)return;
    auto& a=it->second;
    int n=emergency?exAmmoApplyEmergencyGrant(a,exAmmo.rules,weapon,amount):exAmmoApplyGrant(a,exAmmo.rules,weapon,amount);
    if(!n)return;
    auto& cumulative=exAmmo.accounts[-pid];cumulative.total[weapon]+=n;cumulative.seq=a.seq;
    if(!net.active()||pid==net.myId()) {
        weapons[weapon].reserve+=n;exAmmo.ack=a.grant;
        addFeed("+"+std::to_string(n)+" ROUNDS / "+WEAPONS[weapon].name,{.8f,.85f,.5f});
    } else net.sendToPlayer(pid,ammoGrantLine(ex.epoch,a.grant,cumulative));
}
void Game::extractionAmmoLine(const std::string& line) {
    std::istringstream in(line);std::string tag;int epoch;in>>tag>>epoch;
    if(!in||epoch!=ex.epoch||!exReceived)return;
    if(tag=="XG") {
        int id;if(!(in>>id)||id<=exAmmo.ack)return;
        std::array<int,MODERN_WEAPON_COUNT> granted{};auto& received=exAmmo.accounts[0].total;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(!(in>>granted[w])||granted[w]<received[w]||granted[w]>4096||
            (granted[w]>0&&(WEAPONS[w].kind==1||(w>=STANDARD_WEAPON_COUNT&&w!=exAmmo.special))))return;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
            int n=granted[w]-received[w];
            if(n>0) {
                int accepted=std::max(0,std::min(n,EX_AMMO[w].cap-weapons[w].mag-weapons[w].reserve));
                weapons[w].reserve+=accepted;
                if(accepted>0)addFeed("+"+std::to_string(accepted)+" ROUNDS / "+WEAPONS[w].name,{.8f,.85f,.5f});
            }
        }
        received=granted;exAmmo.ack=id;
    } else if(tag=="XS") {
        int grant,seq;if(!(in>>grant>>seq)||grant!=exAmmo.ack)return;
        std::array<int,MODERN_WEAPON_COUNT> corrected{};
        for(int& t:corrected)if(!(in>>t)||t<0||t>600)return;
        for(int w=0;w<MODERN_WEAPON_COUNT;w++) {
            int t=std::min(corrected[w],weapons[w].mag+weapons[w].reserve);
            weapons[w].mag=std::min(weapons[w].mag,t);weapons[w].reserve=t-weapons[w].mag;
        }
    } else if(tag=="XC") {
        ExSupply c;int on;
        if(!(in>>c.id>>c.weapon>>c.amount>>c.pos.x>>c.pos.z>>on)||c.id<1||c.id>8+EX_EMERGENCY_MAX||c.weapon<0||c.weapon>=MODERN_WEAPON_COUNT||WEAPONS[c.weapon].kind==1||c.amount<1||c.amount>EX_AMMO[c.weapon].pickup||!std::isfinite(c.pos.x)||!std::isfinite(c.pos.z)||std::fabs(c.pos.x)>46||c.pos.z>40||c.pos.z< -350||(on!=0&&on!=1))return;
        // Extended snapshots keep the legacy prefix, so stored test/replay fixtures
        // can still describe ordinary caches. Emergency caches require the suffix.
        in>>std::ws;
        if(!in.eof()) {
            int emergency;
            if(!(in>>c.pos.y>>emergency>>c.claimant)||!std::isfinite(c.pos.y)||c.pos.y< -10||c.pos.y>20||(emergency!=0&&emergency!=1)||c.claimant<0)return;
            c.emergency=emergency!=0;
            std::string extra;if(in>>extra)return;
        }
        if(c.emergency&&(c.id<=8||EX_AMMO[c.weapon].rare||c.claimant<=0))return;
        if(!c.emergency&&(c.id>8||c.claimant!=0))return;
        c.active=on!=0;
        for(auto& old:exAmmo.supplies)if(old.id==c.id) { if(!old.active)return;old=c;return; }
        exAmmo.supplies.push_back(c);
    }
}
void Game::extractionAmmoUpdate(float dt) {
    if(gameMode!=MODE_EXTRACTION||!exReceived)return;
    exAmmo.cooldown=std::max(0.f,exAmmo.cooldown-dt);
    exAmmo.emergencyCooldown=std::max(0.f,exAmmo.emergencyCooldown-dt);
    bool authority=!net.active()||net.isHost();
    int local=net.active()?net.myId():1;
    std::array<int,MODERN_WEAPON_COUNT> totals{};
    for(int w=0;w<MODERN_WEAPON_COUNT;w++)totals[w]=weapons[w].mag+weapons[w].reserve;
    if(!authority) {
        exAmmo.reportT-=dt;
        if(exAmmo.reportT<=0) {
            std::string s="MI A "+std::to_string(ex.epoch)+" "+std::to_string(++exAmmo.seq)+" "+std::to_string(exAmmo.ack)+" "+std::to_string(exAmmo.primary)+" "+std::to_string(exAmmo.special);
            for(int t:totals)s+=" "+std::to_string(t);
            net.sendModeInput(s);exAmmo.reportT=.25f;
        }return;
    }
    for(auto& pair:exAmmo.accounts)if(pair.first>0) {
        auto& a=pair.second;a.reportAge+=dt;a.pickupAge+=dt;
        a.shortageTime=exAmmoCombatPower(a)<400?std::min(60.f,a.shortageTime+dt):0;
    }
    exAmmoReport(exAmmo.accounts[local],++exAmmo.seq,exAmmo.ack,totals);
    for(auto& ev:net.evModeIn) {
        if(ev.line.rfind("MI A ",0)!=0)continue;
        std::istringstream in(ev.line.substr(5));int epoch,seq,ack,primary,special;
        std::array<int,MODERN_WEAPON_COUNT> t{};
        if(!(in>>epoch>>seq>>ack>>primary>>special)||epoch!=ex.epoch||primary<0||primary>=STANDARD_WEAPON_COUNT||primary==W_KATANA||special<W_SPECTRE||special>=MODERN_WEAPON_COUNT)continue;
        bool valid=true;for(int& n:t)if(!(in>>n))valid=false;
        auto* peer=net.findById(ev.player);
        if(!valid||!peer||special!=signatureWeapon(peer->skin))continue;
        auto& a=exAmmo.accounts[ev.player];
        if(!a.ready) { exAmmoIssue(a,primary,special);a.caches=ex.lootMask;a.bosses=ex.bosses; }
        if(!exAmmoReport(a,seq,ack,t)&&seq>a.seq&&ack==a.grant) {
            std::string correction="XS "+std::to_string(ex.epoch)+" "+std::to_string(a.grant)+" "+std::to_string(seq);
            for(int n:a.total)correction+=" "+std::to_string(n);
            net.sendToPlayer(ev.player,correction);
        }
    }
    auto team=extractionTeam();
    for(auto& p:team) {
        auto it=exAmmo.accounts.find(p.id);if(it==exAmmo.accounts.end())continue;
        auto& a=it->second;
        unsigned gained=ex.lootMask&~a.caches;a.caches|=ex.lootMask;
        if(p.alive)for(int i=0;i<10;i++)if(gained&(1u<<i)) {
            int k=EX_CACHES[i].kind;
            if(k==0||k==3)for(const auto& drop:exAmmoRollLoot(a,exAmmo.rules,k==3?EX_LOOT_ARMORY:EX_LOOT_CACHE,exAmmo.random))
                extractionAmmoGrant(p.id,drop.weapon,drop.amount);
        }
        unsigned bosses=(unsigned)clampInt(ex.bosses,0,3),previous=a.bosses;
        a.bosses=std::max(a.bosses,bosses);
        if(p.alive)for(unsigned milestone=previous;milestone<bosses;milestone++) {
            for(const auto& drop:exAmmoRollLoot(a,exAmmo.rules,EX_LOOT_BOSS,exAmmo.random))
                extractionAmmoGrant(p.id,drop.weapon,drop.amount);
        }
        if(p.alive&&p.use)for(auto& c:exAmmo.supplies)if(c.active&&length(p.pos-c.pos)<3&&p.pos.z>=ex.gate()&&lineOfSight(p.pos+Vec3(0,1,0),c.pos+Vec3(0,1,0))) {
            if(c.weapon<0||c.weapon>=MODERN_WEAPON_COUNT||c.amount<=0)continue;
            if(c.emergency) {
                if(c.claimant!=p.id||a.emergencyClaims>=exAmmo.rules.emergencyPerPlayer||EX_AMMO[c.weapon].rare||a.total[c.weapon]>=EX_AMMO[c.weapon].cap)continue;
            } else if(ammoGrantRoom(a,exAmmo.rules,c.weapon)<=0)continue;
            int granted=a.grant;extractionAmmoGrant(p.id,c.weapon,c.amount,c.emergency);
            if(a.grant==granted)continue;
            // The first successful host-side grant wins. Full, exhausted or incompatible
            // operators leave the supply available for another teammate.
            c.active=false;exAmmo.syncT=0;exAmmo.cooldown=90;
            if(c.emergency)exAmmo.emergencyCooldown=exAmmo.rules.emergencyCooldown;
        }
    }
    // Emergency relief is evaluated independently from the optional, hidden normal
    // support director. Exhausted finite loot, zero kills, or an unchanged stage
    // cannot prevent an empty operator from reaching an actual, visible pickup.
    exAmmo.emergencyT-=dt;
    if(exAmmo.emergencyT<=0&&!ex.result) {
        exAmmo.emergencyT=.5f;
        int living=0;float teamPower=0;
        for(const auto& p:team)if(p.alive) {
            living++;
            auto it=exAmmo.accounts.find(p.id);
            if(it!=exAmmo.accounts.end()&&it->second.reportAge<=2)teamPower+=exAmmoCombatPower(it->second);
        }
        const int teamLimit=exAmmoEmergencyTeamLimit(exAmmo.rules,std::max(living,ex.peakPlayers));
        auto reachable=[&](const Vec3& from,const Vec3& to) {
            if(to.x<bounds.minX+1||to.x>bounds.maxX-1||to.z<ex.gate()+.75f||to.z>bounds.maxZ-1||std::fabs(to.y-from.y)>1.1f||
               circleBlocked(to.x,to.z,to.y,.5f,1.8f,STEP_HEIGHT)||!lineOfSight(from+Vec3(0,1.4f,0),to+Vec3(0,.5f,0)))return false;
            if(nav.ready())return nav.los(from,to);
            int steps=std::max(1,(int)(length(to-from)/.4f));
            for(int i=1;i<=steps;i++) {Vec3 p=from+(to-from)*(float(i)/steps);if(circleBlocked(p.x,p.z,p.y,.45f,1.8f,STEP_HEIGHT))return false;}
            return true;
        };
        bool outstanding=false;
        for(auto& c:exAmmo.supplies)if(c.active&&c.emergency) {
            // A disconnected or eliminated claimant cannot strand the team's one
            // outstanding allocation. Transfer only to another eligible operator.
            bool present=false;
            for(const auto& p:team)if(p.id==c.claimant&&p.alive) {
                auto it=exAmmo.accounts.find(p.id);
                present=it!=exAmmo.accounts.end()&&it->second.emergencyClaims<exAmmo.rules.emergencyPerPlayer&&
                    exAmmoCombatPower(it->second)<600&&length(p.pos-c.pos)<=45;
            }
            if(!present) {
                int replacement=0;
                for(const auto& p:team)if(p.alive) {
                    auto it=exAmmo.accounts.find(p.id);
                    if(it!=exAmmo.accounts.end()&&it->second.reportAge<=2&&it->second.emergencyClaims<exAmmo.rules.emergencyPerPlayer&&
                       exAmmoCombatPower(it->second)<400&&exAmmoCompatible(it->second,c.weapon)&&reachable(p.pos,c.pos)){replacement=p.id;break;}
                }
                if(replacement)c.claimant=replacement;else c.active=false;
                exAmmo.syncT=0;
            }
            outstanding|=c.active;
        }
        if(!outstanding&&living>0&&exAmmo.emergencyCooldown<=0&&exAmmo.emergencyUsed<teamLimit) {
            int recipient=0;Vec3 recipientPos;float recipientYaw=0;ExSupplyDecision chosen;
            for(const auto& p:team)if(p.alive) {
                auto it=exAmmo.accounts.find(p.id);if(it==exAmmo.accounts.end())continue;auto& a=it->second;
                ExSupplyContext context;context.livingPlayers=living;context.teamCombatPower=teamPower;context.objectivesRemain=ex.stage<9;
                const NetPlayer* peer=net.active()?net.findById(p.id):nullptr;
                context.currentWeapon=p.id==local?curWeapon:(peer?peer->weapon:a.primary);
                for(const auto& e:enemies)if(e.alive&&e.creature>=0&&length(e.pos-p.pos)<65)
                    context.enemyHealth+=std::max(0.f,e.health)+std::max(0.f,e.exArmor);
                bool lootUsable=false;
                for(int w=0;w<MODERN_WEAPON_COUNT;w++)if(!EX_AMMO[w].rare&&ammoGrantRoom(a,exAmmo.rules,w)>0&&
                    (exAmmo.rules.weapon[w].weight[EX_LOOT_CACHE]>0||exAmmo.rules.weapon[w].weight[EX_LOOT_ARMORY]>0))lootUsable=true;
                if(lootUsable)for(int i=0;i<10;i++)if(!(ex.lootMask&(1u<<i))&&(EX_CACHES[i].kind==0||EX_CACHES[i].kind==3)) {
                    Vec3 approach=EX_CACHES[i].pos+Vec3(0,0,2.2f);
                    if(length(approach-p.pos)<13&&reachable(p.pos,approach))context.nearbyLoot=true;
                }
                for(const auto& c:exAmmo.supplies)if(c.active&&!c.emergency&&ammoGrantRoom(a,exAmmo.rules,c.weapon)>0&&length(c.pos-p.pos)<13&&reachable(p.pos,c.pos))context.nearbyLoot=true;
                auto decision=exAmmoAssistance(a,exAmmo.rules,context);
                if(decision.amount>0&&a.shortageTime>=exAmmo.rules.emergencyDwell&&
                   (decision.urgency>chosen.urgency||(decision.urgency==chosen.urgency&&recipient&&a.emergencyClaims<exAmmo.accounts[recipient].emergencyClaims))) {
                    recipient=p.id;recipientPos=p.pos;recipientYaw=p.id==local?player.yaw:(peer?peer->yaw:0);chosen=decision;
                }
            }
            if(recipient) {
                Vec3 placement;bool found=false;
                // Prefer the operator's forward hemisphere, then search a close ring.
                // Every candidate is visible and walkable on the current side of the gate.
                for(float radius:{5.f,3.5f,7.f}) {
                    for(int i=0;i<16&&!found;i++) {
                        float angle=recipientYaw+(i%2?1.f:-1.f)*((i+1)/2)*.39269908f;
                        Vec3 candidate=recipientPos+Vec3(-std::sin(angle)*radius,0,-std::cos(angle)*radius);
                        candidate.y=groundHeightAt(candidate.x,candidate.z,.5f,recipientPos.y);
                        if(!reachable(recipientPos,candidate))continue;
                        bool dangerous=false;for(const auto& e:enemies)if(e.alive&&length(e.pos-candidate)<2.5f)dangerous=true;
                        for(const auto& h:exHazards)if(h.life>0&&h.damage>0&&length(h.pos-candidate)<h.radius+.8f)dangerous=true;
                        if(!dangerous){placement=candidate;found=true;}
                    }
                    if(found)break;
                }
                if(found) {
                    ExSupply c;c.id=8+(++exAmmo.emergencyUsed);c.weapon=chosen.weapon;c.amount=chosen.amount;c.pos=placement;c.emergency=true;c.claimant=recipient;
                    exAmmo.supplies.push_back(c);exAmmo.syncT=0;exAmmo.accounts[recipient].shortageTime=0;
                    addFeed("ECHO: EMERGENCY AMMUNITION NEARBY. COLLECT THE MARKED SUPPLY.",{.72f,.9f,.55f});
                    logLine("[extractionammo] emergency id=%d claimant=%d weapon=%d rounds=%d at=(%.2f,%.2f,%.2f) team=%d/%d",c.id,c.claimant,c.weapon,c.amount,c.pos.x,c.pos.y,c.pos.z,exAmmo.emergencyUsed,teamLimit);
                }
            }
        }
    }
    exAmmo.rollT-=dt;
    if(exAmmo.rollT<=0&&!ex.result) {
        exAmmo.rollT=20+ammoRoll(exAmmo.random)*20;
        bool active=false;for(auto& c:exAmmo.supplies)active|=c.active;
        if(!active&&exAmmo.used<8&&ex.stage!=exAmmo.lastStage&&ex.slain>=exAmmo.lastKills+2&&exAmmo.cooldown<=0) {
            for(auto& p:team) {
                auto it=exAmmo.accounts.find(p.id);if(!p.alive||it==exAmmo.accounts.end()||!exAmmoNeedy(it->second,ex.stage,ex.slain))continue;
                if(ammoRoll(exAmmo.random)>(ex.bossStarted&&!ex.bossDefeated?.65f:.40f))break;
                int start=(int)(ammoRoll(exAmmo.random)*10);
                for(int n=0;n<10;n++) {
                    Vec3 pos=EX_CACHES[(start+n)%10].pos+Vec3(0,0,2.5f);
                    float d=length(pos-p.pos);if(pos.z<ex.gate()+2||d<12||d>55||circleBlocked(pos.x,pos.z,pos.y,.5f,1,STEP_HEIGHT))continue;
                    bool seen=false;for(auto& pl:team)if(pl.alive&&lineOfSight(pl.pos+Vec3(0,1.7f,0),pos+Vec3(0,.4f,0)))seen=true;
                    if(seen)continue;
                    auto loot=exAmmoRollLoot(it->second,exAmmo.rules,EX_LOOT_SUPPORT,exAmmo.random);
                    if(loot.empty())break;
                    ExSupply c;c.id=++exAmmo.used;c.weapon=loot[0].weapon;c.amount=loot[0].amount;c.pos=pos;
                    exAmmo.supplies.push_back(c);exAmmo.lastStage=ex.stage;exAmmo.lastKills=ex.slain;exAmmo.cooldown=90;exAmmo.syncT=0;
                    addFeed("ECHO: CHECK THE SIDE ROOMS FOR ABANDONED SUPPLIES.",{.65f,.8f,.72f});break;
                }break;
            }
        }
    }
    exAmmo.syncT-=dt;
    if(net.active()&&exAmmo.syncT<=0) {
        for(auto& c:exAmmo.supplies)net.sendExtraction("XC "+std::to_string(ex.epoch)+" "+std::to_string(c.id)+" "+std::to_string(c.weapon)+" "+std::to_string(c.amount)+" "+std::to_string(c.pos.x)+" "+std::to_string(c.pos.z)+" "+std::to_string(c.active?1:0)+" "+std::to_string(c.pos.y)+" "+std::to_string(c.emergency?1:0)+" "+std::to_string(c.claimant),false);
        for(auto& p:team)if(p.id!=local) {
            auto it=exAmmo.accounts.find(p.id);
            if(it!=exAmmo.accounts.end()&&it->second.grant>0&&it->second.seq<=exAmmo.accounts[-p.id].seq)
                net.sendToPlayer(p.id,ammoGrantLine(ex.epoch,it->second.grant,exAmmo.accounts[-p.id]));
        }
        exAmmo.syncT=.5f;
    }
}
