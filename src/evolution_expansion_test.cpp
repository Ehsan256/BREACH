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

bool pvpEvolutionGunEligible(int weapon);

int runEvolutionExpansionTests(){
    int pass=0,fail=0;
    auto check=[&](bool ok,const char* name){logLine("[expansion-test] %s %s",ok?"PASS":"FAIL",name);ok?++pass:++fail;};
    check(W_EXP_HARRIER==W_ARSENAL_SP_04+1&&W_EXP_FUSEBOX-W_EXP_HARRIER+1==20&&WEAPON_COUNT>W_EXP_FUSEBOX&&std::string(WEAPONS[W_EXP_HARRIER].name).find("HARRIER")!=std::string::npos&&std::string(WEAPONS[W_EXP_FUSEBOX].name).find("FUSEBOX")!=std::string::npos,"20 expansion weapons keep one unbroken block of IDs");
    check(WEAPONS[W_ARSENAL_SP_01].damage==4800.f&&weaponLauncherProfile(W_ARSENAL_SP_01).damage==4800.f,"Javelin base and authoritative projectile damage match");
    check(weaponLauncherProfile(W_ARSENAL_SP_01).selfDamage==487.5f,"Javelin human and self-blast damage budget scales with it");
    check(weaponLauncherProfile(W_ARSENAL_SP_01).radius==8&&WEAPONS[W_ARSENAL_SP_01].rpm==30,"Javelin blast radius and cadence remain unchanged");
    bool rotations=true,excluded=true;
    for(int count:{20,30,40})for(unsigned seed=1;seed<=256;seed++){
        for(int round=0;round<2;round++){
            std::set<int> unique;
            for(int i=0;i<count;i++){int w=pvpEvolutionWeapon(round*count+i,seed,count);rotations&=w>=0&&w<WEAPON_COUNT&&w!=W_KATANA&&unique.insert(w).second;
                excluded&=!isHiddenWeapon(w);
            }
        }
        rotations&=pvpEvolutionWeapon(count*2,seed,count)==W_KATANA;
    }
    check(rotations,"20/30/40-gun rotations contain valid unique guns and end with Katana");
    check(excluded,"no hidden gun enters an Evolution basket");
    std::array<int,WEAPON_COUNT> basketFrequency{};
    for(unsigned seed=1;seed<=4096;seed++)for(int stage=0;stage<20;stage++)++basketFrequency[pvpEvolutionWeapon(stage,seed,20)];
    int eligible=0;for(int w=0;w<WEAPON_COUNT;w++)eligible+=pvpEvolutionGunEligible(w);
    const float expected=4096.f*20/eligible;bool balanced=true;
    for(int w=0;w<WEAPON_COUNT;w++)if(pvpEvolutionGunEligible(w))balanced&=basketFrequency[w]>expected*.75f&&basketFrequency[w]<expected*1.25f;
    check(balanced,"4096 short baskets do not systematically favor older weapon IDs");
    std::set<std::string> codes;
    for(int w=W_EXP_HARRIER;w<=W_EXP_FUSEBOX;w++){
        const auto& d=WEAPONS[w];const auto* meta=armory::weaponMeta(w);const auto& geometry=arsenalGeometry(arsenalWeaponSpec(w));
        bool ok=meta&&meta->collection==(isHiddenWeapon(w)?armory::EVOLUTION_COLLECTION:armory::STANDARD)&&d.magSize>0&&d.rpm>=28&&d.rpm<=1100&&d.reloadTime>=1.5f&&d.reloadTime<=5.5f&&codes.insert(geometry.code).second;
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
    check(prog::parse(wire,restored)&&restored.inventory.weapons[W_EXP_FUSEBOX]&&!restored.inventory.weapons[64],"profile serialization keeps the third ownership word separate");
    profile.inventory.weapons[W_EXP_FUSEBOX]=false;
    check(prog::parse(prog::serialize(profile),restored)&&!restored.inventory.weapons[W_EXP_FUSEBOX],"unowned high-ID weapon is not granted on a current-version reload");
    // Build the actual previous 77-weapon save schema (format 13), in that build's ids: its id 73 is 63 today.
    const std::string old77="BREACHPROF 13\nroster 77\nxp 1888\nstats 0 0 0 0 0 0 0 0\ncosm -1 0 0 -1\ngk 0 1 2\nwk 0 1 2 3 4 5 6 7 8 20\n"
        "chal -1 -1\ndprog 0 0 0 0 0 0\nwprog 0 0 0 0 0 0\nw 73 450 0\n";
    std::string old=old77;
    for(int n=0;n<5;n++)old+="cn "+std::to_string(n)+" CLASS\ncl "+std::to_string(n)+" 0 9 0 0 -1 0 0 -1 0 0 0 0\n";
    old+="armory 1 0\nowned 4294967295\nowned_extra 4294967295 8191\nln 0 KIT\nll 0 0 0 0\nlg 0 0 1 2\n"
        "lc 0 0 0 0 0 0 0 0 0 0 0 -1 0 0 0 0\nlc 0 1 9 0 0 0 0 0 0 0 0 -1 0 0 0 0\n";
    unsigned hash=2166136261u;for(unsigned char c:old){hash^=c;hash*=16777619u;}
    char crc[32];std::snprintf(crc,sizeof crc,"crc %08x\n",hash);old+=crc;
    check(prog::parse(old,restored)&&restored.xp==1888&&restored.wxp[63]==450&&restored.inventory.weapons[W_EXP_FUSEBOX],"previous 77-weapon saves retain progress and migrate the new roster");
    logLine("[expansion-test] %d passed, %d failed",pass,fail);return fail;
}
