#include "game.h"
#include <sstream>
#include <fstream>
#include <algorithm>
#include <cmath>

const ExAmmoProfile EX_AMMO[14]={
    {30,60,120,45,false}, {15,30,60,15,false}, {50,0,100,40,true},
    {3,2,6,2,true}, {0,0,0,0,true}, {6,6,18,6,false}, {1,1,2,1,true},
    {40,60,140,50,false}, {30,45,105,40,false}, {7,14,28,7,false},
    {12,0,30,8,true}, {25,0,60,18,true}, {4,0,8,3,true}, {2,0,4,1,true}
};
static_assert(WEAPON_COUNT==14,"Update Extraction ammunition tables when the weapon registry changes");
static float ammoRoll(unsigned& s) { s=s*1664525u+1013904223u; return float(s>>8)/16777216.f; }
bool exAmmoCompatible(const ExAmmoAccount& a,int weapon) {
    return weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind!=1&&
           (weapon<STANDARD_WEAPON_COUNT||weapon==a.special);
}
ExLootRules exAmmoDefaultLootRules() {
    ExLootRules rules;
    // min/max rounds, total loot budget, then cache / armory / boss / support weights.
    // The initial issue is separate; none of these budgets regenerate with time or kills.
    rules.weapon={{
        {30,45,320,{{12,8,10,16}}}, {10,15,100,{{9,5,5,12}}},
        {24,40,120,{{2,8,8,0}}}, {1,2,10,{{3,9,8,0}}}, {0,0,0,{{0,0,0,0}}},
        {3,6,30,{{8,8,8,10}}}, {1,1,4,{{2,9,9,0}}},
        {34,50,360,{{12,8,10,16}}}, {26,40,280,{{11,8,10,15}}},
        {4,7,40,{{7,7,6,8}}}, {5,8,40,{{3,10,10,0}}},
        {12,18,80,{{3,10,10,0}}}, {2,3,12,{{3,10,10,0}}}, {1,1,6,{{3,10,10,0}}}
    }};
    return rules;
}
bool exAmmoLootConfigLine(ExLootRules& rules,const std::string& line) {
    std::istringstream in(line);std::string kind;if(!(in>>kind)||kind[0]=='#')return false;
    if(kind=="weapon") {
        int w;ExLootRule r;
        if(!(in>>w>>r.minimum>>r.maximum>>r.budget)||w<0||w>=WEAPON_COUNT||WEAPONS[w].kind==1)return false;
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
    a.total[weapon]+=n;a.granted[weapon]+=n;a.discovered|=1u<<weapon;a.grant++;
    return n;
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
        for(int w=0;w<WEAPON_COUNT;w++)if(eligible(w)&&(!ordinaryOnly||!EX_AMMO[w].rare))candidates|=1u<<w;
        if(!candidates)return -1;
        // Every enabled compatible type becomes usable before repeats consume the finite caches.
        unsigned unseen=candidates&~a.discovered;
        if(unseen)candidates=unseen;
        else if(candidates&~a.lootBag)candidates&=~a.lootBag;
        else a.lootBag&=~candidates;
        float sum=0;float weights[WEAPON_COUNT]={};
        for(int w=0;w<WEAPON_COUNT;w++)if(candidates&(1u<<w)) {
            float missing=1-clampf(float(a.total[w])/std::max(1,EX_AMMO[w].cap),0,1);
            weights[w]=rules.weapon[w].weight[context]*(1+missing*2);sum+=weights[w];
        }
        float roll=ammoRoll(random)*sum;int last=-1;
        for(int w=0;w<WEAPON_COUNT;w++)if(weights[w]>0){last=w;if(roll<weights[w])return w;roll-=weights[w];}
        return last;
    };
    int count=context==EX_LOOT_SUPPORT?1:clampInt(rules.draws[context],2,3);
    for(int slot=0;slot<count;slot++) {
        int w=-1;
        if(slot==0) {
            // Keep one usable ordinary allocation without allowing the primary to monopolize loot.
            int primary=a.primary>=0&&a.primary<STANDARD_WEAPON_COUNT?a.primary:0;
            int preferred=EX_AMMO[primary].rare?0:primary;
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
    a.primary=primary>=0&&primary<10&&primary!=4?primary:0;
    a.special=special>=10&&special<14?special:10;
    for(int w:{a.primary,1,a.special})a.total[w]=EX_AMMO[w].loaded+EX_AMMO[w].reserve;
    if(EX_AMMO[a.primary].rare)a.total[0]=EX_AMMO[0].loaded+EX_AMMO[0].reserve; // rare primary needs a sustainable fallback
    for(int w=0;w<WEAPON_COUNT;w++)if(a.total[w]>0)a.discovered|=1u<<w;
}
bool exAmmoReport(ExAmmoAccount& a,int seq,int ack,const std::array<int,14>& totals) {
    if(!a.ready||seq<=a.seq||ack!=a.grant)return false;
    for(int w=0;w<14;w++)if(totals[w]<0||totals[w]>a.total[w])return false;
    for(int w=0;w<14;w++)a.spent+=a.total[w]-totals[w];
    a.total=totals;a.seq=seq;return true;
}
bool exAmmoNeedy(const ExAmmoAccount& a,int stage,int kills) {
    if(!a.ready||stage<1||kills<2||a.spent<30)return false;
    // Switching to an empty rare weapon cannot request more ammunition.
    float ordinary=0;
    for(int w=0;w<14;w++)if(!EX_AMMO[w].rare)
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
    for(int w=0;w<WEAPON_COUNT;w++) {
        weapons[w].mag=std::min(a.total[w],EX_AMMO[w].loaded);
        weapons[w].reserve=a.total[w]-weapons[w].mag;
        weapons[w].grip=false; weapons[w].suppressor=false;
    }
    exAmmo.accounts[net.active()?net.myId():1]=a;
    g_upgLocal=UpgLevels();activePowerups.clear();
}
void Game::extractionAmmoGrant(int pid,int weapon,int amount) {
    auto it=exAmmo.accounts.find(pid);
    if(it==exAmmo.accounts.end()||!it->second.ready||weapon<0||weapon>=14||amount<=0)return;
    auto& a=it->second;
    int n=exAmmoApplyGrant(a,exAmmo.rules,weapon,amount);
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
        std::array<int,14> granted{};auto& received=exAmmo.accounts[0].total;
        for(int w=0;w<14;w++)if(!(in>>granted[w])||granted[w]<received[w]||granted[w]>4096||
            (granted[w]>0&&(WEAPONS[w].kind==1||(w>=STANDARD_WEAPON_COUNT&&w!=exAmmo.special))))return;
        for(int w=0;w<14;w++) {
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
        std::array<int,14> corrected{};
        for(int& t:corrected)if(!(in>>t)||t<0||t>600)return;
        for(int w=0;w<14;w++) {
            int t=std::min(corrected[w],weapons[w].mag+weapons[w].reserve);
            weapons[w].mag=std::min(weapons[w].mag,t);weapons[w].reserve=t-weapons[w].mag;
        }
    } else if(tag=="XC") {
        ExSupply c;int on;
        if(!(in>>c.id>>c.weapon>>c.amount>>c.pos.x>>c.pos.z>>on)||c.id<1||c.id>8||c.weapon<0||c.weapon>=14||WEAPONS[c.weapon].kind==1||c.amount<1||c.amount>EX_AMMO[c.weapon].pickup||!std::isfinite(c.pos.x)||!std::isfinite(c.pos.z)||std::fabs(c.pos.x)>40||c.pos.z>30||c.pos.z< -350||(on!=0&&on!=1))return;
        c.active=on!=0;
        for(auto& old:exAmmo.supplies)if(old.id==c.id) { if(!old.active)return;old=c;return; }
        exAmmo.supplies.push_back(c);
    }
}
void Game::extractionAmmoUpdate(float dt) {
    if(gameMode!=MODE_EXTRACTION||!exReceived)return;
    exAmmo.cooldown=std::max(0.f,exAmmo.cooldown-dt);
    bool authority=!net.active()||net.isHost();
    int local=net.active()?net.myId():1;
    std::array<int,14> totals{};
    for(int w=0;w<14;w++)totals[w]=weapons[w].mag+weapons[w].reserve;
    if(!authority) {
        exAmmo.reportT-=dt;
        if(exAmmo.reportT<=0) {
            std::string s="MI A "+std::to_string(ex.epoch)+" "+std::to_string(++exAmmo.seq)+" "+std::to_string(exAmmo.ack)+" "+std::to_string(exAmmo.primary)+" "+std::to_string(exAmmo.special);
            for(int t:totals)s+=" "+std::to_string(t);
            net.sendModeInput(s);exAmmo.reportT=.25f;
        }return;
    }
    exAmmoReport(exAmmo.accounts[local],++exAmmo.seq,exAmmo.ack,totals);
    for(auto& ev:net.evModeIn) {
        if(ev.line.rfind("MI A ",0)!=0)continue;
        std::istringstream in(ev.line.substr(5));int epoch,seq,ack,primary,special;
        std::array<int,14> t{};
        if(!(in>>epoch>>seq>>ack>>primary>>special)||epoch!=ex.epoch||primary<0||primary>=10||primary==4||special<10||special>=14)continue;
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
            if(c.weapon<0||c.weapon>=WEAPON_COUNT||c.amount<=0||ammoGrantRoom(a,exAmmo.rules,c.weapon)<=0)continue;
            int granted=a.grant;extractionAmmoGrant(p.id,c.weapon,c.amount);
            if(a.grant==granted)continue;
            // The first successful host-side grant wins. Full, exhausted or incompatible
            // operators leave the supply available for another teammate.
            c.active=false;exAmmo.syncT=0;exAmmo.cooldown=90;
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
        for(auto& c:exAmmo.supplies)net.sendExtraction("XC "+std::to_string(ex.epoch)+" "+std::to_string(c.id)+" "+std::to_string(c.weapon)+" "+std::to_string(c.amount)+" "+std::to_string(c.pos.x)+" "+std::to_string(c.pos.z)+" "+std::to_string(c.active?1:0),false);
        for(auto& p:team)if(p.id!=local) {
            auto it=exAmmo.accounts.find(p.id);
            if(it!=exAmmo.accounts.end()&&it->second.grant>0&&it->second.seq<=exAmmo.accounts[-p.id].seq)
                net.sendToPlayer(p.id,ammoGrantLine(ex.epoch,it->second.grant,exAmmo.accounts[-p.id]));
        }
        exAmmo.syncT=.5f;
    }
}
