// Complete weapon ladder through the real Game attack, projectile and UDP paths.
#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

int runPvpEvolutionNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const std::string& label,bool ok){(ok?passed:failed)++;logLine("[evolutionnet] %s %s",ok?"PASS":"FAIL",label.c_str());};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;g_set.autoReload=true;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& h=*host;Game& c=*client;
    auto cleanup=[&](){for(auto* g:{&h,&c}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const auto* map=mapDefByKey("foundry");check("real authored arena is registered",map!=nullptr);
    if(!map){cleanup();return failed;}
    for(auto* g:{&h,&c}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();
        g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();
        g->net.setPreferredTeam(0);
    }
    h.playerName="EVOLUTION_HOST";c.playerName="EVOLUTION_CHALLENGER";
    constexpr int port=25975;
    if(!h.net.host(port,false,map->id,h.playerName.c_str())){check("bind real Evolution UDP session",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());
    DWORD handshakeEnd=GetTickCount()+700;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(handshakeEnd-GetTickCount())>0);
    check("actual LAN handshake joins the requested same-color team",c.net.status()==NET_READY&&h.net.peerCount()==2&&h.net.myTeam()==c.net.myTeam());
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId();
    check("host begins Evolution",h.pvpStart(PVP_EVOLUTION));
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int milliseconds){DWORD end=GetTickCount()+milliseconds;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){int n=(int)std::ceil(seconds/.02f);for(int i=0;i<n;i++)step(.02f);drain(100);};
    drain(600);
    check("client adopts host mode and starting weapon without local match authority",c.pvpEvolutionOn()&&c.curWeapon==0&&c.pvpAppliedLife>0&&c.net.ffa()&&h.net.ffa());
    if(!c.pvpEvolutionOn()||!c.pvpAppliedLife){cleanup();return failed;}
    Vec3 lane;bool found=false;
    for(int z=-32;z<=32&&!found;z+=4)for(int x=-32;x<=32&&!found;x+=4) {
        Vec3 from(float(x),0,float(z)),target=from+Vec3(0,0,-6);
        if(!h.circleBlocked(from.x,from.z,0,.4f,1.9f,0)&&!h.circleBlocked(target.x,target.z,0,.4f,1.9f,0)&&
           h.lineOfSight(from+Vec3(0,1.6f,0),target+Vec3(0,1.4f,0))) {lane=from;found=true;}
    }
    check("fixture finds an unobstructed actual-map shooting lane",found);
    if(!found){cleanup();return failed;}
    auto lineUp=[&](float distance){
        c.player.pos=lane;h.player.pos=lane+Vec3(0,0,-distance);
        c.player.yaw=0;h.player.yaw=PI;c.player.pitch=h.player.pitch=0;
        for(auto* g:{&h,&c}){g->player.vel={};g->player.onGround=true;g->clearGameplayInput();g->netPushLocal();}
        drain(220);
    };
    advance(2.1f);lineUp(6);
    const int epoch=h.pvpm.epoch;
    bool completed=true;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++) {
        const int wi=pvpEvolutionWeapon(stage);
        if(stage){advance(4.15f);lineUp(wi==4?2.f:6.f);}
        check("stage "+std::to_string(stage+1)+" equips "+WEAPONS[wi].name+" on the remote player",
              c.curWeapon==wi&&h.pvpm.find(cid)&&h.pvpm.find(cid)->evolutionStage==stage&&c.pvpm.find(cid)->evolutionStage==stage);
        if(wi==6) {
            const float health=h.player.health;
            c.net.hitPlayer(hid,1000,false,false,6);drain(180);
            check("forged launcher hitscan cannot bypass host projectile simulation",h.player.health==health&&h.pvpm.find(cid)->evolutionStage==stage);
            // Real input, ordinary reloads and authenticated TR requests. Aiming
            // down hits the nearby floor inside the existing 3m arming distance,
            // producing harmless duds without resetting ammo or advancing stage.
            const float shooterHealth=c.player.health;bool accepted=true,chamber=true;
            const int rounds=WEAPONS[wi].startReserve+WEAPONS[wi].magSize+2;
            for(int shot=0;shot<rounds;shot++) {
                for(int frame=0;frame<300&&(c.weapons[wi].mag<=0||c.weapons[wi].reloading||c.weapons[wi].cooldown>0||c.weapons[wi].switchTimer>0);frame++)step(.02f);
                c.player.yaw=0;c.player.pitch=-1.25f;c.player.vel={};c.netPushLocal();drain(100);
                const int next=h.throwNext;
                c.mouseDown[0]=c.mousePressed[0]=true;step(.02f);c.mouseDown[0]=c.mousePressed[0]=false;
                chamber&=c.weapons[wi].mag==0&&c.weapons[wi].cooldown>0;
                drain(140);accepted&=h.throwNext==next+1;
                advance(WEAPONS[wi].reloadTime+.9f);
            }
            check("remote launcher produces accepted projectiles beyond its original ammunition budget",accepted&&chamber&&c.weapons[wi].mag==1&&c.weapons[wi].reserve>0);
            check("extra launcher shots retain arming distance and do not advance the ladder",h.player.health==health&&c.player.health==shooterHealth&&h.pvpm.find(cid)->evolutionStage==stage&&c.pvpm.find(cid)->evolutionStage==stage);

        }
        int attacks=0;
        for(;attacks<18&&!h.pvpm.over&&h.pvpm.find(cid)->score==stage;attacks++) {
            c.player.yaw=0;c.player.pitch=.035f;c.player.vel={};c.aiming=true;c.adsT=1;c.bloom=0;
            c.netPushLocal();drain(70);
            if(wi==4){c.meleeTimer=0;c.melee();}
            else {c.weapons[wi].switchTimer=0;c.weapons[wi].cooldown=0;c.tryFire();}
            advance(wi==4?.65f:wi==6?.65f:std::max(.20f,60.f/WEAPONS[wi].rpm+.05f));
            if(h.pvpm.find(cid)->score==stage&&c.weapons[wi].mag==0&&wi!=4){c.startReload();advance(WEAPONS[wi].reloadTime+1);}
        }
        bool credited=h.pvpm.find(cid)->score==stage+1&&c.pvpm.find(cid)&&c.pvpm.find(cid)->score==stage+1;
        logLine("[evolutionnet] stage=%d weapon=%d attacks=%d hostscore=%d clientscore=%d hosthealth=%.1f localhealth=%.1f",stage,wi,attacks,h.pvpm.find(cid)->score,c.pvpm.find(cid)?c.pvpm.find(cid)->score:-1,h.player.health,c.player.health);
        check(std::string("real ")+(wi==4?"katana melee":wi==6?"launcher projectile":"firearm")+" kill advances both peers exactly once: "+WEAPONS[wi].name,credited);
        if(!credited){completed=false;break;}
        if(stage+1<PVP_EVOLUTION_STAGES)check("promotion keeps the normal two-second victim respawn delay",h.state==ST_DEAD&&h.pvpm.find(hid)->respawnAt>=h.pvpm.t);
    }
    check("only the final katana kill ends the complete synchronized match",completed&&h.pvpm.over&&c.pvpm.over&&h.pvpm.winnerPlayer==cid&&c.pvpm.winnerPlayer==cid&&h.pvpm.find(cid)->kills==PVP_EVOLUTION_STAGES);
    h.pvpStart(PVP_EVOLUTION);drain(450);
    const auto* hs=h.pvpm.find(cid);const auto* cs=c.pvpm.find(cid);
    check("real rematch adopts a new epoch and clears both peers' previous kills and weapon stage",h.pvpm.epoch>epoch&&c.pvpm.epoch==h.pvpm.epoch&&hs&&cs&&hs->kills==0&&cs->kills==0&&hs->evolutionStage==0&&cs->evolutionStage==0&&c.netKills==0&&c.curWeapon==0);
    cleanup();logLine("[evolutionnet] ---- %d pass, %d fail ----",passed,failed);return failed;
}
