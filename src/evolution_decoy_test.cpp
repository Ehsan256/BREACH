#include "game.h"
#include "evolution_decoy.h"
#include "mapdef.h"
#include <cmath>
#include <memory>

int runEvolutionDecoyTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[evodecoy] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const auto* map=mapDefByKey("foundry");
    auto cleanup=[&](){g.pvpStop();g.net.leave();g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    if(!map){check("arena exists",false);cleanup();return failed;}
    auto ready=[&]() {
        g.pvpStop();g.net.leave();g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.colliders.clear();g.buildCollisionGrid();g.smokes.clear();
        g.pvpStart(PVP_EVOLUTION);g.player.pos={0,0,0};g.player.yaw=0;g.player.pitch=0;g.spawnShield=0;
        // Combat assertions below intentionally fire M4 rays; the first stage is
        // randomized now, so choose a reproducible M4 basket for this fixture.
        unsigned seed=1;while(pvpEvolutionWeapon(0,seed,g.pvpm.evolutionGunsPerRotation)!=0)++seed;
        g.pvpm.evolutionSeed=seed;g.pvpEvolutionSyncLoadout();
        auto* me=g.pvpm.find(g.pvpLocalId());me->pos={};me->protectUntil=0;me->armor=0;
        g.evoDecoyUpdate(0);g.throwTimer=g.meleeTimer=0;
    };
    ready();const int local=g.pvpLocalId();
    check("one decoy complements the three recon drones",g.evoDecoyCharges()==1&&g.pvpDroneCharges==3&&g.grenadeCount(GT_DECOY)==1&&g.gadgetSlots()==2);
    g.grenadeType=GT_DECOY;const int key=g_set.key[ACT_GRENADE];
    g.keys[key]=g.pressed[key]=true;g.updateGrenadeInput(.02f);g.pressed[key]=false;g.updateGrenadeInput(.8f);
    check("holding decoy input does not consume or cook the projection",g.cooking&&g.evoDecoyCharges()==1&&g.evoDecoy.owners[local].serial==0);
    g.keys[key]=false;g.updateGrenadeInput(.02f);
    check("releasing actual gadget input creates one authoritative projection",g.evoDecoyCharges()==0&&g.evoDecoy.owners[local].active&&g.evoDecoy.launchT>0&&!g.cooking&&g.grenadesList.empty()&&g.pvpDroneCharges==3);
    const auto launch=g.evoDecoy.owners[local];const auto encoded=evoDecoyEncode(g.pvpm.epoch,launch);
    int epoch=0;EvoDecoyOwner decoded;
    check("bounded snapshot preserves life charge appearance and timing",encoded.size()<700&&evoDecoyDecode(encoded.c_str(),epoch,decoded)&&epoch==g.pvpm.epoch&&decoded.life==launch.life&&decoded.charges==0&&decoded.skin==launch.skin&&decoded.weapon==launch.weapon&&std::fabs(decoded.until-decoded.started-6)<.002f);
    bool malformed=true;for(const auto& bad:{encoded+" extra",std::string("ED S 1 2"),std::string("ED S 1 2 1 1 1 8 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0")})malformed&=!evoDecoyDecode(bad.c_str(),epoch,decoded);
    check("malformed snapshots reject without partial mutation",malformed&&decoded.serial==launch.serial);
    g.pvpm.find(local)->evolutionStage++;g.pvpEvolutionSyncLoadout();g.evoDecoyUpdate(0);
    check("weapon promotion cannot refill the decoy",g.evoDecoyCharges()==0&&g.evoDecoy.owners[local].serial==launch.serial);
    check("duplicate and later launches cannot duplicate one-life stock",!g.evoDecoyActivate(local,launch.life,launch.request)&&!g.evoDecoyActivate(local,launch.life,launch.request+1)&&g.evoDecoy.owners[local].serial==launch.serial);
    for(int i=0;i<40;i++){g.pvpm.t+=.02f;g.evoDecoyUpdate(.02f);}
    auto& moving=g.evoDecoy.owners[local];
    check("copy follows a real grounded running route",length(moving.pos-launch.pos)>2&&length(moving.pos-launch.pos)<4&&std::fabs(moving.pos.y)<.02f&&!g.circleBlocked(moving.pos.x,moving.pos.z,moving.pos.y,.36f,1.85f,0));
    const float wallZ=moving.pos.z-1.0f;g.colliders.push_back({{-2,0,wallZ-.1f},{2,3,wallZ+.1f}});g.buildCollisionGrid();
    bool valid=true;for(int i=0;i<60;i++){g.pvpm.t+=.02f;g.evoDecoyUpdate(.02f);const auto& d=g.evoDecoy.owners[local];valid&=!g.circleBlocked(d.pos.x,d.pos.z,d.pos.y,.35f,1.8f,0);}
    check("projection turns along cover instead of crossing collision walls",valid&&g.evoDecoy.owners[local].pos.z>wallZ+.30f);
    g.pvpm.t=launch.until+.01f;g.evoDecoyUpdate(0);
    check("projection expires at six seconds without restoring stock",!g.evoDecoy.owners[local].active&&g.evoDecoyCharges()==0);
    auto refill=launch;refill.revision=g.evoDecoy.owners[local].revision+50;refill.serial=0;refill.active=false;refill.charges=1;refill.started=refill.until=refill.ended=0;
    g.evoDecoyRead(evoDecoyEncode(g.pvpm.epoch,refill).c_str());
    check("newer repeated snapshots cannot refund a spent same-life gadget",g.evoDecoyCharges()==0);
    g.pvpm.find(local)->life++;g.pvpAppliedLife=g.pvpm.find(local)->life;g.evoDecoyUpdate(0);
    check("actual new life grants exactly one new decoy",g.evoDecoyCharges()==1&&!g.evoDecoy.owners[local].active);
    check("a stale prior-life input cannot spend the respawn charge",!g.evoDecoyActivate(local,launch.life,999)&&g.evoDecoyCharges()==1);

    ready();g.colliders.push_back({{-2,0,-2},{2,3,2}});g.buildCollisionGrid();
    check("blocked deployment rejects without spending the gadget",!g.evoDecoyActivate(local,g.pvpAppliedLife,1)&&g.evoDecoyCharges()==1);
    g.colliders.clear();g.buildCollisionGrid();
    check("replaying rejected deployment cannot become an unexpected launch",!g.evoDecoyActivate(local,g.pvpAppliedLife,1)&&g.evoDecoyCharges()==1);
    check("fresh request succeeds after clearing the exit",g.evoDecoyActivate(local,g.pvpAppliedLife,2)&&g.evoDecoyCharges()==0);
    g.pvpm.find(local)->alive=false;g.evoDecoyUpdate(0);
    check("owner death dissolves its copy without a second kill",!g.evoDecoy.owners[local].active&&g.pvpm.find(local)->kills==0);

    ready();auto& opponent=g.pvpm.addPlayer(2,1,"DECOY_OWNER");opponent.life=1;opponent.health=100;opponent.alive=true;opponent.pos={0,0,-8};
    g.evoDecoyUpdate(0);check("opponent can deploy its own distinct copy",g.evoDecoyActivate(2,1,1));
    g.pvpm.t=.5f;g.evoDecoyUpdate(0);const auto before=g.evoDecoy.owners[2];
    const Vec3 eye=g.player.pos+Vec3(0,1.5f,0),aim=normalize(before.pos+Vec3(0,1.3f,0)-eye);
    g.colliders.push_back({{-2,0,-4.1f},{2,3,-3.9f}});g.buildCollisionGrid();
    g.evoDecoyShot(eye,aim,40,0,1);
    check("walls stop projection-hit validation",g.evoDecoy.owners[2].active);
    g.colliders.clear();g.buildCollisionGrid();g.pvpm.t+=.2f;
    g.evoDecoyShot(eye,aim,2,0,2);
    check("short rays cannot shatter a distant projection",g.evoDecoy.owners[2].active);
    g.pvpm.t+=.2f;g.evoDecoyShot(eye,aim,40,0,3);
    check("valid firearm ray shatters the human-shaped copy",!g.evoDecoy.owners[2].active&&g.evoDecoy.owners[2].brokenBy==local);
    const int revision=g.evoDecoy.owners[2].revision;g.evoDecoyShot(eye,aim,40,0,3);
    const auto* me=g.pvpm.find(local);const auto* enemy=g.pvpm.find(2);
    check("duplicate shatter cannot award health damage kills or promotions",g.evoDecoy.owners[2].revision==revision&&me->kills==0&&me->evolutionStage==0&&me->damage==0&&enemy->health==100&&enemy->alive);
    check("projection never creates a damageable roster or enemy entity",g.pvpm.pl.size()==2&&g.enemies.empty()&&g.net.players().empty());

    ready();auto& copyOwner=g.pvpm.addPlayer(2,1,"COPY_OWNER");copyOwner.life=1;copyOwner.pos={0,0,-8};
    g.evoDecoyUpdate(0);g.evoDecoyActivate(2,1,1);g.pvpm.t=.5f;
    auto* promoted=g.pvpm.find(local);promoted->evolutionStage=1;promoted->evolution.event=1;promoted->evolution.eventAt=.5f;
    const Vec3 promotedRay=normalize(g.evoDecoy.owners[2].pos+Vec3(0,1.3f,0)-eye);
    g.evoDecoyShot(eye,promotedRay,40,0,1);
    check("the original bullet may disperse a copy after its real target already triggered promotion",!g.evoDecoy.owners[2].active&&g.pvpm.find(local)->evolutionStage==1);

    ready();auto& decoyOwner=g.pvpm.addPlayer(2,1,"BOT_DISTRACTION");decoyOwner.life=1;decoyOwner.pos={0,0,-8};
    auto& botPlayer=g.pvpm.addPlayer(20,0,"BOT");botPlayer.life=1;botPlayer.pos={};
    g.evoDecoyUpdate(0);g.evoDecoyActivate(2,1,1);g.pvpm.find(2)->pos={25,0,-8};g.pvpm.find(local)->pos={30,0,30};g.pvpm.t=.5f;
    Enemy bot;bot.pvpBotId=20;bot.operatorWeapon=0;bot.pos={};bot.alive=true;bot.reaction=.1f;
    WeaponState botWeapon;botWeapon.mag=30;botWeapon.reserve=120;
    bool distracted=false;for(int i=0;i<60&&botWeapon.mag==30;i++)distracted=g.evoDecoyBot(bot,botWeapon,.05f);
    check("grounded bots spend a real round on a nearer believable copy without a kill",distracted&&botWeapon.mag==29&&!g.evoDecoy.owners[2].active&&g.pvpm.find(20)->kills==0&&g.pvpm.find(20)->damage==0);

    ready();g.pvpStart(PVP_TDM);g.evoDecoyUpdate(0);
    check("ordinary PvP mode has no decoys or preserved projection state",g.evoDecoyCharges()==0&&g.evoDecoy.owners.empty()&&!g.evoDecoyActivate(local,g.pvpAppliedLife,1));
    cleanup();logLine("[evodecoy] %d passed, %d failed",passed,failed);return failed;
}
