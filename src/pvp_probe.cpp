// Opt-in native capture fixture: a real local UDP opponent uses normal weapons,
// authoritative damage and respawn. No HUD events or kill counters are inserted.
#include "game.h"
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>

void pvpNativeProbe(Game& game,float dt) {
    static Game* owner=nullptr;
    if(owner&&owner!=&game)return;
    const char* request=std::getenv("MW4_PVP_PROBE");
    if(!request||!*request||!game.demo||game.shotPath.empty())return;
    static std::unique_ptr<Game> peer;
    static std::string mode;
    static Vec3 localPos,remotePos;
    static bool begun=false,fired=false,wasDead=false,logged=false;
    if(!owner) {
        owner=&game;mode=request;
        if(mode!="kill"&&mode!="dead"&&mode!="respawn"&&mode!="radar")mode="kill";
        if(!pvpRulesForMap(game.mapIndex)||game.net.active()) {
            logLine("[pvp-probe] requires an offline demo on a registered PvP map");return;
        }
        bool lane=false;
        for(int z=-12;z<=20&&!lane;z+=4)for(int x=-20;x<=20&&!lane;x+=4) {
            Vec3 p(float(x),0,float(z)),q=p+Vec3(0,0,-6);
            if(!game.circleBlocked(p.x,p.z,0,.4f,1.9f,0)&&!game.circleBlocked(q.x,q.z,0,.4f,1.9f,0)&&
               game.lineOfSight(p+Vec3(0,1.65f,0),q+Vec3(0,1.65f,0))){localPos=p;remotePos=q;lane=true;}
        }
        if(!lane){logLine("[pvp-probe] no unobstructed native firing lane");return;}
        game.pvpStop();game.gameMode=MODE_PRACTICE;game.demoStatic=true;game.clearGameplayInput();
        game.playerName="ALPHA";game.hostilesEnabled=false;game.enemies.clear();
        if(!game.net.host(25972,false,game.mapIndex,"ALPHA")||!game.pvpStart(PVP_TDM)) {
            logLine("[pvp-probe] unable to start loopback host");return;
        }
        peer=std::make_unique<Game>();peer->mapIndex=game.mapIndex;peer->gameMode=MODE_PRACTICE;
        peer->buildLevel();peer->resetGame();peer->state=ST_PLAY;peer->hostilesEnabled=false;
        peer->playerName="BRAVO";peer->demo=false;peer->clearGameplayInput();
        peer->net.beginJoin(25972,"127.0.0.1","BRAVO");
        logLine("[pvp-probe] mode=%s; real UDP peer joining; screenshot frame=%d",mode.c_str(),game.shotFrame);
    }
    if(!peer)return;
    peer->frameTime=dt;peer->update(dt);
    if(peer->net.status()!=NET_READY||!peer->pvpOn())return;
    if(!begun) {
        begun=true;
        game.player.pos=localPos;peer->player.pos=remotePos;
        game.player.yaw=0;peer->player.yaw=PI;game.player.pitch=peer->player.pitch=0;
        game.player.vel=peer->player.vel={};
        logLine("[pvp-probe] real opponent ready id=%d team=%d",peer->net.myId(),peer->net.myTeam());
    }
    const bool viewingOpponent=mode=="kill"||mode=="radar";
    Game& shooter=viewingOpponent?game:*peer;
    Game& victim=viewingOpponent?*peer:game;
    int lead=mode=="kill"?48:mode=="dead"?65:190;
    int beginFrame=std::max(90,game.shotFrame-lead);
    if(mode!="radar"&&game.frameNo>=beginFrame&&!wasDead&&victim.state==ST_PLAY) {
        // Keep the two real operators facing one another during the exchange.
        game.player.yaw=0;peer->player.yaw=PI;game.player.pitch=peer->player.pitch=0;
        shooter.aiming=true;shooter.adsT=1;
        int magazine=shooter.weapons[shooter.curWeapon].mag;
        shooter.tryFire();fired|=shooter.weapons[shooter.curWeapon].mag<magazine;
    }
    if(victim.state==ST_DEAD)wasDead=true;
    if(!logged&&game.frameNo>=game.shotFrame-1) {
        logged=true;
        const auto* stats=game.pvpm.find(shooter.net.myId());
        logLine("[pvp-probe] result mode=%s fired=%d died=%d victimState=%d health=%.1f deathTime=%.2f kills=%d confirmation=%d",
            mode.c_str(),fired?1:0,wasDead?1:0,victim.state,victim.player.health,victim.player.deathTimer,
            stats?stats->kills:-1,shooter.hfx.pvpKill.newest);
    }
}
