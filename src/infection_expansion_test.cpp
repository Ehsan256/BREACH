#include "game.h"
#include "mapdef.h"
#include "net_pvp_snapshot.h"
#include "train_layout.h"
#include "menu_layout.h"
#include <memory>
#include <cmath>
#include <algorithm>

int runInfectionExpansionTests(Game& game){
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[infection-expansion] %s %s",ok?"PASS":"FAIL",label);};
    for(const char* key:{"night","foundry","frostlight_infected"}){
        const auto* map=mapDefByKey(key);bool started=false;
        if(map){game.pvpStop();game.net.leave();game.mapIndex=map->id;game.gameMode=MODE_PRACTICE;game.buildLevel();game.resetGame();game.state=ST_PLAY;
            started=game.net.host(0,false,map->id,"MAP_CHECK")&&game.pvpStart(PVP_INFECTION);}
        const auto* rules=started?game.pvpm.rules:nullptr;
        check((std::string(key)+" supports Infection").c_str(),map&&rules&&rules->supports(PVP_INFECTION)&&infectionMapSupported(map->id));if(!map||!rules)continue;
        int count=0;const auto* routes=infectionRoutes(map->id,count);int clear=0;
        for(int i=0;i<count;i++)clear+=!game.circleBlocked(routes[i].pickup.x,routes[i].pickup.z,routes[i].pickup.y,.35f,1.8f,0);
        game.infectionPlaceSupplies();check((std::string(key)+" supplies occupy collision-clear map positions").c_str(),count>=4&&clear==count&&game.mapPickups.size()==size_t(count));
        if(std::string(key)=="frostlight_infected") {
            bool approaches=true;for(int i=0;i<count;++i)for(const auto& p:routes[i].approach)
                approaches&=!game.circleBlocked(p.x,p.z,p.y,.36f,1.8f,0)&&std::fabs(game.groundHeightAt(p.x,p.z,.36f,p.y+.05f,.05f)-p.y)<.15f;
            check("snow supply approaches are grounded and leave room for human movement",approaches);
        }
        PvpMatch match;match.start(*rules,PVP_INFECTION);bool safe=true;
        for(int id=1;id<=8;id++){match.addPlayer(id,0,"TEST");auto spawn=match.spawnNow(id,{});const auto& p=spawn.spawn.spawn.pos;safe&=spawn.spawn.index>=0&&!game.circleBlocked(p.x,p.z,p.y,.35f,1.8f,0);}
        check((std::string(key)+" eight players receive valid spawn capsules").c_str(),safe);
    }
    game.pvpStop();game.net.leave();
    game.state=ST_MENU;game.mu.page=PG_MAPS;game.gameMode=MODE_DEATHMATCH;game.pvpSel=PVP_INFECTION;
    std::vector<MenuRow> rows;game.menuBuildRows(rows);
    const auto listed=[&](const char* key){const auto* map=mapDefByKey(key);return map&&std::any_of(rows.begin(),rows.end(),[&](const auto& row){return row.id==RID_MAP0+map->id;});};
    check("map browser offers the Infection maps and the separate Snow arena",listed("street")&&listed("night")&&listed("frostlight_infected"));
    check("map browser leaves out the arenas Infection does not use",!listed("cookie_land")&&!listed("wooden_palace")&&!listed("the_train")&&!listed("skyfall"));
    game.mu.page=PG_MULTI;rows.clear();game.menuBuildRows(rows);
    check("multiplayer setup exposes personal infected form selection",std::any_of(rows.begin(),rows.end(),[](const auto& row){return row.id==RID_INFECTION_CLASS&&row.enabled;}));
    const auto* map=mapDefByKey("foundry");if(!map)return 1;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;
    if(!g.net.host(0,false,map->id,"TEST"))return 1;
    for(int id=2;id<=8;id++){NetPlayer p;p.id=id;p.name="PEER";p.alive=true;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
    // Place the authoritative match actor and its actual transport body together.
    // Melee validates current bodies, not a separately edited scoreboard position.
    auto place=[&](int id,Vec3 pos){
        g.pvpm.find(id)->pos=pos;
        if(auto* peer=g.net.findById(id)){peer->x=peer->rx=pos.x;peer->y=peer->ry=pos.y;peer->z=peer->rz=pos.z;}
        if(id==g.pvpLocalId())g.player.pos=pos;
    };
    auto ready=[&](){
        g.pvpStop();g.pvpStart(PVP_INFECTION);g.pvpm.infectionStarters={2,3,4,5,6,7,8};g.pvpm.tick(10,{});g.state=ST_PLAY;g.player.health=150;g.player.armor=0;g.player.pos={0,0,0};g.player.yaw=g.player.pitch=0;
        g.colliders.clear();g.ballisticWorld.clear();g.buildCollisionGrid();g.infectionPreference=INFECTION_RUNNER;
        for(auto& p:g.pvpm.pl){p.protectUntil=0;p.pos={float(p.id*10),0,-25};p.armor=0;auto* peer=g.net.findById(p.id);peer->pvpLife=peer->ownerLife=p.life;peer->health=p.health;peer->alive=true;}
        for(const auto& p:g.pvpm.pl)place(p.id,p.pos);place(1,{});place(2,{0,0,-6});
    };
    ready();const int life=g.pvpm.find(1)->life;
    check("all three forms have distinct HP, speed and damage",infectionClassDef(0).speed>infectionClassDef(1).speed&&infectionClassDef(1).speed>infectionClassDef(2).speed&&infectionClassDef(2).health==450&&infectionClassDef(2).damage==700);
    check("changing a living class schedules a free dead-life redeploy",g.infectionChooseClass(1,g.pvpm.epoch,life,2)&&g.pvpm.find(1)->infection.kind==0&&!g.pvpm.find(1)->alive&&g.pvpm.find(1)->infection.redeploy&&g.pvpm.find(1)->health==0&&g.pvpm.find(1)->deaths==0&&g.pvpm.find(1)->infection.respawnsUsed==0);
    check("stale life and unknown class selections are rejected",!g.infectionChooseClass(1,g.pvpm.epoch,life-1,1)&&!g.infectionChooseClass(1,g.pvpm.epoch,life,INFECTION_CLASS_COUNT));
    g.pvpm.spawnNow(1,{});check("respawn consumes selected brute with appropriate opening health",g.pvpm.find(1)->infection.kind==2&&g.pvpm.find(1)->health==750);
    ready();auto* owner=g.pvpm.find(1);owner->infection.kind=owner->infection.selected=1;g.infectionPreference=1;
    check("spitter launches a host-owned projectile",g.infectionLaunchSpit(1,g.pvpm.epoch,owner->life,1)&&g.pvpm.infection.spit.size()==1);
    check("duplicate and cooldown requests cannot emit extra projectiles",!g.infectionLaunchSpit(1,g.pvpm.epoch,owner->life,1)&&!g.infectionLaunchSpit(1,g.pvpm.epoch,owner->life,2)&&g.pvpm.infection.spit.size()==1);
    check("forged poison damage bypass is rejected",!g.pvpDamage(1,2,100,false,{},INFECTION_POISON_WEAPON));
    auto advance=[&](float time){for(int i=0;i<int(std::ceil(time/.02f));i++){g.pvpm.t+=.02f;g.infectionClassUpdate(.02f);}};
    advance(.65f);check("swept poison hits the survivor once for 30 damage",std::fabs(g.pvpm.find(2)->health-70)<.01f);
    advance(.7f);check("ground pool batches its ten damage per second rate",std::fabs(g.pvpm.find(2)->health-65)<.02f);
    g.pvpm.find(2)->health=5;advance(.6f);check("lethal poison converts victim and queues infected respawn",g.pvpm.find(2)->team==INFECTION_INFECTED&&!g.pvpm.find(2)->alive&&g.pvpm.find(2)->respawnAt>g.pvpm.t);
    advance(4);check("expired poison is removed",g.pvpm.infection.spit.empty());
    ready();g.pvpm.find(1)->infection.kind=1;g.infectionPreference=1;place(2,{0,0,-4});g.colliders.push_back({{-4,0,-3.1f},{4,4,-2.9f}});g.buildCollisionGrid();g.infectionLaunchSpit(1,g.pvpm.epoch,g.pvpm.find(1)->life,1);advance(3);
    check("walls stop projectiles and shield survivors from toxic pools",g.pvpm.find(2)->health==100);
    ready();g.pvpm.find(1)->infection.kind=2;place(2,{0,0,-2});g.pvpm.find(2)->health=100;place(3,{1,0,-2});
    check("brute claw kills a survivor and cannot double-hit another survivor",g.pvpDamage(1,2,1,false,{},-2)&&!g.pvpm.find(2)->alive&&!g.pvpDamage(1,3,1,false,{},-2));
    g.pvpm.t+=2;place(3,{1,0,-9});check("brute cannot claw from invalid distance",!g.pvpDamage(1,3,1,false,{},-2));
    ready();g.pvpm.t=250;g.pvpm.infection.elapsed=240;for(auto& p:g.pvpm.pl){p.infection.survived=239.7f;p.infection.infectedTime=126;p.infection.bottleAt=245;p.infection.bottlePos={-123.4f,12.3f,433.5f};p.damage=12345;p.kills=12;p.deaths=12;p.score=4000;p.infection.kind=p.id%3;p.infection.selected=(p.id+1)%3;}
    for(int i=0;i<8;i++){InfectionSpit s;s.id=i+1;s.owner=i+1;s.life=1;s.pos={-123.4f,12.3f,433.5f};s.velocity={4,-30,16};s.born=249.1f;g.pvpm.infection.spit.push_back(s);}
    auto snap=g.pvpm.snapshot();snap.seq=88;const auto wire=pvpEncodeState(snap);PvpSnapshot decoded;const auto packets=netPvpPackets(wire);
    logLine("[infection-expansion] full snapshot bytes=%u fragments=%u",unsigned(wire.size()),unsigned(packets.size()));
    check("full eight-player state decodes including all three forms and projectiles",pvpDecodeState(wire.c_str(),decoded)&&decoded.infection.spit.size()==8&&decoded.infection.spitSerial==8&&decoded.pl[0].infection.selected==2);
    check("large snapshots are split below the UDP and reliable envelope ceiling",wire.size()>1000&&packets.size()>1&&std::all_of(packets.begin(),packets.end(),[](const auto& p){return p.size()<960;}));
    NetPvpAssembly assembly;std::string result;bool complete=false;for(auto i=packets.rbegin();i!=packets.rend();i++)complete|=assembly.push(i->c_str(),1,result);
    check("out-of-order pieces preserve every byte including spaces at boundaries",complete&&result==wire);
    assembly={};for(size_t i=0;i+1<packets.size();i++)assembly.push(packets[i].c_str(),2,result);check("missing fragments never partially apply",result.empty());
    assembly.push(packets.front().c_str(),5,result);check("expired incomplete packets are discarded",assembly.pending.size()==1&&result.empty());
    check("malformed fragment counts are bounded",!assembly.push("PVF 1 1 0 900|PV ",5,result));
    g.pvpStop();g.net.leave();logLine("[infection-expansion] summary %d passed %d failed",passed,failed);return failed;
}

int runInfectionExpansionNetTests(Game&){
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[infection-expansion-net] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    std::vector<std::unique_ptr<Game>> peers;for(int i=0;i<4;i++)peers.emplace_back(std::make_unique<Game>());auto& h=*peers[0];auto& c=*peers[1];const auto* map=mapDefByKey("foundry");if(!map)return 1;
    for(auto& ptr:peers){auto& g=*ptr;g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.clearGameplayInput();}
    constexpr int port=25989;bool bound=h.net.host(port,false,map->id,"INF_HOST");check("UDP host binds",bound);
    auto handshake=[&](int ms){DWORD until=GetTickCount()+ms;do{for(auto& g:peers)g->net.update(0);Sleep(2);}while(int(until-GetTickCount())>0);};
    if(bound)for(int i=1;i<4;i++){peers[i]->net.beginJoin(port,"127.0.0.1","INF_CLIENT"+std::to_string(i));handshake(350);}
    bool joined=bound&&h.net.peerCount()==4;for(int i=1;i<4;i++)joined&=peers[i]->net.status()==NET_READY;check("three real UDP clients join",joined);
    if(joined){
        auto step=[&](float dt){for(auto& g:peers){g->frameTime=dt;g->update(dt);}Sleep(2);};
        auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while(int(until-GetTickCount())>0);};
        auto advance=[&](float secs){for(int i=0;i<int(std::ceil(secs/.02f));i++)step(.02f);drain(200);};
        h.pvpStart(PVP_INFECTION);drain(600);const int cid=c.net.myId();h.pvpm.infectionStarters={h.net.myId(),peers[2]->net.myId(),peers[3]->net.myId()};
        c.infectionPreference=INFECTION_SPITTER;for(auto& g:peers)g->net.setTestImpairment(.12f,.15f,120+g->net.myId());
        advance(1);drain(600);check("reliable class preference reaches host despite loss and duplication",h.pvpm.find(cid)&&h.pvpm.find(cid)->infection.selected==1);
        advance(10);bool same=true;for(auto& g:peers){auto* p=g->pvpm.find(cid);same&=p&&g->infectionOn()&&p->team==INFECTION_INFECTED&&p->infection.kind==1&&p->life==h.pvpm.find(cid)->life;}
        check("conversion life and selected class agree on all four peers",same);
        auto& gearClient=*peers[2];const int gid=gearClient.net.myId(),glife=h.pvpm.find(gid)->life;
        auto gearSend=[&](char action,int request){gearClient.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(glife)+" "+action+" "+std::to_string(request)+" 0 0");};
        gearSend('F',1);gearSend('F',1);drain(700);
        bool sameFlare=true;for(auto& g:peers)sameFlare &= g->pvpm.find(gid)->infection.flaresUsed==1;
        check("one remote flare converges on four UDP peers despite duplicates and packet loss",sameFlare);
        for(int request=2;request<=INFECTION_FLARES+1;++request){advance(.7f);gearSend('F',request);drain(600);}
        bool five=true;for(auto& g:peers)five &= g->pvpm.find(gid)->infection.flaresUsed==INFECTION_FLARES;
        check("all peers grant five flares and reject a sixth per round",five);
        gearSend('N',INFECTION_FLARES+2);drain(650);bool vision=true;
        for(auto& g:peers)vision &= g->pvpm.find(gid)->infection.visionUsed==1 && std::fabs(g->pvpm.find(gid)->infection.visionUntil-h.pvpm.t-3)<.11f;
        check("three-second vision deadline is authoritative on all four peers",vision && gearClient.infectionNightVisionActive() && !h.infectionNightVisionActive());
        advance(3.1f);gearSend('N',INFECTION_FLARES+3);drain(600);
        check("vision expires locally and cannot be reactivated over LAN",!gearClient.infectionNightVisionActive() && h.pvpm.find(gid)->infection.visionUntil<h.pvpm.t);
        for(auto& g:peers)g->net.setTestImpairment(0,0);
        h.player.pos={0,0,-6};c.player.pos={};c.player.yaw=c.player.pitch=0;peers[2]->player.pos={20,0,-20};peers[3]->player.pos={-20,0,-20};
        for(auto& g:peers){g->colliders.clear();g->ballisticWorld.clear();g->buildCollisionGrid();g->player.vel={};g->netPushLocal();}drain(350);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}h.pvpm.find(h.net.myId())->health=100;h.pvpSyncVitals(h.net.myId());
        // request id, yaw, pitch, then the mouth position the aim was taken from
        auto spit=[&](int life){c.net.sendModeInput("MI IS "+std::to_string(h.pvpm.epoch)+" "+std::to_string(life)+" 1 0 0 0 1.45 0");};
        const int life=h.pvpm.find(cid)->life;spit(life);drain(250);check("remote G request creates exactly one projectile on host",h.pvpm.infection.spit.size()==1);
        advance(.65f);drain(300);const float hp=h.pvpm.find(h.net.myId())->health;bool healthSame=hp==70;
        for(auto& g:peers){auto* p=g->pvpm.find(h.net.myId());healthSame&=p&&std::fabs(p->health-hp)<.01f;}
        check("host-traced remote poison hit delivers identical health to all peers",healthSame);
        spit(life);drain(150);check("duplicate LAN request cannot emit another spit",h.pvpm.infection.spit.size()==1);
        c.player.pos={0,0,0};h.player.pos={0,0,-2};c.netPushLocal();h.netPushLocal();drain(250);h.pvpm.find(h.net.myId())->health=20;
        check("class claw can lethally convert the host",h.pvpDamage(cid,h.net.myId(),1,false,{},-2));advance(2.5f);bool lifeSame=true;
        for(auto& g:peers){auto* p=g->pvpm.find(h.net.myId());lifeSame&=p&&p->alive&&p->team==INFECTION_INFECTED&&p->life==h.pvpm.find(h.net.myId())->life;}
        check("host conversion and respawn converge without a stale team respawn",lifeSame);
        // Exercise the new form using the same live sockets, host damage and respawn path.
        const int deaths=h.pvpm.find(cid)->deaths,tickets=h.pvpm.infection.ticketsUsed,used=h.pvpm.find(cid)->infection.respawnsUsed,localDeaths=c.netDeaths;
        c.infectionPreference=INFECTION_SCREAMER;advance(.7f);drain(400);
        check("remote settings retire the old class and schedule a free redeploy",h.pvpm.find(cid)->infection.selected==INFECTION_SCREAMER && !h.pvpm.find(cid)->alive && h.pvpm.find(cid)->infection.redeploy);
        check("class change consumes no scoreboard death, local death or respawn ticket",h.pvpm.find(cid)->deaths==deaths&&c.netDeaths==localDeaths&&h.pvpm.infection.ticketsUsed==tickets&&h.pvpm.find(cid)->infection.respawnsUsed==used);
        advance(5.5f);drain(400);
        bool screamSpawn=true;for(auto& g:peers){const auto* p=g->pvpm.find(cid);screamSpawn&=p && p->alive && p->infection.kind==INFECTION_SCREAMER && p->infection.screamUsed==0;}
        check("real respawn applies Screamer and refills three screams on every peer",screamSpawn);
        for(auto& g:peers)g->net.setTestImpairment(.12f,.15f,991+g->net.myId());
        const int screamLife=h.pvpm.find(cid)->life;
        c.clearGameplayInput();c.pressed[g_set.key[ACT_GRENADE]]=true;c.infectionFieldInput();c.clearGameplayInput();
        c.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(screamLife)+" S");drain(1400);
        bool screamSame=true,audioSame=true;
        for(auto& g:peers){const auto* p=g->pvpm.find(cid);screamSame&=p && p->infection.screamUsed==1 && p->infection.screamSerial==1 && std::fabs(g->infectionScreamRemaining()-3)<.11f;
            audioSame&=g->infectionHeardScreams[cid]==1 && !g->infectionTakeScreamCue(*p);}
        check("G scream and exact reveal deadline converge under UDP loss and duplicates",screamSame);
        check("all four peers consume scream audio once including both humans",audioSame);
        check("infected teammates reveal humans while humans see no target markers",h.infectionScreamReveals(gid) && c.infectionScreamReveals(gid) && !peers[2]->infectionScreamReveals(cid) && !peers[3]->infectionScreamReveals(cid));
        advance(3.15f);bool expired=true;for(auto& g:peers)expired&=g->infectionScreamRemaining()==0;
        check("scream expires on all four peers",expired);
        for(auto& g:peers)g->net.setTestImpairment(0,0);
        h.pvpDamage(-1,cid,2000,false,h.pvpm.find(cid)->pos);advance(5.5f);drain(350);
        c.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(screamLife)+" S");drain(300);
        check("delayed previous-life scream cannot spend the new charge",h.pvpm.find(cid)->infection.screamUsed==0);
        c.net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(h.pvpm.find(cid)->life)+" S");drain(650);
        bool refill=true;for(auto& g:peers)refill&=g->pvpm.find(cid)->infection.screamUsed==1 && g->pvpm.find(cid)->infection.screamSerial==2 && g->infectionHeardScreams[cid]==2;
        check("next-life scream works and produces a fresh cue on all peers",refill);
        // A saturated eight-player scoreboard and projectile state goes through actual UDP fragmentation.
        auto snap=h.pvpm.snapshot();snap.seq+=1000;for(int id=20;int(snap.pl.size())<8;id++){auto p=snap.pl.front();p.id=id;snap.pl.push_back(p);}
        for(auto& p:snap.pl){p.infection.bottleAt=1;p.infection.bottlePos={123.4f,12.3f,433.4f};p.infection.infectedTime=200;p.infection.survived=200;p.damage=12345;p.score=4000;}
        for(int i=0;i<8;i++){InfectionSpit s;s.id=100+i;s.owner=cid;s.life=life;s.born=1;s.pos={123.4f,12.3f,433.4f};s.velocity={0,-12,18};snap.infection.spit.push_back(s);}if(snap.infection.spit.size()>8)snap.infection.spit.erase(snap.infection.spit.begin(),snap.infection.spit.end()-8);
        for(auto& p:snap.pl) {p.infection.flaresUsed=INFECTION_FLARES;p.infection.visionUsed=1;for(auto& f:p.infection.flares){f.start={123.45f,12.34f,433.45f};f.end={134.56f,12.34f,445.67f};f.born=1;f.flight=1.25f;f.arc=.7f;}}
        const std::string wire=pvpEncodeState(snap);for(auto& g:peers){g->net.evPvp.clear();g->net.setTestImpairment(.15f,.2f,91+g->net.myId());}
        h.net.sendPvp(wire,true);handshake(1800);bool delivered=wire.size()>1000;for(int i=1;i<4;i++)delivered&=std::find(peers[i]->net.evPvp.begin(),peers[i]->net.evPvp.end(),wire)!=peers[i]->net.evPvp.end();
        logLine("[infection-expansion-net] snapshot bytes=%u",unsigned(wire.size()));check("large eight-player state survives real UDP loss, duplication and retransmission",delivered);
        for(auto& g:peers){g->net.evPvp.clear();g->net.setTestImpairment(0,0);}
        h.pvpStop();h.pvpStart(PVP_INFECTION);drain(600);bool reset=true;for(auto& g:peers)reset&=g->pvpm.epoch==h.pvpm.epoch&&g->pvpm.infection.spit.empty()&&g->pvpm.infection.phase!=INFECTION_ACTIVE;
        check("rematch starts a fresh epoch without lingering poison",reset);
        for(const char* key:{"night","frostlight_infected"}){
            const auto* arena=mapDefByKey(key);const int before=h.pvpm.epoch;const bool launch=arena&&h.pvpLaunchRematch(arena->id,PVP_INFECTION,{});
            drain(700);advance(13);bool consistent=launch&&h.net.peerCount()==4;
            for(auto& g:peers)consistent&=g->mapIndex==arena->id&&g->pvpm.epoch==h.pvpm.epoch&&g->pvpm.epoch>before&&g->pvpm.infection.phase==INFECTION_ACTIVE&&g->pvpm.infection.first==h.pvpm.infection.first&&g->state==ST_PLAY;
            check((std::string(key)+" launches all four peers with the same outbreak and valid spawn").c_str(),consistent);
        }

    }
    for(auto& g:peers){g->pvpStop();g->net.leave();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;
    logLine("[infection-expansion-net] summary %d passed %d failed",passed,failed);return failed;
}
