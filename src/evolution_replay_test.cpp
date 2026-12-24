#include "game.h"
#include "evolution_replay.h"
#include "mapdef.h"
#include <algorithm>
#include <limits>
#include <memory>
#include <sstream>

int runEvolutionReplayTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[evolutionreplay] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto upgrades=g_upgLocal;const auto profile=prog::g_prof;const bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto instance=std::make_unique<Game>();auto& g=*instance;
    auto finish=[&](){g.pvpStop();g.net.leave();g_set=settings;g_upgLocal=upgrades;prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;logLine("[evolutionreplay] %d passed, %d failed",pass,fail);return fail;};
    const auto* map=mapDefByKey("foundry");if(!map){check("test arena available",false);return finish();}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;
    if(!g.pvpStart(PVP_EVOLUTION)){check("actual Evolution game starts",false);return finish();}
    const int id=g.pvpLocalId(),botId=870;
    auto& bot=g.pvpm.addPlayer(botId,0,"FINAL VICTIM");bot.life=1;bot.health=100;bot.armor=0;bot.alive=bot.present=true;bot.protectUntil=0;
    g.pvpm.find(id)->evolutionStage=PVP_EVOLUTION_STAGES-1;g.pvpm.find(id)->protectUntil=0;g.pvpEvolutionSyncLoadout();g.enemies.clear();
    Enemy enemy;enemy.pvpBotId=botId;enemy.pvpBotLife=1;enemy.operatorId=2;enemy.operatorWeapon=W_M4;enemy.alive=true;enemy.passive=true;enemy.health=100;g.enemies.push_back(enemy);
    for(int tick=0;tick<90;tick++){
        g.gameTime+=.05f;g.pvpm.t+=.05f;g.player.pos={tick*.025f,0,0};g.player.yaw=PI*.5f;
        g.pvpm.find(id)->pos=g.player.pos;g.enemies[0].pos=g.player.pos+Vec3(1.9f,0,0);g.enemies[0].yaw=-PI*.5f;g.enemies[0].animPhase=tick*.12f;g.enemies[0].animSpd=.65f;
        g.pvpm.find(botId)->pos=g.enemies[0].pos;g.meleeTimer=tick>82?.5f-(tick-82)*.05f:0;g.meleeDur=.5f;
        g.evoReplayUpdate(.05f);
    }
    check("bounded recorder retains only the last three seconds",g.evoReplay.history.size()>35&&g.evoReplay.history.size()<=EVO_REPLAY_FRAMES&&g.evoReplay.history.back().time-g.evoReplay.history.front().time<=3.001f);
    const auto recorded=g.evoReplay.history.back();
    check("recorder uses actual local and offline bot transforms and animation",recorded.actors.size()==2&&length(recorded.actors[0].pos-g.player.pos)<.001f&&recorded.actors[1].phase==g.enemies[0].animPhase&&recorded.actors[0].weaponPose.flags&WP_MELEE);
    g.gameTime+=.025f;g.pvpm.t+=.025f;g.meleeTimer=.125f;g.pvpm.find(botId)->health=55;   // already hurt: a katana needs two hits from full health
    const bool lethal=g.pvpDamage(id,botId,1000,false,g.player.pos,W_KATANA);
    check("real validated winning Katana damage freezes the replay through the kill hook",lethal&&g.pvpm.over&&g.pvpm.winnerPlayer==id&&g.evoReplay.ready&&evoReplayValid(g.evoReplay.clip));
    if(!g.evoReplay.ready)return finish();
    const EvoReplayClip clip=g.evoReplay.clip;const auto wire=evoReplayEncode(clip);
    check("terminal frame records victim death and the actual winning melee progress",!clip.frames.back().actors[1].alive&&clip.frames.back().actors[0].weaponPose.actionU==750&&clip.frames.back().actors[0].weapon==W_KATANA);
    const auto liveScore=g.pvpm.find(id)->score;const auto liveHealth=g.player.health;const auto livePos=g.player.pos;const auto liveAmmo=g.weapons[W_KATANA].reserve;
    for(int tick=0;tick<60;tick++)g.evoReplayUpdate(.02f);
    check("playback advances an independent camera and interpolates recorded positions",g.evoReplayActive()&&g.evoReplay.started&&g.evoReplay.playhead>0&&length(g.cameraPos()-g.player.pos)>.5f&&g.evoReplay.display[0].pos.x<g.player.pos.x);
    check("replay does not rewind or mutate health position ammunition or rewards",g.pvpm.find(id)->score==liveScore&&g.player.health==liveHealth&&length(g.player.pos-livePos)==0&&g.weapons[W_KATANA].reserve==liveAmmo);
    const Vec3 wallFocus=lerp(g.evoReplay.display[0].pos,g.evoReplay.display[1].pos,.55f)+Vec3(0,1.15f,0);
    g.ballisticWorld.clear();g.colliders.clear();g.colliders.push_back({wallFocus+Vec3(-20,-10,-2),wallFocus+Vec3(20,10,-1)});g.buildCollisionGrid();
    for(int tick=0;tick<10;tick++)g.evoReplayUpdate(.02f);
    const Vec3 focus=lerp(g.evoReplay.display[0].pos,g.evoReplay.display[1].pos,.55f)+Vec3(0,1.15f,0),ray=g.evoReplay.camera-focus;
    float obstruction=length(ray);Vec3 normal;
    check("cinematic camera retracts before real solid cover",length(ray)>.1f&&!g.rayWorld(focus,normalize(ray),std::max(.01f,length(ray)-.05f),obstruction,normal));
    g.colliders.clear();g.buildCollisionGrid();
    std::array<EvoReplayPose,2> middle;
    evoReplaySampleAt(clip,(clip.frames[4].time+clip.frames[5].time)*.5f,middle);
    check("interpolated actors match the recorded path",length(middle[0].pos-lerp(clip.frames[4].actors[0].pos,clip.frames[5].actors[0].pos,.5f))<.002f);
    auto teleport=clip;teleport.frames[5].actors[0].pos.x+=25;evoReplaySampleAt(teleport,(teleport.frames[4].time+teleport.frames[5].time)*.5f,middle);
    check("teleports never produce an invented motion path",length(middle[0].pos-teleport.frames[4].actors[0].pos)<.002f);
    EvoReplayState mirror;mirror.epoch=clip.epoch;bool decoded=!wire.empty(),bounded=true;
    for(const auto& line:wire){decoded&=evoReplayReceive(mirror,line.c_str(),clip.epoch);bounded&=line.size()<=900;}
    check("all bounded wire chunks reconstruct the authoritative clip",decoded&&bounded&&mirror.ready&&mirror.clip.frames.size()==clip.frames.size()&&length(mirror.clip.frames.back().actors[0].pos-clip.frames.back().actors[0].pos)<.002f);
    const size_t count=mirror.clip.frames.size();for(const auto& line:wire)evoReplayReceive(mirror,line.c_str(),clip.epoch);
    check("retransmissions are idempotent and do not erase completed frames",mirror.ready&&mirror.clip.frames.size()==count);
    EvoReplayState reordered;evoReplayReceive(reordered,wire.front().c_str(),clip.epoch);evoReplayReceive(reordered,wire.back().c_str(),clip.epoch);
    for(int n=(int)wire.size()-2;n>0;n--)evoReplayReceive(reordered,wire[n].c_str(),clip.epoch);
    check("out-of-order frame delivery commits only a complete verified clip",reordered.ready&&reordered.clip.frames.size()==count);
    const std::string start="ER S "+std::to_string(clip.epoch)+" "+std::to_string(clip.event)+" 0";
    check("host playback start is explicit and cannot precede complete data",evoReplayReceive(mirror,start.c_str(),clip.epoch)&&mirror.started);
    EvoReplayState headerLast;bool buffered=evoReplayReceive(headerLast,start.c_str(),clip.epoch)&&evoReplayReceive(headerLast,wire.back().c_str(),clip.epoch);
    for(int n=(int)wire.size()-2;n>0;n--){buffered&=evoReplayReceive(headerLast,wire[n].c_str(),clip.epoch);buffered&=evoReplayReceive(headerLast,wire[n].c_str(),clip.epoch);}
    check("start checksum and duplicate frames before header stay bounded and never display partial footage",buffered&&!headerLast.ready&&!headerLast.started&&headerLast.outbound.size()==clip.frames.size()+2&&headerLast.outbound.size()<=EVO_REPLAY_FRAMES+2);
    check("header arriving last assembles and starts the complete already-acknowledged clip",evoReplayReceive(headerLast,wire.front().c_str(),clip.epoch)&&headerLast.ready&&headerLast.started&&headerLast.outbound.empty()&&headerLast.clip.frames.size()==clip.frames.size());
    const float beforeDuplicate=headerLast.age;for(const auto& line:wire)evoReplayReceive(headerLast,line.c_str(),clip.epoch);evoReplayReceive(headerLast,start.c_str(),clip.epoch);
    check("duplicate dependencies after header-last completion never restart playback",headerLast.started&&headerLast.age==beforeDuplicate&&headerLast.outbound.empty());
    EvoReplayState missing;for(size_t n=0;n<wire.size();n++)if(n!=2)evoReplayReceive(missing,wire[n].c_str(),clip.epoch);
    check("early start is retained without displaying a partial or invented replay",evoReplayReceive(missing,start.c_str(),clip.epoch)&&!missing.ready&&!missing.started&&missing.outbound.size()==1);
    check("last missing frame automatically consumes an already-acknowledged start",evoReplayReceive(missing,wire[2].c_str(),clip.epoch)&&missing.ready&&missing.started&&missing.outbound.empty());
    EvoReplayState endLast;for(size_t n=0;n+1<wire.size();n++)evoReplayReceive(endLast,wire[n].c_str(),clip.epoch);evoReplayReceive(endLast,start.c_str(),clip.epoch);
    check("early start waits for checksum even when every frame has arrived",!endLast.ready&&!endLast.started&&evoReplayReceive(endLast,wire.back().c_str(),clip.epoch)&&endLast.ready&&endLast.started);
    const std::string pendingStart="ER S "+std::to_string(clip.epoch)+" "+std::to_string(clip.event+2)+" 0";
    EvoReplayState validation;evoReplayReceive(validation,pendingStart.c_str(),clip.epoch);
    const std::string invalidStart="ER S "+std::to_string(clip.epoch)+" "+std::to_string(clip.event+2)+" nan";
    const std::string unknown="ER Z "+std::to_string(clip.epoch)+" "+std::to_string(clip.event+2)+" 0";
    const std::string staleNone="ER N "+std::to_string(clip.epoch)+" "+std::to_string(clip.event);
    check("malformed stale and wrong-epoch dependencies cannot poison or clear the pending clip",!evoReplayReceive(validation,invalidStart.c_str(),clip.epoch)&&!evoReplayReceive(validation,unknown.c_str(),clip.epoch)&&!evoReplayReceive(validation,wire[1].c_str(),clip.epoch)&&!evoReplayReceive(validation,staleNone.c_str(),clip.epoch)&&!evoReplayReceive(validation,pendingStart.c_str(),clip.epoch+1)&&validation.outbound.size()==1&&!validation.ready&&!validation.started);
    auto frameWithIndex=[&](int index){std::istringstream in(wire[1]);std::string prefix,kind,rest;int ep=0,event=0,old=0;in>>prefix>>kind>>ep>>event>>old;std::getline(in,rest);return "ER F "+std::to_string(ep)+" "+std::to_string(event)+" "+std::to_string(index)+rest;};
    EvoReplayState fullInbox;bool boundedInbox=true;for(int n=0;n<EVO_REPLAY_FRAMES;n++)boundedInbox&=evoReplayReceive(fullInbox,frameWithIndex(n).c_str(),clip.epoch);
    boundedInbox&=evoReplayReceive(fullInbox,start.c_str(),clip.epoch)&&evoReplayReceive(fullInbox,wire.back().c_str(),clip.epoch);
    for(int n=0;n<100;n++)boundedInbox&=evoReplayReceive(fullInbox,start.c_str(),clip.epoch);
    check("dependency inbox is capped at 64 unique frames plus checksum and start",boundedInbox&&fullInbox.outbound.size()==EVO_REPLAY_FRAMES+2&&!evoReplayReceive(fullInbox,frameWithIndex(EVO_REPLAY_FRAMES).c_str(),clip.epoch)&&!fullInbox.ready&&!fullInbox.started);
    EvoReplayState unavailable;
    check("host explicitly closes unavailable footage without a fake receiving delay",evoReplayReceive(unavailable,("ER N "+std::to_string(clip.epoch)+" "+std::to_string(clip.event)).c_str(),clip.epoch)&&unavailable.ended&&!unavailable.ready&&!evoReplayReceive(unavailable,start.c_str(),clip.epoch));
    EvoReplayState corrupt;bool rejected=false;
    for(size_t n=0;n<wire.size();n++){std::string line=wire[n];if(n==wire.size()-1)line="ER E "+std::to_string(clip.epoch)+" "+std::to_string(clip.event)+" 1";if(!evoReplayReceive(corrupt,line.c_str(),clip.epoch))rejected=true;}
    check("checksum mismatch rejects a damaged clip",rejected&&!corrupt.ready);
    auto invalid=clip;invalid.frames[2].actors[0].pos.x=std::numeric_limits<float>::quiet_NaN();
    check("invalid coordinates cannot enter encoding or rendering",!evoReplayValid(invalid)&&evoReplayEncode(invalid).empty());
    invalid=clip;invalid.frames[1].actors[1].life++;
    check("a different respawn life cannot be spliced into the replay",!evoReplayValid(invalid));
    const std::string oversized(901,'x');
    check("stale epochs oversized packets and allocation attacks are rejected",!evoReplayReceive(mirror,wire.front().c_str(),clip.epoch+1)&&!evoReplayReceive(mirror,oversized.c_str(),clip.epoch)&&!evoReplayReceive(mirror,("ER B "+std::to_string(clip.epoch)+" 9999 999999 1 2 1 1 2 41 42").c_str(),clip.epoch));
    g.pressed[VK_SPACE]=true;const bool consumed=g.evoReplaySkip();
    check("local skip consumes input and returns to results without changing match state",consumed&&!g.evoReplayActive()&&!g.pressed[VK_SPACE]&&g.pvpm.over&&g.pvpm.find(id)->score==liveScore);
    mirror.finishedEvent=clip.event;
    check("old replay packets cannot restart a skipped or completed replay",!evoReplayReceive(mirror,wire.front().c_str(),clip.epoch)&&!evoReplayReceive(mirror,start.c_str(),clip.epoch));
    g.evoReplay.ended=false;g.evoReplay.age=0;g.evoReplay.wait=0;
    for(int n=0;n<500;n++)g.evoReplayUpdate(.02f);
    check("unskipped playback completes normally into the match summary",!g.evoReplayActive()&&g.evoReplay.finishedEvent==clip.event&&g.pvpm.over);
    g.evoReplayReset();g.evoReplayUpdate(.02f);
    check("late join into a finished match does not start an obsolete replay",!g.evoReplayActive());

    // Real localhost UDP transport: the same ER codec is carried by the existing
    // reliable PvP stream, including its authenticated-host receive filter.
    auto clientGame=std::make_unique<Game>();auto& observer=*clientGame;
    observer.gameMode=MODE_PRACTICE;observer.mapIndex=map->id;observer.pvpm=g.pvpm;observer.evoReplay.epoch=clip.epoch;observer.evoReplay.sawLive=true;observer.state=ST_PLAY;
    Net& host=g.net;Net& client=observer.net;int port=26141;bool bound=false;
    for(;port<26151&&!bound;port++)bound=host.host(port,false,map->id,"REPLAY HOST");port--;
    check("real UDP replay host binds",bound);
    if(bound){
        client.beginJoin(port,"127.0.0.1","REPLAY OBSERVER");
        DWORD until=GetTickCount()+850;do{host.update(0);client.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
        check("real UDP observer completes handshake",client.status()==NET_READY);
        EvoReplayState network;int delivered=0;bool allRead=true;
        for(const auto& line:wire){host.sendPvp(line,true);host.update(0);client.update(0);}
        host.sendPvp(start,true);
        until=GetTickCount()+1800;do{
            host.update(0);client.update(0);
            for(const auto& line:client.evPvp)if(line.compare(0,3,"ER ")==0){allRead&=evoReplayReceive(network,line.c_str(),clip.epoch);allRead&=observer.evoReplayRead(line.c_str());delivered++;}
            client.evPvp.clear();Sleep(2);
        }while((int)(until-GetTickCount())>0);
        check("actual reliable UDP delivers and starts the complete final-kill replay",allRead&&network.ready&&network.started&&delivered>=(int)wire.size()+1);
        check("network replay agrees with the host winning actors and recorded poses",network.ready&&network.clip.killer==clip.killer&&network.clip.victim==clip.victim&&length(network.clip.frames.back().actors[1].pos-clip.frames.back().actors[1].pos)<.002f);
        observer.evoReplayUpdate(.05f);
        check("connected Game client consumes host chunks and displays the recorded camera without changing the match",observer.evoReplayActive()&&observer.evoReplay.ready&&observer.evoReplay.started&&observer.pvpm.winnerPlayer==clip.killer&&observer.pvpm.find(clip.victim)->health==0&&length(observer.cameraPos()-observer.evoReplay.camera)<.001f);
        check("Game host rejects replay data as a client-authored state path",!g.evoReplayRead(wire.front().c_str()));
        host.evPvp.clear();client.sendPvp(wire.front(),true);until=GetTickCount()+100;do{client.update(0);host.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
        check("client sendPvp cannot author a replay for the host",host.evPvp.empty());
        g.evoReplayReset();g.evoReplay.epoch=clip.epoch;g.evoReplay.event=clip.event;g.evoReplay.clip=clip;g.evoReplay.ready=true;g.evoReplay.sawLive=true;g.evoReplay.outbound=wire;
        EvoReplayState skippedHostObserver;bool skippedMidUpload=false;
        for(int tick=0;tick<100;tick++){
            g.evoReplayUpdate(.02f);
            if(tick==18){g.pressed[VK_SPACE]=true;skippedMidUpload=g.evoReplay.sendIndex<(int)wire.size()&&g.evoReplaySkip()&&g.evoReplay.ended;}
            host.update(0);client.update(0);
            for(const auto& line:client.evPvp)if(line.compare(0,3,"ER ")==0)evoReplayReceive(skippedHostObserver,line.c_str(),clip.epoch);
            client.evPvp.clear();Sleep(2);
        }
        check("host skipping mid-transfer still delivers the complete replay and start to actual UDP observer",skippedMidUpload&&g.evoReplay.ended&&g.evoReplay.started&&skippedHostObserver.ready&&skippedHostObserver.started);
        // Application dependencies are deliberately reversed, independently of
        // transport sequence order. Lose the first start datagram, then use real
        // probabilistic loss + duplicates in both UDP directions during retries.
        observer.evoReplayReset();observer.evoReplay.epoch=clip.epoch;observer.evoReplay.sawLive=true;client.evPvp.clear();
        const int resendBefore=host.stats().relResent,dropBefore=host.stats().relDropped;
        host.setTestImpairment(1,0,8121);host.sendPvp(start,true);
        host.setTestImpairment(.20f,.35f,8122);client.setTestImpairment(.15f,.25f,8123);
        std::vector<std::string> reversed={wire.back()};
        for(int n=(int)wire.size()-2;n>0;n--){reversed.push_back(wire[n]);if(n%7==0)reversed.push_back(wire[n]);}
        reversed.push_back(wire.front());reversed.push_back(wire.front());
        size_t sent=0;bool pendingBeforeHeader=false,neverPartial=true,impairRead=true;
        const DWORD began=GetTickCount();DWORD nextSend=began,lastTick=began;until=began+8000;
        do{
            const DWORD now=GetTickCount();
            if(sent<reversed.size()&&(int)(now-nextSend)>=0){host.sendPvp(reversed[sent++],true);nextSend=now+15;}
            host.update(0);client.update(0);
            for(const auto& line:client.evPvp)if(line.compare(0,3,"ER ")==0)impairRead&=observer.evoReplayRead(line.c_str());
            client.evPvp.clear();
            pendingBeforeHeader|=observer.evoReplay.expected==0&&!observer.evoReplay.outbound.empty();
            neverPartial&=!observer.evoReplay.started||observer.evoReplay.ready;
            observer.evoReplayUpdate((now-lastTick)/1000.f);lastTick=now;
            if(sent==reversed.size()&&observer.evoReplay.ready&&observer.evoReplay.started&&now-began>=2500)break;
            Sleep(2);
        }while((int)(until-GetTickCount())>0);
        host.setTestImpairment(0,0);client.setTestImpairment(0,0);
        check("real UDP loss duplicates and header-last dependencies still start the connected Game replay",impairRead&&pendingBeforeHeader&&neverPartial&&observer.evoReplay.ready&&observer.evoReplay.started&&!observer.evoReplay.ended&&observer.evoReplay.clip.frames.size()==clip.frames.size());
        check("impaired replay uses actual retransmissions without overflowing reliable storage",host.stats().relResent>resendBefore&&host.stats().relDropped==dropBefore);
        check("impaired client replay preserves winner death state and recorded endpoint",observer.pvpm.winnerPlayer==clip.killer&&observer.pvpm.find(clip.victim)->health==0&&observer.evoReplay.ready&&length(observer.evoReplay.clip.frames.back().actors[0].pos-clip.frames.back().actors[0].pos)<.002f);
        logLine("[evolutionreplay] impaired UDP sent=%d/%d bufferedBeforeHeader=%d neverPartial=%d resends=%d overflowDrops=%d ready=%d started=%d",(int)sent,(int)reversed.size(),pendingBeforeHeader?1:0,neverPartial?1:0,host.stats().relResent-resendBefore,host.stats().relDropped-dropBefore,observer.evoReplay.ready?1:0,observer.evoReplay.started?1:0);
        client.leave();host.leave();
    }
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);g.evoReplayUpdate(.05f);g.pvpm.forceEnd();g.evoReplayUpdate(.05f);
    check("administrative match end does not claim a final-kill replay is receiving",!g.evoReplayActive());
    g.pvpStop();g.pvpStart(PVP_FFA);g.evoReplayUpdate(.05f);
    check("ordinary PvP never records or plays an Evolution replay",!g.evoReplayActive()&&g.evoReplay.history.empty());
    return finish();
}
