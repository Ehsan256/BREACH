// Opt-in native capture fixtures. Ordinary cases use a real local UDP opponent;
// evo-* cases build scripted race scenarios through authoritative match damage.
#include "game.h"
#include "mode_catalog.h"
#include "classic_dust2.h"
#include "models.h"
#include <cmath>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>

void pvpNativeProbe(Game& game,float dt) {
    if (!game.demo || game.shotPath.empty()) return;
    if (const char* requested = std::getenv("MW4_INFECTION_PROBE")) {
        auto& g = game;
        const std::string_view scene = requested;
        const bool close = scene == "infected-close";
        if (g.mapIndex != MAP_NIGHT || (!close && scene != "beam" && scene != "fault")) return;
        const Vec3 survivor(-18.3f,0,-5.0f), patient(-18.45f,0,close ? -7.85f : -10.5f), ally(-25.f,0,-9.f);

        if (g.frameNo == 1) {
            if (!g.net.host(0,false,g.mapIndex,"SURVIVOR")) return;
            g.net.setPassword("CAPTURE_" + std::to_string(GetTickCount64()));
            for (int id : {2,3}) {
                NetPlayer peer;
                peer.id = id;
                peer.name = id == 2 ? "PATIENT ZERO" : "SURVIVOR";
                peer.lastHeard = netSnapshotAge(0);
                peer.skin = id-1;
                g.net.players().push_back(peer);
            }
            g.feeds.clear();
            if (!g.pvpStart(PVP_INFECTION)) return;
            g.pvpm.infectionStarters = {1,3};
            g.pvpUpdate(infectionConfig().preparation);
            g.pvpm.spawnNow(3,{});
            g.hostilesEnabled = false;
            g.enemies.clear();
            g.deployFade = 0;
            g.flashOn = true;
            g.player.pitch = close ? .14f : -.045f;
            g.player.yaw = .025f;
        }
        if (!g.infectionOn()) return;
        g.player.pos = survivor;
        for (int id : {2,3}) {
            auto* peer = g.net.findById(id);
            auto* player = g.pvpm.find(id);
            if (!peer || !player) continue;
            const Vec3 pos = id == 2 ? patient : ally;
            player->pos = pos;
            peer->x = peer->rx = pos.x;
            peer->y = peer->ry = pos.y;
            peer->z = peer->rz = pos.z;
            peer->yaw = peer->rYaw = PI;
            peer->pvpLife = peer->ownerLife = player->life;
            peer->health = player->health;
            peer->alive = player->alive;
            peer->lastHeard = netSnapshotAge(0);
        }
        // Advance accumulated runtime so the normal update triggers the fault.
        if (scene == "fault" && g.frameNo == g.shotFrame-25) g.infectionFlashlight.used = 38.f;
        if (g.frameNo == g.shotFrame-1) {
            const bool out = g.infectionFlashlight.outage > 0 && g.infectionFlashlightIntensity() == 0;
            const bool valid = g.pvpm.infection.phase == INFECTION_ACTIVE && g.pvpm.infection.first == 2 && g.flashOn &&
                g.worldBlackoutBlend() == 1.f && (scene == "fault" ? out : g.infectionFlashlightIntensity() > 1);
            logLine("[infectionnative] %s %s blackout=%.2f beam=%.2f fault=%.2f",valid?"PASS":"FAIL",requested,
                g.worldBlackoutBlend(),g.infectionFlashlightIntensity(),g.infectionFlashlight.outage);
        }
        return;
    }
    static Game* owner=nullptr;
    if(owner&&owner!=&game)return;
    // MW4_UISHOT="results|score|rules,mode[,tab]": a filled match of that mode with its results, Tab scoreboard or Match Settings open
    if(const char* shot=std::getenv("MW4_UISHOT")) {
        static int stage=0;
        const std::string view=std::string(shot).substr(0,std::string(shot).find(','));
        int mode=0,tab=0;if(const char* comma=std::strchr(shot,','))std::sscanf(comma+1,"%d,%d",&mode,&tab);
        owner=&game;
        if(stage==0&&game.frameNo>=2) {
            stage=1;game.demoStatic=true;game.pvpBotCount=5;game.msScopeReset();
            if(!game.msChangeMatch(mode,0,modeMapFor((int)game.mapIndex,MODE_DEATHMATCH,mode)))logLine("[uishot] mode %d did not start",mode);
        } else if(stage==1&&game.pvpOn()&&game.frameNo>=20) {
            stage=2;int i=0;
            for(auto& p:game.pvpm.pl)if(p.present) {
                ++i;p.kills=21-i*2;p.deaths=6+i;p.score=pvpIndividualMode(mode)?p.kills:p.kills*100;p.shots=200;p.hits=70-i*5;p.headshots=8-i;p.damage=2400.f-i*180;p.objective=5-i%5;p.teamwork.assists=i;
            }
            if(!pvpIndividualMode(mode)){game.pvpm.teamScore[0]=58;game.pvpm.teamScore[1]=49;}
            if(view=="results")game.pvpm.forceEnd();
            else if(view=="rules"){game.msUi.tab=tab;game.matchModalOpen(true);}
        }
        if(view=="score")game.keys[VK_TAB]=true;
        return;
    }
    const char* request=std::getenv("MW4_PVP_PROBE");
    if(!request||!*request)return;
    if(std::string(request).rfind("dshk-",0)==0) {
        owner=&game;static bool placed=false,reported=false;static Vec3 observer;static float observerYaw=0,observerPitch=0;
        const std::string scene=request;
        if(!placed&&game.frameNo>=2) {
            game.pvpStop();game.net.leave();game.gameMode=MODE_PRACTICE;game.demoStatic=true;game.hostilesEnabled=false;game.enemies.clear();game.clearGameplayInput();game.state=ST_PLAY;game.player.health=100;game.player.onGround=true;game.player.yaw=game.player.pitch=0;game.dshkReset();
            bool available=false;
            for(int z=int(game.bounds.minZ)+4;z<int(game.bounds.maxZ)-4&&!available;z+=3)for(int x=int(game.bounds.minX)+4;x<int(game.bounds.maxX)-4&&!available;x+=3) {
                Vec3 at(float(x),0,float(z));at.y=game.groundHeightAt(at.x,at.z,.4f,3,.5f);
                if(game.circleBlocked(at.x,at.z,at.y,.36f,1.8f,.3f))continue;
                game.player.pos=at;available=game.dshkDeploy();
            }
            if(!available){logLine("[dshk-probe] no valid deployment surface");return;}
            placed=true;game.deployFade=0;
            if(scene=="dshk-side") {
                game.dshkDismount(false);observer=game.dshk.pos+Vec3(2.5f,0,2.2f);observer.y=game.groundHeightAt(observer.x,observer.z,.3f,game.dshk.pos.y+.3f,.6f);
                const Vec3 direction=normalize(game.dshk.pos+Vec3(0,.9f,-.45f)-(observer+Vec3(0,1.7f,0)));observerYaw=std::atan2(-direction.x,-direction.z);observerPitch=std::asin(direction.y);
            }
        }
        if(placed) {
            game.mouseDown[0]=scene=="dshk-hot";game.mouseDown[1]=scene=="dshk-view";
            if(scene=="dshk-side"){game.player.pos=observer;game.player.yaw=observerYaw;game.player.pitch=observerPitch;game.player.vel={};}
            if(!reported&&game.frameNo>=game.shotFrame-1){reported=true;logLine("[dshk-probe] mode=%s capture=%d mounted=%d ammo=%d hp=%.1f heat=%.3f overheated=%d rounds=%d",scene.c_str(),game.dshk.deployed?1:0,game.dshk.on?1:0,game.dshk.ammo,game.dshk.health,game.dshk.heat,game.dshk.overheated?1:0,game.hfx.stats.shotsFired);}
        }
        return;
    }
    if(std::string(request).rfind("evo-",0)==0) {
        owner=&game;
        static bool initialized=false,reported=false;
        static std::string scene;
        static int captureFrame=0,local=0,target=80,rival=81;
        static Vec3 camera,opponent;
        static bool beacon=false,thermal=false,roof=false;
        static float roofHeight=0;
        if(!initialized&&game.frameNo>=2) {
            scene=request;
            beacon=scene=="evo-katana-beacon"||scene=="evo-katana-thermal"||scene=="evo-katana-roof";
            thermal=scene=="evo-katana-thermal";roof=scene=="evo-katana-roof";
            if(!beacon&&scene!="evo-combo"&&scene!="evo-comeback"&&scene!="evo-bounty"&&scene!="evo-bounty-kill"&&scene!="evo-finalist"&&scene!="evo-victory")return;
            bool lane=false;
            for(int z=beacon?-28:-12;z<=(beacon?28:20)&&!lane;z+=beacon?2:4)
            for(int x=beacon?-28:-20;x<=(beacon?28:20)&&!lane;x+=beacon?2:4) {
                Vec3 a(float(x),0,float(z)),b=a+Vec3(0,0,-6);
                if(beacon) {
                    float clearance;Vec3 normal;
                    const bool covered=game.rayWorld(b+Vec3(0,1.8f,0),{0,1,0},8,clearance,normal);
                    if(roof?(!covered||clearance<.6f||clearance>3.2f):covered)continue;
                    roofHeight=covered?1.8f+clearance:0;
                }
                if(!game.circleBlocked(a.x,a.z,0,.4f,1.9f,0)&&!game.circleBlocked(b.x,b.z,0,.4f,1.9f,0)&&game.lineOfSight(a+Vec3(0,1.65f,0),b+Vec3(0,1.65f,0))){camera=a;opponent=b;lane=true;}
            }
            if(!lane){logLine("[evolution-probe] no native standing lane");return;}
            game.pvpStop();game.net.leave();game.gameMode=MODE_PRACTICE;game.demoStatic=true;
            game.hostilesEnabled=false;game.enemies.clear();game.pvpBotCount=0;game.clearGameplayInput();game.playerName="ALPHA";
            const int debug=game.hfx.dbg;game.hfx=HudFx();game.hfx.dbg=debug;
            if(!game.pvpStart(PVP_EVOLUTION)){logLine("[evolution-probe] unable to start Evolution");return;}
            local=game.pvpLocalId();game.pvpm.addPlayer(target,1,"RANGE TARGET");game.pvpm.addPlayer(rival,1,"NIGHT RUNNER");
            auto place=[&](int id,const Vec3& p){auto* racer=game.pvpm.find(id);racer->pos=p;racer->health=100;racer->armor=0;racer->alive=true;racer->life=std::max(1,racer->life);racer->protectUntil=0;};
            place(local,camera);place(target,opponent);place(rival,opponent);
            game.player.pos=camera;game.player.vel={};game.player.onGround=true;game.player.health=100;game.player.armor=0;game.state=ST_PLAY;
            game.pvpEvolutionSyncLoadout();
            auto eliminate=[&](int killer,int victim) {
                auto* racer=game.pvpm.find(victim);
                if(!racer->alive)game.pvpm.spawnNow(victim,[&](const Vec3& a,const Vec3& b){return game.lineOfSight(a,b);});
                place(victim,victim==local?camera:opponent);
                const auto* attacker=game.pvpm.find(killer);
                if(attacker->evolutionStage==PVP_EVOLUTION_STAGES-1)racer->health=50;   // the katana needs two hits from full health
                return game.pvpDamage(killer,victim,300,false,attacker->pos,game.pvpm.evolutionWeapon(attacker->evolutionStage));
            };
            bool valid=true;
            if(scene=="evo-combo") {
                game.pvpm.find(local)->health=20;game.player.health=20;
                game.pvpm.find(local)->lastDamage=0;game.player.lastDamage=0;
                for(int n=0;n<3;n++)valid=eliminate(local,target)&&valid;
            } else if(scene=="evo-comeback") {
                for(int n=0;n<3;n++) {
                    valid=eliminate(rival,local)&&valid;game.pvpm.t+=2.1f;game.pvpSpawnLocal();
                    place(local,camera);
                }
            } else if(scene=="evo-bounty"||scene=="evo-bounty-kill") {
                for(int n=0;n<4;n++)valid=eliminate(rival,target)&&valid;
                valid=eliminate(local,target)&&valid;
                if(scene=="evo-bounty-kill") {
                    game.pvpm.find(local)->health=30;game.player.health=30;
                    game.pvpm.find(local)->lastDamage=0;game.player.lastDamage=0;
                    valid=eliminate(local,rival)&&valid;
                } else game.pvpm.t=10.1f;
            } else {
                const int finalist=scene=="evo-victory"?local:rival;
                for(int n=0;n<PVP_EVOLUTION_STAGES-1;n++)valid=eliminate(finalist,target)&&valid;
                if(scene=="evo-victory")valid=eliminate(local,target)&&valid;
            }
            game.pvpm.find(target)->alive=false;game.pvpm.find(target)->respawnAt=-1;
            if(scene=="evo-bounty-kill")game.pvpm.find(rival)->respawnAt=-1;
            game.player.pos=camera;game.player.vel={};game.player.onGround=true;game.player.yaw=game.player.pitch=0;game.state=ST_PLAY;
            game.pvpm.setPos(local,camera);game.player.health=game.pvpm.find(local)->health;game.player.armor=game.pvpm.find(local)->armor;
            game.hitmarker=0;game.bannerTimer=0;game.dmgInds.clear();game.player.damageFlash=0;game.player.shake=0;game.deployFade=0;
            if(beacon) {
                Enemy actor;actor.pvpBotId=rival;actor.pvpBotLife=game.pvpm.find(rival)->life;
                actor.pos=opponent;actor.yaw=PI;actor.operatorId=0;actor.operatorWeapon=W_KATANA;
                actor.type=ET_RIFLEMAN;actor.passive=true;actor.targetId=-2;actor.reaction=60;
                actor.netId=99081;actor.seed=.37f;actor.health=actor.maxHealth=100;
                enemyAnimUpdate(actor,.02f,game.gameTime);game.enemies.push_back(actor);
                game.thermalEnabled=thermal;
                // Keep the capture independent of the ordinary bounty pulse and
                // transient promotion announcement: this is the ongoing beacon.
                game.pvpm.t=24;
            }
            game.pvpEvolutionSyncLoadout();game.clearGameplayInput();
            if(beacon)game.evolutionFinalistT=0;
            initialized=true;captureFrame=game.frameNo+(scene=="evo-victory"?48:60);game.shotFrame=captureFrame;
            logLine("[evolution-probe] initialized mode=%s damageAccepted=%d seed=%u",scene.c_str(),valid?1:0,game.pvpm.evolutionSeed);
            if(!valid)logLine("[evolution-probe] FAILED authoritative damage setup");
        }
        if(initialized) {
            game.player.pos=camera;game.player.vel={};game.player.yaw=game.player.pitch=0;game.pvpm.setPos(local,camera);game.clearGameplayInput();
            if(beacon)for(auto& actor:game.enemies)if(actor.pvpBotId==rival) {
                actor.pos=opponent;actor.vel={};actor.yaw=PI;actor.reaction=60;actor.attackT=0;
                game.pvpm.setPos(rival,opponent);
            }
            if(!reported&&game.frameNo>=captureFrame-1) {
                reported=true;const auto* racer=game.pvpm.find(local);const auto* other=game.pvpm.find(rival);
                bool actorPresent=false;
                for(const auto& actor:game.enemies)if(actor.pvpBotId==rival&&actor.alive&&actor.operatorWeapon==W_KATANA&&actor.operatorId==0&&length(actor.pos-opponent)<.25f)actorPresent=true;
                const bool visible=beacon?pvpEvolutionKatanaMarked(game.pvpm,*other)&&actorPresent&&!game.pvpm.evolutionPulseActive()&&game.thermalActive()==thermal:
                    scene=="evo-combo"?racer->evolution.combo==3&&racer->evolution.comboUntil>game.pvpm.t:
                    scene=="evo-comeback"?game.pvpm.evolutionReloadScale(local)<1:
                    scene=="evo-bounty"?game.pvpm.evolutionPulseActive()&&game.pvpm.evolutionLeader()==rival:
                    scene=="evo-bounty-kill"?(racer->evolution.flags&PVP_EVO_BOUNTY)&&racer->evolution.heal==50:
                    scene=="evo-finalist"?other->evolutionStage==PVP_EVOLUTION_STAGES-1&&game.evolutionFinalistT>game.gameTime:
                    game.pvpm.over&&game.pvpm.winnerPlayer==local&&game.evolutionVictoryT>game.gameTime;
                logLine("[evolution-probe] mode=%s capture=%d stage=%d combo=%d comeback=%.2f leader=%d pulse=%d heal=%.1f finalist=%d winner=%d",scene.c_str(),visible?1:0,racer->evolutionStage,racer->evolution.combo,game.pvpm.evolutionReloadScale(local),game.pvpm.evolutionLeader(),game.pvpm.evolutionPulseActive()?1:0,racer->evolution.heal,other->evolutionStage,game.pvpm.winnerPlayer);
                if(beacon)logLine("[evolution-probe] katana actor=%d marked=%d thermal=%d roof=%.2f camera=%.1f,%.1f,%.1f target=%.1f,%.1f,%.1f",
                    actorPresent?1:0,pvpEvolutionKatanaMarked(game.pvpm,*other)?1:0,game.thermalActive()?1:0,roofHeight,camera.x,camera.y,camera.z,opponent.x,opponent.y,opponent.z);
            }
        }
        return;
    }
    static std::unique_ptr<Game> peer;
    static std::unique_ptr<Game> helper;
    static PvpRules resultsRules;
    static std::string mode;
    static Vec3 localPos,remotePos,helperPos;
    static bool begun=false,fired=false,wasDead=false,logged=false,droneReleased=false;
    if(!owner) {
        owner=&game;mode=request;
        if(mode!="aa-lock"&&mode!="aa-warning"&&mode!="aa-damage"&&mode!="aa-broken"&&mode!="aa-aircraft"&&mode!="aa-held"&&mode!="gunship"&&mode!="gunship-ground"&&mode!="gunship-aircraft"&&mode!="gunship-impact"&&mode!="air"&&mode!="air-ww2"&&mode!="ww2"&&mode!="ww2-kill"&&mode!="results"&&mode!="assist"&&mode!="evolution"&&mode!="weapon"&&mode!="kill"&&mode!="dead"&&mode!="respawn"&&mode!="radar"&&mode!="radar-near"&&mode!="radar-far"&&mode!="drone"&&mode!="drone-far"&&mode!="drone-far-expired"&&mode!="drone-launch"&&mode!="exposed"&&mode!="drone-expired")mode="kill";
        if(!pvpRulesForMap(game.mapIndex)||game.net.active()) {
            logLine("[pvp-probe] requires an offline demo on a registered PvP map");return;
        }
        bool lane=false;
        const bool distant=mode=="radar-far"||mode=="drone-far"||mode=="drone-far-expired";
        // Keep the camera operator outside the now-lethal impact capture.
        const float separation=distant?30.f:mode=="gunship-impact"?AIR_RADIUS+4.f:6.f;
        // Far recon also works through cover. Prefer a visible lane, then use
        // two valid floor positions if the arena has no straight 30m sightline.
        for(int cover=0;cover<(distant?2:1)&&!lane;cover++)
        for(int z=-12;z<=20&&!lane;z+=4)for(int x=-20;x<=20&&!lane;x+=4) {
            Vec3 p(float(x),0,float(z)),q=p+Vec3(0,0,-separation);
            if(dust2Active()) {
                std::vector<float> floors;dust2Floors(p.x,p.z,floors);if(floors.empty())continue;
                p.y=floors.front();q.y=game.groundHeightAt(q.x,q.z,.4f,p.y,0);
                if(std::fabs(p.y-q.y)>.08f)continue;
            }
            const Vec3 supportPos=p+Vec3(2,0,0);
            if(mode.compare(0,7,"gunship")==0||mode.compare(0,3,"aa-")==0) {
                float roof;Vec3 normal;
                if(game.rayWorld(p+Vec3(0,1.8f,0),{0,1,0},160,roof,normal)||game.rayWorld(q+Vec3(0,1.8f,0),{0,1,0},160,roof,normal))continue;
            }
            if((mode=="assist"||mode=="results"||mode=="gunship"||mode=="gunship-impact")&&(game.circleBlocked(supportPos.x,supportPos.z,supportPos.y,.4f,1.9f,0)||!game.lineOfSight(supportPos+Vec3(0,1.65f,0),q+Vec3(0,1.65f,0))))continue;
            if(q.x<game.bounds.minX+2||q.x>game.bounds.maxX-2||q.z<game.bounds.minZ+2||q.z>game.bounds.maxZ-2)continue;
            if(!game.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)&&!game.circleBlocked(q.x,q.z,q.y,.4f,1.9f,0)&&
               (cover||game.lineOfSight(p+Vec3(0,1.65f,0),q+Vec3(0,1.65f,0)))){localPos=p;remotePos=q;lane=true;}
        }
        if(lane)helperPos=localPos+Vec3(2,0,0);
        // Imported arenas can have elevated courtyards, stacked floors and no
        // north-facing lane in the small central search above. The aerial
        // fixture uses actual walkable support over the full registered bounds.
        // Its roof check is the strike's own exposure query, so capture setup
        // cannot quietly bypass an air-support collision problem.
        if(!lane&&mode.compare(0,7,"gunship")==0) {
            auto floorsAt=[&](float x,float z) {
                std::vector<float> ys;
                if(dust2Active())dust2Floors(x,z,ys);
                else {float hit;Vec3 n;if(game.rayWorld({x,60,z},{0,-1,0},100,hit,n)&&n.y>.5f)ys.push_back(60-hit+.002f);}
                return ys;
            };
            auto open=[&](const Vec3& p) {
                if(p.x<game.bounds.minX+2||p.x>game.bounds.maxX-2||p.z<game.bounds.minZ+2||p.z>game.bounds.maxZ-2||game.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0))return false;
                AirStrike overhead;overhead.pos=p;
                return game.airExposed(overhead,p);
            };
            const bool needHelper=mode=="gunship"||mode=="gunship-impact";
            for(float z=game.bounds.minZ+4;z<game.bounds.maxZ-4&&!lane;z+=3)
            for(float x=game.bounds.minX+4;x<game.bounds.maxX-4&&!lane;x+=3)
            for(float y:floorsAt(x,z)) {
                Vec3 p(x,y,z);if(lane||!open(p))continue;
                for(Vec3 forward:{Vec3(0,0,-1),Vec3(1,0,0),Vec3(0,0,1),Vec3(-1,0,0)}) {
                    Vec3 q=p+forward*separation,right(-forward.z,0,forward.x),support=p+right*2.f;
                    for(float qy:floorsAt(q.x,q.z)) {
                        q.y=qy;if(lane||std::fabs(p.y-q.y)>1.f||!open(q)||!game.lineOfSight(p+Vec3(0,1.65f,0),q+Vec3(0,1.65f,0)))continue;
                        bool helperValid=!needHelper;
                        if(needHelper)for(float sy:floorsAt(support.x,support.z)) {
                            support.y=sy;
                            if(std::fabs(p.y-sy)<1.f&&open(support)&&game.lineOfSight(support+Vec3(0,1.65f,0),q+Vec3(0,1.65f,0))){helperValid=true;break;}
                        }
                        if(helperValid){localPos=p;remotePos=q;helperPos=support;lane=true;logLine("[gunship-probe] outdoor floor lane %.2f %.2f %.2f -> %.2f %.2f %.2f",p.x,p.y,p.z,q.x,q.y,q.z);}
                    }
                }
            }
        }
        if(!lane){logLine("[pvp-probe] no unobstructed native firing lane");return;}
        if(mode.compare(0,3,"aa-")==0) {
            // The launcher fixture must equip its two real gadgets through
            // the current three-slot loadout, even when the saved player kit
            // contains neither. This opt-in demo cannot save profile changes.
            prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
            prog::g_prof.arsenalGadgets={{GT_ANTIAIR,GT_GUNSHIP,GT_FRAG}};
        }
        game.pvpStop();game.gameMode=MODE_PRACTICE;game.demoStatic=true;game.clearGameplayInput();
        game.playerName="ALPHA";game.hostilesEnabled=false;game.enemies.clear();
        game.net.setPreferredTeam(mode=="ww2"&&getenv("MW4_WW2_AXIS")?1:0);
        if(!game.net.host(25972,false,game.mapIndex,"ALPHA")||!game.pvpStart(mode=="air-ww2"||mode=="ww2"||mode=="ww2-kill"||((mode.compare(0,7,"gunship")==0||mode.compare(0,3,"aa-")==0)&&game.mapIndex==worldWarMapId())?PVP_WW2:mode=="evolution"?PVP_EVOLUTION:PVP_TDM)) {
            logLine("[pvp-probe] unable to start loopback host");return;
        }
        peer=std::make_unique<Game>();peer->mapIndex=game.mapIndex;peer->gameMode=MODE_PRACTICE;
        peer->buildLevel();peer->resetGame();peer->state=ST_PLAY;peer->hostilesEnabled=false;
        peer->playerName="BRAVO";peer->demo=false;peer->clearGameplayInput();
        peer->net.setPreferredTeam(1-game.net.myTeam());peer->net.beginJoin(25972,"127.0.0.1","BRAVO");
        if(mode=="results"||mode=="assist"||mode=="gunship"||mode=="gunship-impact"||mode.compare(0,3,"aa-")==0) {
            helper=std::make_unique<Game>();helper->mapIndex=game.mapIndex;helper->gameMode=MODE_PRACTICE;
            helper->buildLevel();helper->resetGame();helper->state=ST_PLAY;helper->hostilesEnabled=false;
            helper->playerName="SCOUT";helper->net.setPreferredTeam(0);helper->net.beginJoin(25972,"127.0.0.1","SCOUT");
            if(mode=="results"){resultsRules=*game.pvpm.rules;resultsRules.scoreLimit[PVP_TDM]=1;game.pvpm.rules=&resultsRules;}
        }
        logLine("[pvp-probe] mode=%s; real UDP peer joining; screenshot frame=%d",mode.c_str(),game.shotFrame);
    }
    if(!peer)return;
    peer->frameTime=dt;peer->update(dt);
    if(helper){helper->frameTime=dt;helper->update(dt);if(!helper->pvpOn()||helper->pvpAppliedLife<=0)return;}
    if(peer->net.status()!=NET_READY||!peer->pvpOn())return;
    if(!begun) {
        begun=true;
        game.player.pos=localPos;peer->player.pos=remotePos;
        game.player.yaw=0;peer->player.yaw=PI;game.player.pitch=peer->player.pitch=0;
        game.player.vel=peer->player.vel={};
        if(std::getenv("MW4_PROBE_COSMETIC")) {
            // Render-only fixture: use the same configured state as an Armory
            // spawn, without altering the saved profile or unlock inventory.
            auto& w=game.weapons[game.curWeapon];
            w.configuration=armory::WeaponConfig();w.configuration.weapon=game.curWeapon;
            w.configuration.skin=8;w.configuration.charm=3;w.configuration.stickers[0]=2;
            w.configuration.attachments[armory::OPTIC]=armory::RED_DOT;
            w.configuration.attachments[armory::MUZZLE]=armory::SUPPRESSOR;
            w.configuration.attachments[armory::UNDERBARREL]=armory::FOREGRIP;
            armory::normalize(w.configuration);w.armoryConfigured=true;
        }
        if(helper){helper->player.pos=helperPos;helper->player.pitch=0;helper->player.vel={};}
        logLine("[pvp-probe] real opponent ready id=%d team=%d",peer->net.myId(),peer->net.myTeam());
    }
    if(mode.compare(0,3,"aa-")==0) {
        const bool operatorView=mode=="aa-warning"||mode=="aa-damage"||mode=="aa-broken";
        Game& pilot=mode=="aa-held"?*helper:operatorView?game:*peer;
        Game& shooter=operatorView||mode=="aa-held"?*peer:game;
        static int requested=0,shots=0;
        static float destroyedAt=-1;
        if(!requested)requested=game.shotFrame;
        shots=ANTIAIR_AMMO-shooter.antiAirCount();
        if(!droneReleased&&game.frameNo>=100) {
            for(Game* caller:{&pilot,mode=="aa-held"?nullptr:helper.get()})if(caller) {
                caller->player.vel={};caller->player.onGround=true;caller->grenadeType=GT_GUNSHIP;
                caller->throwTimer=caller->meleeTimer=0;caller->throwGrenade();
            }
            droneReleased=true;
        }
        auto flight=shooter.gunship.flights.find(pilot.gunshipLocalId());
        if(flight!=shooter.gunship.flights.end()) {
            const Vec3 position=gunshipPlanePosition(flight->second);
            Vec3 d=normalize(position-shooter.cameraPos());
            shooter.player.yaw=std::atan2(-d.x,-d.z);shooter.player.pitch=std::asin(clampf(d.y,-1,1));
            if(mode=="aa-held") {
                game.player.pos=peer->player.pos+Vec3(1.4f,0,2.1f);
                Vec3 view=normalize(peer->player.pos+Vec3(0,1.4f,0)-game.cameraPos());
                game.player.yaw=std::atan2(-view.x,-view.z);game.player.pitch=std::asin(view.y);
            }
            if(mode!="aa-aircraft"&&!shooter.antiAirHandsBusy()&&flight->second.active&&shots==0) {
                shooter.grenadeType=GT_ANTIAIR;shooter.antiAirToggle();
            }
            shooter.mouseDown[1]=true;shooter.mouseDown[0]=false;
            auto unit=shooter.antiAir.units.find(shooter.gunshipLocalId());
            if(operatorView&&!shooter.antiAir.pending&&!shooter.antiAir.fireHeld&&unit!=shooter.antiAir.units.end()&&unit->second.lock>=ANTIAIR_LOCK_TIME-.01f&&unit->second.cooldown<=0&&shots<(mode=="aa-broken"?2:1)) {
                shooter.mouseDown[0]=true;
            }
            if(flight->second.destroyed&&destroyedAt<0)destroyedAt=game.gameTime;
            const auto* localFlight=pilot.gunshipLocalFlight();
            bool capture=false;
            if(mode=="aa-lock")capture=unit!=shooter.antiAir.units.end()&&unit->second.lock>=ANTIAIR_LOCK_TIME-.01f&&game.frameNo>=requested;
            if(mode=="aa-warning")capture=localFlight&&localFlight->incoming>0;
            if(mode=="aa-damage")capture=localFlight&&localFlight->health==40&&localFlight->damageFlash<.5f;
            if(mode=="aa-broken")capture=destroyedAt>=0&&game.gameTime-destroyedAt>.6f&&game.gunshipBroken(game.gunshipLocalId());
            if(mode=="aa-aircraft")capture=game.frameNo>=requested&&game.gunship.flights.size()>=2;
            if(mode=="aa-held")capture=game.frameNo>=requested&&shooter.antiAirActive();
            if(capture&&!logged) {
                logged=true;game.shotFrame=game.frameNo+1;
                logLine("[antiair-probe] mode=%s capture=1 shots=%d hp=%.0f broken=%d lock=%.2f missiles=%u planes=%u colors=%d,%d",
                    mode.c_str(),shots,localFlight?localFlight->health:-1,game.gunshipBroken(pilot.gunshipLocalId()),unit==shooter.antiAir.units.end()?0:unit->second.lock,
                    (unsigned)shooter.antiAir.missiles.size(),(unsigned)game.gunship.flights.size(),flight->second.colorSlot,helper&&helper->gunshipLocalFlight()?helper->gunshipLocalFlight()->colorSlot:-1);
            }
        }
        if(!logged){game.shotFrame=game.frameNo+600;if(game.frameNo>1800){logged=true;game.shotFrame=game.frameNo+1;logLine("[antiair-probe] FAILED to reach %s",mode.c_str());}}
        return;
    }
    if(mode.compare(0,7,"gunship")==0) {
        static bool designated=false;static int requestedFrame=0;
        if(!requestedFrame)requestedFrame=game.shotFrame;
        const bool ground=mode=="gunship-ground"||mode=="gunship-aircraft";
        Game& caller=ground?*peer:game;
        if(!droneReleased&&game.frameNo>=100) {
            caller.player.vel={};caller.player.onGround=true;caller.grenadeType=GT_GUNSHIP;caller.throwTimer=caller.meleeTimer=0;caller.throwGrenade();droneReleased=true;
        }
        if(const auto* flight=caller.gunshipLocalFlight()) {
            if(caller.gunshipActive()) {
                if(ground) {
                    Vec3 focus=mode=="gunship-aircraft"?gunshipPlanePosition(*flight):flight->body+Vec3(0,.70f,0);
                    Vec3 direction=normalize(focus-game.cameraPos());game.player.yaw=std::atan2(-direction.x,-direction.z);game.player.pitch=std::asin(clampf(direction.y,-1,1));
                    if(mode=="gunship-ground")game.player.pos=flight->body+Vec3(1.35f,0,2.1f);
                } else {
                    Vec3 focus=peer->player.pos+Vec3(0,.8f,0);Vec3 direction=normalize(focus-game.gunshipCameraPos());
                    game.gunship.yaw=std::atan2(-direction.x,-direction.z);game.gunship.pitch=std::asin(clampf(direction.y,-1,1));
                    const char* zoom=getenv("MW4_GUNSHIP_ZOOM");if(zoom)game.gunship.zoom=clampf((float)atof(zoom),0,1);
                    if(mode=="gunship-impact"&&!designated&&flight->age>GUNSHIP_LINK_TIME+.2f) {
                        // A real host command, including ground/trajectory validation, starts the strike.
                        Vec3 target=peer->player.pos;
                        designated=game.gunshipStrike(game.gunshipLocalId(),flight->life,flight->id,++game.gunship.request,target);
                    }
                }
                bool capture=flight->age>GUNSHIP_LINK_TIME+.5f&&game.frameNo>=requestedFrame-1;
                if(mode=="gunship-impact")capture=!game.air.strikes.empty()&&game.air.strikes.back().age>=AIR_WARNING+.12f;
                if(!logged&&capture) {
                    logged=true;game.shotFrame=game.frameNo+1;
                    const Vec3 camera=caller.gunshipCameraPos();
                    logLine("[gunship-probe] mode=%s active=%d remoteOperator=%d charges=%d rounds=%d aircraft=%.1f,%.1f,%.1f camera=%.1f,%.1f,%.1f body=%.1f,%.1f,%.1f peerHealth=%.1f designated=%d redStrikes=%u",
                        mode.c_str(),caller.gunshipActive(),game.gunshipOperator(caller.gunshipLocalId()),caller.grenadeCount(GT_GUNSHIP),flight->shots,
                        gunshipPlanePosition(*flight).x,gunshipPlanePosition(*flight).y,gunshipPlanePosition(*flight).z,camera.x,camera.y,camera.z,
                        caller.player.pos.x,caller.player.pos.y,caller.player.pos.z,peer->player.health,designated,(unsigned)game.air.strikes.size());
                }
            }
        }
        if(!logged){game.shotFrame=game.frameNo+600;if(game.frameNo>1800){logged=true;game.shotFrame=game.frameNo+1;logLine("[gunship-probe] FAILED to reach active linked capture");}}
        return;
    }
    if(helper) {
        const char* squadScene=std::getenv("MW4_SQUAD_PROBE");
        if(squadScene&&*squadScene&&!game.shotPath.empty()) {
            // Opt-in screenshot fixture on the already-authenticated UDP helper.
            // Enemy/ammo/supply markers still pass through the client's real MI
            // request and the ordinary host validation; no markers are inserted.
            static bool squadSent=false,squadReported=false;
            const std::string scene=squadScene;const int id=helper->net.myId();
            const bool help=scene=="help",ammo=scene=="ammo",supply=scene=="supply",objective=scene=="objective";
            const int expected=help?squad::HELP:ammo?squad::AMMO:supply?squad::SUPPLY:objective?squad::OBJECTIVE:squad::ENEMY;
            game.player.pos=localPos;game.player.vel={};game.player.yaw=game.player.pitch=0;game.player.health=100;
            helper->player.pos=helperPos;helper->player.vel={};helper->player.health=help?24.f:48.f;
            peer->player.pos=remotePos;peer->player.vel={};
            if(auto* mate=game.pvpm.find(id)){mate->pos=helperPos;mate->health=helper->player.health;mate->alive=true;}
            if(auto* target=game.pvpm.find(peer->net.myId()))target->pos=remotePos;
            if(auto* mate=game.net.findById(id)){mate->health=helper->player.health;mate->alive=true;}
            // TDM has no downed state. This case is explicitly a synthetic
            // rendering fixture; the log distinguishes it from co-op life tests.
            if(help&&id>0&&id<REVIVE_SLOTS){game.revive[id].downed=true;game.revive[id].bleed=16;game.revive[id].progress=0;}
            Vec3 target=remotePos+Vec3(0,1,0);
            if(ammo||help)target=helperPos+Vec3(0,1,0);
            if(supply) {
                target=localPos+Vec3(0,.2f,-2);
                if(game.pickups.empty())game.pickups.push_back(Pickup());
                game.pickups[0].pos=target-Vec3(0,.2f,0);game.pickups[0].life=30;game.pickups[0].granted=false;
            }
            if(objective)target=localPos+Vec3(-1,.2f,-1);
            if(!squadSent&&game.frameNo>=game.shotFrame-90) {
                const auto* mate=game.pvpm.find(id);
                if(mate&&game.squadState.epoch>0) {
                    std::ostringstream request;
                    request<<"MI PING "<<game.squadState.epoch<<' '<<mate->life<<" 1 "<<expected<<' '<<target.x<<' '<<target.y<<' '<<target.z;
                    helper->net.sendModeInput(request.str());squadSent=true;
                }
            }
            game.bannerTimer=0;game.deployFade=0;game.player.damageFlash=0;
            if(!squadReported&&game.frameNo>=game.shotFrame-1) {
                bool actual=false;for(const auto& ping:game.squadState.pings)actual|=ping.owner==id&&ping.kind==expected;
                const bool valid=actual&&game.squadFriendly(id)&&game.net.peerCount()==3;
                logLine("[squad-probe] mode=%s capture=%d actualHostMarker=%d kind=%d owner=%d connected=%d syntheticDown=%d",
                    scene.c_str(),valid?1:0,actual?1:0,expected,id,game.net.peerCount(),help?1:0);
                squadReported=true;
            }
            return;
        }
        if(!droneReleased&&game.frameNo>=game.shotFrame-145){game.grenadeType=GT_DRONE;game.throwGrenade();droneReleased=true;}
        if(!fired&&game.frameNo>=game.shotFrame-85&&!game.pvpm.over) {
            game.player.yaw=0;game.player.pitch=0;game.weapons[W_M4].cooldown=0;int magazine=game.weapons[W_M4].mag;game.tryFire();fired=game.weapons[W_M4].mag<magazine;
        }
        if(fired&&game.frameNo>=game.shotFrame-60&&peer->state==ST_PLAY&&!game.pvpm.over) {
            const Vec3 direction=peer->player.pos-helper->player.pos;
            helper->aiming=true;helper->adsT=1;helper->player.yaw=std::atan2(-direction.x,-direction.z);helper->player.pitch=0;helper->tryFire();
        }
        if(game.pvpPost.open&&game.pvpPost.age>.6f&&game.pvpPost.request==0){game.pvpPostAction(1,1);game.pvpPostAction(0,1);}
        if(!logged&&game.frameNo>=game.shotFrame-1){logged=true;const auto* p=game.pvpm.find(game.pvpLocalId());logLine("[social-probe] mode=%s realShot=%d kills=%d assists=%d recon=%d result=%d connected=%d",mode.c_str(),fired?1:0,p?p->kills:0,p?p->teamwork.assists:0,p?p->teamwork.recon:0,game.pvpm.over?1:0,game.net.peerCount());}
        return;
    }
    if(mode=="weapon"||mode=="ww2") {
        const char* selected=getenv("MW4_REMOTE_WEAPON");int wi=clampInt(selected?atoi(selected):(mode=="ww2"?worldWarWeapon(peer->worldWarTeam(),0):0),0,WEAPON_COUNT-1);
        if(mode=="ww2"){
            const char* own=getenv("MW4_WW2_WEAPON");if(own)game.switchWeapon(atoi(own));
            if(!worldWarCanUseWeapon(wi,peer->worldWarTeam()))wi=worldWarWeapon(peer->worldWarTeam(),0);
        }
        game.player.pos=localPos;peer->player.pos=localPos+Vec3(-.7f,0,-2.6f);game.player.yaw=0;peer->player.yaw=PI+.45f;
        peer->curWeapon=wi;if(isSignatureWeapon(wi))g_set.skin=wi-W_SPECTRE;
        const bool stock=std::getenv("MW4_REMOTE_STOCK")!=nullptr;
        peer->weapons[wi].suppressor=!stock&&weaponCanSuppress(wi);peer->weapons[wi].optic=stock?-1:OPT_REDDOT;
        const char* reload=getenv("MW4_REMOTE_RELOAD");
        if(reload)reloadDebugFreeze(peer->weapons[wi],wi,true,(float)atof(reload));
        peer->aiming=true;peer->netPushLocal();
        if(!logged&&game.frameNo>=game.shotFrame-1){logged=true;const auto* remote=game.net.findById(peer->net.myId());logLine("[weapon-probe] selected=%d received=%d phase=%d",wi,remote?remote->weapon:-1,remote?remote->presentation.phase:-1);}
        return;
    }
    if(mode=="air"||mode=="air-ww2") {
        static bool placed=false;
        if(!droneReleased&&game.frameNo>=100){if(game.mapIndex==worldWarMapId()){game.player.pos={0,0,-5};game.player.yaw=PI;}game.grenadeType=GT_AIR;game.player.pitch=.12f;game.throwGrenade();droneReleased=true;}
        if(!game.air.strikes.empty()) {
            auto& strike=game.air.strikes.front();
            if(!placed) {
                placed=true;
                bool cameraPlaced=false;
                for(float distance:{24.f,16.f,13.f,32.f})for(int i=0;i<32&&!cameraPlaced;i++) {
                    float angle=i*PI/16;Vec3 p=strike.pos+Vec3(std::sin(angle)*distance,0,std::cos(angle)*distance);
                    p.y=game.groundHeightAt(p.x,p.z,.4f,strike.pos.y+.5f,.6f);
                    float roof;Vec3 normal;
                    if(p.x<game.bounds.minX+1||p.x>game.bounds.maxX-1||p.z<game.bounds.minZ+1||p.z>game.bounds.maxZ-1||game.rayWorld(p+Vec3(0,1.8f,0),{0,1,0},160,roof,normal)||game.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)||!game.lineOfSight(p+Vec3(0,1.65f,0),strike.pos+Vec3(0,2,0))||!game.lineOfSight(p+Vec3(0,1.65f,0),strike.pos+Vec3(0,8,0)))continue;
                    game.player.pos=p;game.player.vel={};Vec3 d=strike.pos-p;game.player.yaw=std::atan2(-d.x,-d.z);game.player.pitch=.35f;cameraPlaced=true;
                    logLine("[air-probe] outdoor camera %.1f %.1f %.1f; marker %.1f %.1f %.1f",p.x,p.y,p.z,strike.pos.x,strike.pos.y,strike.pos.z);
                }
                peer->player.pos=strike.pos+Vec3(1,0,0);peer->player.pos.y=game.groundHeightAt(peer->player.pos.x,peer->player.pos.z,.4f,strike.pos.y+.4f,.6f);peer->player.vel={};
            }
            const char* requested=getenv("MW4_AIR_CAPTURE_AGE");float target=requested?(float)atof(requested):4.2f;
            if(!logged&&strike.age>=target){logged=true;game.shotFrame=game.frameNo+1;logLine("[air-probe] mode=%s age=%.2f hostCharges=%d hostHealth=%.1f peerHealth=%.1f strikes=%u",mode.c_str(),strike.age,game.air.charges,game.player.health,peer->player.health,(unsigned)game.air.strikes.size());}
        }
        if(!logged){game.shotFrame=game.frameNo+600;if(game.frameNo>1400){logged=true;game.shotFrame=game.frameNo+1;logLine("[air-probe] FAILED to reach requested strike age");}}
        return;
    }
    const bool droneMode=mode=="drone"||mode=="drone-far"||mode=="drone-launch"||mode=="exposed"||mode=="drone-expired"||mode=="drone-far-expired";
    if(droneMode) {
        const bool expired=mode=="drone-expired"||mode=="drone-far-expired";
        const int lead=mode=="drone-launch"?10:expired?(int)std::ceil((PVP_DRONE_SECONDS+1.f)*60.f):70;
        if(!droneReleased&&game.frameNo>=std::max(90,game.shotFrame-lead)) {
            Game& launcher=mode=="exposed"?*peer:game;
            game.player.yaw=0;peer->player.yaw=PI;game.player.pitch=peer->player.pitch=0;
            launcher.grenadeType=GT_DRONE;launcher.throwGrenade();droneReleased=true;
        }
        if(!logged&&game.frameNo>=game.shotFrame-1) {
            logged=true;Game& launcher=mode=="exposed"?*peer:game;
            logLine("[pvp-probe] result mode=%s released=%d ownerCharges=%d scan=%d scanLeft=%.3f exposedLeft=%.3f exposedBy=%s separation=%.2f",
                mode.c_str(),droneReleased?1:0,launcher.pvpDroneCharges,launcher.pvpDroneScanning()?1:0,
                launcher.pvpDroneScanUntil-launcher.pvpm.t,game.pvpDroneExposedUntil-game.pvpm.t,game.pvpDroneExposedBy.c_str(),length(peer->player.pos-game.player.pos));
        }
        return;
    }
    const bool radarMode=mode=="radar"||mode=="radar-near"||mode=="radar-far";
    const bool viewingOpponent=mode=="kill"||mode=="ww2-kill"||mode=="evolution"||radarMode;
    Game& shooter=viewingOpponent?game:*peer;
    Game& victim=viewingOpponent?*peer:game;
    int lead=mode=="kill"||mode=="ww2-kill"||mode=="evolution"?48:mode=="dead"?65:190;
    int beginFrame=std::max(90,game.shotFrame-lead);
    if(!radarMode&&game.frameNo>=beginFrame&&!wasDead&&victim.state==ST_PLAY) {
        // Keep the two real operators facing one another during the exchange.
        game.player.yaw=0;peer->player.yaw=PI;game.player.pitch=peer->player.pitch=0;
        if(std::getenv("MW4_PROBE_HEADSHOT")) {
            const Vec3 aim=normalize(victim.player.pos+Vec3(0,1.72f,0)-shooter.cameraPos());
            shooter.player.yaw=std::atan2(-aim.x,-aim.z);shooter.player.pitch=std::asin(clampf(aim.y,-1,1));
        }
        shooter.aiming=true;shooter.adsT=1;
        int magazine=shooter.weapons[shooter.curWeapon].mag;
        shooter.tryFire();fired|=shooter.weapons[shooter.curWeapon].mag<magazine;
    }
    if(victim.state==ST_DEAD)wasDead=true;
    if(!logged&&game.frameNo>=game.shotFrame-1) {
        logged=true;
        const auto* stats=game.pvpm.find(shooter.net.myId());
        logLine("[pvp-probe] result mode=%s fired=%d died=%d victimState=%d health=%.1f deathTime=%.2f kills=%d confirmation=%d separation=%.2f",
            mode.c_str(),fired?1:0,wasDead?1:0,victim.state,victim.player.health,victim.player.deathTimer,
            stats?stats->kills:-1,shooter.hfx.pvpKill.newest,length(peer->player.pos-game.player.pos));
        if(std::getenv("MW4_PROBE_HEADSHOT")) {
            bool actualHeadshot=false;for(const auto& row:game.hfx.killFeed)actualHeadshot|=row.head&&row.weapon==WEAPON_SHORT[shooter.curWeapon];
            logLine("[combat-review-probe] headshot=%d weapon=%d configured=%d charm=%d skin=%d",actualHeadshot?1:0,shooter.curWeapon,
                shooter.weapons[shooter.curWeapon].armoryConfigured?1:0,shooter.weapons[shooter.curWeapon].configuration.charm,shooter.weapons[shooter.curWeapon].configuration.skin);
        }
        if(mode=="evolution")logLine("[pvp-probe] evolution stage=%d weapon=%d promotionVisible=%d",stats?stats->evolutionStage:-1,shooter.curWeapon,shooter.evolutionPromoteT>shooter.gameTime);
    }
}
