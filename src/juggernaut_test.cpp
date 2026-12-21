#include "game.h"
#include "level_pool.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

int runJuggernautTests() {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[juggernaut-test] %s %s",ok?"PASS":"FAIL",name);};
    const PvpLosFn los=[](const Vec3&,const Vec3&){return false;};
    PvpRules rules;rules.modeMask|=1u<<PVP_JUGGERNAUT;
    for(int i=0;i<16;++i) {
        PvpSpawn spawn;spawn.pos=Vec3(float(i*8-60),0,float(i%2?20:-20));
        rules.ffa.push_back(spawn);rules.fallback.push_back(spawn);rules.team[i%2].push_back(spawn);
    }
    auto ready=[&](PvpMatch& m,int count=3) {
        m=PvpMatch();m.epoch=7;
        for(int id=1;id<=count;++id)m.addPlayer(id,id%2,"PLAYER "+std::to_string(id));
        m.start(rules,PVP_JUGGERNAUT);
        for(int id=1;id<=count;++id)m.spawnNow(id,los);
        m.tick(0,los);
    };
    auto unprotect=[](PvpMatch& m){for(auto& p:m.pl)p.protectUntil=m.t;};
    auto decode=[](const PvpSnapshot& s){PvpSnapshot out;return pvpDecodeState(pvpEncodeState(s).c_str(),out);};

    check("appended mode preserves all established wire identifiers",PVP_JUGGERNAUT==12&&PVP_KNIVES==11&&PVP_TRAIN==10&&PVP_ROCKET_RIOT==13&&PVP_INFECTION==16&&PVP_DEATH_RACE==17&&PVP_COUNT==24&&PVP_KNOCKOUT==14&&PVP_CHRISTMAS==15&&PVP_HVT==18);
    check("five-minute individual points contest has no score limit",rules.timeLimit[PVP_JUGGERNAUT]==300&&rules.scoreLimit[PVP_JUGGERNAUT]==0&&pvpIndividualMode(PVP_JUGGERNAUT));
    PvpRules registered=rules;registered.modeMask=3;
    pvpRegisterRules(904,registered);
    check("ordinary arenas automatically support relay using FFA spawns",pvpRulesForMap(904)&&pvpRulesForMap(904)->supports(PVP_JUGGERNAUT));
    registered.trainAuthored=true;pvpRegisterRules(905,registered);
    check("train-specific maps cannot select relay",pvpRulesForMap(905)&&!pvpRulesForMap(905)->supports(PVP_JUGGERNAUT));
    registered.trainAuthored=false;registered.ffa.clear();pvpRegisterRules(906,registered);
    check("a map without FFA spawns cannot select relay",pvpRulesForMap(906)&&!pvpRulesForMap(906)->supports(PVP_JUGGERNAUT));
    pvpClearRules(904);pvpClearRules(905);pvpClearRules(906);

    PvpMatch m;ready(m,1);m.tick(30,los);
    check("one player cannot farm ownership points or consume the round clock",m.juggernautId==-1&&m.find(1)->score==0&&m.timeLeft==300&&!m.over);
    m.addPlayer(2,1,"JOINING");m.tick(5,los);
    check("an unspawned late join does not start the match",m.juggernautId==-1&&m.timeLeft==300&&m.juggernautParticipants()==1);
    m.spawnNow(2,los);m.tick(0,los);
    check("second spawned participant begins an eligible ownership relay",m.juggernautId==1&&m.juggernautEvent==1&&m.find(1)->health==600&&m.find(1)->armor==150);
    m.tick(.49f,los);m.tick(.50f,los);
    check("fractional ownership time cannot award an early second",m.find(1)->score==0);
    m.tick(.02f,los);
    check("one complete ownership second scores exactly one point",m.find(1)->score==1&&m.find(1)->objective==1);
    m.tick(2.05f,los);
    check("multi-second ticks preserve the remaining fraction",m.find(1)->score==3&&std::fabs(m.juggernautSecond-.06f)<.001f);
    const int owner=m.juggernautId,event=m.juggernautEvent;const float time=m.timeLeft,health=m.find(owner)->health;
    m.addPlayer(3,1,"LATE");m.spawnNow(3,los);m.tick(0,los);
    check("late joins preserve owner, points, vitals, and remaining time",m.juggernautId==owner&&m.juggernautEvent==event&&m.find(owner)->score==3&&m.timeLeft==time&&m.find(owner)->health==health&&m.juggernautHealth==600);
    check("challengers are allied while each opposes the current Juggernaut",m.sameSide(*m.find(2),*m.find(3))&&!m.sameSide(*m.find(1),*m.find(2))&&!m.teamMode());
    unprotect(m);
    check("normal damage rules block challenger friendly fire",!m.canDamage(2,3)&&m.canDamage(1,2)&&m.canDamage(2,1));
    m.friendlyFire=true;check("explicit friendly-fire settings still apply",m.canDamage(2,3));m.friendlyFire=false;

    auto* challenger=m.find(2);challenger->health=12;challenger->armor=4;challenger->droneCharges=1;
    const int life=challenger->life,vital=challenger->vitalSeq;
    const auto kill=m.kill(2,1,true,0);
    check("killing the Juggernaut gives exactly 25 points and takes the role",kill.valid&&kill.credited&&kill.killerScore==25&&m.find(2)->score==25&&m.juggernautId==2&&m.juggernautEvent==event+1);
    check("role grant scales health for three participants and grants armor",m.juggernautHealth==800&&m.find(2)->health==800&&m.find(2)->armor==150&&m.isProtected(2));
    check("role transfer preserves life and equipment while refreshing authoritative vitals",m.find(2)->life==life&&m.find(2)->vitalSeq==vital+1&&m.find(2)->droneCharges==1&&m.find(2)->protectUntil==m.t+.75f);
    check("ownership fraction resets on a transfer",m.juggernautSecond==0);
    const int transferred=m.juggernautEvent;
    check("replaying a dead owner's kill cannot duplicate reward or transfer",!m.kill(2,1,false,0).valid&&m.find(2)->score==25&&m.juggernautEvent==transferred);
    check("acquisition protection blocks an immediate hostile death",!m.kill(3,2,false,0).valid&&m.find(2)->alive);
    m.find(2)->health=400;
    check("reassigning the same owner cannot refresh health or equipment",!m.juggernautAssign(2)&&m.find(2)->health==400&&m.juggernautEvent==transferred);
    m.tick(1.99f,los);
    check("fallen players remain dead for the full two-second delay",!m.find(1)->alive);
    m.tick(.02f,los);
    check("automatic respawn restores an ordinary challenger",m.find(1)->alive&&m.find(1)->health==100&&m.find(1)->armor==0&&m.find(1)->team==0&&m.juggernautId==2);
    unprotect(m);const int bossScore=m.find(2)->score;
    const auto defending=m.kill(2,3,false,0);
    check("defending kills count as kills but cannot generate bonus points",defending.credited&&defending.killerScore==0&&m.find(2)->score==bossScore&&defending.medals.empty());
    m.spawnNow(3,los);unprotect(m);
    m.find(3)->teamwork.incoming.push_back({1,40,m.t});
    const auto friendly=m.kill(1,3,false,0);
    check("challenger deaths cannot generate normal kill points or assist medals",friendly.teamKill&&!friendly.credited&&friendly.killerScore==0&&friendly.medals.empty()&&m.find(1)->teamwork.bonus==0);

    ready(m,4);unprotect(m);m.tick(.8f,los);
    const auto suicide=m.kill(1,1,false,-1);
    check("suicide transfers fairly to a living challenger without rewarding anyone",suicide.suicide&&m.juggernautId==2&&m.find(1)->score==0&&m.find(2)->score==0&&m.juggernautSecond==0);
    unprotect(m);m.kill(-1,2,false,-1);
    check("world death selects the next eligible challenger",m.juggernautId==3&&m.find(3)->score==0);
    m.removePlayer(3);
    check("disconnecting the owner transfers immediately without death rewards",m.juggernautId==4&&m.find(4)->score==0&&m.find(4)->health==800);
    m.removePlayer(2);m.removePlayer(1);
    check("last participant loses the role and bonus vitals when the match pauses",m.juggernautId==-1&&m.find(4)->health==100&&m.find(4)->armor==0);
    const float paused=m.timeLeft;m.tick(40,los);
    check("paused relay never consumes its remaining time",m.timeLeft==paused&&m.find(4)->score==0);

    ready(m,4);m.tick(2,los);
    const int disconnectedLife=m.find(1)->life,disconnectedScore=m.find(1)->score;
    m.find(1)->connected=false;m.tick(0,los);
    check("transport interruption transfers ownership while keeping the vulnerable body",m.juggernautId==2&&m.juggernautParticipants()==3&&m.find(1)&&m.find(1)->present&&m.find(1)->alive&&m.find(1)->health==100);
    m.tick(1,los);
    check("disconnected owner cannot continue earning holding points",m.find(1)->score==disconnectedScore&&m.find(2)->score==1);
    m.find(1)->connected=true;m.tick(0,los);
    check("transport reclaim preserves score and life without stealing the active role",m.find(1)->score==disconnectedScore&&m.find(1)->life==disconnectedLife&&m.juggernautId==2);
    for(int id=2;id<=4;++id)m.find(id)->connected=false;
    const float disconnectPause=m.timeLeft;m.tick(30,los);
    check("reserved disconnected bodies cannot keep a solo round clock running",m.juggernautId==-1&&m.juggernautParticipants()==1&&m.timeLeft==disconnectPause&&m.find(1)->score==disconnectedScore);
    check("disconnected preferred recipient cannot receive the role",!m.juggernautAssign(3)&&m.juggernautId==-1);

    ready(m,3);unprotect(m);m.kill(1,2,false,0);m.kill(1,3,false,0);
    m.kill(2,1,false,PVP_FRAG_WEAPON);
    check("a dead projectile owner can earn a legitimate takedown but cannot become boss",m.find(2)->score==25&&m.juggernautId==-1);
    m.tick(2.01f,los);
    check("all-dead state recovers through respawns and fair ownership",m.juggernautId==2&&m.find(2)->alive&&m.find(2)->health==800);
    ready(m,16);
    check("large lobbies have bounded boss health",m.juggernautHealth==2400&&m.find(m.juggernautId)->health==2400);
    bool arsenal=true;
    for(int weapon=0;weapon<WEAPON_COUNT;++weapon) {
        ready(m,2);unprotect(m);
        const auto result=m.kill(2,1,false,weapon);
        arsenal&=result.credited&&m.find(2)->score==25&&m.juggernautId==2;
    }
    for(int weapon:{-2,PVP_FRAG_WEAPON,PVP_DSHK_WEAPON,AIR_WEAPON,GUNSHIP_WEAPON,KNIFE_WEAPON}) {
        ready(m,2);unprotect(m);arsenal&=m.kill(2,1,false,weapon).credited&&m.find(2)->score==25;
    }
    check("every existing firearm, melee, and gadget kill method may take the role",arsenal);
    bool networkArsenal=true;
    for(int weapon=0;weapon<WEAPON_COUNT;++weapon)for(int op=0;op<4;++op) {
        armory::WeaponConfig config;config.weapon=weapon;
        networkArsenal&=netArmoryAllowed(config,ARMORY_NET_JUGGERNAUT,op,op%2);
    }
    check("LAN armory accepts the complete arsenal regardless of operator or faction",networkArsenal);
    armory::WeaponConfig modified;modified.weapon=0;modified.attachments[armory::MUZZLE]=armory::SUPPRESSOR;
    check("compatible armory builds remain usable in relay",netArmoryAllowed(modified,ARMORY_NET_JUGGERNAUT,0,0));
    modified.attachments[armory::MUZZLE]=999;
    check("unrestricted arsenal still rejects invented attachment identifiers",!netArmoryAllowed(modified,ARMORY_NET_JUGGERNAUT,0,0));

    ready(m,3);m.find(1)->score=5000;m.checkEnd();
    check("arbitrarily high score does not end the timed match",!m.over);
    m.find(2)->score=6000;m.find(1)->kills=100;m.timeLeft=.5f;m.juggernautSecond=.75f;m.tick(3,los);
    check("long final frame scores only remaining round time and highest points wins",m.over&&m.winnerPlayer==2&&m.winnerTeam==-1&&m.find(1)->score==5001);
    const auto summary=m.summary();
    check("summary identifies an individual winner regardless of current role",!summary.draw&&summary.rows.front().id==2&&summary.rows.front().team==-1&&summary.headline=="PLAYER 2 WINS");
    const int final=m.find(2)->score;
    check("post-round attacks cannot change scores or role",!m.kill(3,2,false,0).valid&&m.find(2)->score==final);
    m.removePlayer(m.juggernautId);m.removePlayer(2);
    check("post-round departures preserve a decodable final result",m.over&&m.winnerPlayer==2&&decode(m.snapshot()));
    ready(m,3);m.find(1)->score=10;m.find(2)->score=10;m.find(1)->kills=100;m.timeLeft=.1f;m.tick(.1f,los);
    check("equal top points draw without secretly breaking ties on kills",m.over&&m.winnerPlayer==-1&&m.summary().draw);
    m.start(rules,PVP_JUGGERNAUT);
    check("rematch resets score, kills, time, ownership and fair-rotation history",m.timeLeft==300&&m.juggernautId==-1&&m.juggernautEvent==0&&m.find(1)->score==0&&m.find(1)->kills==0&&m.find(1)->juggernautTurns==0&&m.find(1)->name=="PLAYER 1");

    ready(m,4);unprotect(m);m.kill(3,1,false,W_GARAND);m.tick(1.1f,los);
    auto state=m.snapshot();state.seq=8;state.map=1;PvpSnapshot decoded;
    const auto line=pvpEncodeState(state);
    check("versioned role and scores survive the bounded PV wire format",line.size()<1000&&pvpDecodeState(line.c_str(),decoded)&&decoded.juggernautId==3&&decoded.juggernautEvent==2&&decoded.juggernautHealth==1000&&decoded.pl[2].score==26);
    PvpMatch mirror;mirror.active=true;mirror.apply(decoded);mirror.find(3)->health=287;
    mirror.apply(decoded);
    check("client role adoption preserves PH health instead of healing on snapshots",mirror.juggernautId==3&&mirror.find(3)->score==26&&mirror.find(3)->health==287);
    auto stale=decoded;stale.juggernautEvent=1;stale.juggernautId=2;mirror.apply(stale);
    check("older role events cannot roll a client back",mirror.juggernautId==3&&mirror.juggernautEvent==2);
    auto bad=state;bad.juggernautId=999;
    check("unknown owner is rejected",!decode(bad));
    bad=state;bad.pl[2].alive=false;
    check("dead owner is rejected",!decode(bad));
    bad=state;bad.pl[1].team=1;
    check("multiple boss teams are rejected",!decode(bad));
    bad=state;bad.juggernautHealth=999;
    check("invalid max-health grants are rejected",!decode(bad));
    bad=state;bad.juggernautEvent=-1;
    check("negative role events are rejected",!decode(bad));
    bad=state;bad.pl[1].id=bad.pl[0].id;
    check("duplicate player IDs are rejected",!decode(bad));
    auto version=line;version.replace(version.find(" JG 1 "),6," JG 2 ");
    check("unknown relay wire versions are rejected",!pvpDecodeState(version.c_str(),decoded));
    check("missing and trailing relay payloads are rejected",!pvpDecodeState(line.substr(0,line.find(" JG ")).c_str(),decoded)&&!pvpDecodeState((line+" EXTRA").c_str(),decoded));
    ready(m,16);state=m.snapshot();state.map=1024;state.seq=1000000;state.epoch=1000000;state.juggernautEvent=1000000;
    const int previousOwner=state.juggernautId;
    for(auto& p:state.pl) { const int old=p.id;p.id=999900+p.id;p.kills=p.deaths=p.life=100000;p.score=1000000;p.protect=60;p.respawn=60;if(old==previousOwner)state.juggernautId=p.id; }
    check("sixteen maximum-sized legal player rows fit the UDP payload",pvpEncodeState(state).size()<1000&&decode(state));
    const float previousTime=m.t,previousLeft=m.timeLeft;
    m.tick(-1,los);m.tick(std::numeric_limits<float>::quiet_NaN(),los);
    check("invalid time steps cannot corrupt match state",m.t==previousTime&&m.timeLeft==previousLeft);
    ready(m,2);unprotect(m);m.addPlayer(3,0,"UNSPAWNED");
    check("unspawned joiners cannot submit a credited boss kill",!m.kill(3,1,false,0).valid&&m.juggernautId==1&&m.find(3)->score==0);

    PvpMatch legacy;legacy.addPlayer(1,0,"BLUE");legacy.addPlayer(2,1,"RED");legacy.start(rules,PVP_TDM);legacy.spawnNow(1,los);legacy.spawnNow(2,los);legacy.t=3;
    const auto legacyKill=legacy.kill(1,2,false,0);
    check("ordinary team deathmatch keeps its normal kill scoring",legacyKill.credited&&legacy.teamScore[0]==1&&legacy.find(1)->score==1&&legacy.teamMode()&&legacy.juggernautId==-1);
    check("ordinary match snapshots retain their original payload",pvpEncodeState(legacy.snapshot()).find(" JG ")==std::string::npos&&decode(legacy.snapshot()));
    logLine("[juggernaut-test] %d passed, %d failed",passed,failed);
    return failed?1:0;
}
