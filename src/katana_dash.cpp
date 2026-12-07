#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float dashDuration=.22f,dashDistance=3.5f,dashCost=.20f,dashCooldown=5.f;
constexpr float cleaveReach=2.8f,cleaveDamage=220.f;
}

bool Game::katanaCover(int shooter,int target) {
    const auto* from=net.findById(shooter);if(!from)return false;
    Vec3 a=shooter==net.myId()?player.pos:Vec3(from->x,from->y,from->z),b;
    a.y+=(from->presentation.flags&WP_CROUCH)?.95f:1.4f;
    if(target<0) {
        const Enemy* enemy=nullptr;for(const auto& e:enemies)if(e.netId==-target&&e.alive){enemy=&e;break;}
        if(!enemy)return false;b=enemy->pos+Vec3(0,clampf(1.05f*enemy->scale,.7f,1.8f),0);
    } else {
        const auto* to=net.findById(target);if(!to)return false;
        b=target==net.myId()?player.pos:Vec3(to->x,to->y,to->z);
        b.y+=(to->presentation.flags&WP_CROUCH)?.8f:1.05f;
    }
    Vec3 delta=b-a;float distance=length(delta),hit;Vec3 normal;
    return distance<.01f||!rayBallistic(a,delta/distance,std::max(0.f,distance-.08f),hit,normal);
}

bool Game::katanaPowerAttack() {
    if(gunshipOperator(gunshipLocalId())||antiAirHandsBusy()||antiAir.equipBlend>.02f)return false;
    if(state!=ST_PLAY||player.health<=0||curWeapon!=W_KATANA||!player.onGround||player.rootT>0||player.mantleT>0||
       trav.deepAt(player.pos.x,player.pos.z,player.pos.y)||wpnMenuOpen||upg.open||showScores)return false;
    const WeaponState& weapon=weapons[curWeapon];
    if(weapon.reloading||weapon.switchTimer>0||weapon.cooldown>0||throwTimer>0||meleeTimer>0||cooking||vm.inspectT>0||katanaDashT>0)return false;
    if(gameMode==MODE_EXTRACTION&&(ex.result||!extractionActive(extractionLocalId())))return false;
    if(katanaDashCooldown>0) {addFeed("KATANA POWER ATTACK RECHARGING",{.8f,.85f,.9f});return false;}
    const float cost=std::min(1.f,dashCost*matchApplied.staminaScale());   // host stamina rule: 0 when infinite, larger when the tank is smaller
    if(matchApplied.staminaNone()||player.stamina+1e-5f<cost) {addFeed(matchApplied.staminaNone()?"STAMINA IS DISABLED IN THIS MATCH":"POWER ATTACK NEEDS 20% STAMINA",{1,.8f,.35f});return false;}
    player.stamina=std::max(0.f,player.stamina-cost);player.staminaDelay=1;
    // One attack counter, regardless of the number of cleave victims. Besides
    // accuracy, the normal PvP stats path uses this to end spawn protection.
    hfx.stats.shotsFired++;
    if(pvpOn()) {
        pvpm.setStats(pvpLocalId(),hfx.stats.shotsFired,hfx.stats.shotsHit,headshots);
        spawnShield=0;
    }
    player.vel={};player.sprinting=false;player.walking=false;sprintLatch=false;
    aiming=false;adsLatch=false;adsT=scopeFade=0;
    katanaDashT=dashDuration;katanaDashCooldown=dashCooldown;
    katanaDashDir={-std::sin(player.yaw),0,-std::cos(player.yaw)};katanaDashHits.clear();
    // Reuse the overhead finisher pose, but let the swept power attack own damage.
    meleeStage=2;meleeDur=meleeTimer=.45f;meleeStruck=true;katanaChain=0;katanaChainT=0;
    lungeT=lungeLeft=0;actQueue=ActionQueue();vm.knifeSlash=!vm.knifeSlash;vmKick=.25f;
    int next=nextEnemyNetId;
    for(const auto& e:enemies)if(e.netId>=next)next=e.netId+1;
    for(auto& e:enemies)if(e.netId<=0)e.netId=next++;
    nextEnemyNetId=next;
    audio.play(SND_KNIFE,.65f,0,.72f);addFeed("KATANA POWER ATTACK",{.9f,.84f,.55f});
    updateKatanaDash(0);return true;
}

void Game::updateKatanaDash(float dt) {
    dt=clampf(dt,0,.1f);katanaDashCooldown=std::max(0.f,katanaDashCooldown-dt);
    if(katanaDashT<=0)return;
    if(state!=ST_PLAY||player.health<=0||curWeapon!=W_KATANA||!player.onGround||player.rootT>0||player.mantleT>0||
       weapons[W_KATANA].reloading||weapons[W_KATANA].switchTimer>0||throwTimer>0||trav.deepAt(player.pos.x,player.pos.z,player.pos.y)) {
        katanaDashT=0;player.vel={};return;
    }
    const float hull=player.crouched?1.25f:1.8f;
    auto eligible=[&](const Vec3& feet) {
        Vec3 d=feet-player.pos;float vertical=std::fabs(d.y);d.y=0;
        float distance=length(d);
        return distance<cleaveReach&&vertical<1.4f&&(distance<.05f||dot(d/distance,katanaDashDir)>.342f);
    };
    auto clearBlade=[&](const Vec3& at) {
        Vec3 from=player.pos+Vec3(0,player.crouched?.95f:1.4f,0),delta=at-from;
        float distance=length(delta);if(distance<.01f)return true;
        float hit;Vec3 normal;const Vec3 dir=delta/distance;
        // Trace the rendered surfaces, not the conservative walking hulls that
        // can extend across open window/door space. Movement still uses the hull.
        return !rayBallistic(from,dir,std::max(0.f,distance-.08f),hit,normal);
    };
    // Store exact (kind, actor ID, life) triples rather than a packed/hash key:
    // long-running lobbies can reuse low ID bits and must not merge two targets.
    auto alreadyHit=[&](int kind,int id,int life){
        for(size_t i=0;i+2<katanaDashHits.size();i+=3)
            if(katanaDashHits[i]==kind&&katanaDashHits[i+1]==id&&katanaDashHits[i+2]==life)return true;
        return false;
    };
    auto rememberHit=[&](int kind,int id,int life){katanaDashHits.insert(katanaDashHits.end(),{kind,id,life});};
    auto cleave=[&]() {
        bool connected=false;const char* previousTag=hfx.srcTag;hfx.srcTag="KATANA POWER";
        for(size_t i=0;i<enemies.size();i++) {
            Enemy& e=enemies[i];if(!e.alive||e.health<=0||alreadyHit(1,e.netId,e.pvpBotLife)||!eligible(e.pos))continue;
            if(e.pvpBotId&&pvpOn()) {
                const auto* me=pvpm.find(pvpLocalId());const auto* target=pvpm.find(e.pvpBotId);
                if(!me||!target||!target->alive||pvpm.sameSide(*me,*target)||pvpm.isProtected(target->id))continue;
            }
            Vec3 impact=e.pos+Vec3(0,clampf(1.05f*e.scale,.7f,1.8f),0);
            if(!clearBlade(impact))continue;
            rememberHit(1,e.netId,e.pvpBotLife);e.hurtT=std::max(e.hurtT,.35f);
            float bonus=gameMode==MODE_EXTRACTION?1.f:upgDamageMul(W_KATANA)*powerupDamageMul();
            damageEnemy(e,cleaveDamage*bonus,false,impact,true,W_KATANA);connected=true;
        }
        if(net.active()&&!net.coop())for(const auto& peer:net.players()) {
            if(peer.local||!peer.alive||peer.health<=0||(!net.ffa()&&peer.team==net.myTeam()))continue;
            if(pvpOn()){const auto* p=pvpm.find(peer.id);if(!p||!p->alive||pvpm.isProtected(peer.id))continue;}
            // A new life is a different target, even when its player ID is reused.
            Vec3 feet(peer.rx,peer.ry,peer.rz);
            if(alreadyHit(2,peer.id,peer.pvpLife)||!eligible(feet)||!clearBlade(actorPoint(peer.id,feet,AP_CENTRE)))continue;
            rememberHit(2,peer.id,peer.pvpLife);net.hitPlayer(peer.id,cleaveDamage,false,true,W_KATANA);connected=true;
        }
        hfx.srcTag=previousTag;
        if(connected&&!pvpOn()){hitmarker=.22f;hitmarkerHead=false;}
    };
    cleave();
    const float advance=std::min(dt,katanaDashT);katanaDashT=std::max(0.f,katanaDashT-advance);
    float remaining=dashDistance*(advance/dashDuration);
    while(remaining>1e-5f) {
        const float step=std::min(.10f,remaining);Vec3 next=player.pos;
        moveCircle(next,.36f,katanaDashDir*step,hull,STEP_HEIGHT);clampToWorld(next);
        float moved=dot(next-player.pos,katanaDashDir);
        float ground=groundHeightAt(next.x,next.z,.36f,player.pos.y,STEP_HEIGHT);
        if(moved<step*.85f||player.pos.y-ground>STEP_HEIGHT||ground-player.pos.y>STEP_HEIGHT||
           circleBlocked(next.x,next.z,ground,.36f,hull,STEP_HEIGHT)||trav.deepAt(next.x,next.z,ground)) {
            katanaDashT=0;break;
        }
        float rise=ground-player.pos.y;next.y=ground;player.pos=next;
        if(std::fabs(rise)>.06f)player.camStep=clampf(player.camStep-rise,-.7f,.7f);
        remaining-=step;cleave();
    }
    player.vel={};player.sprinting=false;
}
