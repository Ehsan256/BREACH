#include "game.h"
#include "evolution_chaos.h"
#include "mapdef.h"
#include "menu_layout.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

int runEvolutionChaosTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[evolutionchaos] %s %s",ok?"PASS":"FAIL",name.c_str());};
    EvoChaosState off;evolutionChaosBegin(off,1,17,false);evolutionChaosTick(off,900);
    check("classic Evolution is OFF by default and never schedules an event",!matchset::Config().evolutionChaos&&off.serial==0&&off.phase()==0);
    EvoChaosState model;evolutionChaosBegin(model,42,123,true);model.pads.push_back({2,0,3});
    bool kinds[4]={},fair=true;
    for(int i=0;i<9;i++){
        const float t=model.nextAt;evolutionChaosTick(model,t);kinds[model.kind]=true;
        fair&=model.phase()==1&&model.beginsAt-t==4&&model.endsAt-model.beginsAt==14&&model.nextAt-t>=70&&model.nextAt-t<=86;
        evolutionChaosTick(model,model.beginsAt-.01f);fair&=model.phase()==1;
        evolutionChaosTick(model,model.beginsAt);fair&=model.phase()==2;
        evolutionChaosTick(model,model.endsAt);fair&=model.phase()==0;
    }
    check("all three events rotate with four-second warnings and bounded cooldowns",fair&&kinds[1]&&kinds[2]&&kinds[3]);
    EvoChaosState peer;check("late snapshot preserves exact shared schedule and pad geometry",evolutionChaosDecode(evolutionChaosEncode(model),42,peer)&&peer.kind==model.kind&&peer.serial==model.serial&&peer.phase()==model.phase()&&peer.pads.size()==1&&length2(peer.pads[0]-model.pads[0])<.00001f);
    const auto good=evolutionChaosEncode(model);auto stale=model;stale.serial--;stale.clock-=20;
    check("old epochs replayed packets and malformed payloads cannot replace state",!evolutionChaosDecode(good,41,peer)&&!evolutionChaosDecode(evolutionChaosEncode(stale),42,peer)&&!evolutionChaosDecode(good+" rubbish",42,peer)&&!evolutionChaosDecode("EC 42 1 1 1 1 nan 0 4 18 70 0",42,peer)&&peer.serial==model.serial);
    EvoChaosState discontinuity=model;evolutionChaosTick(discontinuity,100000);
    check("a long hitch schedules one warned event rather than a burst of missed events",discontinuity.serial==model.serial+1&&discontinuity.phase()==1&&discontinuity.beginsAt==100004);

    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readonly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;g_set.autoReload=false;
    auto game=std::make_unique<Game>();auto& g=*game;
    const auto* map=mapDefByKey("foundry");
    if(!map){check("foundry fixture exists",false);prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;g_set=settings;return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.pvpBotCount=0;
    g.matchApplied.evolutionChaos=true;
    check("real Evolution match accepts opt-in chaos",g.pvpStart(PVP_EVOLUTION)&&g.evoChaos.enabled);
    check("real arena produces reachable floor launch pads",!g.evoChaos.pads.empty());
    bool safe=!g.evoChaos.pads.empty();
    for(const auto& p:g.evoChaos.pads){
        safe&=!g.circleBlocked(p.x,p.z,p.y,1.4f,4.6f,0)&&g.ceilingHeightAt(p.x,p.z,.4f,p.y+.05f)>p.y+4.5f&&!g.trav.waterAt(p);
        for(const auto& spawn:g.pvpm.rules->ffa)safe&=length2(p-spawn.pos)>=15.99f;
    }
    check("pad placements have launch headroom and avoid authored spawns",safe);
    Vec3 floor=g.evoChaos.pads.empty()?g.player.pos:g.evoChaos.pads[0];
    const int id=g.pvpLocalId();
    auto force=[&](int kind){g.pvpm.t+=25;g.evoChaos.kind=kind;g.evoChaos.serial++;g.evoChaos.enabled=true;g.evoChaos.clock=g.pvpm.t;g.evoChaos.warningAt=g.pvpm.t-4;g.evoChaos.beginsAt=g.pvpm.t;g.evoChaos.endsAt=g.pvpm.t+14;g.evoChaos.nextAt=g.pvpm.t+72;g.evoChaos.leases.clear();};
    auto place=[&](){g.clearGameplayInput();g.state=ST_PLAY;g.player.pos=floor;g.player.vel={};g.player.onGround=true;g.player.rootT=0;g.player.mantleT=0;g.player.health=100;g.pvpm.find(id)->health=100;g.pvpm.find(id)->pos=floor;g.pvpm.find(id)->alive=true;};
    auto jump=[&](){place();float top=floor.y;g.keys[g_set.key[ACT_JUMP]]=true;for(int i=0;i<200;i++){g.updatePlayer(.01f);g.keys[g_set.key[ACT_JUMP]]=false;top=std::max(top,g.player.pos.y);if(i>3&&g.player.onGround)break;}return top-floor.y;};
    g.evoChaos.enabled=false;const float normal=jump();force(EVO_CHAOS_GRAVITY);const float moon=jump();
    check("low gravity changes the actual jump arc and safely lands",normal>1.f&&normal<1.1f&&moon>1.5f&&moon<1.75f&&g.player.onGround&&g.player.health==100);
    g.evoChaos.clock=g.evoChaos.endsAt;const float restored=jump();
    check("gravity restores exactly at expiry without a respawn",std::fabs(restored-normal)<.02f&&g.evolutionChaosGravityScale()==1);
    force(EVO_CHAOS_GRAVITY);place();
    const size_t boxes=g.colliders.size();g.colliders.push_back({floor+Vec3(-2,2.25f,-2),floor+Vec3(2,2.5f,2)});g.buildCollisionGrid();
    const float underRoof=jump();check("low-gravity jump respects the actual ceiling capsule",underRoof<.5f&&g.player.onGround);
    g.colliders.resize(boxes);g.buildCollisionGrid();
    force(EVO_CHAOS_PADS);place();const float hp=g.player.health;g.updatePlayer(.01f);
    check("walking onto a holographic pad launches the real body",g.player.vel.y>9.f&&g.player.pos.y>floor.y&& !g.player.onGround);
    const int life=g.pvpm.find(id)->life;
    check("same pad cannot double-trigger during its lease or in midair",g.evolutionChaosPadImpulse(id,life,floor,true)==0&&g.evolutionChaosPadImpulse(id,life,floor,false)==0);
    float apex=g.player.pos.y;for(int i=0;i<150&&!g.player.onGround;i++){g.updatePlayer(.01f);apex=std::max(apex,g.player.pos.y);}
    check("pad launch has a bounded real arc and no arbitrary landing damage",apex-floor.y>2.2f&&apex-floor.y<2.5f&&g.player.onGround&&g.player.health==hp);
    g.pvpm.find(id)->alive=false;check("dead bodies cannot activate launch pads",g.evolutionChaosPadImpulse(id,life+1,floor,true)==0);g.pvpm.find(id)->alive=true;
    g.evoChaos.clock=g.evoChaos.endsAt;check("expired pads immediately stop issuing impulses",g.evolutionChaosPadImpulse(id,life,floor,true)==0);
    force(EVO_CHAOS_PADS);const int botId=g.msAddBot(matchset::PICK_RANDOM,matchset::SKILL_EASY);
    Enemy* body=nullptr;for(auto& e:g.enemies)if(e.pvpBotId==botId)body=&e;
    if(body){
        body->pos=floor;body->vel={};g.pvpm.find(botId)->pos=floor;
        g.player.pos=floor+Vec3(0,0,8);g.pvpm.find(id)->pos=g.player.pos;g.pvpm.find(id)->protectUntil=100000;
        g.updatePvpBots(.01f);
        check("offline bot body uses the same pad launch physics",body->vel.y>9.f&&body->pos.y>floor.y);
        float top=body->pos.y;for(int i=0;i<125;i++){g.updatePvpBots(.01f);top=std::max(top,body->pos.y);}
        check("bot launch returns to a colliding floor without a navigation snap",top-floor.y>2.2f&&top-floor.y<2.5f&&std::fabs(body->vel.y)<.01f&&std::fabs(body->pos.y-g.groundHeightAt(body->pos.x,body->pos.z,.34f,body->pos.y,0))<.08f);
        g.msRemoveBot(botId);
    }else check("offline bot fixture spawns",false);
    // The ladder is shuffled: reload a magazine gun that this rotation really issues.
    int gun=-1;for(int stage=0;stage<20&&gun<0;++stage){const int w=g.pvpm.evolutionWeapon(stage);
        if(w>=0&&WEAPONS[w].kind==0&&WEAPONS[w].magSize>1&&!reloadProfile(w).shell){gun=w;g.pvpm.find(id)->evolutionStage=stage;}}
    if(gun<0){check("the rotation issues a magazine gun",false);gun=W_M4;}
    auto reload=[&](){place();g.pvpEvolutionSyncLoadout();g.curWeapon=gun;auto& w=g.weapons[gun];w=WeaponState();w.mag=0;w.reserve=weaponMagSize(w,gun)*2;g.pvpDroneLaunchT=0;g.startReload();float elapsed=0;
        for(int i=0;i<2400&&w.reloading;i++){g.updateWeapons(1.f/240);elapsed+=1.f/240;}return w.mag==weaponMagSize(w,gun)?elapsed:0.f;};
    g.evoChaos.enabled=false;const float standardReload=reload();force(EVO_CHAOS_OVERCLOCK);const float clockedReload=reload();
    logLine("[evolutionchaos] gun %d reload %.4f overclocked %.4f reserve %d",gun,standardReload,clockedReload,g.weapons[gun].reserve);
    check("Overclock accelerates the real reload animation without creating rounds",standardReload>0&&clockedReload>0&&std::fabs(clockedReload/standardReload-.8f)<.01f&&g.weapons[gun].reserve==weaponMagSize(g.weapons[gun],gun));
    g.pvpm.find(id)->evolution.deathsAtStage=3;
    check("comeback plus Overclock uses a bounded reload multiplier",g.modesReloadMul()<=1.501f&&g.modesReloadMul()>=1.49f);
    g.matchDraft=g.matchApplied;g.matchDraft.evolutionChaos=false;g.msApplyDraft();
    check("applying another in-match rule cannot disable host chaos",g.matchApplied.evolutionChaos);
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);
    check("rematch retains host choice with a fresh schedule and no stale event",g.evoChaos.enabled&&g.evoChaos.serial==0&&g.evoChaos.phase()==0&&g.evoChaos.leases.empty());
    g.pvpm.over=true;g.evolutionChaosUpdate(.01f);
    check("match completion removes all physics modifiers",g.evolutionChaosGravityScale()==1&&g.evolutionChaosReloadMul()==1&&!g.evoChaos.enabled);
    g.pvpStop();g.pvpStart(PVP_TDM);force(EVO_CHAOS_GRAVITY);
    check("stale chaos state cannot affect normal PvP modes",g.evolutionChaosGravityScale()==1&&g.evolutionChaosReloadMul()==1&&g.evolutionChaosPadImpulse(g.pvpLocalId(),1,floor,true)==0);
    g.pvpStop();g.state=ST_MENU;g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_EVOLUTION;g.mu.page=PG_PLAY;g.matchApplied.evolutionChaos=false;g.matchDraft=g.matchApplied;g.matchDraft.evolutionChaos=true;g.msApplyDraft();
    std::vector<MenuRow> rows;g.menuBuildRows(rows);bool row=false;for(const auto& r:rows)if(r.id==RID_MATCHSET)row=r.enabled&&r.value=="1 CHANGED";
    check("offline setup exposes an enabled working optional chaos choice",row&&g.matchApplied.evolutionChaos);
    g.matchApplied.evolutionChaos=false;g.state=ST_PLAY;g.pvpStart(PVP_EVOLUTION);g.pvpm.t=1000;g.evolutionChaosUpdate(.1f);
    check("a full disabled match cannot accidentally schedule any event",!g.evoChaos.enabled&&g.evoChaos.serial==0&&g.evolutionChaosGravityScale()==1&&g.evolutionChaosReloadMul()==1);
    g.pvpStop();prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;g_set=settings;
    logLine("[evolutionchaos] %d passed %d failed",passed,failed);return failed;
}

int runEvolutionChaosNetTests(Game&){
    int passed=0,failed=0;auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[evolutionchaosnet] %s %s",ok?"PASS":"FAIL",name.c_str());};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readonly=prog::g_profReadOnly;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();auto& h=*host;auto& c=*client;auto& l=*late;bool joinedLate=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&l}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;};
    const auto* map=mapDefByKey("foundry");if(!map){check("native map exists",false);cleanup();return failed;}
    for(auto* g:{&h,&c,&l}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->hostilesEnabled=false;g->pvpBotCount=0;g->demo=false;g->state=ST_PLAY;g->clearGameplayInput();}
    constexpr int port=25988;
    if(!h.net.host(port,false,map->id,"CHAOS HOST")){check("UDP host binds",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","CHAOS CLIENT");
    DWORD handshake=GetTickCount()+800;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(handshake-GetTickCount())>0);
    check("real UDP client joins",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    h.matchApplied.evolutionChaos=true;h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,1,0,false,h.matchApplied);
    // Positive simulation time is essential: snapshots/late-join heartbeats
    // use match time, while actual UDP reliability uses the wall clock.
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c}){g->frameTime=.005f;g->update(.005f);}if(joinedLate){l.frameTime=.005f;l.update(.005f);}Sleep(2);}while((int)(end-GetTickCount())>0);};
    drain(220);check("LAN lobby transmits the host optional rule bit",c.net.sessionRules.evolutionChaos);
    check("authority starts a live Evolution round",h.pvpStart(PVP_EVOLUTION));drain(1300);
    check("client receives host choice schedule and safe pad positions",c.pvpEvolutionOn()&&c.evoChaos.enabled&&c.evoChaos.epoch==h.pvpm.epoch&&c.evoChaos.pads.size()==h.evoChaos.pads.size());
    const auto serial=h.evoChaos.serial;c.net.sendModeInput("EC 1 1 1 999 3 10 6 10 24 80 0");drain(120);
    check("client cannot issue its own event schedule",h.evoChaos.serial==serial);
    c.state=ST_MENU;c.matchApplied.evolutionChaos=false;c.matchDraft=c.matchApplied;c.matchDraft.evolutionChaos=true;c.msApplyDraft();check("client menu cannot toggle host rules",!c.matchApplied.evolutionChaos);c.state=ST_PLAY;
    auto force=[&](int kind,bool warning){h.pvpm.t+=30;h.evoChaos.enabled=true;h.evoChaos.serial++;h.evoChaos.kind=kind;h.evoChaos.clock=h.pvpm.t;
        h.evoChaos.warningAt=h.pvpm.t-(warning?0:4);h.evoChaos.beginsAt=h.evoChaos.warningAt+4;h.evoChaos.endsAt=h.evoChaos.beginsAt+14;h.evoChaos.nextAt=h.pvpm.t+72;h.evoChaos.sendAt=0;h.net.sendPvp(evolutionChaosEncode(h.evoChaos),true);drain(250);};
    bool all=true;
    for(int kind:{EVO_CHAOS_GRAVITY,EVO_CHAOS_PADS,EVO_CHAOS_OVERCLOCK}){
        force(kind,true);check(std::string(evolutionChaosName(kind))+" gives the remote peer the same warning",c.evoChaos.kind==kind&&c.evoChaos.phase()==1&&std::fabs(c.evoChaos.beginsAt-h.evoChaos.beginsAt)<.01f);
        h.pvpm.t=h.evoChaos.beginsAt;h.evolutionChaosUpdate(0);drain(250);
        const bool active=c.evoChaos.active(kind)&&h.evoChaos.active(kind);all&=active;
        check(std::string(evolutionChaosName(kind))+" activates on both peers",active&&c.evolutionChaosGravityScale()==h.evolutionChaosGravityScale()&&c.evolutionChaosReloadMul()==h.evolutionChaosReloadMul());
        if(kind==EVO_CHAOS_PADS&&!h.evoChaos.pads.empty()){
            const Vec3 p=h.evoChaos.pads[0];for(auto* g:{&h,&c}){g->player.pos=p;g->player.vel={};g->player.onGround=true;g->clearGameplayInput();g->updatePlayer(.01f);}
            check("actual host and client bodies both launch from the same pad",h.player.vel.y>9&&c.player.vel.y>9);
        }
        h.pvpm.t=h.evoChaos.endsAt;h.evolutionChaosUpdate(0);drain(250);
        check(std::string(evolutionChaosName(kind))+" restores on both peers at expiry",c.evoChaos.phase()==0&&c.evolutionChaosGravityScale()==1&&c.evolutionChaosReloadMul()==1);
    }
    force(EVO_CHAOS_PADS,false);l.net.beginJoin(port,"127.0.0.1","LATE CHAOS");joinedLate=true;drain(1500);
    check("late join receives current event rather than restarting its timer",l.net.status()==NET_READY&&l.pvpEvolutionOn()&&l.evoChaos.active(EVO_CHAOS_PADS)&&l.evoChaos.serial==h.evoChaos.serial&&std::fabs(l.evoChaos.endsAt-h.evoChaos.endsAt)<.01f&&l.evoChaos.pads.size()==h.evoChaos.pads.size());
    const auto old=evolutionChaosEncode(h.evoChaos);h.pvpStop();h.matchApplied.evolutionChaos=false;h.pvpStart(PVP_EVOLUTION);drain(1500);
    h.net.sendPvp(old,true);drain(200);
    check("disabled rematch clears every peer and rejects previous-epoch state",!h.evoChaos.enabled&&!c.evoChaos.enabled&&!l.evoChaos.enabled&&c.evoChaos.epoch==h.pvpm.epoch&&c.evolutionChaosGravityScale()==1&&l.evolutionChaosReloadMul()==1);
    check("all three distinct native UDP events executed",all);cleanup();logLine("[evolutionchaosnet] %d passed %d failed",passed,failed);return failed;
}
