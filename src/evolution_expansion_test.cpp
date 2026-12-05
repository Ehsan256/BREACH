#include "game.h"
#include "arsenal_model.h"
#include "models_arsenal.h"
#include "weapon_handling.h"
#include "weapon_presentation.h"
#include "progression.h"
#include <set>
#include <array>
#include <cmath>
#include <sstream>

int runEvolutionExpansionTests(){
    int pass=0,fail=0;
    auto check=[&](bool ok,const char* name){logLine("[expansion-test] %s %s",ok?"PASS":"FAIL",name);ok?++pass:++fail;};
    check(WEAPON_COUNT==97&&W_EXP_FUSEBOX==96&&ARSENAL_AUTHORED_COUNT==70,"20 append-only weapons preserve the original IDs");
    check(WEAPONS[W_ARSENAL_SP_01].damage==640.f*5&&weaponLauncherProfile(W_ARSENAL_SP_01).damage==3200.f,"Javelin base and authoritative projectile damage are fivefold");
    check(weaponLauncherProfile(W_ARSENAL_SP_01).selfDamage==65.f*5,"Javelin human and self-blast damage budgets are also fivefold");
    check(weaponLauncherProfile(W_ARSENAL_SP_01).radius==8&&WEAPONS[W_ARSENAL_SP_01].rpm==30,"Javelin blast radius and cadence remain unchanged");
    std::array<int,20> seen{};bool rotations=true;
    for(int count:{20,30,40})for(unsigned seed=1;seed<=256;seed++){
        for(int round=0;round<2;round++){
            std::set<int> unique;
            for(int i=0;i<count;i++){int w=pvpEvolutionWeapon(round*count+i,seed,count);rotations&=w>=0&&w<WEAPON_COUNT&&w!=W_KATANA&&unique.insert(w).second;
                if(isExpansionWeapon(w))seen[w-W_EXP_HARRIER]++;
            }
        }
        rotations&=pvpEvolutionWeapon(count*2,seed,count)==4;
    }
    check(rotations,"20/30/40-gun rotations contain valid unique guns and end with Katana");
    bool coverage=true;for(int count:seen)coverage&=count>100;
    check(coverage,"every new gun appears across deterministic random baskets");
    std::array<int,WEAPON_COUNT> basketFrequency{};
    for(unsigned seed=1;seed<=4096;seed++)for(int stage=0;stage<20;stage++)++basketFrequency[pvpEvolutionWeapon(stage,seed,20)];
    const float expected=4096.f*20/(WEAPON_COUNT-1);bool balanced=true;
    for(int w=0;w<WEAPON_COUNT;w++)if(w!=W_KATANA)balanced&=basketFrequency[w]>expected*.75f&&basketFrequency[w]<expected*1.25f;
    check(balanced,"4096 short baskets do not systematically favor older weapon IDs");
    std::set<std::string> codes;
    for(int w=W_EXP_HARRIER;w<=W_EXP_FUSEBOX;w++){
        const auto& d=WEAPONS[w];const auto* meta=armory::weaponMeta(w);const auto& geometry=arsenalGeometry(arsenalWeaponSpec(w));
        bool ok=meta&&meta->collection==armory::EVOLUTION_COLLECTION&&d.magSize>0&&d.rpm>=28&&d.rpm<=1100&&d.reloadTime>=1.8f&&d.reloadTime<=5.5f&&codes.insert(geometry.code).second;
        logLine("[expansion-test] weapon=%d name=%s",w,d.name);
        check(ok,"authored identity, category and bounded combat stats");
        for(bool empty:{false,true}){
            WeaponState state;state.mag=empty?0:std::max(1,d.magSize/2);state.reserve=200;
            if(state.mag>=d.magSize)state.mag=0;
            const int total=state.mag+state.reserve;
            bool started=reloadStart(state,w)!=0;
            for(int i=0;i<2400&&state.rl.phase!=RP_NONE;i++)reloadAdvance(state,w,1.f/120.f);
            check(started&&state.rl.phase==RP_NONE&&state.mag==d.magSize&&state.mag+state.reserve==total,"reload finishes and commits ammunition exactly once");
        }
        WeaponState cancel;cancel.mag=0;cancel.reserve=200;reloadStart(cancel,w);reloadAdvance(cancel,w,.04f);reloadCancel(cancel);
        check(cancel.mag==0&&cancel.reserve==200,"cancel before loading does not create ammunition");
        bool finite=true,moves=false;const Vec3 restingHand=worldWeaponPose(w,WeaponPresentation{}).left;
        for(int phase=RP_MAG_OUT;phase<=RP_RETURN;phase++)for(int u:{0,250,500,750,1000}){
            WeaponPresentation p;p.flags=WP_RELOAD|WP_EMPTY;p.phase=phase;p.phaseU=u;
            const auto pose=worldWeaponPose(w,p);
            for(const auto* matrix:{&pose.gun,&pose.magazine,&pose.action})for(float v:matrix->m)finite&=std::isfinite(v);
            moves|=length2(pose.left-restingHand)>.0001f;
        }
        check(finite&&moves,"shared first/third-person reload poses remain finite and animate the loading hand");
        check(weaponStockOptic(w)>=OPT_IRON&&weaponStockOptic(w)<OPT_COUNT&&weaponAdsSettleTime(w)>0&&sprintFireDelay(w)>0,"sights and handling times resolve without indexing legacy tables");
        if(isArsenalLauncher(w))check(weaponLauncherProfile(w).damage==d.damage&&weaponLauncherProfile(w).radius<=6,"launcher uses its own authoritative blast profile");
    }
    WeaponBits mask=weaponBit(31)|weaponBit(32)|weaponBit(63)|weaponBit(64)|weaponBit(95)|weaponBit(96);
    check(mask.test(96)&&!(mask&weaponBitsBelow(96)).test(96)&&(mask&weaponBitsBelow(97)).test(96)&&!(~mask).test(96),"four-word weapon masks retain ID 96 without aliasing");
    prog::Profile profile;prog::sanitize(profile);profile.inventory.weapons[W_EXP_FUSEBOX]=true;profile.inventory.weapons[64]=false;
    prog::Profile restored;const auto wire=prog::serialize(profile);
    check(prog::parse(wire,restored)&&restored.inventory.weapons[96]&&!restored.inventory.weapons[64],"profile serialization keeps the fourth ownership word separate");
    profile.inventory.weapons[96]=false;
    check(prog::parse(prog::serialize(profile),restored)&&!restored.inventory.weapons[96],"unowned high-ID weapon is not granted on a current-version reload");
    // Build the actual previous 77-weapon save schema, including its two
    // extra ownership words and checksum, rather than relabelling a new save.
    profile.xp=1888;profile.wxp[73]=450;
    const auto current=prog::serialize(profile);std::istringstream lines(current.substr(0,current.rfind("crc ")));
    std::string line,old;
    while(std::getline(lines,line)){
        if(line.rfind("BREACHPROF ",0)==0)line="BREACHPROF 13";
        else if(line.rfind("roster ",0)==0)line="roster 77";
        else if(line.rfind("owned_extra ",0)==0){std::istringstream in(line);std::string key;unsigned middle,high;in>>key>>middle>>high;
            line="owned_extra "+std::to_string(middle)+" "+std::to_string(high&8191u);}
        old+=line+'\n';
    }
    unsigned hash=2166136261u;for(unsigned char c:old){hash^=c;hash*=16777619u;}
    char crc[32];std::snprintf(crc,sizeof crc,"crc %08x\n",hash);old+=crc;
    check(prog::parse(old,restored)&&restored.xp==1888&&restored.wxp[73]==450&&!restored.inventory.weapons[64]&&restored.inventory.weapons[96],"previous 77-weapon saves retain progress and migrate the new roster");
    logLine("[expansion-test] %d passed, %d failed",pass,fail);return fail;
}
