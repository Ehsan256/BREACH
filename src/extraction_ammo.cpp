#include "game.h"
#include <sstream>
#include <algorithm>
#include <cmath>

const ExAmmoProfile EX_AMMO[14]={
    {30,60,120,45,false}, {15,30,60,15,false}, {50,0,100,40,true},
    {3,2,6,2,true}, {0,0,0,0,true}, {6,6,18,6,false}, {1,1,2,1,true},
    {40,60,140,50,false}, {30,45,105,40,false}, {7,14,28,7,false},
    {12,0,30,8,true}, {25,0,60,18,true}, {4,0,8,3,true}, {2,0,4,1,true}
};
void exAmmoIssue(ExAmmoAccount& a,int primary,int special) {
    a=ExAmmoAccount(); a.ready=true;
    a.primary=primary>=0&&primary<10&&primary!=4?primary:0;
    a.special=special>=10&&special<14?special:10;
    for(int w:{a.primary,1,a.special})a.total[w]=EX_AMMO[w].loaded+EX_AMMO[w].reserve;
    if(EX_AMMO[a.primary].rare)a.total[0]=EX_AMMO[0].loaded+EX_AMMO[0].reserve; // rare primary needs a sustainable fallback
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
static float ammoRoll(unsigned& s) { s=s*1664525u+1013904223u; return float(s>>8)/16777216.f; }
void Game::extractionAmmoReset() {
    exAmmo=ExAmmoState();exAmmo.random=(unsigned)ex.epoch^0x58414d4du;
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
    // Reserve cap is conservative even while a remote magazine is partly empty.
    int n=std::max(0,std::min(amount,EX_AMMO[weapon].cap-a.total[weapon]));
    if(!n)return;
    a.total[weapon]+=n;a.grant++;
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
        for(int w=0;w<14;w++)if(!(in>>granted[w])||granted[w]<received[w]||granted[w]>4096)return;
        for(int w=0;w<14;w++) {
            int n=granted[w]-received[w];
            if(n>0) {weapons[w].reserve=std::min(EX_AMMO[w].cap,weapons[w].reserve+n);addFeed("+"+std::to_string(n)+" ROUNDS / "+WEAPONS[w].name,{.8f,.85f,.5f});}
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
        if(!(in>>c.id>>c.weapon>>c.amount>>c.pos.x>>c.pos.z>>on)||c.id<1||c.id>8||c.weapon<0||c.weapon>=14||EX_AMMO[c.weapon].rare||c.amount<1||c.amount>60||!std::isfinite(c.pos.x)||!std::isfinite(c.pos.z)||std::fabs(c.pos.x)>40||c.pos.z>30||c.pos.z< -350||(on!=0&&on!=1))return;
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
        unsigned gained=ex.lootMask&~a.caches;a.caches=ex.lootMask;
        if(p.alive)for(int i=0;i<10;i++)if(gained&(1u<<i)) {
            int k=EX_CACHES[i].kind;
            if(k==0||k==3) {
                int w=EX_AMMO[a.primary].rare?0:a.primary;
                extractionAmmoGrant(p.id,w,EX_AMMO[w].pickup*(k==3?2:1));
                if(w!=1)extractionAmmoGrant(p.id,1,15);
                if(k==3) {extractionAmmoGrant(p.id,a.special,EX_AMMO[a.special].pickup);if(EX_AMMO[a.primary].rare)extractionAmmoGrant(p.id,a.primary,EX_AMMO[a.primary].pickup);}
            }
        }
        if(a.bosses<(unsigned)ex.bosses) {
            a.bosses=ex.bosses;
            if(p.alive){int w=EX_AMMO[a.primary].rare?0:a.primary;extractionAmmoGrant(p.id,w,EX_AMMO[w].pickup);}
        }
        if(p.alive&&p.use)for(auto& c:exAmmo.supplies)if(c.active&&length(p.pos-c.pos)<3&&p.pos.z>=ex.gate()&&lineOfSight(p.pos+Vec3(0,1,0),c.pos+Vec3(0,1,0))) {
            if(a.total[c.weapon]>=EX_AMMO[c.weapon].cap)continue;
            c.active=false;extractionAmmoGrant(p.id,c.weapon,c.amount);exAmmo.syncT=0;exAmmo.cooldown=90;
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
                    int w=EX_AMMO[it->second.primary].rare?0:it->second.primary;
                    ExSupply c;c.id=++exAmmo.used;c.weapon=w;c.amount=std::max(1,(int)(EX_AMMO[w].pickup*(.7f+ammoRoll(exAmmo.random)*.3f)));c.pos=pos;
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
