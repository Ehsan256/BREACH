#include "game.h"
#include "mapdef.h"
#include <memory>
#include <algorithm>
#include <chrono>

int runExtractionDirectorTests(Game&) {
    int failed=0,passed=0;auto check=[&](const char* name,bool ok){logLine("[exdirector-test] %s %s",ok?"PASS":"FAIL",name);ok?passed++:failed++;};
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;g.mute=true;g.difficulty=DIFF_REGULAR;
    g.buildLevel();g.resetGame();g.state=ST_PLAY;g.curWeapon=0;g.extractionStart();g.clearGameplayInput();
    check("reinforcement budgets increase for co-op while active populations remain bounded",extractionEncounterCount(4,4)>extractionEncounterCount(4,1)&&extractionActiveCap(7,8)==28&&extractionActiveCap(1,1)==9);
    g.ex.stage=0;g.extractionDirectorUpdate(.1f,g.extractionTeam());check("radio preparation remains a quiet safe staging area",g.enemies.empty());
    int total=0;bool route=true,capacity=true,quiet=true,moved=true,finite=true;
    auto begin=std::chrono::steady_clock::now();
    for(int scenario=0;scenario<8;scenario++)for(int stage=1;stage<=8;stage++) {
        g.enemies.clear();g.extractionStart();g.ex.stage=g.exSeenStage=stage;g.ex.participants=1;g.exSpawnT=0;g.ex.result=0;
        g.ex.epoch=1000+scenario;
        float back=stage<7?EX_CHAPTERS[stage-1].gateZ:-280.f;
        g.player.pos={0,0,stage>=7?-319.f:(back+g.ex.gate())*.5f};g.flashOn=false;
        g.exLife.slots[1].pos=g.player.pos;g.exLife.slots[1].shield=1000;
        auto team=g.extractionTeam();int peak=0,firstContact=-1;bool progressed=false;
        for(int frame=0;frame<750;frame++) {
            g.ex.elapsed+=.1f;g.gameTime+=.1f;g.extractionDirectorUpdate(.1f,team);
            if(firstContact<0&&!g.enemies.empty())firstContact=frame;
            for(auto& e:g.enemies)if(e.alive) {
                // Pursuit uses aiAccelerate's 0.34m/1.82m navigation hull;
                // charge movement separately sweeps the scaled combat hull.
                bool clear=std::isfinite(e.pos.x)&&std::isfinite(e.pos.z)&&!g.circleBlocked(e.pos.x,e.pos.z,e.pos.y,.34f,1.82f,STEP_HEIGHT);
                if(!clear&&finite)logLine("[exdirector-test] blocked actor seed=%d sector=%d frame=%d kind=%d pos=(%.3f,%.3f,%.3f)",scenario,stage,frame,e.creature,e.pos.x,e.pos.y,e.pos.z);
                finite&=clear;
                std::vector<Vec3> p;if(frame%80==0){bool connected=g.nav.findPath(e.pos,g.player.pos,p)&&!g.nav.lastPathPartial();if(!connected&&route)logLine("[exdirector-test] disconnected actor sector=%d frame=%d kind=%d pos=(%.3f,%.3f,%.3f)",stage,frame,e.creature,e.pos.x,e.pos.y,e.pos.z);route&=connected;}
            }
            g.extractionEnemies(.1f);peak=std::max(peak,g.aliveEnemies());
            for(auto& e:g.enemies)if(e.alive)progressed|=e.walkPhase>1||e.atkT>0;
            // An assisted encounter clear every eight seconds exercises refill,
            // recovery windows and finite per-sector reserves without a human.
            if(frame%80==79)for(auto& e:g.enemies)if(e.alive){e.alive=false;e.deathTime=0;g.ex.slain++;}
        }
        char message[180];snprintf(message,sizeof message,"seed %d sector %d produces repeated encounters along its actual navigation (spawned %d, waves %d, first %.1fs, peak %d)",scenario,stage,g.exDirector.spawned,g.exDirector.waves,firstContact*.1f,peak);
        check(message,g.exDirector.spawned>=6&&g.exDirector.waves>=2&&firstContact>=0&&firstContact<100);
        capacity&=peak<=extractionActiveCap(stage,1);moved&=progressed;quiet&=stage>=7||g.exDirector.quietWindows>0;total+=g.exDirector.spawned;
    }
    check("all route encounters fit collision and reachable navigation",route&&finite);
    check("higher populations respect each sector's active cap",capacity);
    check("ordinary sectors retain deliberate recovery windows between packs",quiet);
    check("spawned creatures actually move or attack rather than remaining stuck",moved);
    // These are sustained director/AI fixtures with four/eight positioned
    // participants, not a claim that eight physical LAN clients were exercised.
    // Keep enemies alive long enough to actually fill each cap, then clear a
    // portion and verify the same reserve can reinforce without overshooting.
    for(int participants:{4,8})for(int stage:{2,7}) {
        g.extractionStart();g.ex.stage=g.exSeenStage=stage;g.ex.participants=g.ex.peakPlayers=participants;
        g.ex.epoch=4200+participants*stage;g.exSpawnT=0;g.player.pos={0,0,stage==7?-319.f:-89.f};g.flashOn=false;
        g.exLife.slots[1].pos=g.player.pos;g.exLife.slots[1].shield=1000;
        std::vector<ExtractParticipant> positioned;
        for(int id=1;id<=participants;id++) {
            Vec3 desired=g.player.pos+Vec3(float((id-1)%3-1)*2,0,float((id-1)/3)*2),at=desired;
            if(g.nav.ready())g.nav.nearestFree(desired,at,8);
            positioned.push_back({id,at,true,false});
            exAmmoIssue(g.exAmmo.accounts[id],0,10);
        }
        int cap=extractionActiveCap(stage,participants),peak=0,atCap=0,spawnedBefore=0;
        bool bounded=true,connected=true,clear=true,mobile=false;int initialBudget=extractionEncounterCount(stage,participants);
        for(int frame=0;frame<2400;frame++) {
            g.ex.elapsed+=.1f;g.gameTime+=.1f;g.extractionDirectorUpdate(.1f,positioned);g.extractionEnemies(.1f);
            int active=g.aliveEnemies();peak=std::max(peak,active);atCap+=active==cap;bounded&=active<=cap;
            for(const auto& e:g.enemies)if(e.alive) {
                clear&=std::isfinite(e.pos.x)&&std::isfinite(e.pos.y)&&std::isfinite(e.pos.z)&&!g.circleBlocked(e.pos.x,e.pos.z,e.pos.y,.34f,1.82f,STEP_HEIGHT);
                mobile|=e.walkPhase>1||e.atkT>0;
                if(frame%200==0) {std::vector<Vec3> path;connected&=g.nav.findPath(e.pos,g.player.pos,path)&&!g.nav.lastPathPartial();}
            }
            if(frame==1199) {
                spawnedBefore=g.exDirector.spawned;int remove=cap/2;
                for(auto& e:g.enemies)if(e.alive&&remove-->0){e.alive=false;e.deathTime=0;g.ex.slain++;}
            }
        }
        char label[180];snprintf(label,sizeof label,"%d-participant sector %d reaches and sustains its actual active cap (peak %d/%d, %.1fs full)",participants,stage,peak,cap,atCap*.1f);
        check(label,bounded&&peak==cap&&atCap>=30);
        snprintf(label,sizeof label,"%d-participant sector %d creatures retain navigable collision and real AI movement",participants,stage);
        check(label,clear&&connected&&mobile);
        snprintf(label,sizeof label,"%d-participant sector %d replenishes a partial clear without renewing the finite reserve",participants,stage);
        check(label,g.exDirector.spawned>spawnedBefore&&g.exBudget>=0&&g.exDirector.visited==0&&g.exDirector.spawned+g.exBudget==initialBudget);
        logLine("[exdirector-test] co-op actors=%d stage=%d spawned=%d reserve=%d peak=%d connected=%d clear=%d",participants,stage,g.exDirector.spawned,g.exBudget,peak,connected,clear);
    }

    // Sirens use the actual wind-up/completion path. Their summoned creatures
    // must draw from the same reserve and living-player cap as ordinary packs.
    g.extractionStart();g.ex.stage=g.exSeenStage=1;g.exSpawnT=999;g.ex.participants=1;g.player.pos={0,0,-38};g.exLife.slots[1].shield=1000;
    g.exBudget=1;g.extractionSpawn(XC_SIREN,{0,0,-52});
    if(!g.enemies.empty())g.enemies[0].atkCd=0;
    g.extractionEnemies(.1f);bool winding=!g.enemies.empty()&&g.enemies[0].atkKind==4&&g.enemies[0].atkT>0;
    for(int frame=0;frame<30;frame++)g.extractionEnemies(.1f);
    check("real Siren wind-up creates one safe reinforcement and spends its final reserve",winding&&g.aliveEnemies()==2&&g.exBudget==0&&g.exDirector.spawned==1);
    bool summonClear=false;
    for(const auto& e:g.enemies)if(e.creature==XC_STALKER){std::vector<Vec3> path;summonClear=g.nav.findPath(e.pos,g.player.pos,path)&&!g.nav.lastPathPartial()&&!g.circleBlocked(e.pos.x,e.pos.z,e.pos.y,.34f,1.82f,STEP_HEIGHT);}
    check("Siren reinforcement follows the actual map's reachable collision surface",summonClear);
    for(int frame=0;frame<250;frame++)g.extractionEnemies(.1f);
    check("repeated Siren attack cycles cannot create enemies after the reserve is exhausted",g.aliveEnemies()==2&&g.exBudget==0&&g.exDirector.spawned==1);
    g.enemies.clear();g.ex.participants=8;g.exBudget=5;g.extractionSpawn(XC_SIREN,{0,0,-52});
    if(!g.enemies.empty())g.enemies[0].atkCd=0;
    for(int i=0;i<8;i++){g.extractionSpawn(XC_STALKER,{float(-4+(i%3)*3),0,-45-float(i/3)*3});if(!g.enemies.empty())g.enemies.back().exRecover=100;}
    int beforeCap=g.aliveEnemies();for(int frame=0;frame<35;frame++)g.extractionEnemies(.1f);
    check("downed or absent teammates cannot inflate the Siren's living-player active cap",beforeCap==9&&g.aliveEnemies()==9&&g.exBudget==5);
    g.extractionStart();g.ex.stage=g.exSeenStage=2;g.player.pos={0,0,-86};g.exSpawnT=0;
    auto team=g.extractionTeam();size_t count=g.enemies.size();
    check("spawn candidate on top of operator is rejected",!g.extractionSpawnSafe(XC_STALKER,g.player.pos,team)&&g.enemies.size()==count);
    check("spawn beyond locked sector gate is rejected",!g.extractionSpawnSafe(XC_STALKER,{0,0,-200},team));
    check("spawn inside a tall tank is rejected",!g.extractionSpawnSafe(XC_BRUTE,{25,0,-77},team));
    g.ex.stage=g.exSeenStage=1;g.exSpawnT=0;g.exDirector.reset();g.player.pos=EX_CACHES[0].pos+Vec3(0,0,3);team=g.extractionTeam();
    g.extractionDirectorUpdate(.1f,team);unsigned visits=g.exDirector.visited;int budget=g.exBudget;g.exSpawnT=10;
    for(int n=0;n<10;n++)g.extractionDirectorUpdate(.1f,team);
    check("optional-room visits add one pressure event without revisit farming",(visits&1)&&g.exDirector.visited==visits&&g.exBudget==budget);
    logLine("[exdirector-test] %d spawned across route scenarios, %.3f wall seconds",total,std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count());
    logLine("[exdirector-test] end: %d pass, %d fail",passed,failed);return failed;
}
