#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <functional>
#define private public
#include "game.h"
#undef private
#include "models.h"
int runPvpBotExperienceTests(Game&);
int runBallisticCoverTests(Game&);
int runKatanaDashTests(Game&);
int runKatanaNetTests(Game&);
int runFieldContractTests(Game&);

int runPlayerExperienceTests(Game& g) {
    int fail=0;
    auto check=[&](bool ok,const std::string& name){logLine("[experiencetest] %s %s",ok?"PASS":"FAIL",name.c_str());if(!ok)fail++;};
    for(int wi=0;wi<WEAPON_COUNT;wi++) {
        Enemy e;e.operatorId=isSignatureWeapon(wi)?wi-W_SPECTRE:0;e.operatorWeapon=wi;e.passive=true;
        bool wrong=false,finite=true;int base=0;Mat4 gun;
        enemyEmitParts(e,0,false,[&](const Mat4& m,int id){
            for(float f:m.m)finite&=std::isfinite(f);
            if(id>=WORLD_WEAPON_ID&&id<WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE){
                wrong|=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE!=wi;
                if((id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE<3){base++;gun=m;}
            }
        });
        WorldWeaponPose pose=worldWeaponPose(wi,{});
        Vec3 muzzle=enemyMuzzleWorld(e,0);
        // gun includes the shared gun-space grip transform, so compare its muzzle
        // against a separately emitted pose without relying on enemy type models.
        Vec3 delta=pose.muzzle-pose.gun.transformPoint({0,0,0});
        check(!wrong&&base==3&&finite&&length(muzzle-gun.transformPoint(delta))<.01f,"weapon "+std::to_string(wi)+": one selected gun, finite pose and actual muzzle");
        if(wi==W_KATANA)continue;
        bool moving=false,valid=true;Vec3 previous=pose.left;
        for(int empty=0;empty<2;empty++)for(int phase=RP_MAG_OUT;phase<RP_COUNT;phase++)for(int u:{0,250,500,750,1000}) {
            WeaponPresentation p;p.flags=WP_RELOAD|(empty?WP_EMPTY:0);p.phase=phase;p.phaseU=u;p.shellCount=3;
            auto r=worldWeaponPose(wi,p);moving|=length(r.left-previous)>.03f;
            for(float f:r.gun.m)valid&=std::isfinite(f);
            for(float f:r.magazine.m)valid&=std::isfinite(f);
            previous=r.left;
        }
        check(valid&&moving,"weapon "+std::to_string(wi)+": shared tactical/empty/shell reload tracks move the support hand");
    }
    {
        Enemy remote;remote.operatorId=0;remote.operatorWeapon=W_M4;remote.passive=true;remote.presentation.flags=WP_CROUCH|WP_AIM;
        for(int frame=0;frame<120;frame++)enemyAnimUpdate(remote,1.f/60,frame/60.f);
        check(remote.animCrouch>.98f,"remote crouch reaches the full operator pose instead of fighting the NPC spring");
        remote.presentation.flags=WP_SPRINT;
        for(int frame=0;frame<120;frame++)enemyAnimUpdate(remote,1.f/60,2+frame/60.f);
        check(remote.animAim<.02f,"remote sprint lowers the weapon through the canonical animation spring");
        WeaponPresentation one;one.flags=WP_RELOAD|WP_EMPTY;one.phase=RP_MAG_SWAP;one.phaseU=500;one.shellCount=1;
        auto six=one;six.shellCount=6;
        check(length(worldWeaponPose(W_SPAS,one).left-worldWeaponPose(W_SPAS,six).left)>.03f,"shell reload presentation preserves the owner shell count and cyclic hand phase");
    }
    {
        Net n;n.m_role=NET_CLIENT;n.m_id=1;
        auto packet=[](unsigned seq,int wi,int flags,int phaseU,int camo){
            const auto config=armory::fromLegacy(wi,OPT_ACOG,true,true,camo);
            char b[400];snprintf(b,sizeof b,"P 2 1 0 0 -4 3.14 .2 100 1 %d 0 0 PEER 15 %u %.3f 0 0 %d %d 2 %d 3 500 19 %s",wi,seq,seq*.05,flags,camo,phaseU,netArmoryEncode(config).c_str());return std::string(b);
        };
        n.addPlayerLine(packet(1,W_AK,WP_RELOAD|WP_CROUCH,350,6),1,nullptr);
        auto* p=n.find(2);check(p&&p->weapon==W_AK&&p->presentation.camo==6&&p->presentation.phaseU==350&&p->attach==15&&p->armoryConfig.attachments[armory::OPTIC]==armory::ACOG,"network accepts selected weapon, compatible attachments, camo and reload/crouch state together");
        n.addPlayerLine(packet(2,W_DEAGLE,WP_AIM,800,11),1.05f,nullptr);
        p=n.find(2);check(p&&p->weapon==W_DEAGLE&&p->presentation.flags==WP_AIM&&p->presentation.camo==11,"weapon switch clears the previous reload state");
        n.addPlayerLine(packet(1,W_M134,WP_RELOAD,100,0),1.1f,nullptr);
        check(p&&p->weapon==W_DEAGLE&&p->presentation.camo==11,"reordered movement cannot restore an old weapon or reload");
        n.addPlayerLine(packet(3,W_M4,WP_RELOAD,1001,0),1.2f,nullptr);
        n.addPlayerLine(packet(4,W_M4,2048,300,0),1.3f,nullptr);
        check(p&&p->weapon==W_DEAGLE&&p->presentation.camo==11,"malformed cosmetic phases and flags are rejected before changing a player");
        n.m_role=NET_HOST;p->addr.sin_family=AF_INET;p->addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);p->addr.sin_port=htons(29001);
        sockaddr_in spoof=p->addr;spoof.sin_port=htons(29002);
        n.addPlayerLine(packet(5,W_M4,0,0,0),1.4f,&spoof);
        check(p&&p->weapon==W_DEAGLE,"a different sender cannot change another player's held weapon");
        n.addPlayerLine(packet(6,W_M4,0,0,0),1.5f,&p->addr);
        check(p&&p->weapon==W_M4,"authenticated owner can update presentation");
        n.m_role=NET_OFF;
    }
    g.net.leave();g.pvpStop();
    {
        const auto oldWeapon=g.weapons[W_M4];const int oldMode=g.gameMode,oldSelected=g.curWeapon;
        const int oldSkin=prog::g_prof.camo[W_M4],oldCharm=prog::g_prof.charm;
        auto deployed=armory::fromLegacy(0,OPT_ACOG,true,true,6,1);
        deployed.attachments[armory::MAGAZINE]=armory::EXTENDED_MAG;deployed.stickers={1,2,3,4};
        g.weapons[W_M4].configuration=deployed;g.weapons[W_M4].armoryConfigured=true;g.curWeapon=W_M4;g.gameMode=MODE_EXTRACTION;
        prog::g_prof.camo[W_M4]=11;prog::g_prof.charm=2;
        bool hosted=g.net.host(0,true,0,"EXTRACTION_BUILD");
        if(hosted)g.netPushLocal();
        auto expected=deployed;for(int slot=armory::MUZZLE;slot<armory::SLOT_COUNT;++slot)expected.attachments[slot]=armory::ATT_STOCK;
        const auto* local=g.net.findById(g.net.myId());
        check(hosted&&local&&netArmoryEncode(local->armoryConfig)==netArmoryEncode(expected)&&local->presentation.armoryConfigured&&netArmoryEncode(local->presentation.configuration)==netArmoryEncode(expected)&&netArmoryAllowed(local->armoryConfig,ARMORY_NET_EXTRACTION,0,0),"Extraction local network snapshot preserves deployed optic and cosmetics while removing combat mods");
        check(netArmoryEncode(g.weapons[W_M4].configuration)==netArmoryEncode(deployed),"network mode filtering does not mutate the deployed build");
        g.weapons[W_M4].armoryConfigured=false;g.weapons[W_M4].optic=OPT_ACOG;g.weapons[W_M4].suppressor=g.weapons[W_M4].grip=true;g.gameMode=MODE_SURVIVAL;
        if(hosted)g.netPushLocal();
        expected=armory::fromLegacy(0,OPT_ACOG,true,true,6,1);
        local=g.net.findById(g.net.myId());
        check(hosted&&local&&netArmoryEncode(local->armoryConfig)==netArmoryEncode(expected),"legacy network appearance combines deployed cosmetic snapshot with current legacy attachments");
        g.net.leave();g.weapons[W_M4]=oldWeapon;g.curWeapon=oldSelected;g.gameMode=oldMode;prog::g_prof.camo[W_M4]=oldSkin;prog::g_prof.charm=oldCharm;
    }
    g.colliders.clear();g.ramps.clear();g.trav=Traversal();
    g.colliders.push_back({{0,0,-5},{.03f,3,5}});g.buildCollisionGrid();
    Vec3 walker(-2,0,0);g.moveCircle(walker,.35f,{4,0,0},1.82f,.5f);
    check(walker.x<-.34f&&!g.circleBlocked(walker.x,walker.z,0,.35f,1.82f,.5f),"slow-frame movement cannot tunnel through a thin wall");
    g.colliders={{{0,0,0},{2,3,2}}};g.buildCollisionGrid();walker={-.5f,0,-.3f};
    g.moveCircle(walker,.35f,{.4f,0,0},1.82f,.5f);
    check(walker.x>-.25f&&walker.x<0&&!g.circleBlocked(walker.x,walker.z,0,.35f,1.82f,.5f),"circular hull slides around a prop corner without the old square snag");
    g.bounds={-8,8,-8,8};g.colliders={{{-.1f,0,-8},{.1f,3,-.48f}},{{-.1f,0,.48f},{.1f,3,4}},{{-.1f,0,6.5f},{.1f,3,8}}};
    g.playerSpawn={-4,0,0};g.buildCollisionGrid();g.buildNavGrid();
    auto wideFits=[&](const Vec3& a,const Vec3& b){int steps=std::max(1,(int)std::ceil(length(b-a)/.15f));for(int i=1;i<=steps;i++){Vec3 p=lerp(a,b,(float)i/steps);if(g.circleBlocked(p.x,p.z,p.y,.7f,1.82f,.5f))return false;}return true;};
    std::vector<Vec3> path;bool route=g.nav.findPath({-4,0,0},{4,0,0},path,nullptr,wideFits),clear=true;float detour=0;Vec3 prev(-4,0,0);
    for(const auto& p:path){clear&=wideFits(prev,p);detour=std::max(detour,p.z);prev=p;}
    check(route&&!g.nav.lastPathPartial()&&clear&&detour>4,"large-body path search chooses a wide doorway and preserves clearance while smoothing");
    g.colliders.clear();g.buildCollisionGrid();g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.demo=false;g.enemies.clear();
    g.player.pos={0,0,0};g.player.yaw=0;g.player.pitch=0;g.bounds={-60,60,-60,60};
    g.experience=ExperienceState();g.experience.map=g.mapIndex;g.practiceReset(true);
    check(g.enemies.size()==1&&std::fabs(length(g.enemies[0].pos)-10)<.01f,"Practice places a target at the chosen unobstructed distance");
    g.experience.moving=true;Vec3 start=g.enemies[0].pos;g.gameTime=.9f;g.experienceUpdate(.1f);
    check(length(g.enemies[0].pos-start)>.01f,"moving Practice target travels through physical collision");
    g.experience.armor=1;g.practiceReset(false);
    check(g.enemies.size()==1&&g.enemies[0].armorMul==.5f,"Practice armor setting changes actual target damage resistance");
    g.hfx.stats.shotsFired++;g.enemies[0].health=1000;
    for(int pellet=0;pellet<3;pellet++)g.damageEnemy(g.enemies[0],1,false,g.enemies[0].pos+Vec3(0,1,0));
    check(g.experience.practiceHits==1,"shotgun pellets count as one accurate trigger pull in the Practice report");
    const int launcherHits=g.experience.practiceHits,accuracyShots=g.hfx.stats.shotsFired;
    for(int round=0;round<2;round++) {
        g.presentationShots=std::max(g.presentationShots,g.hfx.stats.shotsFired)+1;
        for(int fragment=0;fragment<3;fragment++)g.damageEnemy(g.enemies[0],1,false,g.enemies[0].pos+Vec3(0,1,0));
    }
    check(g.experience.practiceHits==launcherHits+2&&g.hfx.stats.shotsFired==accuracyShots,"successive launcher impacts advance Practice once per actual shot without changing hitscan accuracy");

    {
        const auto savedSettings=g_set;g_set.key[ACT_RELOAD]=VK_F2;g.experience.map=-1;
        g.experienceUpdate(.1f);check(!g.experience.help,"a rebound F2 does not trap the player behind an automatically opened guide");g_set=savedSettings;
        g.colliders={{{-2,0,-2},{2,2,2}}};g.buildCollisionGrid();
        auto& target=g.enemies[0];target.pos=target.lastSeen={0,2,0};g.experience.moving=true;g.experience.right={1,0,0};g.gameTime=PI/(2*1.25f);
        for(int frame=0;frame<40;frame++)g.experienceUpdate(.1f);
        check(target.pos.y>1.99f&&target.pos.x<2.35f,"moving Practice target stays on an elevated lane instead of falling off its edge");
        g.colliders.clear();g.buildCollisionGrid();
    }
    g.enemies.clear();g.gameMode=MODE_SURVIVAL;g.player.health=100;g.wave=5;g.waveClear=false;g.experience=ExperienceState();
    g.experience.wave=5;g.experience.rallyActive=true;g.experience.rally=g.player.pos;
    int score=g.score;for(int i=0;i<121;i++)g.experienceUpdate(.1f);
    check(g.experience.rallyDone&&g.score==score+150,"optional hold objective rewards a completed uncontested hold once");
    for(int i=0;i<121;i++)g.experienceUpdate(.1f);
    check(g.score==score+150,"completed optional objective cannot be farmed every frame");
    g.experience.rallyActive=true;g.experience.rallyDone=false;g.experience.rallyProgress=0;Enemy enemy;enemy.pos=g.player.pos;g.enemies.push_back(enemy);g.experienceUpdate(.1f);
    check(g.experience.rallyProgress==0,"nearby enemies contest the optional supply point");
    g.enemies.clear();g.experience=ExperienceState();
    for(int mode=0;mode<PVP_COUNT;mode++) {
        if(mode==PVP_HUNT){
            g.pvpStop();g.mapIndex=huntDefaultMap();g.buildLevel();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.pvpBotCount=7;
            bool started=g.pvpStart(mode);g.startPvpBots();for(int i=0;i<20;i++)g.pvpUpdate(.1f);
            int bots=0;for(const auto& e:g.enemies)if(e.pvpBotId)bots++;
            check(started&&bots==0&&g.pvpm.pl.size()==1&&!g.hunt.started&&g.hunt.phase==HUNT_WAITING,"Hunt never creates bots or starts with only one human");
            continue;
        }
        int map=-1;for(int m=0;m<mapDefCount();m++){const auto* r=pvpRulesForMap(m);if(r&&(r->modeMask&(1u<<mode))){map=m;break;}}
        check(map>=0,"authored arena supports bot mode "+std::to_string(mode));if(map<0)continue;
        g.pvpStop();g.mapIndex=map;g.buildLevel();g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.player.health=100;g.pvpBotCount=3;
        bool started=g.pvpStart(mode);if(started)g.startPvpBots();
        int bots=0;for(auto& e:g.enemies)if(e.pvpBotId){bots++;e.reaction=999;}
        check(started&&bots==(mode==PVP_DEATH_RACE?0:3)&&g.pvpm.pl.size()==4,"mode "+std::to_string(mode)+": offline match creates managed allies and opponents");
        for(int i=0;i<20;i++)g.pvpUpdate(.1f);
        bool valid=true;for(const auto& e:g.enemies)if(e.pvpBotId){const auto* q=g.pvpm.find(e.pvpBotId);valid&=q&&q->life>0&&std::isfinite(e.pos.x+e.pos.y+e.pos.z)&&length(e.pos-q->pos)<.01f;}
        check(valid,"mode "+std::to_string(mode)+": bot bodies stay attached to authoritative lives and positions");
    }
    g.pvpStop();g.experience=ExperienceState();g.mapIndex=MAP_STREET;g.buildLevel();
    check(runPvpBotExperienceTests(g)==0,"offline bots complete actual objectives and managed respawns");
    check(runBallisticCoverTests(g)==0,"shots follow visible cover while movement hulls and glass/fence policies remain correct");
    check(runKatanaDashTests(g)==0,"katana power dash obeys stamina, frontal cleave, physical walls and real cover");
    check(runKatanaNetTests(g)==0,"LAN host validates katana cleave ownership, cover, range, lives and cooldown");
    check(runFieldContractTests(g)==0,"field contracts use reachable locations, fair contest rules and one-time rewards");
    logLine("[experiencetest] ---- %d failed ----",fail);return fail;
}
