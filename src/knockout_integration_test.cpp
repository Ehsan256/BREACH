#include "game.h"
#include "menu_layout.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include <memory>
#include <cmath>
#include <algorithm>

int runKnockoutIntegrationTests(Game&) {
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    struct Restore { decltype(g_set) settings;decltype(prog::g_prof) profile;bool readOnly,dirty;~Restore(){g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;} } restore{settings,profile,readOnly,dirty};
    prog::g_profReadOnly=true;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mute=true;
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[knockoutintegration] %s %s",ok?"PASS":"FAIL",name);};
    const auto* map=mapDefByKey("knockout_stadium");
    check("new mode and stadium preserve all existing wire identifiers",PVP_KNOCKOUT==14&&PVP_INFECTION==16&&PVP_DEATH_RACE==17&&PVP_COUNT==24&&PVP_ROCKET_RIOT==13&&PVP_HVT==18&&map&&map->id==29&&rocketRiotMapId()==28&&std::string(mapDef(27).key)=="pool_day");
    if(!map)return ++fail;
    g.menuActivate(500+PVP_KNOCKOUT);
    check("mode picker selects authored stadium with offline opponents",g.gameMode==MODE_DEATHMATCH&&g.pvpSel==PVP_KNOCKOUT&&g.mapIndex==map->id&&g.netMode==1&&g.pvpBotCount>=3);
    g.menuAdjust(RID_MAP,1);
    check("mode picker prevents mismatched arena selection",g.mapIndex==map->id);
    check("LAN browser advertises the new red-blue team mode",lobbyModeForPvp(PVP_KNOCKOUT)==LM_KNOCKOUT&&lobbyUsesTeams(LM_KNOCKOUT));
    const auto* rules=pvpRulesForMap(map->id);std::string why;
    check("authored stadium passes real map-rule validation",rules&&pvpValidateRules(*rules,why));
    if(!why.empty())logLine("[knockoutintegration] %s",why.c_str());
    bool isolated=rules!=nullptr;for(int m=0;m<PVP_COUNT;m++)isolated&=rules&&rules->supports(m)==(m==PVP_KNOCKOUT);
    for(int m=0;m<mapDefCount();m++)if(m!=map->id)if(const auto* r=pvpRulesForMap(m))isolated&=!r->supports(PVP_KNOCKOUT);
    check("stadium and objective do not leak into existing modes",isolated);
    if(!rules)return ++fail;
    g.state=ST_PLAY;g.matchApplied.friendlyFire=true;
    check("match starts with team damage disabled and forced RPG",g.pvpStart(PVP_KNOCKOUT)&&g.curWeapon==RIOT_WEAPON&&!g.pvpm.friendlyFire);
    g.pvpm.addPlayer(81,1,"RED");g.pvpm.spawnNow(81,{});
    g.pvpm.knockoutTick(0);g.knockoutUpdate(0);
    const int local=g.pvpLocalId();
    g.pvpm.find(local)->team=0;g.pvpm.find(local)->protectUntil=0;
    g.pvpm.find(81)->protectUntil=0;
    check("kickoff blocks incoming damage and firing",!g.pvpDamage(81,local,260,false,{},RIOT_WEAPON)&&([&](){g.tryFire();return g.grenadesList.empty();})());
    for(int i=0;i<200;i++)g.knockoutUpdate(.02f);
    check("countdown releases the ball and combat",!g.knockoutWaiting());
    bool spawns=true;for(int i=0;i<16;i++)for(int team=0;team<2;team++) {
        const int id=team?81:local;auto spawn=g.pvpm.spawnNow(id,{});
        spawns&=spawn.spawn.index>=0&&(team?spawn.spawn.spawn.pos.z>0:spawn.spawn.spawn.pos.z<0);
    }
    check("repeat respawns stay in the selected team's own half",spawns);
    g.pvpm.find(local)->protectUntil=g.pvpm.find(81)->protectUntil=0;
    const int oldScore=g.pvpm.teamScore[0];
    g.pvpm.kill(local,81,false,RIOT_WEAPON);
    check("enemy kill scores one team point with two-second auto respawn",g.pvpm.teamScore[0]==oldScore+1&&!g.pvpm.find(81)->alive&&g.pvpm.find(81)->respawnRequested&&std::fabs(g.pvpm.find(81)->respawnAt-g.pvpm.t-2)<.001f);
    g.pvpm.tick(1.99f,{});const bool held=!g.pvpm.find(81)->alive;g.pvpm.tick(.02f,{});
    check("respawn actually waits for its two-second deadline",held&&g.pvpm.find(81)->alive);
    const int before=g.pvpm.teamScore[0];const int goals=g.pvpm.find(local)->objective;
    check("goals credit five team points and a player goal",g.pvpm.knockoutGoal(0,local)&&g.pvpm.teamScore[0]==before+5&&g.pvpm.find(local)->objective==goals+1);
    PvpSnapshot decoded;const auto wire=pvpEncodeState(g.pvpm.snapshot());
    PvpMatch mirror;mirror.rules=rules;
    const bool valid=pvpDecodeState(wire.c_str(),decoded);if(valid)mirror.apply(decoded);
    check("team scores and personal goal counts survive the real snapshot codec",valid&&mirror.teamScore[0]==g.pvpm.teamScore[0]&&mirror.find(local)&&mirror.find(local)->objective==g.pvpm.find(local)->objective);
    auto malformed=g.pvpm.snapshot();for(auto& p:malformed.pl)p.team=0;malformed.riotWaiting=false;
    check("snapshot cannot start play with both teams on one side",!pvpDecodeState(pvpEncodeState(malformed).c_str(),decoded));
    malformed=g.pvpm.snapshot();malformed.over=true;malformed.winnerTeam=1;
    check("snapshot cannot award victory to the losing team",!pvpDecodeState(pvpEncodeState(malformed).c_str(),decoded));
    g.pvpm.removePlayer(81);const float remaining=g.pvpm.timeLeft;g.pvpm.tick(5,{});
    check("empty opposing team pauses the match clock",g.pvpm.riotWaiting&&g.pvpm.timeLeft==remaining);
    g.pvpm.addPlayer(81,1,"RED");g.pvpm.spawnNow(81,{});g.pvpm.knockoutTick(0);
    g.pvpm.teamScore[0]=g.pvpm.teamScore[1]=10;g.pvpm.timeLeft=.01f;g.pvpm.tick(.02f,{});
    check("five-minute tie enters playable sudden death",!g.pvpm.over&&g.pvpm.riotOvertime);
    g.pvpm.knockoutGoal(1,81);
    check("next scoring team wins overtime",g.pvpm.over&&g.pvpm.winnerTeam==1&&g.pvpm.winnerPlayer==-1);
    const auto end=pvpEncodeState(g.pvpm.snapshot());
    check("team victory snapshot reaches clients",pvpDecodeState(end.c_str(),decoded)&&decoded.over&&decoded.winnerTeam==1);
    g.pvpStop();g.pvpStart(PVP_KNOCKOUT);
    check("rematch clears both teams goals and ball ownership",!g.pvpm.over&&g.pvpm.teamScore[0]==0&&g.pvpm.teamScore[1]==0&&g.knockout.goals[0]==0&&g.knockout.goals[1]==0&&g.knockout.lastTouch==-1);
    // Use production capsule collision, including the highest normal jump altitude.
    bool contained=true;for(int sector=0;sector<32;sector++) {
        const float a=2*PI*sector/32;Vec3 p(std::cos(a)*35,20,std::sin(a)*35);
        for(int step=0;step<80;step++)g.moveCircle(p,.34f,{std::cos(a)*.2f,0,std::sin(a)*.2f},1.8f,.12f);
        contained&=p.x*p.x+p.z*p.z<43.f*43.f;
    }
    check("full circular wall contains airborne player capsules in every direction",contained);
    g.pvpStop();logLine("[knockoutintegration] %d pass, %d fail",pass,fail);return fail;
}
