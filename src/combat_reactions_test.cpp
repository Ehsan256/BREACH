#include "game.h"
#include "combat_reactions.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <sstream>

int runCombatReactionTests(Game& g) {
    int passed=0,failed=0;
    const auto savedProfile=prog::g_prof;const bool savedReadOnly=prog::g_profReadOnly,savedDirty=prog::g_profDirty;
    prog::g_profReadOnly=true;
    auto ck=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[combat] %s %s",ok?"PASS":"FAIL",label);};
    auto actor=[](){Enemy e;e.pos={0,9,0};e.yaw=0;e.operatorId=1;e.operatorWeapon=W_M4;e.health=100;return e;};
    Enemy front=actor(),rear=actor(),side=actor();
    combatImpactPose(front,{0,9,-8},35,false,true);
    combatImpactPose(rear,{0,9,8},35,false,true);
    combatImpactPose(side,{-8,9,0},35,false,true);
    ck("front, rear and side hits choose the corresponding directional fall",front.deathKind==0&&rear.deathKind==1&&side.deathKind==2&&side.deathSide<0);
    Enemy turned=actor();turned.yaw=PI*.5f;combatImpactPose(turned,{-8,9,0},35,false,true);
    ck("impact direction follows the actor's facing",turned.deathKind==0&&std::fabs(turned.flinchDir)<.01f);
    Enemy repeated=actor();enemyAnimUpdate(repeated,.016f,0);
    for(int i=0;i<100;i++)combatImpactPose(repeated,{-8,9,-3},500,true,false);
    ck("automatic fire cannot accumulate unbounded animation impulses",std::fabs(repeated.animHdPV)<=4.5f&&std::fabs(repeated.animSpYV)<=2.f&&repeated.animHitSV<=9.f&&repeated.flinch<=1);
    ck("presentation cannot move, hurt, stun or rotate the gameplay actor",repeated.health==100&&length2(repeated.pos-Vec3(0,9,0))==0&&length2(repeated.vel)==0&&repeated.yaw==0&&repeated.staggerT==0);
    const float impulse=repeated.animHdPV;enemyAnimUpdate(repeated,.016f,.016f);
    ck("the render update does not deliver the same network hit impulse twice",std::fabs(repeated.animHdPV)<=std::fabs(impulse)+.001f&&repeated.animHitS>0);
    for(int i=0;i<180;i++){repeated.hitFlash=0;repeated.flinch=std::max(0.f,repeated.flinch-.016f*2);enemyAnimUpdate(repeated,.016f,.032f+i*.016f);}
    ck("hit springs settle after firing stops",std::fabs(repeated.animHitS)<.001f&&std::fabs(repeated.animHdP)<.001f&&std::fabs(repeated.animSpY)<.001f);
    Enemy invalid=actor();combatImpactPose(invalid,{NAN,0,0},40,true,true);combatImpactPose(invalid,{0,0,0},-40,true,true);
    ck("invalid damage presentation cannot poison pose state",invalid.deathKind==-1&&invalid.animHit==0&&invalid.flinch==0);
    Enemy rescue=actor();rescue.rescuePose=1;combatImpactPose(rescue,{0,0,-5},100,true,true);
    ck("extraction rescue retains its authored downed pose",rescue.deathKind==-1&&rescue.animHit==0);

    g.net.leave();g.pvpStop();g.combatReset();g.ballisticWorld.clear();g.colliders.clear();g.ramps.clear();
    AABB slab;slab.mn={-100,8,-100};slab.mx={100,9,100};slab.mat=MAT_WOOD;g.colliders.push_back(slab);g.buildCollisionGrid();
    bool fits=true,translated=true,finitePoses=true;
    for(int kind=0;kind<3;kind++)for(int op=0;op<SKIN_COUNT;op++) {
        Enemy e=actor();e.operatorId=op;
        g.combatActorImpact(e,kind==0?Vec3(0,9,-8):kind==1?Vec3(0,9,8):Vec3(-8,9,0),100,false,true);
        e.alive=false;e.deathTime=2;
        fits&=e.deathLift>=0&&e.deathLift<=1.3f&&std::fabs(e.deathTilt)<.001f&&std::fabs(e.deathLift-enemyRestSink(e))<.001f;
        // Full emitted pose, including held/dropped weapon, must translate with
        // the floor. This catches the former hard-coded world y=.04 gun fall.
        auto wholePose=[](const Enemy& body,std::vector<Vec3>& out){enemyEmitParts(body,0,false,[&](const Mat4& matrix,int){out.push_back(matrix.transformPoint(Vec3()));});};
        std::vector<Vec3> upper,lower;wholePose(e,upper);e.pos.y=0;wholePose(e,lower);
        translated&=upper.size()==lower.size()&&!upper.empty();
        for(size_t j=0;j<std::min(upper.size(),lower.size());j++)translated&=std::fabs(upper[j].y-lower[j].y-9.f)<.001f;
        for(float t=0;t<1.6f;t+=.02f){e.deathTime=t;std::vector<Vec3> pose;enemyPoseSignature(e,t,pose);for(const Vec3& p:pose)finitePoses&=std::isfinite(p.x+p.y+p.z);}
    }
    ck("directional corpses fit the upper floor for all four operators",fits);
    ck("fallen weapons and bodies remain on their own floor",translated);
    ck("complete directional death animations produce finite poses",finitePoses);

    // Actual accepted/filtered host damage route into the same human-style mesh
    // used by offline PvP bots. Direction is supplied by the authoritative hit.
    PvpRules rules;rules.modeMask=1u<<PVP_FFA;rules.scoreLimit[PVP_FFA]=50;rules.timeLimit[PVP_FFA]=0;
    g.pvpm.pl.clear();g.pvpm.start(rules,PVP_FFA);g.pvpm.epoch=17;
    const int shooter=g.pvpLocalId(),victim=2001;
    g.pvpm.addPlayer(shooter,0,"SHOOTER");auto& target=g.pvpm.addPlayer(victim,1,"TARGET");
    target.alive=true;target.life=1;target.health=100;target.armor=20;target.pos={0,9,0};target.protectUntil=10;
    Enemy bot=actor();bot.pvpBotId=victim;g.enemies.clear();g.enemies.push_back(bot);
    ck("spawn protection does not produce a false hit reaction",!g.pvpDamage(shooter,victim,25,false,{-8,9,0},0)&&g.enemies[0].animHit==0);
    g.pvpm.find(victim)->protectUntil=0;
    const bool accepted=g.pvpDamage(shooter,victim,25,false,{-8,9,0},0);
    ck("authoritative armored PvP damage drives a directional mesh reaction",accepted&&g.enemies[0].animHit>0&&std::sin(g.enemies[0].flinchDir)>.9f&&g.pvpm.find(victim)->health<100);
    const bool fatal=g.pvpDamage(shooter,victim,200,true,{0,9,8},0);
    ck("a lethal PvP hit grounds the correct forward death pose",fatal&&!g.enemies[0].alive&&g.enemies[0].deathKind==1&&g.enemies[0].deathLift>=0&&!g.pvpm.find(victim)->alive);
    const float finalRoll=g.enemies[0].deathRoll;
    ck("repeated damage on an already dead PvP target cannot restart the fall",!g.pvpDamage(shooter,victim,200,true,{-8,9,0},0)&&g.enemies[0].deathRoll==finalRoll);
    g.pvpStop();g.pvpm.rules=nullptr;

    ck("shock attenuation respects range and cover",combatShockStrength(4,8,false)>combatShockStrength(20,8,false)&&combatShockStrength(4,8,true)<combatShockStrength(4,8,false)*.25f&&combatShockStrength(60,8,false)==0);
    ck("invalid blast inputs are rejected",combatShockStrength(-1,8,false)==0&&combatShockStrength(1,NAN,false)==0&&combatShockStrength(1,0,false)==0);
    g.state=ST_PLAY;g.player.pos={0,9,10};g.player.health=100;g.player.eye=1.7f;g.player.shake=0;g.freecam=false;
    g.combatBlast({0,10,0},8);
    ck("a nearby explosion schedules a traveling shock and real wood debris",!g.combat.shocks.empty()&&!g.combat.debris.empty()&&g.combat.debris.front().material==SURF_WOOD);
    const float originalYaw=g.player.yaw,originalPitch=g.player.pitch;const Vec3 originalVelocity=g.player.vel;
    for(int i=0;i<20;i++)g.combatUpdate(.02f);
    ck("shock reaches the camera without changing input or movement",g.player.shake>0&&g.player.shake<=.68f&&g.player.yaw==originalYaw&&g.player.pitch==originalPitch&&length2(g.player.vel-originalVelocity)==0);
    for(int i=0;i<200;i++)g.combatBlast({0,10,0},8);
    ck("repeated barrages keep fixed debris and pending-shock budgets",g.combat.debris.size()<=COMBAT_DEBRIS_LIMIT&&g.combat.shocks.size()<=COMBAT_SHOCK_LIMIT);
    for(int i=0;i<125;i++)g.combatUpdate(.02f);
    bool floorSafe=!g.combat.debris.empty(),settled=false;
    for(const auto& bit:g.combat.debris){floorSafe&=bit.pos.y>=8.99f&&std::isfinite(bit.pos.y);settled|=bit.resting;}
    ck("falling debris collides with the real upper floor and settles",floorSafe&&settled);
    for(int i=0;i<400;i++)g.combatUpdate(.02f);
    ck("debris expires completely rather than accumulating across a match",g.combat.debris.empty()&&g.combat.shocks.empty());
    // Sweep a fast fragment into a wall rather than allowing large frame steps
    // to tunnel to the other room.
    AABB wall;wall.mn={2,9,-3};wall.mx={2.2f,13,3};wall.mat=MAT_CONCRETE;g.colliders.push_back(wall);g.buildCollisionGrid();
    CombatDebris bit;bit.pos={0,10,0};bit.vel={80,0,0};bit.size={.12f,.1f,.2f};g.combat.debris.push_back(bit);g.combatUpdate(.1f);
    ck("swept debris cannot pass through a wall at high speed",g.combat.debris.front().pos.x<2.f&&g.combat.debris.front().bounces>0);
    g.combatReset();ck("round reset removes all presentation state",g.combat.debris.empty()&&g.combat.shocks.empty()&&g.combat.serial==0);
    ck("refined gun audio remains finite, audible and below its original peak",combatAudioRegression());

    // Real UDP authority routing, followed by the production PH parser. This
    // isolates visual event ordering from full match movement and rendering.
    auto remoteFixture=std::make_unique<Game>();Game& client=*remoteFixture;Net host;
    const int port=25983;const bool bound=host.host(port,false,0,"REACTION_HOST");
    ck("reaction network fixture binds a real host socket",bound);
    if(bound) {
        client.net.beginJoin(port,"127.0.0.1","REACTION_OBSERVER");
        const ULONGLONG until=GetTickCount64()+700;
        while(GetTickCount64()<until){host.update(0);client.net.update(0);Sleep(2);}
        const bool connected=client.net.status()==NET_READY;
        ck("reaction observer completes the actual UDP handshake",connected);
        if(connected) {
            client.pvpm.active=true;client.pvpm.mode=PVP_FFA;client.pvpm.epoch=17;client.pvpm.rules=&rules;
            const int id=host.myId();auto& target=client.pvpm.addPlayer(id,0,"REACTION_HOST");
            target.life=1;target.health=100;target.armor=0;target.alive=true;target.pos={0,9,0};
            auto* peer=client.net.findById(id);
            if(peer){peer->rx=peer->x=0;peer->ry=peer->y=9;peer->rz=peer->z=0;peer->rYaw=peer->yaw=0;peer->health=100;peer->alive=true;}
            client.colliders.push_back(slab);client.buildCollisionGrid();
            client.remoteGeneration=client.net.generation;client.net.evPvp.clear();
            auto line=[&](int life,int seq,float hp,float impact,int head=0,int impactSeq=-1){std::ostringstream out;out<<"PH 17 "<<id<<' '<<life<<' '<<seq<<' '<<hp<<" 0 -8 0 "<<impact<<' '<<head;if(impactSeq>=0)out<<' '<<impactSeq;return out.str();};
            auto receive=[&](const std::string& packet){
                client.net.evPvp.clear();host.sendPvp(packet,true);
                const ULONGLONG stop=GetTickCount64()+110;
                while(GetTickCount64()<stop){host.update(0);client.net.update(0);Sleep(2);}
                bool accepted=false;for(const auto& message:client.net.evPvp)accepted|=client.pvpReadVitals(message.c_str());
                client.net.evPvp.clear();return accepted;
            };
            ck("authenticated PH creates a remote directional reaction",receive(line(1,1,70,30))&&client.remoteAnimations.count(id)&&client.remoteAnimations[id].flinch>.3f&&std::sin(client.remoteAnimations[id].flinchDir)>.9f);
            const float velocity=client.remoteAnimations[id].animSpYV;
            ck("a duplicated reliable hit cannot stack another pose impulse",!receive(line(1,1,70,30))&&client.remoteAnimations[id].animSpYV==velocity);
            ck("new absolute-health refreshes do not replay the previous flinch",receive(line(1,2,70,0))&&client.remoteAnimations[id].animSpYV==velocity);
            ck("stale and wrong-life hits cannot replace live pose or health",!receive(line(1,1,40,30))&&!receive(line(2,3,40,30))&&client.pvpm.find(id)->health==70&&client.remoteAnimations[id].animSpYV==velocity);
            ck("malformed impact metadata is rejected atomically",!receive(line(1,3,40,50001))&&!receive(line(1,3,40,30,2))&&client.pvpm.find(id)->health==70);
            // A reliable queue overflow may skip a hit while a newer refresh
            // survives. The refresh carries the original impact sequence.
            ck("newer health refresh recovers a skipped lethal impact",receive(line(1,4,0,70,1,3))&&!client.remoteAnimations[id].alive&&client.remoteAnimations[id].deathKind==2&&client.remoteAnimations[id].deathLift>=0);
            client.remoteAnimations[id].deathTime=.6f;
            const float fatalImpulse=client.remoteAnimations[id].animSpYV;
            ck("a late original lethal event cannot rewind the recovered death",!receive(line(1,3,0,70,1,3))&&client.remoteAnimations[id].deathTime==.6f);
            ck("newer refreshes carrying the same impact do not replay death",receive(line(1,5,0,70,1,3))&&client.remoteAnimations[id].deathTime==.6f&&client.remoteAnimations[id].animSpYV==fatalImpulse);
            target.life=2;target.alive=true;target.health=100;target.vitalSeq=0;
            ck("a delayed previous-life lethal hit cannot kill the respawned actor",!receive(line(1,6,0,70,1,3))&&target.health==100&&target.alive);
        }
    }
    client.pvpStop();client.net.leave();host.leave();
    prog::g_prof=savedProfile;prog::g_profReadOnly=savedReadOnly;prog::g_profDirty=savedDirty;
    logLine("[combat] %d passed, %d failed",passed,failed);return failed;
}
