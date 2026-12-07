#include "game.h"
#include "mapdef.h"
#include <cmath>
#include <memory>

int runEvolutionArcadeTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[evolutionarcade] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,ro=prog::g_profReadOnly;
    auto restore=[&](){g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=ro;};
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto owned=std::make_unique<Game>();auto& g=*owned;const auto* map=mapDefByKey("foundry");
    if(!map){check("authored test arena available",false);restore();return fail;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    check("starts Evolution",g.pvpStart(PVP_EVOLUTION));const int me=g.pvpLocalId();
    g.pvpm.addPlayer(80,0,"RIVAL");g.pvpm.addPlayer(81,0,"OTHER");
    for(auto& p:g.pvpm.pl){p.alive=p.present=true;p.life=1;p.protectUntil=0;p.armor=0;p.health=100;}
    g.pvpm.t=10;g.evoRivalryUpdate(0);
    check("no free rush at round start",g.pvpm.evolutionRushScale(me)==1);
    auto kill=[&](int k,int v){auto* target=g.pvpm.find(v);target->alive=true;target->health=100;target->armor=0;target->protectUntil=0;
        auto* attacker=g.pvpm.find(k);attacker->alive=true;attacker->health=100;attacker->protectUntil=0;
        if(v==me){g.state=ST_PLAY;g.player.health=100;g.spawnShield=0;}
        return g.pvpDamage(k,v,1000,false,attacker->pos,g.pvpm.evolutionWeapon(attacker->evolutionStage));};
    check("real valid kill grants bounded two-second rush",kill(me,80)&&g.pvpm.evolutionRushScale(me)==1.2f);
    g.pvpEvolutionSyncLoadout();check("promotion equips new weapon with quicker draw",g.weapons[g.curWeapon].switchTimer==.26f);
    const auto seq=g.evoRivalry.seq;g.pvpHandleKill(me,80,false,g.curWeapon);
    check("duplicate dead-victim kill does not award score or rivalry",g.evoRivalry.seq==seq&&g.pvpm.find(me)->kills==1);
    g.pvpm.t+=1.9f;check("rush remains active before two seconds",g.pvpm.evolutionRushScale(me)==1.2f);
    check("second kill refreshes without stacking",kill(me,81)&&g.pvpm.evolutionRushScale(me)==1.2f);
    g.pvpm.t+=2;check("rush expires at two seconds",g.pvpm.evolutionRushScale(me)==1);
    kill(me,80);g.pvpm.t+=.2f;kill(me,80);
    check("three unanswered kills against same rival trigger domination",g.evoRivalry.card.kind==1&&g.evoRivalry.card.killer==me&&g.evoRivalry.card.victim==80);
    const auto d=g.evoRivalry.duels.at({std::min(me,80),std::max(me,80)});
    check("other opponents do not corrupt head-to-head scores",d.run==3&&(d.a==me?d.ak:d.bk)==3);
    kill(80,me);
    check("revenge breaks a dominating rival's streak",g.evoRivalry.card.kind==2&&g.evoRivalry.card.killer==80&&g.evoRivalry.duels.at({std::min(me,80),std::max(me,80)}).run==1);
    check("death removes rush immediately",g.pvpm.evolutionRushScale(me)==1);
    auto respawn=[&](){const float wait=g.pvpm.rules->respawnDelay+.1f;g.pvpm.t+=wait;g.gameTime+=wait;g.player.deathTimer=wait;g.pvpSpawnLocal();return g.state==ST_PLAY&&g.pvpAppliedLife==g.pvpm.find(me)->life;};
    const int oldLife=g.pvpm.find(me)->life;const bool aliveAgain=respawn();
    check("respawn after the real cooldown restores a body without previous rush",aliveAgain&&g.pvpm.find(me)->life>oldLife&&g.pvpm.evolutionRushScale(me)==1);

    // Measure the actual player movement integration on a collision-free lane.
    Vec3 lane;bool found=false;
    for(float z=g.bounds.minZ+3;z<g.bounds.maxZ-3&&!found;z+=2)for(float x=g.bounds.minX+3;x<g.bounds.maxX-3&&!found;x+=2){
        Vec3 at(x,0,z);at.y=g.groundHeightAt(x,z,.4f,0,0);bool clear=true;
        for(float n=0;n<8&&clear;n+=.5f){Vec3 p=at+Vec3(0,0,-n);clear=!g.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)&&std::fabs(g.groundHeightAt(p.x,p.z,.4f,p.y,0)-p.y)<.1f;}
        if(clear){lane=at;found=true;}
    }
    check("movement test uses a real clear map lane",found);
    if(found){
        auto speed=[&](bool rush){g.clearGameplayInput();g.state=ST_PLAY;g.player.pos=lane;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=true;g.player.rootT=g.player.mantleT=0;g.player.launch={};g.player.stamina=1;g.curWeapon=W_M4;g.aiming=false;g.freecam=false;
            auto* p=g.pvpm.find(me);p->alive=true;p->health=100;p->evolution.combo=rush?1:0;p->evolution.event=10;p->evolution.eventAt=g.pvpm.t;
            g.keys[g_set.key[ACT_FORWARD]]=true;for(int i=0;i<90;i++)g.updatePlayer(1.f/120.f);g.clearGameplayInput();return std::sqrt(g.player.vel.x*g.player.vel.x+g.player.vel.z*g.player.vel.z);};
        const float normal=speed(false),rush=speed(true);logLine("[evolutionarcade] measured movement normal=%.3f rush=%.3f",normal,rush);
        check("real movement speed increases twenty percent",normal>3&&std::fabs(rush/normal-1.2f)<.025f);
    }
    auto* local=g.pvpm.find(me);local->evolutionStage=2;g.pvpm.find(81)->evolutionStage=9;g.evoRivalryUpdate(0);
    local->evolutionStage=7;g.evoRivalryUpdate(0);
    check("comeback award records recovered deficit",g.evoRivalry.awards.at(me).comeback>=5);
    bool deathsCounted=true;for(int i=0;i<4;i++){deathsCounted&=kill(80,me);deathsCounted&=respawn();}local=g.pvpm.find(me);local->evolutionStage++;g.evoRivalryUpdate(0);
    check("four real deaths and respawns survive a later promotion in the struggle award",deathsCounted&&g.evoRivalry.awards.at(me).struggle==4);
    local->evolutionStage=PVP_EVOLUTION_STAGES-1;local->alive=true;g.evoRivalryUpdate(0);g.pvpm.t+=.7f;local->alive=false;g.evoRivalryUpdate(0);
    check("short-lived finalist records actual life duration",std::fabs(g.evoRivalry.awards.at(me).shortestFinal-.7f)<.005f);

    EvoRivalryState mirror;mirror.epoch=g.pvpm.epoch;bool decoded=true;for(const auto& wire:evoRivalryEncodeState(g.evoRivalry))decoded&=evoRivalryDecode(mirror,wire);
    check("state snapshots preserve duel scores and award records",decoded&&mirror.duels.size()==g.evoRivalry.duels.size()&&mirror.awards.at(me).struggle==4);
    EvoRivalryEvent received;const auto staleEvent=g.evoRivalry.card;
    const auto& latest=g.evoRivalry.duels.at({std::min(me,80),std::max(me,80)});
    EvoRivalryEvent event;event.seq=latest.seq;event.killer=latest.owner;event.victim=latest.owner==latest.a?latest.b:latest.a;event.kind=latest.run==3?1:0;event.at=g.pvpm.t;event.duel=latest;
    const auto wire=evoRivalryEncodeEvent(g.pvpm.epoch,event);
    check("newer pair repair suppresses an older delayed domination card",staleEvent.seq<latest.seq&&evoRivalryDecode(mirror,evoRivalryEncodeEvent(g.pvpm.epoch,staleEvent),&received)&&received.seq==0&&mirror.duels.at({latest.a,latest.b}).seq==latest.seq);
    check("live rivalry event decodes once after repair state",evoRivalryDecode(mirror,wire,&received)&&received.seq==event.seq);
    check("duplicate live event cannot replay animation",evoRivalryDecode(mirror,wire,&received)&&received.seq==0);
    check("stale epochs and malformed counts are rejected",!evoRivalryDecode(mirror,"EVR P 999999 1 1 2 3 0 1 3")&&!evoRivalryDecode(mirror,wire+" BAD"));
    check("nonfinite event time rejected",!evoRivalryDecode(mirror,"EVR E "+std::to_string(mirror.epoch)+" 900 1 2 1 nan 1 2 3 0 1 3"));
    const int epoch=g.pvpm.epoch;g.pvpStop();g.pvpStart(PVP_EVOLUTION);
    check("new round resets rivalries awards rush and scores",g.pvpm.epoch!=epoch&&g.evoRivalry.duels.empty()&&g.evoRivalry.awards.empty()&&g.pvpm.find(me)->kills==0&&g.pvpm.evolutionRushScale(me)==1);
    EvoRivalryState newRound;newRound.epoch=g.pvpm.epoch;
    check("codec cannot import an old-round event into a new round",!evoRivalryDecode(newRound,wire,&received)&&received.seq==0&&newRound.duels.empty());
    event.seq=event.duel.seq=1;event.kind=0;event.duel.ak=event.killer==event.duel.a?1:0;event.duel.bk=event.killer==event.duel.b?1:0;event.duel.run=1;
    check("new epoch accepts its fresh first event with a reset sequence",evoRivalryDecode(newRound,evoRivalryEncodeEvent(newRound.epoch,event),&received)&&received.seq==1&&newRound.duels.size()==1);
    g.pvpStop();g.pvpStart(PVP_FFA);g.pvpm.find(me)->evolution.combo=4;g.pvpm.find(me)->evolution.event=1;g.pvpm.find(me)->evolution.eventAt=g.pvpm.t;g.evoRivalryUpdate(.1f);
    check("ordinary PvP has no rush or rivalry modifiers",g.pvpm.evolutionRushScale(me)==1&&g.evoRivalry.duels.empty());
    g.pvpStop();restore();
    logLine("[evolutionarcade] %d passed, %d failed",pass,fail);return fail;
}

int runEvolutionArcadeNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[evolutionarcadenet] %s %s",ok?"PASS":"FAIL",label);};
    Net host,client;const int port=26021;check("bind actual UDP host",host.host(port,false,0,"RIVAL_HOST"));client.beginJoin(port,"127.0.0.1","RIVAL_CLIENT");
    auto pump=[&](int ms){DWORD until=GetTickCount()+ms;do{host.update(0);client.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);};pump(650);
    check("actual peer completes protocol39 handshake",client.status()==NET_READY&&host.peerCount()==2);
    PvpRules rules;rules.modeMask=1u<<PVP_EVOLUTION;rules.ffa.push_back({{0,0,0},0});rules.fallback=rules.ffa;
    PvpMatch m;m.start(rules,PVP_EVOLUTION);m.epoch=45;m.addPlayer(1,0,"HOST");m.addPlayer(2,0,"CLIENT");for(auto& p:m.pl){p.life=1;p.protectUntil=0;}m.t=10;
    EvoRivalryState s;s.epoch=m.epoch;EvoRivalryEvent e;
    for(int i=1;i<=3;i++){m.find(2)->alive=true;m.find(2)->health=100;m.kill(1,2,false,m.evolutionWeapon(m.find(1)->evolutionStage));evoRivalryKill(s,m,1,2,i,e);}
    host.sendPvp(evoRivalryEncodeEvent(m.epoch,e),true);host.sendPvp(pvpEncodeState(m.snapshot()),true);for(auto& line:evoRivalryEncodeState(s))host.sendPvp(line,false);pump(450);
    EvoRivalryState mirror;mirror.epoch=m.epoch;PvpMatch remote;remote.start(rules,PVP_EVOLUTION);remote.addPlayer(1,0,"HOST");remote.addPlayer(2,0,"CLIENT");int events=0;
    for(auto& line:client.evPvp){EvoRivalryEvent found;if(evoRivalryDecode(mirror,line,&found)&&found.seq)events++;PvpSnapshot snap;if(pvpDecodeState(line.c_str(),snap))remote.apply(snap);}
    check("host and connected client agree on domination and exact duel score",events==1&&mirror.duels.count({1,2})&&mirror.duels.at({1,2}).ak==3&&mirror.duels.at({1,2}).run==3);
    check("rush propagates through authoritative match snapshots",remote.evolutionRushScale(1)==m.evolutionRushScale(1)&&remote.evolutionRushScale(1)==1.2f);
    client.evPvp.clear();host.sendPvp(evoRivalryEncodeEvent(m.epoch,e),true);pump(150);int replayed=0;for(auto& line:client.evPvp){EvoRivalryEvent found;evoRivalryDecode(mirror,line,&found);if(found.seq)replayed++;}
    check("repeated wire events cannot duplicate rivalry celebrations",replayed==0);
    host.evPvp.clear();client.sendPvp(evoRivalryEncodeEvent(m.epoch,e),true);pump(150);check("client cannot author host rivalry awards",host.evPvp.empty());
    host.leave();client.leave();logLine("[evolutionarcadenet] %d passed, %d failed",pass,fail);return fail;
}
