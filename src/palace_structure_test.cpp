#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {
int nearestPart(int kind,Vec3 point) {
    int best=-1;float score=1e9f;const auto& defs=palaceStructureLayout();
    for(size_t i=0;i<defs.size();i++)if(defs[i].kind==kind&&length2(defs[i].center-point)<score){score=length2(defs[i].center-point);best=(int)i;}
    return best;
}
}
int runPalaceStructureTests(Game& g) {
    int passed=0,failed=0;auto check=[&](const char* text,bool ok){(ok?passed:failed)++;logLine("[structure-test] %s %s",ok?"PASS":"FAIL",text);};
    // Pellet spread shares the gameplay RNG with AI and effects. Start from
    // the same stream standalone and after the other suites in --alltests.
    rnd01Seed(0);
    const auto saved=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;
    g.net.leave();g.pvpStop();g.mapIndex=woodenPalaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();g.mute=true;g.pvpBotCount=0;
    const auto& defs=palaceStructureLayout();const int wall=nearestPart(PS_WALL,{42,1.85f,22}),door=nearestPart(PS_DOOR,{61,1.6f,-12.5f});
    const int cover=nearestPart(PS_COVER,{45.1f,.49f,24}),roof=nearestPart(PS_ROOF,{58,20.2f,12});
    check("authored doors, cover, walls and roof tiles have a bounded complete runtime roster",defs.size()>300&&defs.size()<=PALACE_STRUCTURE_LIMIT&&g.palaceStructures.items.size()==defs.size()&&wall>=0&&door>=0&&cover>=0&&roof>=0);
    bool symmetric=true;for(int kind=0;kind<4;kind++){int n[2]={};for(const auto& d:defs)if(d.kind==kind&&d.team>=0)n[d.team]++;symmetric&=n[0]==n[1];}
    check("both castles receive the same structural opportunities",symmetric);
    auto fresh=[&](){g.pvpStop();g.enemies.clear();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.player.health=100;g.player.armor=0;g.clearGameplayInput();g.freecam=false;g.structureReset();g.air=AirSupport();};
    auto aim=[&](int weapon,Vec3 feet,Vec3 target){g.curWeapon=weapon;g.weapons[weapon]=WeaponState();g.weapons[weapon].mag=WEAPONS[weapon].magSize;g.weapons[weapon].reserve=30;g.player.pos=feet;g.player.recoilPitch=g.player.recoilYaw=0;Vec3 d=normalize(target-g.cameraPos());g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::asin(d.y);g.adsT=1;g.aiming=true;g.bloom=0;};
    fresh();float hit=10;Vec3 normal;
    check("intact facade blocks actual ballistic and walking queries",g.rayBallistic({39,1.7f,22},{1,0,0},4,hit,normal)&&hit<3&&g.circleBlocked(42,22,0,.34f,1.8f,0));
    const float protectedCover=g.palaceStructures.items[cover].health;
    g.structureBlast({41.45f,1.8f,22},4,220,1,6);
    check("launcher blast breaches a real wall panel",g.palaceStructures.items[wall].stage==2);
    Vec3 walking(39,0,22);g.moveCircle(walking,.34f,{4,0,0},1.8f,.5f);hit=4;
    check("breached facade opens the same visible ballistic and walking route",!g.rayBallistic({39,1.7f,22},{1,0,0},4,hit,normal)&&walking.x>42.8f);
    check("one blast cannot destroy protected cover through the wall it just removed",g.palaceStructures.items[cover].health==protectedCover);
    Enemy observer;observer.alive=true;g.enemies.push_back(observer);const auto navStart=GetTickCount64();g.structureUpdate(.02f);
    logLine("[structure-test] navigation refresh took %llu ms",(unsigned long long)(GetTickCount64()-navStart));
    check("AI navigation refresh recognizes the breached facade",!g.palaceStructures.navDirty&&g.nav.los({39,0,22},{43,0,22}));g.enemies.clear();
    fresh();aim(W_SPAS,{57,0,-12.5f},defs[door].center);const int before=g.weapons[W_SPAS].mag;g.tryFire();
    check("one actual close shotgun trigger breaches a door and spends one shell",g.weapons[W_SPAS].mag==before-1&&g.palaceStructures.items[door].stage==2&&g.palaceStructures.items[door].seq==1);
    fresh();g.pvpStart(PVP_TDM);g.enemies.clear();const int opposingTeam=1-g.pvpm.find(g.pvpLocalId())->team;auto& sheltered=g.pvpm.addPlayer(20,opposingTeam,"BEHIND DOOR");
    sheltered.pos={65,0,-12.5f};sheltered.health=100;sheltered.armor=0;sheltered.life=1;sheltered.protectUntil=0;sheltered.present=sheltered.alive=true;
    Enemy body;body.pvpBotId=20;body.pvpBotLife=1;body.netId=20;body.pos=sheltered.pos;body.alive=body.passive=true;body.health=body.maxHealth=100;g.enemies.push_back(body);
    aim(W_SPAS,{57,0,-12.5f},defs[door].center);g.tryFire();
    check("one shotgun volley breaches cover without sending later pellets through it",g.palaceStructures.items[door].stage==2&&g.pvpm.find(20)->health==100);
    g.gameTime+=1;aim(W_SPAS,{57,0,-12.5f},{65,1.5f,-12.5f});const int followupShells=g.weapons[W_SPAS].mag;g.tryFire();
    if(g.pvpm.find(20)->health>=100)logLine("[structure-test] follow-up volley diagnostic: shells spent=%d health=%.2f door stage=%d",followupShells-g.weapons[W_SPAS].mag,g.pvpm.find(20)->health,g.palaceStructures.items[door].stage);
    check("the following shotgun volley can hit through the open doorway",g.pvpm.find(20)->health<100);
    fresh();aim(W_M4,{45.1f,0,18},defs[cover].center);
    for(int n=0;n<4&&g.palaceStructures.items[cover].stage<2;n++){g.gameTime+=.25f;aim(W_M4,{45.1f,0,18},defs[cover].center);g.tryFire();}
    check("actual rifle shots tear away wooden cover",g.palaceStructures.items[cover].stage==2);
    fresh();const int stack=nearestPart(PS_COVER,{-14,1.6f,-55.8f});
    check("tall courtyard stacks are single supported breakable cover pieces",stack>=0&&
          length(defs[stack].center-Vec3(-14,1.6f,-55.8f))<.01f&&defs[stack].size.y==3.2f);
    if(stack>=0&&defs[stack].size.y==3.2f) {
        hit=5;const bool intact=g.rayBallistic({-17,1.7f,-55.8f},{1,0,0},5,hit,normal);
        for(int n=0;n<8&&g.palaceStructures.items[stack].stage<2;n++) {
            g.gameTime+=.25f;aim(W_M4,{-17,0,-55.8f},defs[stack].center);g.tryFire();
        }
        Vec3 runner(-17,0,-55.8f);g.moveCircle(runner,.34f,{5,0,0},1.8f,.5f);hit=5;
        check("rifle breach removes the entire courtyard stack from both shots and movement",intact&&
              g.palaceStructures.items[stack].stage==2&&!g.rayBallistic({-17,1.7f,-55.8f},{1,0,0},5,hit,normal)&&runner.x>-12.1f);
    }
    fresh();g.player.pos={-88,0,0};g.explode({41.45f,1.8f,22},5.5f,165,0);
    check("actual offline frag explosion opens a wall",g.palaceStructures.items[wall].stage==2);
    fresh();g.player.pos={-88,0,0};g.pvpStart(PVP_TDM);g.enemies.clear();
    Grenade grenade;grenade.type=GT_FRAG;grenade.pos={41.45f,1.8f,22};grenade.radius=5.5f;grenade.dmg=165;grenade.throwOwner=g.pvpLocalId();
    g.throwDetonate(grenade,false);check("actual PvP grenade detonation opens a wall",g.palaceStructures.items[wall].stage==2);
    fresh();aim(W_M4,{57,0,-12.5f},defs[door].center);Vec3 ro=g.cameraPos(),dir=normalize(defs[door].center-ro);
    const int owner=g.gunshipLocalId(),life=g.airLife(owner);g.gameTime+=1;
    bool accepted=g.structureShot(owner,life,1,door,0,ro,dir);const float hp=g.palaceStructures.items[door].health;
    check("duplicate and impossible rapid requests cannot apply another structural hit",accepted&&!g.structureShot(owner,life,1,door,0,ro,dir)&&!g.structureShot(owner,life,2,door,0,ro,dir)&&g.palaceStructures.items[door].health==hp);
    g.gameTime+=1;check("stale lives, false held weapons and invalid shot origins are rejected",!g.structureShot(owner,life+1,3,door,0,ro,dir)&&!g.structureShot(owner,life,3,door,1,ro,dir)&&!g.structureShot(owner,life,3,door,0,ro+Vec3(0,0,8),dir));
    fresh();const Vec3 feet(58,15,12),impact(58,20.55f,12);AirStrike s;s.owner=owner;s.life=life;s.pos=impact;s.gunship=true;
    hit=50;check("vertical rays on roof tile seams retain upward impact normals",g.airRay({-69,40,0},{0,-1,0},50,hit,normal)&&normal.y>.99f&&std::fabs(hit-19.5f)<.01f);
    AirBomb bomb;bomb.valid=true;bomb.impact=impact;bomb.radius=8;
    check("castle roofs can be targeted while protecting the fourth floor",g.palaceAirTarget(impact)&&!g.airExposed(s,feet,&bomb));
    g.structureBlast(impact,8,95,owner,AIR_WEAPON);
    check("air support destroys timber roof tiles",g.palaceStructures.items[roof].stage==2);
    hit=80;check("roof breach removes upward collision and exposes players to later waves",!g.airRay(feet+Vec3(0,1.75f,0),{0,1,0},80,hit,normal)&&g.airExposed(s,feet,&bomb));
    check("lower intact floor decks still protect players below",!g.airExposed(s,{58,10,12},&bomb));
    bool floors=true;for(int team=0;team<2;team++){const Vec3 flag=WoodenPalace::flag(team);floors&=std::fabs(g.groundHeightAt(flag.x,flag.z,.34f,15,.5f)-15)<.01f&&!g.circleBlocked(flag.x,flag.z,15,.34f,1.8f,.5f);}
    check("roof and facade damage preserve both supported fourth-floor flags",floors);
    // Real planned aircraft ordnance must continue through a vanished roof.
    s.id=99001;s.flight=77;s.planned=true;s.receivedMask=7;s.pos=impact;s.fresh=false;
    bomb.release={58,60,12};bomb.velocity={0,-2.5f,0};bomb.target=impact;bomb.releaseAt=.85f;
    bomb.flightTime=(bomb.velocity.y+std::sqrt(bomb.velocity.y*bomb.velocity.y+2*AIR_BOMB_GRAVITY*(bomb.release.y-impact.y)))/AIR_BOMB_GRAVITY;
    bomb.impactAt=bomb.releaseAt+bomb.flightTime;s.bombs[0]=bomb;s.age=bomb.impactAt;g.air.strikes={s};
    const Vec3 beforeCorrection=airBombPosition(bomb,bomb.impactAt-.1f);g.airUpdate(0);
    const auto corrected=g.air.strikes[0].bombs[0];
    check("in-flight bomb continues to the real floor after its planned roof disappears",corrected.revision==1&&corrected.impact.y<16&&corrected.impactAt>bomb.impactAt&&!(g.air.strikes[0].impactMask&1));
    check("roof correction preserves continuous bomb flight",length(airBombPosition(corrected,bomb.impactAt-.1f)-beforeCorrection)<.002f);
    fresh();g.pvpStart(PVP_TDM);g.enemies.clear();g.player.pos=feet;g.player.health=100;g.player.armor=0;g.spawnShield=0;
    auto* me=g.pvpm.find(g.pvpLocalId());me->pos=feet;me->health=100;me->armor=0;me->protectUntil=0;
    AirStrike damage;damage.owner=g.pvpLocalId();damage.life=me->life;damage.gunship=true;damage.pos=impact;
    g.airDamage(damage,&bomb);check("first roof impact cannot damage a sheltered player",me->health==100);
    g.structureBlast(impact,8,475,damage.owner,GUNSHIP_WEAPON);g.airDamage(damage,&bomb);
    check("a later strike can kill through the new roof breach",me->health==0&&!me->alive);
    const size_t colliders=g.colliders.size();g.structureReset();
    check("round reset restores every panel without accumulating collision boxes",g.colliders.size()==colliders&&std::all_of(g.palaceStructures.items.begin(),g.palaceStructures.items.end(),[](const PalaceStructurePiece& p){return p.stage==0&&p.seq==0&&p.health>0;}));
    g.pvpStop();g.mapIndex=0;g.buildLevel();g.structureReset();
    check("other maps have no castle destruction state",g.palaceStructures.items.empty());
    prog::g_prof=saved;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;
    logLine("[structure-test] %d passed, %d failed",passed,failed);return failed;
}

void palaceStructureNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_STRUCTURE_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty()||!g.palaceOn()||g.frameNo<2)return;
    static bool initialized=false;static std::string mode;static Vec3 eye,target;static bool valid=false;
    if(!initialized) {
        initialized=true;mode=requested;g.demoStatic=true;g.hostilesEnabled=false;g.enemies.clear();g.structureReset();g.deployFade=0;
        const auto& defs=palaceStructureLayout();int index=-1;
        if(mode.rfind("wall",0)==0){index=nearestPart(PS_WALL,{42,1.85f,22});eye={32,3,26};target={44,2,22};}
        else if(mode.rfind("door",0)==0){index=nearestPart(PS_DOOR,{61,1.6f,-12.5f});eye={55,2,-15};target={63,1.8f,-12.5f};}
        else if(mode.rfind("cover",0)==0){index=nearestPart(PS_COVER,{53,.64f,7});eye={49,2.4f,11};target={54,.7f,7};}
        else if(mode.rfind("roof",0)==0){index=nearestPart(PS_ROOF,{58,20.2f,12});eye={30,37,31};target={64,18,10};}
        else if(mode.rfind("interior",0)==0){index=nearestPart(PS_ROOF,{58,20.2f,12});eye={54,16.7f,5};target={60,23,13};}
        else if(mode=="castle-ruins"){eye={9,33,68};target={65,12,0};}
        else return;
        const bool broken=mode.find("breached")!=std::string::npos||mode.find("shotgun")!=std::string::npos||mode.find("rifle")!=std::string::npos||mode.find("exposed")!=std::string::npos;
        if(index>=0&&broken) {
            if(defs[index].kind==PS_ROOF)g.structureBlast({58,20.56f,12},8,475,g.gunshipLocalId(),GUNSHIP_WEAPON);
            else if(defs[index].kind==PS_DOOR||defs[index].kind==PS_COVER) {
                g.freecam=false;g.state=ST_PLAY;g.player.health=100;g.player.pos=eye-Vec3(0,1.6f,0);
                const int weapon=defs[index].kind==PS_DOOR?5:0;g.curWeapon=weapon;
                const Vec3 dir=normalize(defs[index].center-g.cameraPos());g.player.yaw=std::atan2(-dir.x,-dir.z);g.player.pitch=std::asin(dir.y);
                g.player.recoilPitch=g.player.recoilYaw=0;g.adsT=1;g.aiming=true;g.bloom=0;
                for(int n=0;n<8&&g.palaceStructures.items[index].stage<2;n++) {
                    g.weapons[weapon]=WeaponState();g.weapons[weapon].mag=WEAPONS[weapon].magSize;
                    g.player.recoilPitch=g.player.recoilYaw=0;g.bloom=0;g.gameTime+=.3f;g.tryFire();
                }
            } else g.structureBlast(defs[index].center+Vec3(-defs[index].size.x*.5f-.15f,0,0),4,220,g.gunshipLocalId(),6);
        }
        if(mode=="castle-ruins")for(int floor=0;floor<4;floor++)for(float z:{-22.f,7.f,22.f})g.structureBlast({41.35f,floor*5.f+2.f,z},8,475,1,GUNSHIP_WEAPON);
        if(mode=="castle-ruins")for(float z:{-26.f,-10.f,8.f,25.f})g.structureBlast({58,20.56f,z},8,475,1,GUNSHIP_WEAPON);
        valid=index<0||g.palaceStructures.items[index].stage==(broken?2:0);
        logLine("[structure-probe] mode=%s capture=%d pieces=%u",mode.c_str(),valid?1:0,(unsigned)g.palaceStructures.items.size());
    }
    if(!valid)return;g.freecam=true;g.freecamPos=eye;Vec3 dir=normalize(target-eye);g.freecamYaw=std::atan2(-dir.x,-dir.z);g.freecamPitch=std::asin(dir.y);
    g.player.pos={-87,0,0};g.clearGameplayInput();
}
