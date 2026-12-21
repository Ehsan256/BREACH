#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>

int runPvpEvolutionGameTests(Game&);

int runPvpEvolutionTests(Game& testGame) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[evolutiontest] %s %s",ok?"PASS":"FAIL",name);};
    bool completeRemixes=true;std::set<int> available;
    for(unsigned seed=1;seed<=128;seed++)for(int count:{10,20,30,40}) {
        for(int round=0;round<PVP_EVOLUTION_ROTATIONS;round++){
            std::set<int> rotation;
            for(int i=0;i<count;i++){int w=pvpEvolutionWeapon(round*count+i,seed,count);
                completeRemixes&=w>=0&&w<WEAPON_COUNT&&w!=W_KATANA&&rotation.insert(w).second;available.insert(w);}
        }
        completeRemixes&=pvpEvolutionWeapon(pvpEvolutionStageCount(count)-1,seed,count)==W_KATANA;
    }
    check("128 deterministic remixes preserve two unique gun rotations and final Katana",completeRemixes);
    bool shaped=true;
    for(unsigned seed=1;seed<=256;seed++)for(int count:{10,20,30,40}) {
        for(int round=0;round<PVP_EVOLUTION_ROTATIONS;round++) {
            int launchers=0,hard=0;
            for(int i=0;i<count;i++) {
                const int w=pvpEvolutionWeapon(round*count+i,seed,count);
                launchers+=WEAPONS[w].kind==2;hard+=pvpEvolutionHardStage(w);
                if(i<2||i==count-1)shaped&=!pvpEvolutionHardStage(w);
                if(i+1<count)shaped&=!(pvpEvolutionHardStage(w)&&pvpEvolutionHardStage(pvpEvolutionWeapon(round*count+i+1,seed,count)));
            }
            shaped&=launchers<=count/10&&hard<=(count+2)/3;
        }
        shaped&=pvpEvolutionWeapon(count-1,seed,count)!=pvpEvolutionWeapon(count,seed,count);
        shaped&=pvpEvolutionStageCount(count)==2*count+1;
    }
    check("shaped rotations never open, cluster or close on hard guns and cap launchers",shaped);
    check("ten-gun short race is a valid host choice",pvpEvolutionGunCount(10)==10&&pvpEvolutionStageCount(10)==21&&pvpEvolutionGunCount(15)==20);
    check("random baskets cover the full registered firearm roster",available.size()==WEAPON_COUNT-1);
    bool shotgunCurve=true;
    for(int w:{(int)W_SPAS,(int)W_THUNDER,(int)W_COACH}) {
        shotgunCurve&=pvpEvolutionDamageMultiplier(w,0)==5&&pvpEvolutionDamageMultiplier(w,6)==5&&
            std::fabs(pvpEvolutionDamageMultiplier(w,9)-3)<.0001f&&pvpEvolutionDamageMultiplier(w,12)==1&&pvpEvolutionDamageMultiplier(w,50)==1;
        float previous=5;
        for(int n=0;n<=120;n++){const float value=pvpEvolutionDamageMultiplier(w,n*.1f);shotgunCurve&=value<=previous+.00001f;previous=value;}
    }
    check("all three shotguns get five-times close damage with a smooth bounded six-to-twelve-meter taper",shotgunCurve);
    check("only the actual M320 receives the launcher multiplier",pvpEvolutionDamageMultiplier(W_M320,200)==3&&pvpEvolutionDamageMultiplier(W_RPG,1)==1&&pvpEvolutionDamageMultiplier(W_ATLAS,1)==1);
    PvpEvolutionRun burstBudget;
    const bool burst3=pvpEvolutionAcceptBurst(burstBudget,1,1)&&pvpEvolutionAcceptBurst(burstBudget,1,1)&&pvpEvolutionAcceptBurst(burstBudget,1,1);
    check("host accepts a bunched three-round burst and rejects an impossible fourth report",burst3&&!pvpEvolutionAcceptBurst(burstBudget,1,1));
    check("host burst budget refills at real cadence and resets on a new life",pvpEvolutionAcceptBurst(burstBudget,1,1.14f)&&!pvpEvolutionAcceptBurst(burstBudget,1,1.14f)&&pvpEvolutionAcceptBurst(burstBudget,2,1.14f));
    check("stage validation rejects out-of-bounds progression",!pvpEvolutionValidStage(-1)&&!pvpEvolutionValidStage(PVP_EVOLUTION_MAX_STAGES));
    PvpRules r;r.protectTime=2;r.respawnDelay=2;
    for(int i=0;i<10;i++){PvpSpawn s;s.pos={float(i*8-36),0,float(i%2?20:-20)};r.ffa.push_back(s);r.fallback.push_back(s);r.team[i%2].push_back(s);}
    PvpMatch m;m.addPlayer(1,0,"RACER");m.addPlayer(2,0,"SAME BLUE");m.start(r,PVP_EVOLUTION);
    const auto firstSeed=m.evolutionSeed;
    std::set<int> remixed;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++)remixed.insert(m.evolutionWeapon(stage));
    check("shared remix selects two randomized rotations with a katana finale",
          firstSeed>0&&remixed.size()>=21&&remixed.size()<=41&&m.evolutionWeapon(0)!=W_KATANA&&m.evolutionWeapon(PVP_EVOLUTION_STAGES-1)==W_KATANA);
    auto los=[](const Vec3&,const Vec3&){return false;};
    m.spawnNow(1,los);m.spawnNow(2,los);m.t=3;
    check("Evolution treats same-colored players as enemies and uses individual rules",!m.teamMode()&&m.canDamage(1,2)&&m.timeLeft==0);
    auto wrong=m.kill(1,2,false,W_KATANA);
    check("an unearned katana cannot kill or advance a rifle stage",!wrong.valid&&m.find(2)->alive&&m.find(1)->score==0);
    bool steps=true,duplicates=true,wire=true;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++) {
        const int weapon=m.evolutionWeapon(stage);
        auto result=m.kill(1,2,stage%2!=0,weapon);
        steps &= result.valid&&result.credited&&m.find(1)->score==stage+1&&m.find(1)->kills==stage+1&&
                 m.find(1)->evolutionStage==std::min(stage+1,PVP_EVOLUTION_STAGES-1);
        auto repeat=m.kill(1,2,false,weapon);
        duplicates &= !repeat.valid&&m.find(1)->score==stage+1;
        auto snap=m.snapshot();snap.seq=stage+1;PvpSnapshot decoded;
        wire &= pvpDecodeState(pvpEncodeState(snap).c_str(),decoded);
        PvpMatch mirror;mirror.active=true;mirror.rules=&r;mirror.apply(decoded);
        wire &= mirror.find(1)&&mirror.find(1)->evolutionStage==m.find(1)->evolutionStage&&mirror.find(1)->score==stage+1&&
                mirror.evolutionSeed==m.evolutionSeed&&mirror.evolutionWeapon(stage)==weapon&&
                mirror.find(1)->evolution.event==m.find(1)->evolution.event;
        if(stage+1<PVP_EVOLUTION_STAGES){steps&=!m.over;m.spawnNow(2,los);m.t+=3;}
    }
    check("all valid weapon kills progress once and only final katana wins",steps&&m.over&&m.winnerPlayer==1&&m.winnerTeam==-1);
    check("replayed deaths never skip weapon stages",duplicates);
    check("every weapon promotion and final result survive full snapshot encoding",wire);
    check("Evolution kill streaks cannot grant combat rewards",m.ms.pls.empty()&&!m.ms.useStreak(m,1,STK_SENTRY,{},0));
    auto summary=m.summary();check("end card identifies the individual winner",summary.headline=="RACER WINS"&&summary.rows[0].id==1&&summary.rows[0].team==-1);
    m.start(r,PVP_EVOLUTION);m.spawnNow(1,los);m.spawnNow(2,los);m.t=3;
    check("rematch replaces the shared weapon remix seed",m.evolutionSeed!=firstSeed&&m.evolutionSeed>0);
    check("rematch preserves chosen identity but resets all previous kills and stages",m.find(1)->name=="RACER"&&m.find(1)->team==0&&m.find(1)->kills==0&&m.find(1)->deaths==0&&m.find(1)->score==0&&m.find(1)->evolutionStage==0);
    const int previousGun=m.evolutionWeapon(0);m.kill(1,2,false,previousGun);m.spawnNow(2,los);m.t+=3;
    m.kill(1,1,false,-1);const int retainedStage=m.find(1)->evolutionStage;
    check("suicide demotes one stage instead of buying a free reposition",retainedStage==0&&m.find(1)->score==0&&m.find(1)->deaths==1);
    m.tick(1.99f,los);check("Evolution retains the two-second death delay",!m.find(1)->alive);
    m.tick(.02f,los);check("respawn keeps the earned weapon stage",m.find(1)->alive&&m.find(1)->evolutionStage==retainedStage);
    const int scoreBefore=m.find(1)->score;
    check("late previous-weapon projectiles cannot advance a promoted player",!m.kill(1,2,false,previousGun).valid&&m.find(1)->score==scoreBefore&&m.find(2)->alive);
    auto bad=m.snapshot();bad.pl[0].evolutionStage=PVP_EVOLUTION_STAGES;PvpSnapshot decoded;
    check("malformed stage in the network snapshot is rejected",!pvpDecodeState(pvpEncodeState(bad).c_str(),decoded));

    PvpMatch race;
    for(int id=1;id<=3;id++)race.addPlayer(id,0,"RACER "+std::to_string(id));
    auto ready=[&](){race.start(r,PVP_EVOLUTION);for(int id=1;id<=3;id++)race.spawnNow(id,los);race.t=23;};
    auto frag=[&](int killer,int victim){return race.kill(killer,victim,false,race.evolutionWeapon(race.find(killer)->evolutionStage));};
    ready();race.find(1)->health=40;race.find(1)->armor=17;
    frag(1,2);
    check("valid promotion restores 25 health without adding armor or skipping a stage",
          race.find(1)->health==65&&race.find(1)->armor==17&&race.find(1)->evolutionStage==1&&
          race.find(1)->evolution.heal==25&&race.find(1)->evolution.event==1&&race.find(1)->evolution.combo==1);
    const auto event=race.find(1)->evolution.event;
    check("replayed death cannot grant a second health reward or combo event",
          !frag(1,2).valid&&race.find(1)->health==65&&race.find(1)->evolution.event==event);
    race.spawnNow(2,los);race.t+=3;frag(1,2);
    check("two timely weapon kills build the same-life combo",race.find(1)->evolution.combo==2&&race.find(1)->evolution.event==2);
    race.tick(10.01f,los);
    check("combo expires on match time without further kills",race.find(1)->evolution.combo==0&&race.find(1)->evolution.comboUntil==0);
    ready();race.find(1)->health=90;frag(1,2);
    check("promotion health is capped and reports only the amount actually restored",race.find(1)->health==100&&race.find(1)->evolution.heal==10);

    ready();race.find(1)->evolutionStage=1;race.find(2)->evolutionStage=3;race.find(1)->health=40;
    check("a unique vulnerable racer two or more stages in becomes the bounty leader",race.evolutionLeader()==2&&race.evolutionPulseActive());
    frag(1,2);
    check("defeating the pre-kill leader restores 50 total health and still promotes exactly once",
          race.find(1)->health==90&&race.find(1)->evolutionStage==2&&race.find(1)->evolution.heal==50&&
          (race.find(1)->evolution.flags&PVP_EVO_BOUNTY)!=0&&race.find(1)->evolution.event==1);
    check("a dead leader is never exposed on the bounty pulse",race.evolutionLeader()==-1&&!race.evolutionPulseActive());
    ready();race.find(1)->evolutionStage=race.find(2)->evolutionStage=3;
    check("tied leaders are not arbitrarily singled out",race.evolutionLeader()==-1&&!race.evolutionPulseActive());
    race.find(2)->evolutionStage=4;race.find(2)->protectUntil=race.t+2;
    check("spawn protection suppresses the leading player's bounty reveal",race.evolutionLeader()==-1);
    race.find(2)->protectUntil=0;
    race.t=9.99f;bool pulse=!race.evolutionPulseActive();race.t=10;pulse&=race.evolutionPulseActive();
    race.t=11.99f;pulse&=race.evolutionPulseActive();race.t=12;pulse&=!race.evolutionPulseActive();
    race.over=true;pulse&=!race.evolutionPulseActive();
    check("leader radar pulse lasts only the final two seconds of each twelve-second cycle",pulse);

    ready();
    check("ordinary rifle stages have no Katana warning drone",!pvpEvolutionKatanaMarked(race,*race.find(1)));
    race.find(1)->evolutionStage=PVP_EVOLUTION_STAGES-1;race.t=24;
    check("a living final-stage racer is continuously marked outside bounty pulse time",
          pvpEvolutionKatanaMarked(race,*race.find(1))&&!race.evolutionPulseActive());
    race.find(1)->protectUntil=race.t+2;
    race.find(2)->evolutionStage=PVP_EVOLUTION_STAGES-1;
    check("all tied finalists remain marked including a protected respawn",
          race.evolutionLeader()==-1&&pvpEvolutionKatanaMarked(race,*race.find(1))&&pvpEvolutionKatanaMarked(race,*race.find(2)));
    race.find(1)->protectUntil=0;frag(3,1);
    check("authoritative death removes only the fallen finalist's warning drone",
          !pvpEvolutionKatanaMarked(race,*race.find(1))&&pvpEvolutionKatanaMarked(race,*race.find(2)));
    race.spawnNow(1,los);
    check("normal respawn restores the earned Katana warning immediately during protection",
          race.isProtected(1)&&pvpEvolutionKatanaMarked(race,*race.find(1)));
    auto finalist=*race.find(1);
    finalist.health=0;bool invalid=!pvpEvolutionKatanaMarked(race,finalist);
    finalist=*race.find(1);finalist.life=0;invalid&=!pvpEvolutionKatanaMarked(race,finalist);
    finalist=*race.find(1);finalist.present=false;invalid&=!pvpEvolutionKatanaMarked(race,finalist);
    finalist=*race.find(1);finalist.evolutionStage=PVP_EVOLUTION_STAGES;invalid&=!pvpEvolutionKatanaMarked(race,finalist);
    check("dead-health unspawned absent and invalid-stage actors cannot create ghost beacons",invalid);
    race.removePlayer(2);
    bool departedClear=true;for(const auto& p:race.pl)if(p.id==2)departedClear&=!pvpEvolutionKatanaMarked(race,p);
    check("disconnect cannot retain a marked roster entry",departedClear);
    race.addPlayer(2,0,"RETURNING RACER");
    race.over=true;bool ended=!pvpEvolutionKatanaMarked(race,*race.find(1));race.over=false;race.active=false;
    check("victory and inactive match state suppress all finalist beacons",ended&&!pvpEvolutionKatanaMarked(race,*race.find(1)));
    ready();
    check("rematch clears final-stage warning state with the earned weapon ladder",!pvpEvolutionKatanaMarked(race,*race.find(1)));
    race.find(1)->evolutionStage=PVP_EVOLUTION_STAGES-1;
    bool otherModes=true;for(int mode=0;mode<PVP_COUNT;mode++)if(mode!=PVP_EVOLUTION){race.mode=mode;otherModes&=!pvpEvolutionKatanaMarked(race,*race.find(1));}
    check("Katana possession in every other PvP mode never creates an Evolution beacon",otherModes);

    ready();bool comeback=true;
    for(int loss=1;loss<=3;loss++) {
        comeback&=frag(2,1).credited&&race.find(1)->evolution.deathsAtStage==loss&&race.find(1)->evolution.combo==0&&race.evolutionReloadScale(1)==1;
        race.spawnNow(1,los);race.t+=3;
        comeback&=std::fabs(race.evolutionReloadScale(1)-(loss==3?.8f:1.f))<.001f&&race.find(1)->evolutionStage==0;
    }
    check("three enemy deaths at the same stage grant a bounded reload boost after respawn",comeback);
    frag(1,2);
    check("the earned promotion clears comeback assistance immediately",race.find(1)->evolutionStage==1&&race.find(1)->evolution.deathsAtStage==0&&race.evolutionReloadScale(1)==1);
    ready();race.kill(1,1,false,-1);race.spawnNow(1,los);race.t+=3;race.kill(-1,1,false,-1);
    check("suicide and world deaths cannot farm comeback reload assistance",race.find(1)->evolution.deathsAtStage==0);
    ready();race.find(1)->alive=false;race.find(1)->health=0;race.find(1)->protectUntil=0;
    frag(1,2);
    check("a valid delayed projectile may advance a dead owner but never heals or resurrects them",
          race.find(1)->evolutionStage==1&&!race.find(1)->alive&&race.find(1)->health==0&&race.find(1)->evolution.heal==0);

    ready();race.find(1)->health=40;frag(1,2);
    auto valid=race.snapshot();valid.seq=55;
    bool malformed=true;
    auto rejects=[&](PvpSnapshot state){PvpSnapshot untouched;untouched.epoch=7654321;return !pvpDecodeState(pvpEncodeState(state).c_str(),untouched)&&untouched.epoch==7654321;};
    auto corrupt=valid;corrupt.evolutionSeed=0;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.deathsAtStage=4;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.combo=15;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.event=-1;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.flags=8;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.heal=60;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.eventAt=-1;malformed&=rejects(corrupt);
    corrupt=valid;corrupt.pl[0].evolution.comboUntil=valid.t+11;malformed&=rejects(corrupt);
    std::string packet=pvpEncodeState(valid);auto extension=packet.find(" EV ");
    if(extension!=std::string::npos) {
        auto seedEnd=packet.find(' ',extension+4);
        for(const char* seed:{"-1","4294967296","0"}) {
            const std::string forged=packet.substr(0,extension+4)+seed+packet.substr(seedEnd);
            PvpSnapshot unchanged;unchanged.epoch=7654321;
            malformed&=!pvpDecodeState(forged.c_str(),unchanged)&&unchanged.epoch==7654321;
        }
        malformed&=!pvpDecodeState(packet.substr(0,extension).c_str(),decoded);
    } else malformed=false;
    check("malformed remix and reward extensions are rejected atomically",malformed);
    PvpMatch mirrored;mirrored.active=true;mirrored.rules=&r;
    auto initial=valid;initial.epoch=40;initial.seq=1;initial.pl[0].life=5;mirrored.apply(initial);
    PvpMatch spawnFirst;spawnFirst.addPlayer(1,0,"SPAWN FIRST");spawnFirst.start(r,PVP_EVOLUTION);
    spawnFirst.epoch=40;spawnFirst.evolutionSeed=0;spawnFirst.find(1)->life=5;spawnFirst.apply(initial);
    check("a client whose spawn grant arrives first can still adopt the host's initial remix",
          spawnFirst.evolutionSeed==initial.evolutionSeed&&spawnFirst.find(1)->life==5&&spawnFirst.find(1)->evolutionStage==1);
    auto rewind=initial;rewind.seq=1000;rewind.evolutionSeed=initial.evolutionSeed==1?2:1;rewind.t+=5;
    mirrored.apply(rewind);
    check("an established round refuses a different seed even in a higher-sequence state",
          mirrored.evolutionSeed==initial.evolutionSeed&&mirrored.t==initial.t&&mirrored.find(1)->evolutionStage==1&&mirrored.find(1)->evolution.event==1);
    rewind=initial;rewind.seq=1001;rewind.pl[0].life=4;rewind.pl[0].evolutionStage=2;rewind.pl[0].evolution.event=2;rewind.pl[0].score=2;
    mirrored.apply(rewind);
    check("higher-sequence state from an older life cannot overwrite current promotion or rewards",
          mirrored.find(1)->life==5&&mirrored.find(1)->evolutionStage==1&&mirrored.find(1)->evolution.event==1&&mirrored.find(1)->score==1);
    rewind=initial;rewind.seq=1002;rewind.pl[0].evolutionStage=0;rewind.pl[0].evolution.event=2;rewind.pl[0].score=0;mirrored.apply(rewind);
    bool noRollback=mirrored.find(1)->evolutionStage==1&&mirrored.find(1)->evolution.event==1&&mirrored.find(1)->score==1;
    rewind=initial;rewind.seq=1003;rewind.pl[0].evolutionStage=2;rewind.pl[0].evolution.event=0;rewind.pl[0].score=2;mirrored.apply(rewind);
    noRollback&=mirrored.find(1)->evolutionStage==1&&mirrored.find(1)->evolution.event==1&&mirrored.find(1)->score==1;
    check("stage or reward rollback never overwrites a newer same-round racer",noRollback);
    auto progress=initial;progress.seq=1004;progress.pl[0].evolutionStage=2;progress.pl[0].evolution.event=2;progress.pl[0].score=2;mirrored.apply(progress);
    check("valid same-life progression still adopts after stale state was rejected",mirrored.find(1)->evolutionStage==2&&mirrored.find(1)->evolution.event==2&&mirrored.find(1)->score==2);
    progress.epoch=41;progress.evolutionSeed=pvpEvolutionNextSeed(initial.evolutionSeed);progress.t=0;
    for(auto& racer:progress.pl){racer.life=1;racer.evolutionStage=racer.kills=racer.deaths=racer.score=0;racer.evolution={};}
    mirrored.start(r,PVP_EVOLUTION);mirrored.apply(progress);
    check("new round can legitimately replace the ladder and reset all earned progress",
          mirrored.epoch==41&&mirrored.evolutionSeed==progress.evolutionSeed&&mirrored.find(1)->evolutionStage==0&&mirrored.find(1)->evolution.event==0&&mirrored.find(1)->life==1);
    PvpMatch crowded;
    for(int id=1;id<=NET_MAX_PLAYERS;id++)crowded.addPlayer(id,id%2,"NETWORK RACER");
    crowded.start(r,PVP_EVOLUTION);crowded.t=36000;
    for(auto& racer:crowded.pl) {
        racer.life=1001;racer.kills=racer.score=racer.evolutionStage=PVP_EVOLUTION_STAGES-1;racer.deaths=1000;
        racer.evolution.event=racer.evolution.combo=PVP_EVOLUTION_STAGES;racer.evolution.deathsAtStage=3;
        racer.evolution.flags=PVP_EVO_BOUNTY|PVP_EVO_FINAL;racer.evolution.comboUntil=crowded.t+10;racer.evolution.eventAt=crowded.t;racer.evolution.heal=50;
    }
    auto crowdedSnapshot=crowded.snapshot();crowdedSnapshot.seq=100000;
    const std::string crowdedPacket=pvpEncodeState(crowdedSnapshot);
    check("full eight-player remix snapshot fits the real UDP receive budget with long-match counters",
          crowdedPacket.size()<1000&&pvpDecodeState(crowdedPacket.c_str(),decoded)&&decoded.pl.size()==NET_MAX_PLAYERS);
    race.start(r,PVP_FFA);for(int id=1;id<=3;id++)race.spawnNow(id,los);race.t=23;race.find(1)->health=40;
    race.kill(1,2,false,W_M4);
    check("ordinary FFA receives no Evolution healing combo reload or bounty behavior",
          race.find(1)->health==40&&race.find(1)->evolution.event==0&&race.find(2)->evolution.deathsAtStage==0&&
          race.evolutionReloadScale(1)==1&&race.evolutionLeader()==-1&&!race.evolutionPulseActive());

    // Melee demotion, suicide demotion, snowball and comeback-gap rules.
    ready();race.find(1)->evolutionStage=5;race.find(1)->score=5;race.find(1)->health=40;
    race.find(2)->evolutionStage=7;race.find(2)->score=7;race.find(2)->evolution.deathsAtStage=2;
    auto bash=race.kill(1,2,false,PVP_EVOLUTION_MELEE_WEAPON);
    check("gun-bash kill demotes the victim one stage and never advances or heals the attacker",
          bash.valid&&bash.credited&&bash.killerScore==0&&race.find(2)->evolutionStage==6&&race.find(2)->score==6&&
          race.find(2)->evolution.deathsAtStage==0&&race.find(1)->evolutionStage==5&&race.find(1)->health==40&&
          race.find(1)->evolution.event==0&&race.find(1)->kills==1);
    ready();race.find(2)->evolutionStage=PVP_EVOLUTION_STAGES-1;race.find(2)->score=PVP_EVOLUTION_STAGES-1;
    race.kill(1,2,false,PVP_EVOLUTION_MELEE_WEAPON);
    check("bashing the finalist strips the katana back to the last gun",
          race.find(2)->evolutionStage==PVP_EVOLUTION_STAGES-2&&!race.over);
    ready();race.find(1)->evolutionStage=PVP_EVOLUTION_STAGES-1;
    check("a finalist cannot bash instead of winning with the katana",
          !race.kill(1,2,false,PVP_EVOLUTION_MELEE_WEAPON).valid&&race.find(2)->alive);
    ready();race.kill(1,2,false,PVP_EVOLUTION_MELEE_WEAPON);
    check("melee demotion floors at the first gun",race.find(2)->evolutionStage==0&&race.find(2)->score==0);
    ready();race.find(1)->evolutionStage=PVP_EVOLUTION_STAGES-1;race.find(1)->score=PVP_EVOLUTION_STAGES-1;
    race.kill(-1,1,false,-1);
    check("a finalist fall or suicide sheds the katana mark by demoting",
          race.find(1)->evolutionStage==PVP_EVOLUTION_STAGES-2&&race.find(1)->evolution.deathsAtStage==0);
    ready();race.find(1)->evolutionStage=8;race.find(2)->evolutionStage=4;race.find(3)->evolutionStage=5;
    race.find(1)->health=40;frag(1,2);
    check("a leader three or more stages clear heals only 10 per promotion",
          race.find(1)->evolutionStage==9&&race.find(1)->health==50&&race.find(1)->evolution.heal==10);
    ready();race.find(1)->evolutionStage=7;race.find(2)->evolutionStage=4;race.find(3)->evolutionStage=5;
    race.find(1)->health=40;frag(1,2);
    check("a leader inside three stages keeps the ordinary 25-health momentum",
          race.find(1)->health==65&&race.find(1)->evolution.heal==25);
    ready();race.find(2)->evolutionStage=6;race.find(1)->evolution.deathsAtStage=2;
    const bool gapHelp=race.evolutionReloadScale(1)==.8f;
    race.find(2)->evolutionStage=4;
    check("a racer five stages behind earns comeback reload after two deaths, not three",
          gapHelp&&race.evolutionReloadScale(1)==1.f);
    // Demotion snapshots: adopted on the respawn life, rejected same-life.
    ready();race.find(1)->evolutionStage=6;race.find(1)->score=6;race.find(1)->life=3;
    auto demoted=race.snapshot();demoted.seq=900;demoted.pl[0].evolutionStage=5;demoted.pl[0].score=5;demoted.pl[0].life=4;
    PvpMatch demotionMirror;demotionMirror.active=true;demotionMirror.rules=&r;
    auto beforeDemotion=race.snapshot();beforeDemotion.seq=899;
    demotionMirror.apply(beforeDemotion);demotionMirror.apply(demoted);
    check("a demoted stage is adopted with the respawn life",
          demotionMirror.find(1)->evolutionStage==5&&demotionMirror.find(1)->score==5&&demotionMirror.find(1)->life==4);
    auto staleDemotion=demoted;staleDemotion.seq=901;staleDemotion.pl[0].evolutionStage=4;staleDemotion.pl[0].score=4;
    demotionMirror.apply(staleDemotion);
    check("a same-life stage rollback is still rejected as stale",
          demotionMirror.find(1)->evolutionStage==5);
    // Unsafe respawns get the extra protected second; safe ones do not.
    ready();
    for(auto& p:race.pl){p.pos={0,0,0};}
    auto alwaysLos=[](const Vec3&,const Vec3&){return true;};
    race.spawnNow(1,alwaysLos);
    const float unsafeProtect=race.find(1)->protectUntil-race.t;
    race.spawnNow(1,los);
    const float safeProtect=race.find(1)->protectUntil-race.t;
    check("an Evolution respawn with no safe candidate gets three protected seconds",
          std::fabs(unsafeProtect-3.f)<.001f&&std::fabs(safeProtect-2.f)<.001f);
    // The 10-gun short race survives snapshot encoding like the longer ones.
    PvpMatch shortRace;shortRace.evolutionGunsPerRotation=10;
    shortRace.addPlayer(1,0,"SHORT A");shortRace.addPlayer(2,0,"SHORT B");
    shortRace.start(r,PVP_EVOLUTION);
    PvpSnapshot shortDecoded;
    matchset::Config shortConfig;shortConfig.evolutionGunsPerRotation=10;shortConfig.clamp();
    matchset::Config invalidConfig;invalidConfig.evolutionGunsPerRotation=15;invalidConfig.clamp();
    check("match settings keep the 10-gun choice and reject in-between sizes",
          shortConfig.evolutionGunsPerRotation==10&&invalidConfig.evolutionGunsPerRotation==20);
    check("ten-gun short race runs 21 stages and round-trips the wire",
          shortRace.evolutionStageCount()==21&&shortRace.evolutionWeapon(20)==W_KATANA&&
          pvpDecodeState(pvpEncodeState(shortRace.snapshot()).c_str(),shortDecoded)&&
          shortDecoded.evolutionGunsPerRotation==10);

    struct Restore {prog::Profile p=prog::g_prof;bool dirty=prog::g_profDirty,ro=prog::g_profReadOnly;Settings s=g_set;decltype(g_upgLocal) upgrades=g_upgLocal;~Restore(){g_upgLocal=upgrades;prog::g_prof=p;prog::g_profDirty=dirty;prog::g_profReadOnly=ro;g_set=s;}} restore;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const auto* map=mapDefByKey("foundry");
    if(map) {
        g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.playerName="RESET HOST";
        bool hosted=g.net.host(0,false,map->id,g.playerName.c_str());
        check("reset fixture starts a real host session",hosted);
        if(hosted) {
            g.netKills=98;g.netDeaths=87;g.kills=76;g.headshots=65;g.score=54;g.hfx.stats.shotsFired=43;g.hfx.stats.shotsHit=32;
            g.net.pushLocal(0,0,0,0,0,100,true,0,98,87);g.net.setLocalStats(65,43,32,54);
            for(auto& p:g.net.players()){p.kills=98;p.deaths=87;p.headshots=65;p.shots=43;p.hits=32;p.score=54;}
            const int career=prog::g_prof.kills;
            bool started=g.pvpStart(PVP_EVOLUTION);const auto* lp=g.pvpm.find(g.net.myId());
            bool peersClean=true;for(const auto& p:g.net.players())peersClean&=p.kills==0&&p.deaths==0&&p.shots==0&&p.hits==0&&p.headshots==0&&p.score==0;
            check("new match clears local, network, and match kill/stat counters",started&&peersClean&&lp&&lp->kills==0&&lp->shots==0&&g.netKills==0&&g.netDeaths==0&&g.kills==0&&g.headshots==0&&g.score==0&&g.hfx.stats.shotsFired==0);
            g.net.update(0);peersClean=true;for(const auto& p:g.net.players())peersClean&=p.kills==0&&p.deaths==0;
            check("network's cached pre-round kills do not reappear on its next tick",peersClean&&prog::g_prof.kills==career);
            unsigned fixtureSeed=1;while(pvpEvolutionWeapon(0,fixtureSeed)!=W_M4)++fixtureSeed;
            g.pvpm.evolutionSeed=fixtureSeed;g.pvpEvolutionSyncLoadout();
            auto& victim=g.pvpm.addPlayer(99,0,"TARGET");victim.protectUntil=0;victim.life=1;
            const int shooter=g.net.myId();
            bool rejected=!g.pvpDamage(shooter,99,100,false,{},W_KATANA)&&!g.pvpDamage(shooter,99,100,false,{},-1);
            check("wrong weapon and unattributed hits are rejected before health mutation",rejected&&victim.health==100&&victim.alive&&g.pvpm.find(shooter)->score==0);
            const int assigned=g.pvpm.evolutionWeapon(0);
            const float expectedHealth=100-5*pvpEvolutionDamageMultiplier(assigned,length(victim.pos));
            check("assigned firearm damage reaches authoritative health",g.pvpDamage(shooter,99,5,false,{},assigned)&&std::fabs(victim.health-expectedHealth)<.001f);
            // Gun-bash damage is host-clamped and dealing it ends the
            // attacker's own spawn protection at once.
            victim.health=100;victim.armor=0;victim.evolutionStage=3;victim.score=3;
            g.pvpm.find(shooter)->protectUntil=g.pvpm.t+2;
            const bool bashed=g.pvpDamage(shooter,99,500,false,{},PVP_EVOLUTION_MELEE_WEAPON);
            check("host gun-bash clamps to 55 and ends attacker spawn protection",
                  bashed&&std::fabs(victim.health-45)<.001f&&!g.pvpm.isProtected(shooter));
            const bool bashKill=g.pvpDamage(shooter,99,55,false,{},PVP_EVOLUTION_MELEE_WEAPON);
            check("host gun-bash kill demotes without advancing the attacker",
                  bashKill&&!victim.alive&&victim.evolutionStage==2&&g.pvpm.find(shooter)->evolutionStage==0);
            victim.health=expectedHealth;victim.alive=true;
            victim.regenPerk=PERK_REGEN;victim.perkLife=1;victim.lastDamage=6;
            g.pvpTickVitals(.1f);
            check("Evolution uses ordinary regeneration even if a peer reports a perk",std::fabs(victim.health-(expectedHealth+1.6f))<.001f);
            g.pvpStop();g.net.leave();
        }
    } else check("registered PvP map exists for lifecycle verification",false);
    check("real Evolution input, loadout, drone and inventory regressions",runPvpEvolutionGameTests(testGame)==0);
    logLine("[evolutiontest] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
