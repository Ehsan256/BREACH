#include "game.h"
#include "mapdef.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <chrono>
#include <limits>

namespace {
int passed=0,failed=0;
void check(const char* name,bool ok){if(ok)passed++;else failed++;logLine("[extractiontest] %s %s",ok?"PASS":"FAIL",name);}
void advance(ExtractionState& s,std::vector<ExtractParticipant>& team,float seconds){for(int i=0;i<(int)(seconds*20);i++)s.tick(.05f,team);}
}
int runExtractionTests(Game& g) {
    passed=failed=0;logLine("[extractiontest] begin");
    ExtractionState s;s.reset(100);std::vector<ExtractParticipant> team={{1,s.objective(),true,true}};
    advance(s,team,2.1f);check("radio launches a solo campaign",s.stage==1);
    for(int chapter=1;chapter<7;chapter++) {
        team[0].pos=s.objective();
        if(chapter>=3&&chapter<=5){advance(s,team,4);check("boss terminal stays locked before kill",s.stage==chapter);s.bossDefeated=true;s.bosses++;}
        advance(s,team,chapter==6?5.1f:3.1f);check("objective advances exactly one chapter",s.stage==chapter+1);
    }
    check("rescue defense has a real countdown",s.stage==7&&s.timer>80);
    team[0].use=false;advance(s,team,100);check("helicopter reaches boarding phase",s.stage==8&&s.result==0);
    team[0].pos=s.objective();advance(s,team,2.1f);check("solo survivor boards and wins",s.result==1&&s.boarded==1);
    s.reset(101);s.stage=8;s.timer=1;team[0].pos={0,0,0};advance(s,team,2);check("missing the flight fails the mission",s.result==2&&s.reason==2);
    s.reset(102);team[0].alive=false;advance(s,team,3);check("solo death ends the run",s.result==2&&s.reason==1);
    s.reset(103);team={{1,s.objective(),true,true},{2,{0,0,-30},true,true}};advance(s,team,3);check("insertion waits for team rally",s.stage==0);
    team[1].pos=team[0].pos;advance(s,team,2.1f);check("co-op team starts together",s.stage==1&&s.participants==2);
    s.stage=8;s.timer=20;s.hold=0;team[0].pos=s.objective();team[1].pos={0,0,-290};advance(s,team,3);check("boarding waits for every living teammate",s.result==0);
    team.pop_back();advance(s,team,2.1f);check("disconnected teammate cannot block boarding",s.result==1);
    s.reset(104);s.stage=8;s.timer=20;team={{1,s.objective(),true,false},{2,{0,0,-290},false,false}};advance(s,team,2.1f);check("surviving team can extract a failed rescue",s.result==1&&s.boarded==1);
    check("solo has lowest enemy health and count",extractionHpScale(1,true)==1&&extractionHpScale(4,true)>2&&extractionEncounterCount(3,1)<extractionEncounterCount(3,4));
    check("co-op damage grows gently and encounters are capped",extractionDamageScale(8)<1.2f&&extractionEncounterCount(8,8)<=28);
    s.reset(200);s.seq=7;s.stage=4;s.lootMask=5;s.intel=1;s.timer=18;s.bossStarted=true;s.bossId=71;
    ExtractionState copy;check("campaign packet round-trips",extractionDecode(extractionEncode(s).c_str(),copy)&&copy.stage==4&&copy.lootMask==5&&copy.bossId==71);
    check("duplicate and stale snapshots rejected",!extractionDecode(extractionEncode(s).c_str(),copy));
    auto before=extractionEncode(copy);check("truncated snapshot rejected atomically",!extractionDecode("XR 200 8 5",copy)&&extractionEncode(copy)==before);
    s.seq++;s.timer=std::numeric_limits<float>::quiet_NaN();check("nonfinite clock rejected",!extractionDecode(extractionEncode(s).c_str(),copy));
    std::vector<ExtractHazard> hz(12);for(int i=0;i<12;i++){hz[i].id=i+1;hz[i].pos={float(i),0,-123};}
    auto line=extractionHazardsEncode(200,9,hz);std::vector<ExtractHazard> out;int hs=0;
    check("maximum hazard snapshot fits a single datagram",line.size()<1000);
    check("hazard state round-trips and rejects other run",extractionHazardsDecode(line.c_str(),200,hs,out)&&out.size()==12&&!extractionHazardsDecode(line.c_str(),201,hs,out));
    NetBot wire;wire.id=91;wire.creature=XC_HARROW;wire.phase=2;wire.attack=6;wire.hp=940;wire.maxhp=17000;wire.tx=12;wire.tz=-251;wire.recover=2;wire.armor=80;wire.charge=.7f;
    NetBotRepl replica;bool decoded=replica.onLine(netEncodeB(wire).c_str(),1);
    check("boss combat snapshot preserves phase, aim, armor and charge",decoded&&replica.bots[0].phase==2&&replica.bots[0].attack==6&&replica.bots[0].maxhp==17000&&replica.bots[0].tz==-251&&replica.bots[0].armor==80&&replica.bots[0].charge==.7f);
    NetBot old;old.id=92;old.alive=false;old.hp=-20;
    check("ordinary-mode overkill death snapshots still parse",replica.onLine(netEncodeB(old).c_str(),1)&&!replica.bots.back().alive);
    for(int k=0;k<XC_COUNT;k++) {
        bool finite=true;size_t verts=0;for(int p=0;p<8;p++){MeshBuilder b;extractionBuildMesh(k,p,b);verts+=b.vertices.size();for(auto& v:b.vertices)finite &= std::isfinite(v.pos.x)&&std::isfinite(v.normal.y)&&length(v.normal)>.8f;for(auto i:b.indices)finite &= i<b.vertices.size();}
        check(EX_CREATURES[k].name,finite&&verts>2500);
        Enemy e;e.creature=k;e.scale=EX_CREATURES[k].scale;float t=0,m=0;
        Vec3 eye={0,(k==XC_STALKER||k==XC_LURKER?.78f:1.72f)*e.scale,-10};
        check("custom creature hit volume matches head height",extractionRay(e,eye,{0,0,1},20,t,m)&&t>0&&m>1);
        int parts=0;bool poseOk=true;extractionEmitParts(e,1,[&](const Mat4& a,int id){parts++;for(float v:a.m)poseOk &= std::isfinite(v);poseOk &= id>=EXTRACTION_MESH_ID;});
        check("articulated creature pose is finite",parts>=15&&poseOk);
    }
    int oldMode=g.gameMode,oldMap=g.mapIndex;g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;
    g.demo=false;g.state=ST_PLAY;g.difficulty=DIFF_REGULAR;g.applyDifficulty();g.pvpStop();g.buildLevel();g.resetGame();g.extractionStart();g.spawnShield=0;
    check("campaign world is substantially longer than arena maps",g.bounds.depth()>=380&&g.colliders.size()>250);
    Vec3 prev=g.playerSpawn;bool paths=true;
    for(auto& c:EX_CHAPTERS){Vec3 next=c.terminal+Vec3(0,0,2.2f);std::vector<Vec3> p;bool ok=g.nav.findPath(prev,next,p)&&!g.nav.lastPathPartial();check(c.name,ok);paths &= ok;prev=next;}
    for(auto& c:EX_CACHES){Vec3 next=c.pos+Vec3(0,0,1.5f);std::vector<Vec3> p;check(c.name,g.nav.findPath(g.playerSpawn,next,p)&&!g.nav.lastPathPartial());}
    g.ex.stage=3;g.ex.participants=1;g.enemies.clear();g.extractionSpawn(XC_WARDEN,{0,0,-135});
    check("furnace boss spawns with dedicated geometry and armor",!g.enemies.empty()&&g.enemies[0].creature==XC_WARDEN&&g.enemies[0].exArmor>0);
    if(!g.enemies.empty()){
        Enemy& e=g.enemies[0];float hp=e.health;g.extractionDamage(e,100,false,e.pos);float plated=hp-e.health;e.exRecover=2;hp=e.health;g.extractionDamage(e,100,false,e.pos);
        check("exposed core receives more damage than shell",hp-e.health>plated*3);
        g.player.pos={0,0,-129};e.atkCd=0;e.exRecover=0;g.extractionEnemies(.05f);check("boss winds up before dealing damage",e.tele>0&&g.player.health==100);
        e.health=e.maxHealth*.30f;g.extractionEnemies(.05f);
        // Phase transitions append summons and may reallocate the enemy vector.
        check("boss enters its final phase on damage",g.enemies[0].exPhase==2);
        g.extractionDamage(g.enemies[0],100000,true,g.enemies[0].pos);check("boss kill unlocks the actual mission terminal",g.ex.bossDefeated&&g.ex.bosses==1);
    }
    g.player.health=100;g.state=ST_PLAY;g.player.armor=0;g.exHazards.clear();g.extractionHazard(g.player.pos,3,15,1,3,0);g.extractionUpdate(.05f);check("acid warning causes no early damage",g.player.health==100);
    for(int i=0;i<25;i++)g.extractionUpdate(.05f);check("acid activates after the visible warning",g.player.health<100);
    g.ex.result=1;float protectedHealth=g.player.health;g.damagePlayer(50,g.player.pos);
    check("completed mission ignores delayed damage",g.player.health==protectedHealth);g.ex.result=0;
    int ammo=g.weapons[0].reserve;g.extractionGrant(1);int gained=g.weapons[0].reserve;g.extractionGrant(1);check("shared cache reward applies once",gained>ammo&&g.weapons[0].reserve==gained);
    g.enemies.clear();g.exHazards.clear();g.extractionStart();g.state=ST_PLAY;g.keys['E']=true;
    // Assisted combat exercises the real director through the entire mission.
    // It is a state-machine/AI regression run, not a claim of human difficulty tuning.
    int stages=0;float sim=0;auto start=std::chrono::steady_clock::now();
    while(!g.ex.result&&sim<240) {
        g.player.pos=g.ex.objective()+Vec3(0,0,1.7f);g.player.health=100;g.spawnShield=1;g.state=ST_PLAY;
        g.frameTime=.05f;g.update(.05f);
        for(auto& e:g.enemies)if(e.alive)g.extractionDamage(e,450,false,e.pos+Vec3(0,1,0));
        stages|=1<<g.ex.stage;sim+=.05f;
    }
    check("actual solo director completes all chapters and extraction",g.ex.result==1&&g.ex.bosses==3&&(stages&0x1fe)==0x1fe);
    double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();logLine("[extractiontest] scripted campaign %.1f simulated seconds / %.2f wall seconds; assisted combat, no rendering",sim,secs);
    g.keys['E']=false;g.net.leave();g.gameMode=oldMode;g.mapIndex=oldMap;g.resetGame();g.ex=ExtractionState();
    logLine("[extractiontest] end: %d pass, %d fail",passed,failed);return failed;
}

int runExtractionNetTests(Game& g) {
    passed=failed=0;logLine("[extractiontest] real UDP loopback host/client begin");
    auto client=std::make_unique<Game>();Game& c=*client;
    g.net.leave();g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;g.difficulty=DIFF_REGULAR;g.demo=false;
    g.buildLevel();g.resetGame();g.state=ST_PLAY;g.extractionStart();
    constexpr int port=25938;
    if(!g.net.host(port,true,g.mapIndex,"EX_HOST")){check("bind extraction loopback host",false);return failed;}
    g.net.setZombieMode(2);c.net.beginJoin(port,"127.0.0.1","EX_CLIENT");
    auto pump=[&](int ms){DWORD until=GetTickCount()+ms;while((int)(until-GetTickCount())>0){g.net.update(0);c.net.update(0);Sleep(2);}};
    pump(700);check("LAN handshake preserves extraction mode and registry map",c.net.status()==NET_READY&&c.net.zombieMode()==2&&c.net.netMap()==g.mapIndex);
    if(c.net.status()!=NET_READY){g.net.leave();c.net.leave();return failed;}
    c.gameMode=MODE_EXTRACTION;c.mapIndex=g.mapIndex;c.state=ST_PLAY;c.resetGame();c.extractionStart();
    g.frameTime=c.frameTime=.05f;g.netPushLocal();c.netPushLocal();
    auto tick=[&](){
        g.gameTime+=.05f;c.gameTime+=.05f;g.netPushLocal();c.netPushLocal();pump(6);
        g.netHandleEvents();c.netHandleEvents();g.extractionUpdate(.05f);g.extractionEnemies(.05f);g.netSendBots();
        pump(3);c.syncNetBots();c.extractionUpdate(.05f);c.extractionEnemies(.05f);
    };
    for(int i=0;i<25;i++)tick();check("client applies initial host campaign snapshot",c.exReceived&&c.ex.epoch==g.ex.epoch);
    g.ex.stage=3;g.exSeenStage=3;g.exBudget=0;g.player.pos={0,0,-129};c.player.pos={2,0,-129};g.extractionSpawn(XC_WARDEN,{0,0,-138});
    for(int i=0;i<30;i++)tick();
    check("creature identity, max health and phases replicate",!c.enemies.empty()&&c.enemies[0].creature==XC_WARDEN&&std::fabs(c.enemies[0].maxHealth-g.enemies[0].maxHealth)<1);
    if(!c.enemies.empty()){
        float hp=g.enemies[0].health;int id=g.enemies[0].netId;c.net.hitBot(id,100,false);for(int i=0;i<20;i++)tick();
        check("remote weapon damage changes host enemy health",g.enemies[0].health<hp);
        check("remote hit converges to authoritative health",std::fabs(c.enemies[0].health-g.enemies[0].health)<1);
    }
    g.extractionHazard({5,0,-130},3,12,2,8,0);for(int i=0;i<15;i++)tick();check("hazard telegraph and radius replicate",!c.exHazards.empty()&&c.exHazards[0].radius==3);
    g.enemies.clear();g.exHazards.clear();g.exBudget=0;g.exSpawnT=100;
    c.player.health=100;c.player.armor=0;c.spawnShield=0;c.state=ST_PAUSE;
    g.extractionHitTeam(c.player.pos,2,11,false);for(int i=0;i<15;i++)tick();
    check("host creature damage reaches a paused remote player",c.player.health<100&&c.player.health>0);c.state=ST_PLAY;
    g.ex.stage=1;g.exSeenStage=1;g.exBudget=0;g.exSpawnT=100;
    c.player.pos=EX_CACHES[0].pos+Vec3(0,0,1);c.keys['E']=true;int cacheAmmo=c.weapons[0].reserve;
    for(int i=0;i<25;i++)tick();c.keys['E']=false;
    check("remote cache interaction grants shared loot once",g.ex.lootMask==1&&c.ex.lootMask==1&&g.ex.caches==1&&c.weapons[0].reserve==cacheAmmo+WEAPONS[0].magSize);
    g.enemies.clear();g.exHazards.clear();g.extractionStart();g.exSpawnT=100;g.keys['E']=c.keys['E']=true;
    // Real sockets with packet loss/duplication, real Game damage/revive/snapshot glue.
    g.net.setTestImpairment(.08f,.04f,771);c.net.setTestImpairment(.06f,.03f,772);
    int chapters=0;float sim=0;
    while(!g.ex.result&&sim<260) {
        Vec3 at=g.ex.objective()+Vec3(0,0,1.8f);g.player.pos=at;c.player.pos=at+Vec3(1,0,0);
        g.player.health=c.player.health=100;g.state=c.state=ST_PLAY;g.spawnShield=c.spawnShield=1;
        tick();for(auto& e:g.enemies)if(e.alive)g.extractionDamage(e,700,false,e.pos);
        chapters|=1<<g.ex.stage;sim+=.05f;
    }
    for(int i=0;i<50;i++)tick();
    check("co-op host completes the entire campaign",g.ex.result==1&&g.ex.bosses==3&&(chapters&0x1fe)==0x1fe);
    check("client shares victory, bosses and mission progress under loss",c.ex.result==g.ex.result&&c.ex.bosses==3&&c.ex.stage==g.ex.stage&&c.ex.epoch==g.ex.epoch);
    check("both living operators board before shared victory",g.ex.boarded==2&&c.ex.boarded==2);
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
    // Dead players cannot use free respawn; the existing F revive can restore them.
    g.extractionStart();c.exReceived=false;g.keys['E']=c.keys['E']=false;g.player.pos={0,0,25};c.player.pos={1,0,25};g.state=c.state=ST_PLAY;g.player.health=c.player.health=100;
    for(int i=0;i<30;i++)tick();
    c.weapons[0].mag=3;c.weapons[0].reserve=5;
    c.spawnShield=0;c.player.armor=0;c.damagePlayer(500,c.player.pos);for(int i=0;i<30;i++)tick();
    int cid=c.net.myId();check("co-op death creates an authoritative downed slot",cid<REVIVE_SLOTS&&g.revive[cid].downed&&c.state==ST_DEAD);
    g.player.pos=c.player.pos+Vec3(.8f,0,0);g.keys['F']=true;
    for(int i=0;i<140;i++){g.updateRevive(.05f);tick();}
    check("existing teammate revive restores the remote operator",c.player.health>0&&c.state==ST_PLAY);
    check("co-op revive preserves scarce ammunition",c.weapons[0].mag==3&&c.weapons[0].reserve==5);
    g.keys['F']=false;c.net.leave();for(int i=0;i<30;i++){g.net.update(0);g.extractionUpdate(.05f);Sleep(2);}
    check("disconnect updates campaign participant count",g.ex.participants==1);
    g.ex.stage=4;g.exSeenStage=4;g.exBudget=0;g.ex.lootMask=1;g.ex.caches=1;g.player.pos={0,0,-190};
    c.net.beginJoin(port,"127.0.0.1","EX_REJOIN");pump(700);c.exReceived=false;c.ex.epoch=0;
    for(int i=0;i<30;i++)tick();
    check("late join enters the current campaign checkpoint",c.exReceived&&c.ex.stage==4&&c.ex.epoch==g.ex.epoch&&c.player.pos.z<-130);
    check("late join preserves claimed cache state without duplicate reward",c.ex.lootMask==1&&c.exLootSeen==1&&c.weapons[0].reserve==std::min(WEAPONS[0].startReserve,WEAPONS[0].magSize));
    g.ex.stage=8;g.ex.timer=.1f;g.ex.hold=0;g.player.pos={0,0,-290};c.player.pos=g.player.pos;
    for(int i=0;i<25;i++)tick();
    check("missed flight failure reaches both peers",g.ex.result==2&&g.ex.reason==2&&c.ex.result==2&&c.ex.reason==2);
    int previous=g.ex.epoch;g.extractionStart();g.player.pos={0,0,25};
    for(int i=0;i<25;i++)tick();
    check("host restart resets the client after failure",g.ex.epoch>previous&&c.ex.epoch==g.ex.epoch&&!c.ex.result&&c.state==ST_PLAY);
    g.net.leave();pump(8500);c.extractionUpdate(.05f);
    check("host loss ends the client mission explicitly",c.ex.result==2&&c.ex.reason==3);
    c.net.leave();g.keys['E']=false;g.resetGame();g.ex=ExtractionState();g.gameMode=MODE_SURVIVAL;
    logLine("[extractiontest] real UDP end: %d pass, %d fail",passed,failed);return failed;
}
