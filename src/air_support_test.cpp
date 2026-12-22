#include "game.h"
#include "level_rocket_riot.h"
#include "level_knockout.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runAirSupportTests(Game& g) {
    int pass=0,fail=0;auto ck=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[airsupport] %s %s",ok?"PASS":"FAIL",name);};
    auto profile=prog::g_prof;bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;prog::g_prof.arsenalGadgets={{GT_SMOKE,GT_AIR,GT_FRAG}};
    g.pvpStop();g.net.leave();g.mapIndex=worldWarMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    g.colliders.clear();g.buildCollisionGrid();g.hostilesEnabled=false;
    for(int mode=0;mode<PVP_COUNT;mode++) {
        if(mode==PVP_CASTEL)continue; // Requires the authored Wooden Palace flag rooms.
        if(mode==PVP_HVT)continue; // Rules refuse HVT on maps without its authored route (pvp.cpp); --hvt covers it.
        if(pvpFixedArenaMode(mode)){
            g.pvpStop();g.mapIndex=mode==PVP_DEATH_RACE?deathRaceMapId():mode==PVP_CHRISTMAS?christmasMapId():mode==PVP_KNOCKOUT?knockoutMapId():mode==PVP_SKYFALL?skyfallMapId():rocketRiotMapId();g.buildLevel();const bool started=g.pvpStart(mode);
            ck("authored fixed arena rejects air support and every gadget slot",started&&(g.rocketArenaOn()||g.christmasOn()||g.deathRaceOn()||g.skyfallOn())&&g.pvpm.mode==mode&&g.gadgetSlots()==0&&g.grenadeCount(GT_AIR)==0&&!g.airAvailable()&&!g.airReserve(g.pvpLocalId(),g.airLife(g.pvpLocalId())));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();g.colliders.clear();g.buildCollisionGrid();continue;
        }
        if(mode==PVP_INFECTION){ck("Infection is LAN-only and refuses an offline start",!g.pvpStart(mode));continue;}
        if(mode==PVP_HUNT){
            g.pvpStop();g.mapIndex=huntDefaultMap();g.buildLevel();g.pvpStart(mode);
            bool listed=false;for(int i=0;i<g.gadgetSlots();i++)listed|=g.gadgetSlot(i)==GT_AIR;
            ck("Hunt disables air support and excludes its selector",g.huntOn()&&!listed&&g.grenadeCount(GT_AIR)==0&&!g.airAvailable()&&!g.airReserve(g.pvpLocalId(),1));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();g.colliders.clear();g.buildCollisionGrid();continue;
        }
        if(mode==PVP_TRAIN){g.pvpStop();g.mapIndex=trainMapId();g.buildLevel();g.colliders.clear();g.buildCollisionGrid();}
        ck("support fixture starts its requested authored mode",g.pvpStart(mode));const bool eligible=mode!=PVP_EVOLUTION&&mode!=PVP_KNIVES;
        ck(PVP_MODE_NAMES[mode],g.grenadeCount(GT_AIR)==(eligible?1:0));
        bool found=false;for(int i=0;i<g.gadgetSlots();i++)found|=g.gadgetSlot(i)==GT_AIR;
        ck("saved three-gadget selector matches mode eligibility",found==eligible&&g.gadgetSlots()==(mode==PVP_KNIVES?0:mode==PVP_EVOLUTION?2:3));
        if(mode==PVP_KNIVES)ck("knife-only matches reject direct host air-support authorization",!g.airAvailable()&&!g.airReserve(g.pvpLocalId(),g.airLife(g.pvpLocalId())));
        if(mode==PVP_TRAIN){g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();g.colliders.clear();g.buildCollisionGrid();}
    }
    g.pvpStart(PVP_WW2);g.grenadeType=GT_SMOKE;g.cycleGrenadeType();ck("WWII cycles to air support beside smoke",g.grenadeType==GT_AIR);
    g.grenadeType=GT_AIR;g.throwTimer=g.meleeTimer=0;g.player.pos={0,0,0};g.player.yaw=0;g.player.pitch=.2f;g.throwGrenade();
    ck("throw consumes the only charge and animates the purple canister",g.air.charges==0&&g.grenadesList.size()==1&&g.grenadesList[0].type==GT_AIR&&g.throwTimer>0);
    g.throwTimer=0;g.throwGrenade();ck("second throw in same life is blocked",g.grenadesList.size()==1);
    g.air.charges=1;g.throwGrenade();ck("host rejects a forged local refill",g.grenadesList.size()==1);
    for(int i=0;i<200&&g.air.strikes.empty();i++)g.updateGrenades(.02f);
    ck("real grenade trajectory lands and activates one strike",g.grenadesList.empty()&&g.air.strikes.size()==1&&g.air.strikes[0].pos.y<.3f);
    ck("marker emits actual purple particles",[&](){g.airUpdate(.1f);for(const auto& p:g.fx.ps)if(p.color.z>.5f&&p.color.y<.15f)return true;return false;}());
    g.pvpSpawnLocal();ck("new life restores exactly one marker",g.grenadeCount(GT_AIR)==1);
    g.pvpStart(PVP_TDM);ck("new round clears active strikes and spent life tokens",g.air.strikes.empty()&&g.air.spentLife.empty());
    const int owner=g.pvpLocalId();g.pvpm.find(owner)->pos=g.player.pos={30,0,0};
    for(int id=20;id<=26;id++){g.pvpm.addPlayer(id,id==22?g.pvpm.find(owner)->team:1-g.pvpm.find(owner)->team,"TARGET");auto* p=g.pvpm.find(id);p->alive=true;p->life=1;p->health=100;p->armor=0;p->protectUntil=0;p->pos={(float)(id-20),0,0};}
    g.pvpm.find(20)->armor=80;g.pvpm.find(21)->pos={10.1f,0,0};g.pvpm.find(23)->pos={0,0,5};g.pvpm.find(24)->pos={0,0,-5};g.pvpm.find(24)->protectUntil=100;
    g.pvpm.find(25)->pos={20,0,0};g.pvpm.find(26)->health=50;
    g.colliders.push_back({{-1,2.4f,4},{1,3,6}});g.buildCollisionGrid();
    Grenade marker;marker.type=GT_AIR;marker.throwId=601;marker.throwOwner=owner;marker.airLife=g.airLife(owner);marker.pos={0,.1f,0};g.airBegin(marker);
    for(int i=0;i<39;i++)g.airUpdate(.1f);
    ck("four-second warning does not damage anyone",g.pvpm.find(20)->health==100&&g.pvpm.find(26)->health==50);
    for(int i=0;i<3;i++)g.airUpdate(.1f);
    ck("exposed armored PvP enemy loses exactly 95 health",std::fabs(g.pvpm.find(20)->health-5)<.01f&&g.pvpm.find(20)->armor==80);
    ck("outside radius, allies, roof cover and spawn shield are safe",g.pvpm.find(21)->health==100&&g.pvpm.find(22)->health==100&&g.pvpm.find(23)->health==100&&g.pvpm.find(24)->health==100);
    ck("injured enemy dies with one credited kill",!g.pvpm.find(26)->alive&&g.pvpm.find(owner)->kills==1);
    g.pvpm.find(25)->pos={0,0,1};g.airUpdate(.1f);ck("entering an active barrage takes the same hit",g.pvpm.find(25)->health==5);
    g.pvpm.find(20)->health=100;for(int i=0;i<25;i++)g.airUpdate(.1f);
    ck("seven visual bombs do not multiply damage or re-hit healed players",g.pvpm.find(20)->health==100&&g.pvpm.find(25)->health==5&&g.air.strikes[0].impacts==7);
    for(int i=0;i<20;i++)g.airUpdate(.1f);ck("strike expires and releases its runtime state",g.air.strikes.empty());
    g.pvpStart(PVP_EVOLUTION);g.grenadeType=GT_AIR;g.throwTimer=g.meleeTimer=0;g.throwGrenade();g.airBegin(marker);
    ck("Evolution rejects both throws and late strike events",g.grenadesList.empty()&&g.air.strikes.empty()&&!g.airReserve(g.pvpLocalId(),g.airLife(g.pvpLocalId())));
    g.pvpStop();g.net.leave();
    for(int mode:{MODE_SURVIVAL,MODE_DEATHMATCH,MODE_PRACTICE,MODE_ZOMBIE,MODE_EXTRACTION}) {
        g.gameMode=(GameMode)mode;g.resetGame();g.state=ST_PLAY;g.ex.result=0;
        if(mode==MODE_EXTRACTION)g.extractionLifeReset();
        ck(MODE_NAMES[mode],g.grenadeCount(GT_AIR)==1&&g.airReserve(1,g.airLife(1))&&!g.airReserve(1,g.airLife(1)));
    }
    g.gameMode=MODE_ZOMBIE;g.resetGame();g.state=ST_PLAY;g.player.pos={30,0,0};g.spawnShield=0;
    g.enemies.clear();for(int i=0;i<2;i++){Enemy e;e.netId=900+i;e.pos={(float)i,0,0};e.health=e.maxHealth=200;e.armorMul=1;e.alive=true;g.enemies.push_back(e);}
    g.airBegin(marker);g.air.strikes[0].age=AIR_WARNING;g.airDamage(g.air.strikes[0]);
    ck("PvE damages multiple actual enemies, not just players",g.enemies[0].health<200&&g.enemies[1].health<200);
    float hp=g.enemies[0].health;g.airDamage(g.air.strikes[0]);ck("PvE enemies are damaged only once per barrage",g.enemies[0].health==hp);
    g.gameMode=MODE_EXTRACTION;g.resetGame();g.state=ST_PLAY;g.ex.result=0;g.extractionLifeReset();g.player.pos={30,0,0};g.exLife.slots[1].shield=0;
    Enemy infected;infected.netId=950;infected.creature=0;infected.pos={0,0,0};infected.health=infected.maxHealth=200;g.enemies.push_back(infected);
    g.airBegin(marker);g.airDamage(g.air.strikes[0]);ck("Blackwater creature takes strike damage through extraction combat",std::fabs(g.enemies[0].health-10)<.01f);
    g.air.strikes.clear();ck("Blackwater initial marker is host-authorized",g.airReserve(1,g.airLife(1)));g.air.charges=0;
    g.exLife.slots[1].life++;g.exLife.slots[1].status=XL_ACTIVE;
    ck("Blackwater revive does not grant or authorize a second marker",g.grenadeCount(GT_AIR)==0&&!g.airReserve(1,g.airLife(1)));
    for(int kind=0;kind<5;kind++){MeshBuilder b;if(kind<2)buildAirAircraft(b,kind!=0);else if(kind<4)buildAirBomb(b,kind==2);else buildAirMarker(b);bool ok=b.indices.size()>60;for(const auto& v:b.vertices)ok&=std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z);ck("marker, bomber, jet and ordnance meshes have finite geometry",ok);}
    g.air.strikes.clear();g.gameMode=MODE_PRACTICE;g.pvpStop();prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;
    logLine("[airsupport] ---- %d pass, %d fail ----",pass,fail);return fail;
}

int runAirSupportNetTests(Game&) {
    int pass=0,fail=0;auto ck=[&](const char* n,bool ok){(ok?pass:fail)++;logLine("[airnet] %s %s",ok?"PASS":"FAIL",n);};
    auto profile=prog::g_prof;bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),ally=std::make_unique<Game>();auto& h=*host;auto& c=*client;auto& a=*ally;
    auto cleanup=[&](){for(auto* g:{&h,&c,&a}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;};
    for(auto* g:{&h,&c,&a}){g->mapIndex=worldWarMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->colliders.clear();g->buildCollisionGrid();g->clearGameplayInput();}
    h.net.setPreferredTeam(0);c.net.setPreferredTeam(1);a.net.setPreferredTeam(1);
    constexpr int port=25983;if(!h.net.host(port,false,h.mapIndex,"AIR_HOST")){ck("UDP host binds",false);cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1","AIR_CALLER");a.net.beginJoin(port,"127.0.0.1","AIR_ALLY");
    DWORD until=GetTickCount()+800;do{for(auto* g:{&h,&c,&a})g->net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    ck("three real UDP participants join",c.net.status()==NET_READY&&a.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||a.net.status()!=NET_READY){cleanup();return fail;}
    h.pvpStart(PVP_WW2);
    auto step=[&](float dt){for(auto* g:{&h,&c,&a}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float s){for(int i=0;i<(int)std::ceil(s/.02f);i++)step(.02f);drain(100);};
    drain(700);advance(2.2f);
    ck("all factions receive one charge on their initial life",h.air.charges==1&&c.air.charges==1&&a.air.charges==1&&c.worldWarOn());
    const int cid=c.net.myId(),hid=h.net.myId();
    c.player.pos={0,0,0};c.player.yaw=0;c.player.pitch=.15f;h.player.pos={30,0,0};a.player.pos={30,0,3};for(auto* g:{&h,&c,&a})g->netPushLocal();drain(180);
    c.grenadeType=GT_AIR;c.throwTimer=c.meleeTimer=0;c.throwGrenade();drain(250);
    ck("client request creates exactly one host marker",h.grenadesList.size()==1&&h.grenadesList[0].type==GT_AIR&&c.air.charges==0);
    int oldLife=c.airLife(cid);c.air.charges=1;c.throwTimer=0;c.throwGrenade();drain(250);
    ck("host rejects a second client request in the same life",h.grenadesList.size()==1&&c.air.charges==0);
    for(int i=0;i<200&&h.air.strikes.empty();i++)step(.02f);drain(250);
    ck("detonation replicates the same strike to all peers",h.air.strikes.size()==1&&c.air.strikes.size()==1&&a.air.strikes.size()==1&&h.air.strikes[0].id==c.air.strikes[0].id);
    if(h.air.strikes.empty()){cleanup();return fail;}
    c.air.strikes[0].team=-1;c.air.strikes[0].name="UNKNOWN";h.airSync(true);drain(150);
    ck("host refresh restores marker attribution and faction",c.air.strikes[0].team==h.air.strikes[0].team&&c.air.strikes[0].name==h.air.strikes[0].name);
    Vec3 center=h.air.strikes[0].pos;
    h.player.pos={center.x,0,center.z+1};a.player.pos={center.x+2,0,center.z};c.player.pos=center+Vec3(25,0,0);c.player.pos.y=0;
    for(auto* g:{&h,&c,&a}){g->player.vel={};g->netPushLocal();}drain(180);
    h.pvpm.find(hid)->armor=80;h.pvpSyncVitals(hid);drain(100);
    while(h.air.strikes[0].age<AIR_WARNING-.15f)step(.02f);
    ck("all peers remain unharmed during the synchronized warning",h.player.health==100&&a.player.health==100);
    advance(.35f);
    ck("authoritative strike removes exactly 95 host health and replicates it",std::fabs(h.player.health-5)<.01f&&std::fabs(c.pvpm.find(hid)->health-5)<.01f&&std::fabs(a.pvpm.find(hid)->health-5)<.01f);
    ck("caller's ally and caller outside the area are protected",a.player.health==100&&c.player.health==100);
    advance(2.4f);ck("barrage and repeated network snapshots do not duplicate damage",std::fabs(h.player.health-5)<.01f);
    // Ordinary PvP retains its spent support until the player requests a new
    // life with Space. Expiring the cooldown alone must not grant a marker.
    h.pvpm.find(cid)->protectUntil=0;h.pvpDamage(hid,cid,120,false,h.player.pos,W_GARAND);drain(180);advance(2.2f);
    ck("death cooldown alone cannot refill a spent air marker",c.state==ST_DEAD&&c.air.charges==0&&c.airLife(cid)==oldLife&&!h.pvpm.find(cid)->alive);
    c.inputKey(VK_SPACE,true,false);step(.02f);c.inputKey(VK_SPACE,false,false);c.pressed[VK_SPACE]=false;
    for(int frame=0;frame<150&&c.state==ST_DEAD;frame++)step(.02f);
    drain(150);
    ck("requested respawn refills one marker with exactly one authoritative life",c.state==ST_PLAY&&c.air.charges==1&&c.airLife(cid)==oldLife+1&&h.airLife(cid)==oldLife+1&&c.pvpAppliedLife==oldLife+1);
    advance(.5f);
    ck("repeated spawn state cannot grant another life or extra marker",c.air.charges==1&&c.airLife(cid)==oldLife+1&&h.airLife(cid)==oldLife+1);
    ck("stale-life reservation is rejected",!h.airReserve(cid,oldLife));
    // A forged HP report cannot choose the armor-bypassing strike damage ID.
    float before=h.player.health;c.net.hitPlayer(hid,95,false,false,AIR_WEAPON);drain(180);ck("raw client damage cannot impersonate air support",h.player.health==before);
    h.pvpStart(PVP_EVOLUTION);drain(700);ck("switch to Gun Game clears markers everywhere",h.air.strikes.empty()&&c.air.strikes.empty()&&a.air.strikes.empty()&&c.grenadeCount(GT_AIR)==0);
    c.grenadeType=GT_AIR;c.throwTimer=0;c.throwGrenade();drain(180);ck("Gun Game cannot launch an air marker",h.grenadesList.empty());
    h.pvpStart(PVP_TDM);drain(700);ck("modern rematch restores one air-support charge",h.air.charges==1&&c.air.charges==1&&c.grenadeCount(GT_AIR)==1);
    advance(2.2f);h.player.pos={0,0,0};h.player.yaw=0;h.player.pitch=.15f;c.player.pos={30,0,0};a.player.pos={30,0,3};
    for(auto* g:{&h,&c,&a})g->netPushLocal();drain(180);
    h.grenadeType=GT_AIR;h.throwTimer=h.meleeTimer=0;h.throwGrenade();
    for(int i=0;i<200&&h.air.strikes.empty();i++)step(.02f);drain(180);
    ck("host can launch a modern strike",h.air.charges==0&&!h.air.strikes.empty()&&!h.air.strikes[0].ww2);
    if(!h.air.strikes.empty()) {
        center=h.air.strikes[0].pos;c.player.pos={center.x,0,center.z+1};h.player.pos={center.x+25,0,center.z};a.player.pos={center.x+25,0,center.z+4};
        for(auto* g:{&h,&c,&a})g->netPushLocal();drain(180);
        h.pvpm.find(cid)->armor=80;h.pvpSyncVitals(cid);drain(120);
        while(!h.air.strikes.empty()&&h.air.strikes[0].age<AIR_WARNING+.1f)step(.02f);drain(180);
        ck("remote client receives the same 95-health hit through PH",std::fabs(c.player.health-5)<.01f&&std::fabs(h.pvpm.find(cid)->health-5)<.01f);
        int strikeId=h.air.strikes[0].id;
        a.pvpStop();a.net.leave();a.throwReset();a.net.beginJoin(port,"127.0.0.1","LATE_OBSERVER");drain(800);advance(.35f);
        ck("late join reconstructs active barrage without replaying damage",a.air.strikes.size()==1&&a.air.strikes[0].id==strikeId&&a.air.strikes[0].age>=AIR_WARNING&&std::fabs(c.player.health-5)<.01f);
        advance(4.f);
        std::string stale="TX "+std::to_string(a.throwEpoch)+" "+std::to_string(strikeId)+" "+std::to_string(hid)+" 0 1 0 0 0 0 0 \"AIR_HOST\"";
        ck("late stale snapshot cannot resurrect expired strike",!a.airRead(stale)&&a.air.strikes.empty());
    }
    // Real co-op transport: the same marker affects AI and preserves teammates.
    for(auto* g:{&h,&c,&a}){g->pvpStop();g->net.leave();g->gameMode=MODE_SURVIVAL;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->player.pos={30,0,0};}
    ck("co-op host binds",h.net.host(port,true,h.mapIndex,"COOP_HOST"));h.throwReset();
    c.net.beginJoin(port,"127.0.0.1","COOP_CALLER");a.net.beginJoin(port,"127.0.0.1","COOP_ALLY");drain(800);advance(.3f);
    c.player.pos={0,0,0};c.player.yaw=0;c.player.pitch=.15f;for(auto* g:{&h,&c,&a})g->netPushLocal();drain(180);
    c.grenadeType=GT_AIR;c.throwTimer=c.meleeTimer=0;c.throwGrenade();
    for(int i=0;i<200&&h.air.strikes.empty();i++)step(.02f);drain(180);
    ck("co-op accepts and synchronizes the client marker",h.air.strikes.size()==1&&c.air.strikes.size()==1);
    if(!h.air.strikes.empty()) {
        center=h.air.strikes[0].pos;h.player.pos={center.x,0,center.z};a.player.pos={center.x+2,0,center.z};c.player.pos={center.x+25,0,center.z};
        for(auto* g:{&h,&c,&a}){g->spawnShield=0;g->netPushLocal();}drain(180);
        for(int i=0;i<2;i++){Enemy e;e.netId=990+i;e.pos={center.x+(float)i,0,center.z+1};e.health=40;e.maxHealth=100;e.armorMul=1;e.passive=true;h.enemies.push_back(e);}
        while(!h.air.strikes.empty()&&h.air.strikes[0].age<AIR_WARNING+.15f)step(.02f);drain(200);
        bool dead=true;for(const auto& e:h.enemies)if(e.netId==990||e.netId==991)dead&=!e.alive;
        int seen=0;bool replicated=true;for(const auto& e:c.enemies)if(e.netId==990||e.netId==991){seen++;replicated&=!e.alive;}
        logLine("[airnet] co-op AI dead=%d replicated=%d seen=%d credit=%d localCredit=%d",dead,replicated,seen,h.net.findById(c.net.myId())->kills,c.netKills);
        ck("co-op AI deaths replicate from host",dead&&replicated&&seen==2&&h.net.findById(c.net.myId())->kills>=2);
        int credit=c.netKills;c.airRead("TK "+std::to_string(c.throwEpoch)+" 990");c.airRead("TK "+std::to_string(c.throwEpoch)+" 991");
        ck("duplicate confirmed AI kills never grant extra credit",c.netKills==credit);
        ck("co-op humans inside support zone retain friendly-fire protection",h.player.health==100&&a.player.health==100&&c.player.health==100);
    }
    cleanup();logLine("[airnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
