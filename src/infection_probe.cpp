// Opt-in renderer/benchmark fixtures. These are not a multiplayer test.
#include "game.h"
#include "mapdef.h"
#include "gfx_perf.h"
#include "armory_net.h"
#include "infection_shifter_view.h"
#include <cstdlib>
#include <cmath>
#include <string_view>

void infectionPreviewPose(Enemy& e) {
    const char* value=std::getenv("MW4_INFECTED_POSE");if(!value)return;
    const char* phase=std::getenv("MW4_INFECTED_PHASE");const float u=phase?clampf(float(std::atof(phase)),0,1):.25f;
    const std::string_view pose(value);
    if(pose=="walk"||pose=="run"){e.animReach=1;e.animSpd=pose=="run"?8.f:2.f;e.walkPhase=u*2*PI;}
    if(pose=="attack"){e.atkKind=1;e.tele=u<.6f?u/.6f:0;e.atkT=e.tele>0?.1f:0;e.exRecover=u>=.6f?(1-u)/.4f*.65f:0;e.exRecoverMax=.65f;}
    if(pose=="vault"&&e.knightmareForm){e.windowPose=1;e.flightPose=1;}
    if(pose=="death"){e.alive=false;e.deathTime=u*1.5f;}
}

// Real host bots, one of each form they play, standing in front of the person; "bots-air" shows the hook and the leap.
void infectionBotView(Game& g,bool air){
    static Vec3 origin;static bool ready=false;
    if(!ready){
        ready=true;g.pvpStop();g.net.leave();if(!g.net.host(0,false,g.mapIndex,"OBSERVER"))return;
        g.pvpBotCount=7;g.botRosterCustom=false;if(!g.pvpStart(PVP_INFECTION))return;
        g.startPvpBots();g.pvpm.infectionStarters={g.pvpLocalId()};g.pvpUpdate(10);origin=g.playerSpawn;
        for(const Vec3& p:mapDef(g.mapIndex).ffaSpawns)
            if(g.lineOfSight(p+Vec3(-3,1.4f,0),p+Vec3(-3,1.4f,-7))&&g.lineOfSight(p+Vec3(3,1.4f,0),p+Vec3(3,1.4f,-7))&&g.lineOfSight(p+Vec3(0,1.4f,0),p+Vec3(0,1.4f,-7))){origin=p;break;}
        g.deployFade=0;g.flashOn=true;g.hostilesEnabled=false;
    }
    if(!g.infectionOn())return;
    static const int forms[]={INFECTION_BRUTE,INFECTION_SCREAMER,INFECTION_TELEPORTER,INFECTION_KNIGHTMARE,INFECTION_HARPY,INFECTION_MIND_CONTROLLER,INFECTION_LEASH};
    g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=air?.05f:-.06f;
    for(auto& e:g.enemies)if(auto* p=g.pvpm.find(e.pvpBotId)){
        const int slot=p->id-matchset::BOT_ID_BASE,kind=slot<7?forms[slot]:int(INFECTION_RUNNER);
        p->team=INFECTION_INFECTED;p->alive=e.alive=true;p->infection.kind=kind;p->protectUntil=0;p->health=g.pvpm.infectionHealth(p->id);
        const bool flies=air&&(kind==INFECTION_KNIGHTMARE||kind==INFECTION_HARPY);
        e.pos=p->pos=origin+(flies?Vec3(kind==INFECTION_HARPY?1.3f:-1.3f,1.6f,-5):Vec3((slot-3)*1.15f,0,air?-9.f:-5.f));
        e.yaw=PI;e.vel={};e.mind.air=flies;e.presentation.flags=flies&&kind==INFECTION_HARPY?WP_HARPY_AIR:0;
        if(flies&&kind==INFECTION_KNIGHTMARE){auto& r=p->infection.grapple;r.serial=1;r.life=p->life;r.at=g.pvpm.t-.4f;r.until=g.pvpm.t+1;r.ready=g.pvpm.t+10;r.target=g.pvpLocalId();r.targetLife=g.pvpm.find(r.target)->life;r.targetHeight=1.2f;}
    }
}

// The decoy heart, the Bell and Hunter's Hour, seen by a human and (views ending in "-zombie") by an infected.
void infectionSurvivalView(Game& g,const std::string_view view,Vec3 origin){
    const bool infected=view.find("-zombie")!=std::string_view::npos,bell=view.substr(0,4)=="bell",hour=view.substr(0,4)=="hour",heart=view.substr(0,5)=="heart";
    auto& round=g.pvpm.infection;auto& local=*g.pvpm.find(g.pvpLocalId());
    round.elapsed=40;g.pvpm.timeLeft=200;round.hour.calm=view=="hour-soon"?-32:40;
    round.powers.alpha=0;g.infectionPreference=INFECTION_KNIGHTMARE;g.gameTime=std::max(g.gameTime,20.f);
    static float base=0;static std::string shown;if(shown!=view){shown=view;base=g.pvpm.t;}
    if(bell&&round.bell.placed){
        origin=round.bell.pos+Vec3(0,0,3.4f);float best=0;
        for(int i=0;i<16;++i){const Vec3 way(std::sin(i*PI/8),0,std::cos(i*PI/8));float d=0;
            while(d<4.2f&&!g.circleBlocked(round.bell.pos.x+way.x*(d+.3f),round.bell.pos.z+way.z*(d+.3f),round.bell.pos.y,.4f,1.8f,.4f))d+=.3f;
            if(d>best+.4f){best=d;origin=round.bell.pos+way*(view=="bell-ring"||view=="bell-prompt"?std::min(d,2.1f):d);}}
    }
    if(!bell){origin.y=g.groundHeightAt(origin.x,origin.z,.3f,origin.y+3,.5f);}
    const Vec3 to=bell?round.bell.pos-origin:Vec3(0,0,-1);
    g.player.pos=origin;g.player.vel={};g.player.yaw=std::atan2(-to.x,-to.z);g.player.pitch=bell?.0f:-.04f;g.flashOn=true;
    if(local.team!=(infected?INFECTION_INFECTED:INFECTION_SURVIVOR)){local.team=infected?INFECTION_INFECTED:INFECTION_SURVIVOR;local.infection.kind=local.infection.selected=INFECTION_KNIGHTMARE;g.net.applyPvpTeam(local.id,local.team);}
    local.health=g.player.health=100;local.protectUntil=0;
    const auto put=[&](int id,bool zombie,int kind,const Vec3& at,float yaw){auto& p=*g.pvpm.find(id);auto& n=*g.net.findById(id);
        p.team=zombie?INFECTION_INFECTED:INFECTION_SURVIVOR;g.net.applyPvpTeam(id,p.team);p.infection.kind=p.infection.selected=kind;p.pos=at;p.protectUntil=0;
        n.x=n.rx=at.x;n.y=n.ry=at.y;n.z=n.rz=at.z;n.yaw=n.rYaw=yaw;n.ownerLife=n.pvpLife=p.life;n.skin=1;n.weapon=W_M4;};
    for(int id=2;id<=8;++id)put(id,id!=4&&id!=5,INFECTION_RUNNER,origin+Vec3(float(id),0,25),PI);
    if(heart){
        auto& h=(infected?*g.pvpm.find(4):local).infection.heart;
        h.used=1;h.legs=2;h.route[0]=origin+Vec3(-1.2f,0,-4.2f);h.route[1]=origin+Vec3(1.6f,0,-4.6f);h.path.start=origin;h.path.end=h.route[0]+Vec3(0,.09f,0);h.path.flight=.5f;h.path.arc=1;h.yaw=2;
        h.path.born=g.pvpm.t-(view=="heart-ground"?.75f:view=="heart-run"?1.9f:.9f+2.1f);h.ends=h.rises()+INFECTION_HEART_SECONDS;h.hitAt=0;
        g.infectionGear=IGEAR_HEART;
        if(view=="heart-ground"){h.route[0]=origin+Vec3(-.5f,0,-2.1f);h.path.end=h.route[0]+Vec3(0,.09f,0);g.player.pitch=-.55f;}
        if(view=="heart-lit"){h.ends=h.hitAt=base;h.hitBy=2;put(2,true,INFECTION_KNIGHTMARE,origin+Vec3(.6f,0,-4.2f),PI*.8f);g.pvpm.find(2)->infection.stunUntil=g.pvpm.t+2;g.pvpm.find(2)->infection.litUntil=g.pvpm.t+5;}
        if(view=="heart-lit-zombie"){h.ends=h.hitAt=base;h.hitBy=local.id;local.infection.stunUntil=g.pvpm.t+2;local.infection.litUntil=g.pvpm.t+5;}
    }
    if(hour){
        put(2,true,INFECTION_RUNNER,origin+Vec3(-1.3f,0,-4.2f),PI);put(3,true,INFECTION_HARPY,origin+Vec3(1.2f,0,-4.6f),PI);put(6,true,INFECTION_RUNNER,origin+Vec3(5,0,-26),PI);
        if(view!="hour-soon"){round.hour.serial=1;round.hour.until=g.pvpm.t+11;}
    }
    if(bell){
        if(view=="bell-ring"||view=="bell-ring-zombie"||view=="bell-ring-team"){
            const int who=view=="bell-ring"?local.id:4;if(who==4)put(4,false,0,round.bell.pos+Vec3(to.z,0,-to.x)*(1.3f/std::max(.1f,length(to))),g.player.yaw+PI*.5f);
            round.bell.ringer=who;round.bell.progress=.6f;(who==local.id?local:*g.pvpm.find(4)).infection.bellAt=g.pvpm.t;
        }
        if(view=="bell-silenced"||view=="bell-silenced-zombie"){round.bell.serial=1;round.bell.uses=1;round.bell.until=g.pvpm.t+11.5f;}
    }
}

void infectionNativeProbe(Game& g,float){
    const char* value=std::getenv("MW4_INFECTION_FORMS");if(!value||!g.demo)return;
    static int map=-1;static Vec3 origin;const bool benchmark=benchActive();
    const std::string_view view(value);
    if(view.substr(0,4)=="bots"){infectionBotView(g,view=="bots-air");return;}
    const bool survivor=view!="infected" && view!="attack" && view!="scream";
    if(map!=g.mapIndex||!g.infectionOn()){
        map=g.mapIndex;g.pvpStop();g.net.leave();if(!g.net.host(0,false,map,"OBSERVER"))return;
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id=2;id<=8;id++){NetPlayer p;p.id=id;p.name=infectionClassDef(id-2).name;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_INFECTION))return;
        for(auto& p:g.net.players())if(!p.local){p.lastHeard=netSnapshotAge(0);p.disconnected=false;}
        g.pvpm.infectionStarters={1,3,4,5,6,7,8};g.pvpUpdate(10);g.pvpm.infection.first=-1;
        origin=g.playerSpawn;
        // Choose a clear local lane from the map's authored spawn positions.
        bool found=false;for(const Vec3& p:mapDef(map).ffaSpawns){
            bool clear=true;for(float x:{-1.8f,0.f,1.8f})for(float z:{0.f,-4.f})clear&=!g.circleBlocked(p.x+x,p.z+z,p.y,.4f,1.9f,0);
            if(clear&&g.lineOfSight(p+Vec3(0,1.4f,0),p+Vec3(0,1.4f,-4))){origin=p;found=true;break;}
        }
        // Stage the rope beside a real high wall, so ordinary anchor validation
        // remains active in this visual fixture rather than tethering empty sky.
        if(view=="grapple")for(const auto& wall:g.colliders) {
            if(wall.mx.y<4.5f||wall.mx.y>16||wall.mx.y-wall.mn.y<4||wall.mx.x-wall.mn.x<3)continue;
            Vec3 at((wall.mn.x+wall.mx.x)*.5f,0,wall.mx.z+6);
            at.y=g.groundHeightAt(at.x,at.z,.4f,0,.2f);Vec3 bounded=at;g.clampToWorld(bounded);
            const Vec3 actor=at+Vec3(0,1.2f,-3);
            if(length2(bounded-at)>.001f||g.circleBlocked(at.x,at.z,at.y,.4f,1.9f,0)||g.circleBlocked(actor.x,actor.z,actor.y,.4f,1.9f,0))continue;
            if(g.lineOfSight(at+Vec3(0,1.7f,0),actor+Vec3(0,1.4f,0))){origin=at;found=true;break;}
        }
        g.player.pos=origin;g.player.yaw=0;g.player.pitch=-.06f;g.player.vel={};g.flashOn=true;g.deployFade=0;g.enemies.clear();g.hostilesEnabled=false;
        for(auto& p:g.pvpm.pl){p.team=(p.id==1&&survivor)||(p.id==8&&!survivor)?0:1;p.infection.kind=p.infection.selected=p.id>=2&&p.id<=8?p.id-2:0;p.health=g.pvpm.infectionHealth(p.id);p.protectUntil=g.pvpm.t+900;g.net.applyPvpTeam(p.id,p.team);}
        logLine("[infection-render] map=%s lane=%d form=%s draw-distance=%.0f transport=fixture",mapDef(map).key,found,value,g.infectionDrawDistance());
    }
    if(!g.infectionOn())return;
    // These stand-ins have no sockets. Keep their fixture heartbeat alive
    // while first-use mesh/texture uploads stall a captured frame.
    for(auto& p:g.net.players())if(!p.local){p.lastHeard=netSnapshotAge(0);p.disconnected=false;}
    if(view.substr(0,5)=="heart"||view.substr(0,4)=="bell"||view.substr(0,4)=="hour"){infectionSurvivalView(g,view,origin);return;}
    if(view.substr(0,7)=="shifter"){
        auto& local=*g.pvpm.find(g.pvpLocalId());auto& actor=*g.pvpm.find(2);auto& peer=*g.net.findById(2);
        const bool lastSurvivor=view.substr(0,12)=="shifter-last";
        const bool firstPerson=view=="shifter-fp"||view=="shifter-gameplay"||view=="shifter-last-owner"||view=="shifter-last-owner-tab";
        const bool human=view=="shifter-human"||view=="shifter-ping"||view=="shifter-ghost"||view=="shifter-soap"||view=="shifter-farah"||view=="shifter-gun";
        local.team=firstPerson?INFECTION_INFECTED:INFECTION_SURVIVOR;local.protectUntil=0;
        actor.team=firstPerson?INFECTION_SURVIVOR:INFECTION_INFECTED;actor.protectUntil=0;
        if(view!="shifter-gameplay"){local.health=g.player.health=125;actor.health=125;}
        actor.infection.kind=actor.infection.selected=INFECTION_SHAPE_SHIFTER;
        if(firstPerson)local.infection.kind=local.infection.selected=g.infectionPreference=INFECTION_SHAPE_SHIFTER;
        g.net.applyPvpTeam(local.id,local.team);g.net.applyPvpTeam(2,actor.team);g.pvpAppliedLife=local.life;
        // Ordinary disguise views exercise copying a living human; the last-
        // survivor views exercise the special infected-identity rule instead.
        auto& other=*g.pvpm.find(8);other.team=lastSurvivor?INFECTION_INFECTED:INFECTION_SURVIVOR;g.net.applyPvpTeam(8,other.team);
        g.showScores=g.keys[VK_TAB]=view=="shifter-last-tab"||view=="shifter-last-glitch"||view=="shifter-last-owner-tab"||view=="shifter-last-reveal";
        actor.pos=origin+Vec3(0,0,-3.6f);peer.x=peer.rx=actor.pos.x;peer.y=peer.ry=actor.pos.y;peer.z=peer.rz=actor.pos.z;
        peer.yaw=peer.rYaw=view=="shifter-side"?PI*.57f:view=="shifter-back"?0:PI;peer.pitch=0;peer.ownerLife=peer.pvpLife=actor.life;
        for(auto& p:g.pvpm.pl)if(p.id>2){p.pos=origin+Vec3(float(p.id),0,25);auto* n=g.net.findById(p.id);n->x=n->rx=p.pos.x;n->y=n->ry=p.pos.y;n->z=n->rz=p.pos.z;}
        const int skin=view=="shifter-ghost"?0:view=="shifter-soap"?2:view=="shifter-farah"?3:1;
        g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.12f;g.flashOn=true;
        g.freecam=!firstPerson;g.freecamPos=origin+Vec3(0,1.45f,view=="shifter-gun"?-2.5f:.35f);g.freecamYaw=0;g.freecamPitch=view=="shifter-gun"?-.32f:-.10f;
        if(human||view=="shifter-fp"||lastSurvivor){
            auto& p=firstPerson?local:actor;auto& s=p.infection.shape;
            auto& target=lastSurvivor?*g.pvpm.find(3):firstPerson?actor:local;auto& targetPeer=*g.net.findById(target.id);
            target.name=targetPeer.name="CAPTAIN_MASON";targetPeer.skin=skin;targetPeer.weapon=W_M4;
            targetPeer.armoryConfig=armory::fromLegacy(W_M4,1,true,false);targetPeer.armoryConfigured=true;
            armory::Loadout kit;kit.build[0]=targetPeer.armoryConfig;kit.build[1]=armory::fromLegacy(W_DEAGLE,-1,false,false);targetPeer.loadout=netLoadoutEncode(kit);
            // A separate capture triggers G just before the shot so the real
            // transient chromatic glitch is inspected without altering its clock.
            if(s.serial==0&&(view!="shifter-last-glitch"||g.frameNo>=g.shotFrame-5))g.infectionShapeAction(p.id,g.pvpm.epoch,p.life,s.request+1);
            if(view=="shifter-last-reveal"&&s.human&&g.pvpm.t>s.at+.5f)g.infectionShapeAction(p.id,g.pvpm.epoch,p.life,s.request+1);
            if(firstPerson)g.infectionShapeUpdate();
            if(view=="shifter-ping"&&g.squadState.pings.empty()){
                const Vec3 at=actor.pos+Vec3(0,1.8f,0);
                g.squadInput(local.id,"MI PING "+std::to_string(g.squadState.epoch)+" "+std::to_string(local.life)+" "+std::to_string(++g.squadState.request)+" 1 "+std::to_string(at.x)+" "+std::to_string(at.y)+" "+std::to_string(at.z));
            }
            if(g.frameNo==g.shotFrame-1){
                const bool identity=g.infectionShapeName(p.id)=="CAPTAIN_MASON"&&g.infectionShapeHuman(p.id)==(view!="shifter-last-reveal");
                const bool ping=view!="shifter-ping"||(!g.squadState.pings.empty()&&g.squadPingKind(g.squadState.pings.back())==squad::OBJECTIVE);
                logLine("[shifter-identity] %s copied=%s ordinary-ping=%d",identity&&ping?"PASS":"FAIL",g.infectionShapeName(p.id).c_str(),ping);
                if(lastSurvivor){
                    const auto illusion=infectionShapeIllusion(g.pvpm,local.id);
                    const bool expect=view=="shifter-last-tab"||view=="shifter-last-glitch";
                    const bool correct=g.pvpm.infectionCount(INFECTION_SURVIVOR)==1&&s.target==3&&target.team==INFECTION_INFECTED&&bool(illusion)==expect&&(!expect||illusion.row==3);
                    logLine("[shifter-last-survivor] %s actual=1 displayed=%d source=%d viewer=%s disguise=%d",correct?"PASS":"FAIL",1+(illusion?1:0),s.target,firstPerson?"infected":"human",s.human);
                }
            }
        }
        if(view=="shifter-gameplay"){
            static int stage=0;static float began=0,health=0;
            if(!stage){
                peer.skin=1;peer.weapon=W_M4;peer.name="PRICE";g.infectionShapeInput();g.infectionShapeUpdate();began=g.pvpm.t;stage=1;
                logLine("[shifter-gameplay] %s real G copied living human",g.infectionShapeHuman(local.id)?"PASS":"FAIL");
            }
            if(stage==1&&g.pvpm.t>began+.5f){
                health=actor.health;g.tryFire();g.melee();
                logLine("[shifter-gameplay] %s decoy gun and claws blocked",g.meleeTimer==0&&actor.health==health?"PASS":"FAIL");
                g.infectionShapeInput();g.infectionShapeUpdate();began=g.pvpm.t;stage=2;
            }
            if(stage==2&&g.pvpm.t>began+.5f){g.player.pos=actor.pos+Vec3(0,0,1.5f);g.player.pitch=0;g.melee();stage=3;began=g.pvpm.t;}
            if(stage==3){g.player.pos=actor.pos+Vec3(0,0,1.5f);g.player.pitch=0;if(g.pvpm.t>began+.7f){const bool hit=health>0&&(!actor.alive||actor.team==INFECTION_INFECTED);logLine("[shifter-gameplay] %s one revealed animated claw kills, health was %.0f",hit?"PASS":"FAIL",health);stage=hit?4:-1;}}
            if(g.frameNo==g.shotFrame-1)logLine("[shifter-gameplay] %s stage=%d",stage==4?"PASS":"FAIL",stage);
        }
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] Shape Shifter view=%s disguise=%d",value,human||g.infectionShapeHuman(local.id));
        return;
    }
    if(view.substr(0,4)=="mind"){
        auto& local=*g.pvpm.find(g.pvpLocalId());auto& actor=*g.pvpm.find(2);auto& peer=*g.net.findById(2);
        const bool caster=view=="mind-ready";
        local.team=caster?INFECTION_INFECTED:INFECTION_SURVIVOR;local.protectUntil=0;
        g.net.applyPvpTeam(local.id,local.team);g.pvpAppliedLife=local.life;g.player.health=local.health=100;
        actor.team=caster?INFECTION_SURVIVOR:INFECTION_INFECTED;actor.infection.kind=actor.infection.selected=INFECTION_MIND_CONTROLLER;
        actor.health=140;actor.protectUntil=0;peer.name="MIND CONTROLLER";g.net.applyPvpTeam(2,actor.team);
        for(auto& p:g.pvpm.pl)if(p.id>2){p.pos=origin+Vec3(float(p.id),0,25);auto* n=g.net.findById(p.id);n->x=n->rx=p.pos.x;n->y=n->ry=p.pos.y;n->z=n->rz=p.pos.z;}
        actor.pos=origin+Vec3(0,0,-3.6f);peer.x=peer.rx=actor.pos.x;peer.y=peer.ry=actor.pos.y;peer.z=peer.rz=actor.pos.z;
        peer.yaw=peer.rYaw=view=="mind-side"?PI*.57f:view=="mind-back"?0:PI;peer.pitch=0;peer.ownerLife=peer.pvpLife=actor.life;
        g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.12f;g.flashOn=true;g.freecam=false;
        if(caster){local.infection.kind=local.infection.selected=g.infectionPreference=INFECTION_MIND_CONTROLLER;g.infectionMindControl.preview=2;}
        if(view=="mind-red"||view=="mind-cast"){
            auto& m=actor.infection.mind;m.serial=m.request=1;m.life=actor.life;m.target=local.id;m.targetLife=local.life;
            m.result=IM_LOCKED;m.at=g.pvpm.t-1;m.until=m.at+INFECTION_MIND_SECONDS;m.ready=m.at+INFECTION_MIND_RECHARGE;m.anchor=origin;m.yaw=0;m.pitch=-.12f;
            if(view=="mind-cast"){
                // Keep the presentation lock valid without applying red vision
                // to the observing player. This is not a LAN verification.
                auto& target=*g.pvpm.find(3);target.team=INFECTION_SURVIVOR;
                target.health=100;target.protectUntil=0;g.net.applyPvpTeam(3,target.team);
                m.target=3;m.targetLife=target.life;m.anchor=target.pos;
            }
        }
        if(view=="mind-gameplay"){
            static int stage=0;static float began=0;static Vec3 anchor;static float yaw=0;
            if(stage==0){
                g.player.pitch=0;
                if(g.infectionMindAction(2,g.pvpm.epoch,actor.life,3142,0,1)){
                    stage=1;began=g.pvpm.t;anchor=g.player.pos;yaw=g.player.yaw;
                    logLine("[mind-gameplay] PASS real aimed ability acquired rendered human");
                }
            }
            if(stage==1){
                g.keys[g_set.key[ACT_FORWARD]]=g.keys[g_set.key[ACT_JUMP]]=true;g.mouseDX=120;g.mouseDY=80;
                g.updatePlayerMotion(.016f);
                if(g.pvpm.t<began+INFECTION_MIND_SECONDS){
                    if(length(g.player.pos-anchor)>.02f||std::fabs(g.player.yaw-yaw)>.01f||!g.infectionMindVision()){
                        logLine("[mind-gameplay] FAIL body camera or red vision escaped lock");stage=-1;
                    }
                }else{
                    logLine("[mind-gameplay] %s effect released after %.3fs",!g.infectionMindVision()&&g.infectionCanFight()?"PASS":"FAIL",g.pvpm.t-began);stage=2;g.clearGameplayInput();
                }
            }
            if(g.frameNo==g.shotFrame-1)logLine("[mind-gameplay] %s stage=%d",stage==2?"PASS":"FAIL",stage);
        }
        if(view!="mind-ready"&&view!="mind-red"&&view!="mind-gameplay"){
            g.freecam=true;g.freecamPos=origin+Vec3(0,1.5f,.35f);g.freecamYaw=0;g.freecamPitch=-.10f;
        }
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] Mind Controller view=%s red=%d",value,g.infectionMindVision());
        return;
    }
    if(view.substr(0,7)=="swapper"||view.substr(0,5)=="leash"||view.substr(0,8)=="musicbox"||view=="paranoia"){
        // Posed ability views. State is refilled every frame so a host update cannot end it before the shot.
        auto& local=*g.pvpm.find(g.pvpLocalId());auto& actor=*g.pvpm.find(2);auto& human=*g.pvpm.find(3);
        auto place=[&](PvpPlayer& p,Vec3 at,float yaw){
            p.pos=at;auto* n=g.net.findById(p.id);n->x=n->rx=at.x;n->y=n->ry=at.y;n->z=n->rz=at.z;
            n->yaw=n->rYaw=yaw;n->pitch=0;n->ownerLife=n->pvpLife=p.life;n->alive=p.alive=true;
        };
        const bool swapper=view.substr(0,7)=="swapper",box=view.substr(0,8)=="musicbox";
        local.team=human.team=INFECTION_SURVIVOR;actor.team=INFECTION_INFECTED;local.protectUntil=human.protectUntil=actor.protectUntil=0;
        g.net.applyPvpTeam(local.id,local.team);g.net.applyPvpTeam(human.id,human.team);g.net.applyPvpTeam(actor.id,actor.team);g.pvpAppliedLife=local.life;
        actor.infection.kind=actor.infection.selected=box?INFECTION_RUNNER:swapper?INFECTION_SWAPPER:INFECTION_LEASH;
        actor.health=g.pvpm.infectionHealth(actor.id);human.health=local.health=g.player.health=100;
        for(auto& p:g.pvpm.pl)if(p.id>3)place(p,origin+Vec3(float(p.id),0,25),PI);
        const Vec3 aside=origin+Vec3(1.6f,0,-2.8f);
        // A fourth player as a second teammate, for the views that need a crowd.
        auto& mate=*g.pvpm.find(4);
        const bool pair=view=="leash-pair",first=view=="leash-fp"||view=="swapper-fp";
        if(pair||first||view=="paranoia"){mate.team=INFECTION_SURVIVOR;g.net.applyPvpTeam(4,mate.team);g.pvpm.infection.last=-1;}
        if(first){
            local.team=INFECTION_INFECTED;g.net.applyPvpTeam(local.id,local.team);
            local.infection.kind=local.infection.selected=g.infectionPreference=swapper?INFECTION_SWAPPER:INFECTION_LEASH;
            local.health=g.player.health=g.pvpm.infectionHealth(local.id);
            place(actor,origin+Vec3(0,0,25),PI);place(human,origin+Vec3(0,0,swapper?-6.5f:-4.5f),PI);place(mate,origin+Vec3(1.7f,0,swapper?-8.f:-6.f),PI*.8f);
        }else if(pair){
            place(actor,origin+Vec3(.2f,0,-7.5f),0);place(human,origin+Vec3(-1.3f,0,-3.4f),PI*.9f);place(mate,origin+Vec3(1.4f,0,-3.8f),PI*1.1f);
            static float began=0;if(began==0||began>g.pvpm.t)began=g.pvpm.t;
            auto& l=actor.infection.leash;l.life=actor.life;l.serial=l.request=1;l.result=ILR_CAUGHT;l.phase=ILP_HELD;
            l.first=human.id;l.firstLife=human.life;l.second=mate.id;l.secondLife=mate.life;l.at=began-1.2f;
            l.until=g.pvpm.t+INFECTION_LEASH_HOLD;l.ready=l.at+INFECTION_LEASH_REUSE;l.health=INFECTION_LEASH_HEALTH;l.reach=4;
        }else if(view=="leash-flight"){
            place(actor,origin+Vec3(-.9f,0,-6),PI);place(human,origin+Vec3(3,0,8),PI);
            auto& l=actor.infection.leash;l.life=actor.life;l.serial=l.request=1;l.result=ILR_THROWN;l.phase=ILP_FLIGHT;
            l.from=actor.pos+Vec3(0,1.35f,0);l.aim=normalize(origin+Vec3(.5f,1.25f,0)-l.from);
            l.at=g.pvpm.t-INFECTION_LEASH_WINDUP-.17f;l.until=g.pvpm.t+1;l.ready=l.at+INFECTION_LEASH_REUSE;l.tip=INFECTION_LEASH_RANGE;l.reach=0;
        }else if(view=="paranoia"){
            local.infection.campSince=std::max(0.f,g.pvpm.t-62);g.pvpm.infection.extras=INFECTION_EXTRAS_DEFAULT;
            if(local.infection.campSince<=0){g.pvpm.t+=70;local.infection.campSince=g.pvpm.t-62;}
            place(actor,origin+Vec3(0,0,25),PI);place(human,origin+Vec3(-.7f,0,-3.2f),PI);place(mate,origin+Vec3(1.2f,0,-4.2f),PI*.9f);
        }else if(box){
            // A second survivor stands in the lane: a lone survivor breaks every box.
            const bool carried=view=="musicbox-carry";
            g.pvpm.infection.extras|=IXR_MUSIC_BOX;g.pvpm.infection.last=-1;
            place(actor,origin+Vec3(0,0,25),PI);place(human,carried?origin+Vec3(0,0,-2.6f):origin+Vec3(1.8f,0,-4),PI);
            auto& b=actor.infection.box;b.used=b.live=true;b.carrier=carried?human.id:view=="musicbox-fp"?local.id:0;b.flashes=0;b.yaw=.5f;
            b.rest=origin+Vec3(0,0,-1.8f);b.path.start=b.path.end=b.rest;b.path.born=g.pvpm.t-1;b.path.flight=.5f;b.path.arc=0;
            if(view=="musicbox-flash"&&g.frameNo>g.shotFrame-10){b.flashes=1;b.path.born=g.pvpm.t-8.6f;}
            b.path.burn=INFECTION_BOX_BEAT*INFECTION_BOX_FLASHES;
        }else{
            const bool chain=view=="leash-chain",held=chain||view=="leash-channel";
            const Vec3 at=origin+Vec3(chain?-.8f:0,0,-3.6f);
            place(actor,at,view=="leash-channel"?PI*.8f:chain?PI*1.25f:PI);
            place(human,chain?aside:origin+Vec3(3,0,8),chain?PI*.25f:PI);
            if(view=="swapper-cast"){
                auto& s=actor.infection.swap;s.life=actor.life;s.serial=s.request=1;s.result=ISW_WINDUP;s.target=local.id;s.targetLife=local.life;
                s.at=g.pvpm.t-.6f;s.until=s.at+INFECTION_SWAP_WINDUP;s.from=actor.pos;s.to=local.pos;
            }
            if(held){
                static float began=0;if(began==0||began>g.pvpm.t)began=g.pvpm.t;
                auto& l=actor.infection.leash;l.life=actor.life;l.serial=l.request=1;l.result=ILR_CAUGHT;l.phase=ILP_HELD;
                auto& first=chain?human:local;l.first=first.id;l.firstLife=first.life;l.second=l.secondLife=0;
                l.at=began-1.2f;l.until=g.pvpm.t+INFECTION_LEASH_HOLD;l.anchor=first.pos+Vec3(chain?1.9f:-1.4f,1.f,chain?-.4f:-2.4f);l.ready=l.at+INFECTION_LEASH_REUSE;l.health=INFECTION_LEASH_HEALTH;l.reach=INFECTION_LEASH_SOLO_LENGTH;
                l.from=actor.pos+Vec3(0,1.2f,0);l.aim=normalize(first.pos-actor.pos);
            }
        }
        g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.12f;g.flashOn=true;
        g.freecam=true;g.freecamPos=origin+Vec3(0,1.5f,.35f);g.freecamYaw=0;g.freecamPitch=view=="musicbox-ground"?-.45f:-.10f;
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] ability view=%s",value);
        return;
    }
    if(view.substr(0,5)=="city-"){
        auto* local=g.pvpm.find(g.pvpLocalId());local->team=INFECTION_SURVIVOR;g.net.applyPvpTeam(local->id,local->team);
        g.flashOn=false;g.curWeapon=W_M4;g.weapons[W_M4].mag=30;
        if(view=="city-window"){
            static int stage=0;
            // Keep a living human in this infected-camera fixture. Otherwise
            // changing the only survivor's team immediately ends the round.
            auto* passenger=g.pvpm.find(2);passenger->team=INFECTION_SURVIVOR;g.net.applyPvpTeam(2,INFECTION_SURVIVOR);
            local->team=INFECTION_INFECTED;local->infection.kind=local->infection.selected=INFECTION_RUNNER;g.net.applyPvpTeam(local->id,local->team);
            if(!stage){g.player.pos=nightCityLiftOrigin(0);g.player.vel={};g.player.yaw=0;g.player.pitch=.05f;g.freecam=false;stage=1;}
            if(stage==1&&g.nightCity.epoch==g.pvpm.epoch){g.nightCityRequest(local->id,g.pvpm.epoch,local->life,1,0,3);stage=2;}
            const float h=nightCityLiftHeight(g.nightCity.lifts[0],g.nightCity.clock);
            if(stage==2&&g.nightCity.lifts[0].phase==NC_MOVING&&h>2){g.player.pos=nightCityLiftOrigin(0)+Vec3(0,h,2.35f);g.player.vel={};g.player.onGround=false;g.keys[g_set.key[ACT_FORWARD]]=g.keys[g_set.key[ACT_JUMP]]=true;stage=3;}
            if(stage==3&&g.nightCity.vaultTime>=.44f){g.clearGameplayInput();logLine("[night-city-render] boarded moving window feet %.3f car %.3f",g.player.pos.y,h);stage=4;}
            if(stage>=4){g.freecam=true;g.freecamPos=nightCityLiftOrigin(0)+Vec3(0,h+1.7f,6.5f);g.freecamYaw=0;g.freecamPitch=.04f;}
        }else if(view=="city-lift"){
            static int stage=0;
            if(!stage){g.player.pos=nightCityLiftOrigin(0);g.player.vel={};g.player.yaw=0;g.player.pitch=.12f;g.freecam=false;stage=1;}
            if(stage==1&&g.nightCity.epoch==g.pvpm.epoch){g.nightCityRequest(local->id,g.pvpm.epoch,local->life,1,0,3);stage=2;}
            if(stage==2&&g.nightCity.lifts[0].floor==3&&g.nightCity.lifts[0].phase==NC_OPEN){logLine("[night-city-render] roof arrival feet %.3f",g.player.pos.y);stage=3;}
        }else if(view=="city-room"||view=="city-room-off"){
            g.freecam=false;g.player.pos={-18,4,8};g.player.yaw=0;g.player.pitch=.05f;g.player.vel={};
        }else{
            g.freecam=true;g.freecamPos=view=="city-overview"?Vec3(0,22,32):Vec3(0,2,26);g.freecamYaw=0;g.freecamPitch=view=="city-overview"?-.33f:.16f;g.player.pos=g.freecamPos;
        }
        return;
    }
    if(view=="stalker-gameplay"){
        // A rendered input-driven route, separate from the posed model views.
        // No per-frame position/phase overrides: normal movement, cooldowns,
        // collision and host damage run for the entire approach and pounce.
        static int stage=0;static float started=0,arrived=0,healthBefore=0;
        auto* local=g.pvpm.find(g.pvpLocalId());auto* human=g.pvpm.find(2);
        if(!stage){
            stage=1;started=g.gameTime;g.player.pos={-6.5f,0,-3.7f};g.player.vel={};g.player.eye=INFECTION_STALKER_EYE;
            g.infectionPreference=INFECTION_STALKER;local->team=INFECTION_INFECTED;local->infection.kind=local->infection.selected=INFECTION_STALKER;
            local->infection.stalker={};local->health=120;local->protectUntil=0;g.spawnShield=0;g.net.applyPvpTeam(local->id,1);
            InfectionStalker route;const Vec3 aim=normalize(Vec3(-9,1.75f,-3.7f)-g.player.pos-Vec3(0,INFECTION_STALKER_EYE,0));
            if(!g.infectionStalkerPlan(g.player.pos,aim,route)||!route.frame){logLine("[stalker-gameplay] FAIL outside route");stage=-1;return;}
            for(auto& p:g.pvpm.pl)if(p.id>1){
                p.pos=p.id==2?route.route[route.count-1]:origin+Vec3(0,0,30);if(p.id==2)p.pos.y=0;
                p.team=p.id==2?INFECTION_SURVIVOR:INFECTION_INFECTED;p.health=p.id==2?100:120;p.protectUntil=0;p.armor=0;
                auto* n=g.net.findById(p.id);n->x=n->rx=p.pos.x;n->y=n->ry=p.pos.y;n->z=n->rz=p.pos.z;n->health=p.health;n->ownerLife=n->pvpLife=p.life;g.net.applyPvpTeam(p.id,p.team);
            }
            g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::asin(aim.y);g.freecam=false;
        }
        if(stage==1&&g.gameTime-started>.20f){g.infectionStalkerInput('G');stage=2;}
        if(stage==2&&local->infection.stalker.phase==IS_SURFACE){
            logLine("[stalker-gameplay] PASS outside G reaches ceiling through real Elm geometry");stage=3;arrived=g.gameTime;
        }
        if(stage==3){
            const Vec3 aim=normalize(human->pos+Vec3(0,1,0)-g.cameraPos());g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::asin(aim.y);
            if(g.gameTime-arrived>.6f){healthBefore=human->health;g.mousePressed[0]=true;g.infectionStalkerAttackInput();g.mousePressed[0]=false;stage=4;}
        }
        if(stage==4&&std::fabs(healthBefore-human->health-65)<.01f){logLine("[stalker-gameplay] PASS rendered pounce deals exactly 65 damage (%.0f -> %.0f)",healthBefore,human->health);stage=5;}
        if(g.frameNo==g.shotFrame-1)logLine("[stalker-gameplay] %s complete stage=%d health=%.0f seconds=%.2f",stage==5?"PASS":"FAIL",stage,human->health,g.gameTime-started);
        return;
    }
    if(!benchmark){g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.06f;g.freecam=false;}
    for(int id=2;id<=8;id++){
        auto* peer=g.net.findById(id);auto* p=g.pvpm.find(id);if(!peer||!p)continue;
        Vec3 pos=origin+Vec3((id-5.f)*1.15f,0,-4);
        p->pos=pos;peer->x=peer->rx=pos.x;peer->y=peer->ry=pos.y;peer->z=peer->rz=pos.z;
        peer->yaw=peer->rYaw=PI;peer->pitch=0;peer->pvpLife=peer->ownerLife=p->life;peer->alive=p->alive=true;peer->health=p->health;peer->lastHeard=netSnapshotAge(0);
        peer->presentation.flags=0;peer->presentation.actionU=0;
        if(std::string_view(value)=="attack"){peer->presentation.flags=WP_MELEE;peer->presentation.actionU=int(std::fmod(g.gameTime*.8f,1.f)*1000);}
    }
    if(view=="scream") {
        auto* local=g.pvpm.find(g.pvpLocalId());local->team=INFECTION_INFECTED;local->infection.kind=INFECTION_SCREAMER;
        auto* actor=g.pvpm.find(5);actor->infection.screamSerial=1;actor->infection.screamAt=g.pvpm.t-.45f;actor->infection.screamUsed=1;
        auto* human=g.pvpm.find(8);human->team=INFECTION_SURVIVOR;g.net.applyPvpTeam(8,INFECTION_SURVIVOR);auto* peer=g.net.findById(8);human->pos=origin+Vec3(2,0,-8);
        peer->x=peer->rx=human->pos.x;peer->y=peer->ry=human->pos.y;peer->z=peer->rz=human->pos.z;
    }
    if(view=="flight") {
        auto* actor=g.pvpm.find(6);auto* peer=g.net.findById(6);
        actor->pos=origin+Vec3(0,1.65f,-4);
        peer->x=peer->rx=actor->pos.x;peer->y=peer->ry=actor->pos.y;peer->z=peer->rz=actor->pos.z;
        peer->presentation.flags=WP_HARPY_AIR;
        g.player.pitch=.23f;
    }
    if(view=="poison") {
        g.pvpm.find(3)->infection.spitAt=g.pvpm.t-.35f;
        g.pvpm.infection.spit.clear();InfectionSpit shot;shot.id=1;shot.owner=3;shot.life=g.pvpm.find(3)->life;shot.pos=origin+Vec3(-.9f,1.45f,-2);shot.velocity={0,0,18};shot.born=g.pvpm.t-.4f;g.pvpm.infection.spit.push_back(shot);
        shot.id=2;shot.pos=origin+Vec3(1,.06f,-3);shot.impact=g.pvpm.t-.8f;g.pvpm.infection.spit.push_back(shot);
    }
    if(view=="harpy"||view=="harpy-face"||view=="harpy-side"||view=="harpy-back"||view=="knightmare-face"||view=="teleporter-face"||view=="teleporter-side"||view=="teleporter-back") {
        const int selected=view=="knightmare-face"?8:view.substr(0,5)=="harpy"?6:7;g.flashOn=true;
        for(auto& p:g.pvpm.pl)if(p.id>1){p.pos=origin+Vec3(0,0,p.id==selected?(view=="harpy"?-3.f:-1.7f):30.f);auto* peer=g.net.findById(p.id);peer->x=peer->rx=p.pos.x;peer->y=peer->ry=p.pos.y;peer->z=peer->rz=p.pos.z;}
        if(view=="teleporter-side"||view=="harpy-side"){auto* peer=g.net.findById(selected);peer->yaw=peer->rYaw=PI*.65f;}
        if(view=="teleporter-back"||view=="harpy-back"){auto* peer=g.net.findById(selected);peer->yaw=peer->rYaw=0;}
    }
    if(view.substr(0,7)=="stalker") {
        for(auto& p:g.pvpm.pl)if(p.id>1){p.pos=origin+Vec3(0,0,30);auto* n=g.net.findById(p.id);n->x=n->rx=p.pos.x;n->y=n->ry=p.pos.y;n->z=n->rz=p.pos.z;}
        auto& actor=*g.pvpm.find(8);auto& peer=*g.net.findById(8);
        actor.infection.kind=actor.infection.selected=INFECTION_STALKER;actor.pos=origin+Vec3(0,0,-2.2f);
        actor.infection.stalker={};auto& s=actor.infection.stalker;s.life=actor.life;s.serial=s.request=1;
        if(view=="stalker-ceiling"||view=="stalker-entry"){
            InfectionStalker route;const Vec3 outside(-6.5f,0,-3.7f),glass(-9,1.75f,-3.7f);
            if(g.infectionStalkerPlan(outside,normalize(glass-outside-Vec3(0,INFECTION_STALKER_EYE,0)),route)){
                s=route;s.life=actor.life;s.serial=s.request=1;s.phase=IS_SURFACE;
                actor.pos=route.route[route.count-1];g.player.pos=actor.pos+Vec3(-2.4f,0,-.8f);g.player.pos.y=0;
                if(view=="stalker-entry"){actor.pos=route.route[0];s.normal={0,1,0};s.phase=IS_APPROACH;g.player.pos=outside+Vec3(.3f,0,-1.8f);}
                if(g.frameNo==g.shotFrame-1)logLine("[stalker-render] actual Elm route frame=%d ceiling=%.2f",route.frame,route.route[route.count-1].y);
            }
        }
        if(view=="stalker-pounce"){s.phase=IS_POUNCE;s.at=g.pvpm.t-.55f;actor.pos.y+=1.1f;}
        if(view=="stalker-wall"){
            // Pose against a real Elm Court exterior face; collision stays on.
            InfectionStalker route;const Vec3 outside(-6.5f,0,-6.f),wall(-9,2.3f,-6.f);
            if(g.infectionStalkerPlan(outside,normalize(wall-outside-Vec3(0,INFECTION_STALKER_EYE,0)),route)&&!route.frame){
                s=route;s.life=actor.life;s.serial=s.request=1;s.phase=IS_SURFACE;actor.pos=route.route[0];
                g.player.pos=outside+Vec3(.8f,0,1.5f);
                if(g.frameNo==g.shotFrame-1)logLine("[stalker-render] wall normal=%.2f %.2f %.2f hull-clear=%d",s.normal.x,s.normal.y,s.normal.z,g.infectionStalkerClear(actor.pos,actor.pos));
            }
        }
        peer.yaw=peer.rYaw=view=="stalker-side"?PI*.65f:view=="stalker-back"?0:PI;
        peer.x=peer.rx=actor.pos.x;peer.y=peer.ry=actor.pos.y;peer.z=peer.rz=actor.pos.z;
        const Vec3 look=actor.pos+Vec3(0,.65f,0)-g.cameraPos();g.player.yaw=std::atan2(-look.x,-look.z);g.player.pitch=std::atan2(look.y,std::sqrt(look.x*look.x+look.z*look.z));g.flashOn=true;
    }
    if(view=="proportions") {
        g.flashOn=true;
        for(auto& p:g.pvpm.pl)if(p.id>1){p.pos=p.id>=6?origin+Vec3((p.id-7)*1.05f,0,-3):origin+Vec3(0,0,30);auto* peer=g.net.findById(p.id);peer->x=peer->rx=p.pos.x;peer->y=peer->ry=p.pos.y;peer->z=peer->rz=p.pos.z;}
    }
    if(view=="knightmare-50"||view=="knightmare-55"||view=="knightmare-50-back") {
        // Unobstructed elevated lane isolates the actual shader/culling range.
        g.player.pos={-26,30,0};g.player.yaw=-PI*.5f;g.player.pitch=-.025f;g.flashOn=false;
        for(auto& p:g.pvpm.pl)if(p.id>1){p.pos=p.id==8?g.player.pos+Vec3(view=="knightmare-55"?55.f:49.9f,0,0):g.player.pos+Vec3(0,0,30);auto* peer=g.net.findById(p.id);peer->x=peer->rx=p.pos.x;peer->y=peer->ry=p.pos.y;peer->z=peer->rz=p.pos.z;peer->yaw=peer->rYaw=PI*(view=="knightmare-50-back"?-.5f:.5f);}
    }
    if(view=="knightmare"||view=="grapple"||view=="grapple-human"||view=="knightmare-far"||view=="knightmare-back"||view=="knightmare-side") {
        g.flashOn=view=="grapple"||view=="grapple-human"||view=="knightmare-back"||view=="knightmare-side"; // Inspect the nearby red face in actual darkness.
        for(auto& p:g.pvpm.pl)if(p.id>1&&p.id!=8){p.pos=origin+Vec3(0,0,30);auto* peer=g.net.findById(p.id);peer->x=peer->rx=p.pos.x;peer->z=peer->rz=p.pos.z;}
        auto* actor=g.pvpm.find(8);auto* peer=g.net.findById(8);
        actor->pos=origin+Vec3(0,view=="grapple"?1.2f:0,view=="knightmare-far"?-14.f:-3.f);
        peer->x=peer->rx=actor->pos.x;peer->y=peer->ry=actor->pos.y;peer->z=peer->rz=actor->pos.z;
        if(view=="knightmare-back")peer->yaw=peer->rYaw=0;
        if(view=="knightmare-side")peer->yaw=peer->rYaw=PI*.65f;
        if(view=="grapple-human") {
            actor->protectUntil=0;auto& rope=actor->infection.grapple;
            if(!g.infectionGrappleActive(8)) {
                rope.ready=0;
                g.infectionGrappleAction(8,g.pvpm.epoch,actor->life,int(PI*1000),-80);
            }
            if(rope.serial>0){rope.at=g.pvpm.t-.5f;rope.until=g.pvpm.t+2;rope.ready=rope.at+INFECTION_GRAPPLE_RECHARGE;}
            if(g.frameNo==g.shotFrame-1)logLine("[infection-render] human hook active=%d target=%d life=%d",g.infectionGrappleActive(8),rope.target,rope.targetLife);
        }
        if(view=="grapple") {
            auto& rope=actor->infection.grapple;actor->protectUntil=0;
            if(!g.infectionGrappleActive(8)) {
                rope.ready=0;
                for(float pitch:{.65f,.4f,1.f}) {
                    bool attached=false;
                    for(int step=0;step<16;++step)if(g.infectionGrappleAction(8,g.pvpm.epoch,actor->life,int((step-8)*PI/8*1000),int(pitch*1000))) {attached=true;break;}
                    if(attached)break;
                }
            }
            if(rope.serial>0){rope.at=g.pvpm.t-.5f;rope.until=g.pvpm.t+2;rope.ready=rope.at+INFECTION_GRAPPLE_RECHARGE;}
            if(rope.serial>0){const Vec3 to=rope.anchor-actor->pos;peer->yaw=peer->rYaw=std::atan2(-to.x,-to.z);}
            g.player.pitch=.3f;
            if(g.frameNo==g.shotFrame-1)logLine("[infection-render] grapple anchor=%d position=%.1f %.1f %.1f",g.infectionGrappleActive(8),rope.anchor.x,rope.anchor.y,rope.anchor.z);
        }
    }
    if(view=="grapple-window"||view=="frame-vault") {
        InfectionGrapple route;
        const Vec3 outside(-6.5f,0,-3.7f),glass(-9,1.75f,-3.7f);
        const Vec3 eye=outside+Vec3(0,1.5f,0),direction=normalize(glass-eye);
        if(g.infectionGrappleWindow(eye,direction,5,route)){
            for(auto& p:g.pvpm.pl)if(p.id>1&&p.id!=8){p.pos={0,0,15};auto* n=g.net.findById(p.id);n->x=n->rx=0;n->y=n->ry=0;n->z=n->rz=15;}
            auto& actor=*g.pvpm.find(8);auto& peer=*g.net.findById(8);
            route.frame=view=="frame-vault";route.serial=1;route.life=actor.life;route.at=g.pvpm.t-.5f;route.until=g.pvpm.t+2;route.ready=route.at+INFECTION_GRAPPLE_RECHARGE;
            actor.infection.grapple=route;actor.protectUntil=0;actor.pos=route.entry-route.normal*.25f;
            peer.x=peer.rx=actor.pos.x;peer.y=peer.ry=actor.pos.y;peer.z=peer.rz=actor.pos.z;
            peer.yaw=peer.rYaw=PI*.5f;peer.presentation.flags|=WP_CROUCH;
            g.player.pos=outside+Vec3(.6f,0,-1.6f);const Vec3 look=actor.pos+Vec3(0,.65f,0)-g.cameraPos();
            g.player.yaw=std::atan2(-look.x,-look.z);g.player.pitch=std::atan2(look.y,std::sqrt(look.x*look.x+look.z*look.z));g.flashOn=true;
            if(g.frameNo==g.shotFrame-1)logLine("[infection-render] window pane=%d tucked=%d at=%.2f %.2f %.2f",g.infectionGrappleWindowPane(route),g.infectionGrappleTucked(8),actor.pos.x,actor.pos.y,actor.pos.z);
        }
    }
    if(view=="hook-room"||view=="hook-roof") {
        // The landing marker from a real spawn: through an opening into a hidden room, or up on a roof.
        g.infectionPreference=INFECTION_KNIGHTMARE;auto* local=g.pvpm.find(g.pvpLocalId());
        local->team=INFECTION_INFECTED;local->infection.kind=local->infection.selected=INFECTION_KNIGHTMARE;local->protectUntil=0;g.net.applyPvpTeam(local->id,local->team);
        auto* survivor=g.pvpm.find(2);survivor->team=INFECTION_SURVIVOR;g.net.applyPvpTeam(2,survivor->team);
        static bool aimed=false;static Vec3 at;static float yaw,pitch;
        const bool roof=view=="hook-roof";
        for(const Vec3& spawn:mapDef(g.mapIndex).ffaSpawns)for(int i=0;i<72&&!aimed;++i)for(float up:{-.05f,.05f,.2f,.35f}) {
            if(aimed)break;
            const float turn=i*PI/36;const Vec3 dir(-std::sin(turn)*std::cos(up),std::sin(up),-std::cos(turn)*std::cos(up));
            g.player.pos=spawn;g.player.vel={};g.player.crouched=false;InfectionGrapple route;
            if(!g.infectionGrapplePlan(local->id,spawn,dir,!roof,route)||(roof&&!route.ledge))continue;
            const auto mark=g.infectionHookMark(route);const float away=length(mark.land-spawn);
            const bool hidden=!g.lineOfSight(spawn+Vec3(0,1.7f,0),mark.land+Vec3(0,1.f,0));
            if(mark.valid&&!mark.cut&&away>7&&away<22&&(roof||hidden)){aimed=true;at=spawn;yaw=turn;pitch=up;}
        }
        g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=pitch;
        for(auto& actor:g.pvpm.pl)if(actor.id>1){actor.pos={0,0,15};auto* peer=g.net.findById(actor.id);if(peer){peer->x=peer->rx=0;peer->y=peer->ry=0;peer->z=peer->rz=15;}}
        const Vec3 look(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));InfectionGrapple hook,dash;auto& marks=g.infectionHookPreview;
        marks.hook=g.infectionGrapplePlan(local->id,at,look,false,hook)?g.infectionHookMark(hook):InfectionHookMark();
        marks.frame=!roof&&g.infectionGrapplePlan(local->id,at,look,true,dash)?g.infectionHookMark(dash):InfectionHookMark();
        marks.scanAt=g.gameTime+.049f;
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] hook view found=%d hook=%d dash=%d",aimed,g.infectionHookPreview.hook.valid,g.infectionHookPreview.frame.valid);
    }
    if(view=="frame-ready"||view=="frame-armed"||view=="frame-queued"||view=="frame-ambush") {
        g.infectionPreference=INFECTION_KNIGHTMARE;auto* local=g.pvpm.find(g.pvpLocalId());
        local->team=INFECTION_INFECTED;local->infection.kind=local->infection.selected=INFECTION_KNIGHTMARE;local->protectUntil=0;
        local->infection.grapple={};g.net.applyPvpTeam(local->id,local->team);
        auto* survivor=g.pvpm.find(2);survivor->team=INFECTION_SURVIVOR;g.net.applyPvpTeam(survivor->id,survivor->team);
        g.player.pos={-5.5f,0,-3.7f};const Vec3 aim=Vec3(-9,1.75f,-3.7f)-g.player.pos-Vec3(0,1.5f,0);
        g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::atan2(aim.y,std::sqrt(aim.x*aim.x+aim.z*aim.z));g.flashOn=true;
        for(auto& actor:g.pvpm.pl)if(actor.id>1){actor.pos={0,0,15};auto* peer=g.net.findById(actor.id);peer->x=peer->rx=0;peer->y=peer->ry=0;peer->z=peer->rz=15;}
        auto& flow=g.infectionFrameControl;flow.epoch=g.pvpm.epoch;flow.life=local->life;flow.eye=g.player.pos+Vec3(0,1.5f,0);flow.aim=normalize(aim);
        flow.locked=g.infectionFrameRoute(flow.eye,flow.aim,flow.route);flow.scanAt=g.gameTime+1;flow.tapUntil=view=="frame-armed"?g.gameTime+.2f:0;
        flow.lockPoint=(flow.route.entry+flow.route.exit)*.5f+Vec3(0,.65f,0);flow.lockAim=flow.aim;flow.lockUntil=g.gameTime+INFECTION_FRAME_GRACE;
        if(view=="frame-queued"){
            flow.queuedUntil=g.gameTime+.15f;flow.queuedFrame=true;flow.queuedSerial=0;
            local->infection.grapple.ready=g.pvpm.t+.15f;
        }
        if(view=="frame-ambush"){
            auto& rope=local->infection.grapple;rope=flow.route;rope.serial=1;rope.life=local->life;rope.at=g.pvpm.t-.5f;
            rope.ready=rope.at+INFECTION_GRAPPLE_RECHARGE;rope.travel=2;local->infection.ambushUntil=g.pvpm.t+2.4f;
        }
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] frame marker=%d armed=%d",flow.locked,flow.tapUntil>g.gameTime);
    }
    if(view=="teleport") {
        auto* actor=g.pvpm.find(7);auto* peer=g.net.findById(7);auto& t=actor->infection;
        t.teleportUsed=t.teleportSerial=1;t.teleportLife=actor->life;t.teleportTarget=g.pvpLocalId();
        t.teleportAt=g.pvpm.t-.25f;t.teleportWarn=origin;t.teleportPos=origin+Vec3(0,0,INFECTION_TELEPORT_LANDING);
        actor->pos=t.teleportPos;peer->x=peer->rx=actor->pos.x;peer->y=peer->ry=actor->pos.y;peer->z=peer->rz=actor->pos.z;
    }
    if(view=="recharge") {auto* p=g.pvpm.find(g.pvpLocalId());p->infection.visionUsed=1;p->infection.visionUntil=g.pvpm.t-20;g.infectionGear=1;}
    if(view=="teleport-ready"||view=="teleport-blink"||view=="teleport-blocked") {
        g.infectionPreference=INFECTION_TELEPORTER;
        auto* local=g.pvpm.find(g.pvpLocalId());local->team=INFECTION_INFECTED;
        local->infection.kind=local->infection.selected=INFECTION_TELEPORTER;local->protectUntil=0;
        local->health=g.pvpm.infectionHealth(local->id);g.net.applyPvpTeam(local->id,local->team);
        auto* human=g.pvpm.find(2);human->team=INFECTION_SURVIVOR;human->protectUntil=0;g.net.applyPvpTeam(2,human->team);
        human->pos=origin+Vec3(0,0,-4);auto* peer=g.net.findById(2);
        peer->x=peer->rx=human->pos.x;peer->y=peer->ry=human->pos.y;peer->z=peer->rz=human->pos.z;
        for(auto& actor:g.pvpm.pl)if(actor.id>2){
            actor.pos=origin+Vec3(float(actor.id),0,12);auto* other=g.net.findById(actor.id);
            other->x=other->rx=actor.pos.x;other->y=other->ry=actor.pos.y;other->z=other->rz=actor.pos.z;
        }
        auto& flow=g.infectionTeleportControl;flow.epoch=g.pvpm.epoch;flow.life=local->life;
        flow.waiting=false;flow.arrivedAt=view=="teleport-blink"?g.gameTime-.075f:-10.f;
        flow.feedback=view=="teleport-blocked"?IT_BLOCKED:IT_READY;flow.feedbackUntil=view=="teleport-blocked"?g.gameTime+1:0;
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] teleport marker=%d blink=%.2f status=%d",g.infectionTeleportVisibleTarget(),g.infectionTeleportBlink(),flow.feedback);
    }
    if(view=="poison-ready"||view=="poison-windup"||view=="poison-recharge"||view=="poison-hit"||view=="poison-fade") {
        g.infectionPreference=INFECTION_SPITTER;auto* local=g.pvpm.find(g.pvpLocalId());local->team=INFECTION_INFECTED;
        local->infection.kind=local->infection.selected=INFECTION_SPITTER;local->protectUntil=0;local->health=125;
        local->infection.nextSpit=view=="poison-recharge"?g.pvpm.t+2:view=="poison-windup"?g.pvpm.t+INFECTION_SPIT_RECHARGE-.14f:0;g.net.applyPvpTeam(local->id,local->team);
        for(auto& actor:g.pvpm.pl)if(actor.id>1){
            actor.pos=actor.id==2?origin+Vec3(0,0,-4):origin+Vec3(float(actor.id),0,12);
            if(actor.id==2){actor.team=INFECTION_SURVIVOR;g.net.applyPvpTeam(2,actor.team);}
            auto* peer=g.net.findById(actor.id);peer->x=peer->rx=actor.pos.x;peer->y=peer->ry=actor.pos.y;peer->z=peer->rz=actor.pos.z;
        }
        auto& flow=g.infectionSpitControl;flow.epoch=g.pvpm.epoch;flow.life=local->life;
        flow.animationAt=view=="poison-windup"?g.gameTime-.14f:-10;flow.cancelAt=-10;flow.waiting=view=="poison-windup";flow.sentAt=g.gameTime-.14f;
        flow.hitAt=view=="poison-hit"?g.gameTime-.06f:-10;flow.readyAt=view=="poison-ready"?g.gameTime-.18f:-10;
        if(view=="poison-fade"){
            g.player.pitch=-.28f;
            g.pvpm.infection.spit.clear();
            for(int i=0;i<2;++i){InfectionSpit pool;pool.id=i+1;pool.owner=local->id;pool.life=local->life;pool.pos=origin+Vec3(i?2.6f:-2.6f,0,-4.8f);
                pool.pos.y=g.groundHeightAt(pool.pos.x,pool.pos.z,.05f,origin.y+2,.2f)+.06f;
                pool.impact=pool.born=g.pvpm.t-(i?2.7f:.5f);pool.simulated=g.pvpm.t;g.pvpm.infection.spit.push_back(pool);}
        }
        if(g.frameNo==g.shotFrame-1)logLine("[infection-render] poison age=%.2f cooldown=%.2f hit=%.2f",g.infectionSpitPoseAge(),g.infectionSpitRemaining(),g.gameTime-flow.hitAt);
    }
    if(view=="nightvision") {auto* p=g.pvpm.find(g.pvpLocalId());p->infection.visionUsed=1;p->infection.visionUntil=g.pvpm.t+2;g.pvpAppliedLife=p->life;}
    if(view=="flares") {
        auto* p=g.pvpm.find(g.pvpLocalId());p->infection.flaresUsed=INFECTION_FLARES;
        for(int i=0;i<INFECTION_FLARES;++i) {auto& f=p->infection.flares[i];f.born=g.pvpm.t-1;f.flight=.7f;f.start=origin+Vec3(0,1.2f,0);f.end=origin+Vec3((i-(INFECTION_FLARES-1)*.5f)*2.f,.1f,-3);f.arc=.4f;}
    }
    if(std::getenv("MW4_INFECTED_POSE")&&view.substr(0,7)!="stalker"&&view!="flight"&&view!="grapple"&&view!="grapple-window"&&view!="frame-vault"&&view.substr(0,13)!="knightmare-50"&&view!="knightmare-55"){
        // Full-body inspection: keep the weapon out of the frame and the
        // flashlight centred below the face, including the low crawler.
        g.player.pitch=-.22f;
        g.player.pos.y=g.groundHeightAt(g.player.pos.x,g.player.pos.z,.4f,origin.y+2.f,.2f)+.25f;
        for(auto& actor:g.pvpm.pl)if(actor.id>1){
            actor.pos.y=g.groundHeightAt(actor.pos.x,actor.pos.z,.4f,origin.y+2.f,.2f);
            auto* peer=g.net.findById(actor.id);peer->y=peer->ry=actor.pos.y;
        }
    }
    if(view=="picker") {g.state=ST_PAUSE;g.mu.pausePage=1;g.mu.operatorChoosing=g.mu.infectedChoosing=true;g.mu.operatorChoice=1;}
    if(!benchmark&&g.frameNo==g.shotFrame-1)logLine("[infection-render] real scene fixture=%s health=%.0f",value,g.player.health);
}
