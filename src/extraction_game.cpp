#include "game.h"
#include "mapdef.h"
#include "models.h"
#include "extraction_animation.h"
#include "extraction_assets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

int extractionMapId(){const MapDef* d=mapDefByKey("blackwater");return d?d->id:0;}
namespace {
// An exposed-core window is a genuine interruption, including a charge that is
// already moving. Keeping the old attack alive made the recovery cue misleading.
void interruptExtractionAttack(Enemy& e,float recovery) {
    e.atkT=e.tele=e.chargeT=0;
    e.chargeHit=false;e.vel=Vec3();
    e.exRecover=std::max(e.exRecover,recovery);e.exRecoverMax=e.exRecover;e.atkKind=0;
    e.atkCd=std::max(e.atkCd,recovery+.35f);
}
}
std::vector<ExtractParticipant> Game::extractionTeam() {
    std::vector<ExtractParticipant> team;
    if(!serverEnabled())team.push_back({net.active()?net.myId():1,player.pos,extractionActive(extractionLocalId()),state==ST_PLAY && keys['E'] && !wpnMenuOpen && !upg.open && !gunshipOperator(extractionLocalId())&&!antiAirHandsBusy()});
    if(net.active())for(auto& p:net.players())if(!p.local)team.push_back({p.id,{p.x,p.y,p.z},extractionActive(p.id),p.id>=0&&p.id<32&&exUseLease[p.id]>0&&!gunshipOperator(p.id)&&!antiAirOperator(p.id)});
    return team;
}
void Game::extractionStart() {
    static int run=1;run=std::max(run+1,(int)(GetTickCount()&0x3fffffff));
    ex.reset(net.active()&&!net.isHost()?1:run);
    if(net.active()&&!net.isHost())ex.epoch=0;
    exReceived=!(net.active()&&!net.isHost());exRewarded=false;
    exSeenStage=-1;exBudget=0;exHazardId=1;exHazardSeq=0;exJoined=0;exLootSeen=0;
    exSpawnT=exSyncT=exInputT=exAmbienceT=exRotorT=exEndT=0;
    for(float& t:exUseLease)t=0;for(float& t:exFlashLease)t=0;
    exHazards.clear();enemies.clear();pickups.clear();pendingSpawns.clear();
    exDirector.reset();exCombat.reset();exEffects.reset();
    matchWon=matchOver=false;gunsUpgraded=false;gunUpgradeTier=0;
    wave=0;toSpawn=0;bannerTimer=0;hostilesEnabled=true;reviveEnabled=true;
    extractionAmmoReset();
    extractionLifeReset();
    grenades=2;player.armor=25;flashOn=true;flashLevel=1;
    addFeed("BLACKWATER / HOLD E TO INTERACT / F FLASHLIGHT / F TO REVIVE NEAR A TEAMMATE",{.65f,.83f,.79f});
}
void Game::extractionGrant(unsigned mask) {
    unsigned gained=mask & ~exLootSeen;exLootSeen=mask;
    for(int i=0;i<10;i++)if(gained&(1u<<i)) {
        int kind=EX_CACHES[i].kind;
        // Medical lockers are finite inventory supplies owned by extraction_life.cpp.
        if(kind==3 && player.health>0) {grenades=std::min(5,grenades+1);}
        addFeed(std::string("TEAM CACHE / ")+EX_CACHES[i].name,Vec3(.75f,.86f,.48f));
        audio.play(SND_PICKUP,.5f);
    }
}
void Game::extractionSpawn(int kind,const Vec3& at) {
    if(kind<0||kind>=XC_COUNT||enemies.size()>=72)return;
    Vec3 p=at;if(nav.ready() && !nav.nearestFree(at,p,18))return;
    if(circleBlocked(p.x,p.z,p.y,.42f,1.8f,STEP_HEIGHT))return;
    Enemy e;e.creature=kind;e.netId=nextEnemyNetId++;e.pos=p;e.lastSeen=p;e.stuckRef=p;
    const auto& def=EX_CREATURES[kind];
    e.scale=def.scale;e.speed=def.speed;e.health=e.maxHealth=def.hp*extractionHpScale(ex.participants,kind>=XC_WARDEN)*(.85f+.15f*(int)difficulty);
    e.exArmor=(kind==XC_BRUTE||kind==XC_WARDEN||kind==XC_HARROW)?e.maxHealth*.20f:0;
    e.seed=hashf(e.netId)*10;e.atkCd=1.8f;e.groanT=2+hashf(e.netId+31)*6;
    e.yaw=std::atan2(p.x-player.pos.x,p.z-player.pos.z);e.animInit=true;e.animPos=p;
    enemies.push_back(e);
    if(kind>=XC_WARDEN){ex.bossId=e.netId;ex.bossStarted=true;audio.play(SND_BOSS_ROAR,.85f,0,.65f);}
}
void Game::extractionHazard(const Vec3& at,float radius,float damage,float delay,float life,int kind) {
    if(exHazards.size()>=12)return;
    Vec3 origin=at+Vec3(0,.04f,0);
    // Radial boss patterns may land in a wall. A ray starting inside a solid
    // cannot establish cover, so such origins must never become damage sources.
    if(circleBlocked(origin.x,origin.z,origin.y,.12f,1.1f,0))return;
    ExtractHazard h;h.id=exHazardId++;h.pos=origin;h.radius=radius;h.damage=damage;h.delay=delay;h.life=life;h.kind=kind;exHazards.push_back(h);
    exSyncT=0;
}
void Game::extractionHitTeam(const Vec3& at,float radius,float dmg,bool los) {
    float mul=extractionDamageScale(ex.participants)*(.75f+.25f*(int)difficulty);
    auto hit=[&](const Vec3& p){return length(p-at)<radius && (!los||lineOfSight(at+Vec3(0,1,0),p+Vec3(0,1,0)));};
    if(player.health>0&&hit(player.pos))damagePlayer(dmg*mul,at);
    if(net.active()&&net.isHost())for(auto& p:net.players())if(!p.local&&p.alive&&hit({p.x,p.y,p.z}))net.damageClient(p.id,dmg*mul,at.x,at.z);
}
void Game::extractionDamage(Enemy& e,float dmg,bool head,const Vec3& hit,int weapon) {
    if(!e.alive||ex.result||!std::isfinite(dmg)||dmg<=0)return;
    if(net.active()&&!net.isHost()) {bool power=hfx.srcTag&&std::string(hfx.srcTag)=="KATANA POWER";net.hitBot(e.netId,power?220.f:dmg,head,power,weapon);e.hitFlash=.12f;addImpact(hit,normalize(hit-cameraPos()),true,dmg,head);return;}
    bool shellBroke=false;
    if(e.exArmor>0 && e.exRecover<=0) {
        e.exArmor=std::max(0.f,e.exArmor-dmg*(head?.9f:.55f));dmg*=head?.55f:.25f;
        if(e.exArmor<=0){shellBroke=true;interruptExtractionAttack(e,3.5f);addFeed("SHELL BROKEN / CORE EXPOSED",{1,.62f,.24f});}
    }
    e.health=std::max(0.f,e.health-dmg);e.hitFlash=.15f;e.hearT=8;
    addImpact(hit,normalize(hit-cameraPos()),true,dmg,head);
    bool dead=e.health<=0;
    hudFxEnemyHit(e,dmg,head,hit,dead,creditKill);
    if(creditKill&&!dead){if(shellBroke)hudFxArmorBreak();else if(e.exArmor>0)hudFxArmorHit();}
    if(!dead) {audio.playAt(SND_ENEMY_PAIN,e.pos,cameraPos(),cameraRight(),.35f,.55f+e.creature*.04f);return;}
    e.alive=false;e.deathTime=0;e.tele=0;e.chargeT=0;ex.slain++;
    kills++;if(head)headshots++;if(creditKill){netKills++;score+=hudFxKillScore(head);}
    if(e.creature>=XC_WARDEN) {
        ex.bosses++;ex.bossDefeated=true;exSyncT=0;
        // Finite per-operator ammunition is granted by the campaign ledger.
        addFeed("CONTAINMENT CLEARED / OPERATE THE TERMINAL",{.4f,.95f,.7f});
    }
    audio.playAt(SND_ENEMY_DEATH,e.pos,cameraPos(),cameraRight(),.6f,.48f+e.creature*.025f);
}

void Game::extractionUpdate(float dt) {
    if(gameMode!=MODE_EXTRACTION)return;dt=std::min(dt,.1f);
    int beforeStage=exSeenStage,beforeResult=ex.result;unsigned beforeLoot=ex.lootMask;
    bool authority=!net.active()||net.isHost();
    if(demo && authority && exSeenStage<0) {
        // Opt-in native gameplay regression fixture. It uses normal deployment,
        // clocks, AI and damage; only placement and player input are scripted.
        if(!shotPath.empty())if(const char* probe=getenv("MW4_EX_COMBAT_PROBE")) {
            player.pos={0,0,25};player.yaw=player.pitch=0;flashOn=false;
            std::string scenario=probe;int kind=scenario=="ranged"?XC_SPITTER:scenario=="slam"?XC_WARDEN:XC_BRUTE;
            extractionSpawn(kind,player.pos+Vec3(0,0,kind==XC_SPITTER?-12.f:kind==XC_WARDEN?-6.f:-1.8f));
            if(kind==XC_WARDEN&&!enemies.empty()){enemies.back().atkKind=2;enemies.back().atkCd=5.3f;}
            logLine("[combat-probe] start kind=%d health=%.1f spawnShield=%.2f",kind,player.health,spawnShield);
        }
        if(!shotPath.empty())if(const char* preview=getenv("MW4_EX_MODEL_PREVIEW")) {
            int kind=0;float angle=0,distance=6;sscanf(preview,"%d,%f,%f",&kind,&angle,&distance);
            kind=clampInt(kind,0,XC_COUNT-1);distance=clampf(distance,2.5f,15.f);
            player.pos={0,0,25};player.yaw=0;player.pitch=kind>=XC_WARDEN?.08f:-.10f;
            enemies.clear();extractionSpawn(kind,player.pos+Vec3(0,0,-distance));
            if(!enemies.empty()){auto& e=enemies.back();e.passive=true;e.yaw=PI+deg2rad(angle);}
            logLine("[model-preview] kind=%d angle=%.1f distance=%.1f",kind,angle,distance);
        }
        if(!shotPath.empty()&&getenv("MW4_EX_ASSIST_PROBE")) {
            ex.stage=3;exSeenStage=3;ex.stageTime=20;ex.bossStarted=true;exSpawnT=999;exBudget=0;
            player.pos={0,0,-132};player.yaw=0;player.pitch=-.12f;curWeapon=W_MP7;
            ex.lootMask=1023;ex.caches=10;exAmmo.used=8;
            for(int w=0;w<MODERN_WEAPON_COUNT;w++){weapons[w].mag=weapons[w].reserve=0;exAmmo.accounts[1].granted[w]=exAmmo.rules.weapon[w].budget;}
            logLine("[assist-probe] all ordinary caches and ammunition exhausted; actual emergency director enabled");
        }
        if(!shotPath.empty()&&getenv("MW4_EX_DIRECTOR_PROBE")) {
            ex.stage=1;ex.stageTime=20;player.pos={0,0,-35};player.yaw=0;player.pitch=-.08f;
        }
        // Native render fixture uses the same operator rig and rescue pose controls.
        if(const char* preview=getenv("MW4_EX_AID_PREVIEW")) {
            int mode=atoi(preview);
            if(mode==1){spawnShield=0;extractionLifeDamage(extractionLocalId(),1000,player.pos);}
            else {
                for(int i=0;i<4;i++){Enemy e;e.operatorId=i;e.operatorWeapon=W_SPECTRE+i;e.pos=player.pos+Vec3((i-1.5f)*2.2f,0,-5);e.yaw=PI;e.passive=true;e.rescuePose=i==0?.35f:i==1?.75f:i==2?1.f:0;e.rescueHelp=i==3?1.f:0;e.animCrouch=e.rescueHelp;enemies.push_back(e);}
            }
        }
        if(const char* p=getenv("MW4_EX_SCENE")) {ex.stage=clampInt(atoi(p),0,8);player.pos=ex.objective()+Vec3(0,0,15);ex.timer=ex.stage==7?12:45;}
        if(getenv("MW4_EX_ROSTER"))for(int i=0;i<XC_COUNT;i++){size_t n=enemies.size();extractionSpawn(i,{(i-4)*4.f,0,player.pos.z-13});if(enemies.size()>n)enemies.back().passive=true;}
        if(!shotPath.empty())if(const char* p=getenv("MW4_EX_RESULT")) {
            ex.result=clampInt(atoi(p),1,2);ex.reason=ex.result==1?0:2;
            ex.elapsed=843;ex.bosses=3;ex.slain=67;ex.caches=6;ex.intel=2;ex.boarded=ex.result==1?1:0;
            logLine("[extraction] staged result-screen capture, result=%d",ex.result);
        }
    }
    if(demo&&!shotPath.empty()&&getenv("MW4_EX_COMBAT_PROBE")&&frameNo%60==0)
        logLine("[combat-probe] time=%.2f health=%.1f armor=%.1f spawnShield=%.2f lifeShield=%.2f status=%d",exLife.clock,player.health,player.armor,spawnShield,exLife.slots[extractionLocalId()].shield,exLife.slots[extractionLocalId()].status);
    if(demo&&authority&&!shotPath.empty())if(const char* probe=getenv("MW4_EX_AMMO_PROBE")) {
        // Visit the five real supply lockers through normal interaction. No
        // rounds are injected: the host loot ledger must grant usable ammunition.
        const int lockers[]={0,3,4,8,9};
        ex.stage=exSeenStage=6;exBudget=0;exSpawnT=999;ex.stageTime=20;
        keys['E']=frameNo<100;
        if(frameNo<100)player.pos=EX_CACHES[lockers[frameNo/20]].pos+Vec3(0,0,1.8f);
        if(frameNo==101){int w=clampInt(atoi(probe),0,MODERN_WEAPON_COUNT-1);switchWeapon(w);}
        if(frameNo==125)startReload();
        if(frameNo==220){int before=weapons[curWeapon].mag;tryFire();logLine("[ammo-probe] weapon=%s fire mag=%d->%d reserve=%d",WEAPONS[curWeapon].name,before,weapons[curWeapon].mag,weapons[curWeapon].reserve);}
        if(frameNo==100)for(int w=0;w<MODERN_WEAPON_COUNT;w++)logLine("[ammo-probe] collected weapon=%s mag=%d reserve=%d",WEAPONS[w].name,weapons[w].mag,weapons[w].reserve);
    }
    if(demo&&authority&&!shotPath.empty()&&getenv("MW4_EX_ASSIST_PROBE")) {
        if(frameNo>=160&&frameNo<175)for(const auto& supply:exAmmo.supplies)if(supply.active&&supply.emergency){player.pos=supply.pos+Vec3(0,0,1.5f);keys['E']=true;break;}
        if(frameNo==175)keys['E']=false;
        if(frameNo==180)startReload();
        if(frameNo==240){int before=weapons[curWeapon].mag;tryFire();logLine("[assist-probe] weapon=%s actual collected supply reload/fire magazine=%d->%d reserve=%d",WEAPONS[curWeapon].name,before,weapons[curWeapon].mag,weapons[curWeapon].reserve);}
    }
    if(demo&&!shotPath.empty()&&getenv("MW4_EX_MODEL_PREVIEW"))if(const char* pose=getenv("MW4_EX_MODEL_POSE"))for(auto& e:enemies) {
        std::string p=pose;
        if(p=="walk"){e.animSpd=2;e.walkPhase=gameTime*3.7f;}
        else if(p.rfind("attack",0)==0){e.exWindup=EX_CREATURES[e.creature].windup;e.tele=std::fmod(gameTime,2.f)/2.f;e.atkT=e.exWindup*(1-e.tele);e.atkKind=p.size()>7?clampInt(atoi(p.c_str()+7),1,6):1;}
        else if(p=="exposed")e.exRecover=2;
        else if(p=="dead"){e.alive=false;e.deathTime=std::min(gameTime,6.f);}
    }
    if(!authority) {
        if(net.status()==NET_FAILED){ex.fail(3);}
        for(auto& line:net.evExtraction) {
            if(line.rfind("XR ",0)==0) {
                ExtractionState next=ex;
                if(!extractionDecode(line.c_str(),next))continue;
                bool fresh=!exReceived||next.epoch!=ex.epoch;
                if(fresh) {
                    int loadout=exAmmo.primary;resetGame();
                    progSpawnApply(); // Restore sights/cosmetics before the campaign ledger issues ammunition.
                    curWeapon=loadout;extractionStart();exReceived=true;exHazardSeq=0;
                    exLootSeen=next.lootMask; // joining does not duplicate already claimed caches
                    int checkpoint=std::max(0,std::min(6,next.stage)-1);
                    player.pos=next.stage==0?spawnPoints[(net.myId()-1)%9]:EX_CHAPTERS[checkpoint].terminal+Vec3(0,0,5);
                    playerSpawn=player.pos;state=ST_PLAY;spawnShield=5;
                }
                ex=next;extractionGrant(ex.lootMask);
            } else if(line.rfind("XV ",0)==0||line.rfind("XM ",0)==0)extractionLifeLine(line);
            else if(line.rfind("XG ",0)==0||line.rfind("XC ",0)==0||line.rfind("XS ",0)==0)extractionAmmoLine(line);
            else if(line.rfind("XE ",0)==0||line.rfind("XP ",0)==0)extractionCombatLine(line);
            else extractionHazardsDecode(line.c_str(),ex.epoch,exHazardSeq,exHazards);
        }
        net.evExtraction.clear();
        extractionLifeUpdate(dt);
        extractionAmmoUpdate(dt);
        extractionCombatUpdate(dt);
        exInputT-=dt;if(exInputT<=0) {
            bool use=state==ST_PLAY&&keys['E']&&!wpnMenuOpen&&!upg.open&&!gunshipOperator(extractionLocalId())&&!antiAirHandsBusy();
            int flags=(use?1:0)+(flashOn&&player.health>0?2:0);net.sendModeInput("MI X "+std::to_string(ex.epoch)+" "+std::to_string(flags));exInputT=.12f;
        }
    } else if(!ex.result) {
        for(float& t:exUseLease)t=std::max(0.f,t-dt);for(float& t:exFlashLease)t=std::max(0.f,t-dt);
        for(auto& in:net.evModeIn){int run,on;if(sscanf(in.line.c_str(),"MI X %d %d",&run,&on)==2&&run==ex.epoch&&in.player>0&&in.player<32&&on>=0&&on<=3){exUseLease[in.player]=(on&1)?.45f:0;exFlashLease[in.player]=(on&2)?.45f:0;}}
        extractionLifeUpdate(dt);
        extractionAmmoUpdate(dt);
        net.evModeIn.clear();
        auto team=extractionTeam();
        for(auto& p:team)if(p.alive&&p.use)for(int i=0;i<10;i++) {
            if(ex.lootMask&(1u<<i) || EX_CACHES[i].kind==1)continue;
            if(length(p.pos-EX_CACHES[i].pos)<3 && p.pos.z>=ex.gate() && lineOfSight(p.pos+Vec3(0,1,0),EX_CACHES[i].pos+Vec3(0,1,0))) {
                ex.lootMask|=1u<<i;ex.caches++;if(EX_CACHES[i].kind==2)ex.intel++;
                exSyncT=0; // once-only side-room pressure is owned by the encounter director
            }
        }
        extractionGrant(ex.lootMask);
        bool down=false;for(auto& s:exLife.slots)if(s.present&&s.status==XL_DOWN)down=true;
        if(down)ex.wipe=-20; // wait for every authoritative deadline, including a solo downing
        // Mission terminals use the same solid-cover rule as caches. Aim above
        // the console itself so its own collider cannot block a valid operator.
        for(auto& p:team)if(p.use&&ex.stage<7&&length(p.pos-ex.objective())<3.2f)
            p.use=lineOfSight(p.pos+Vec3(0,1.5f,0),ex.objective()+Vec3(0,1.5f,0));
        if(!team.empty())ex.tick(dt,team);
        if(!down&&!team.empty()&&std::none_of(team.begin(),team.end(),[](const ExtractParticipant& p){return p.alive;}))ex.fail(1);
        float front=player.pos.z;for(auto& p:team)if(p.alive)front=std::min(front,p.pos.z);
        if(ex.stage>=3&&ex.stage<=5&&!ex.bossStarted&&front<EX_CHAPTERS[ex.stage].terminal.z+21)extractionSpawn(EX_CHAPTERS[ex.stage].boss,{0,0,EX_CHAPTERS[ex.stage].terminal.z-5});
        extractionDirectorUpdate(dt,team);
        extractionCombatUpdate(dt);
        for(auto& h:exHazards) {
            if(h.delay>0){h.delay=std::max(0.f,h.delay-dt);if(h.delay>0)continue;}
            h.life=std::max(0.f,h.life-dt);h.tick-=dt;
            if(h.tick<=0){
                extractionHitTeam(h.pos,h.radius,h.damage,true);
                if(h.kind==1){extractionAttackEvent(EX_FX_ERUPTION,h.pos,h.radius,XC_CHOIR,1.2f);h.tick=999;h.life=std::min(h.life,.65f);}
                else h.tick=1;
            }
        }
        exHazards.erase(std::remove_if(exHazards.begin(),exHazards.end(),[](const ExtractHazard& h){return h.life<=0;}),exHazards.end());
    }
    if(exSeenStage!=ex.stage) {
        exSeenStage=ex.stage;exSpawnT=2;
        // The director maintains finite per-sector reserves and quiet windows.
        // The dedicated radio subtitle panel carries this message once at a
        // readable size; do not duplicate it in the compact combat feed.
        audio.play(SND_UI,.45f,0,.65f);
        logLine("[extraction] epoch=%d stage=%d players=%d",ex.epoch,ex.stage,ex.participants);
    }
    // The containment fields are physical limits for the local player. A client
    // cannot advance an objective by walking ahead; the host validates its stage.
    if(exReceived&&!ex.result && player.pos.z<ex.gate()+.65f){player.pos.z=ex.gate()+.65f;player.vel.z=std::max(0.f,player.vel.z);}
    bossHp=bossMaxHp=0;bossName.clear();
    for(auto& e:enemies)if(e.alive&&e.creature>=XC_WARDEN){bossHp=e.health;bossMaxHp=e.maxHealth;bossName=std::string(EX_CREATURES[e.creature].name)+" / PHASE "+std::to_string(e.exPhase+1)+(e.exRecover>0?" / CORE EXPOSED":"");break;}
    if(authority&&net.active()) {
        exSyncT-=dt;bool joined=exJoined!=net.peersJoinedCount();exJoined=net.peersJoinedCount();
        if(exSyncT<=0||joined){ex.seq++;bool critical=joined || ex.stage!=beforeStage || ex.result!=beforeResult || ex.lootMask!=beforeLoot || ex.seq%4==0;net.sendExtraction(extractionEncode(ex),critical);net.sendExtraction(extractionHazardsEncode(ex.epoch,ex.seq,exHazards),false);exSyncT=.25f;}
    }
    if(ex.result) {
        if(authority)extractionCombatUpdate(dt);
        matchOver=true;matchWon=ex.result==1;exEndT+=dt;
        if(!exRewarded){exRewarded=true;if(matchWon)score+=2000+ex.intel*500+ex.caches*100;captureMouse(false);logLine("[extraction] result=%d reason=%d bosses=%d kills=%d caches=%d elapsed=%.1f",ex.result,ex.reason,ex.bosses,ex.slain,ex.caches,ex.elapsed);}
        return;
    }
    // Continuous, crossfaded ambience is owned by the music director. Avoid
    // stacking periodic full-length drones over the same recorded bed.
    if(ex.stage>=7 && (ex.stage==8||ex.timer<18)) {exRotorT-=dt;if(exRotorT<=0){audio.playAt(SND_EX_ROTORS,{0,8,-326},cameraPos(),cameraRight(),.6f,1.f);exRotorT=.95f;}}
}

void Game::extractionEnemies(float dt) {
    dt=std::min(dt,.1f);bool authority=!net.active()||net.isHost();auto team=extractionTeam();
    std::vector<Vec3> summons;
    for(auto& e:enemies) {
        if(e.creature<0)continue;
        e.hitFlash=std::max(0.f,e.hitFlash-dt);
        if(!e.alive){e.deathTime+=dt;continue;}
        if(ex.result || (demo && e.passive))continue;
        Vec3 old=e.pos;float oldPhase=e.walkPhase;
        if(!authority){
            e.atkT=e.tele;
            e.groanT-=dt;if(e.groanT<=0){audio.playAt(e.creature>=XC_WARDEN?SND_BOSS_ROAR:SND_EX_STALKER,e.pos,cameraPos(),cameraRight(),.45f,.6f);e.groanT=7+hashf(e.netId)*4;}
            float dist=length(e.pos-e.animPos);e.walkPhase+=std::min(dist,.8f)*3.7f;e.animSpd=dist/std::max(.001f,dt);e.animPos=e.pos;continue;}
        const auto& def=EX_CREATURES[e.creature];
        const ExtractParticipant* target=nullptr;float nearest=1e9f;
        for(auto& p:team)if(p.alive){float d=length2(p.pos-e.pos);if(d<nearest){nearest=d;target=&p;}}
        if(!target)continue;
        float dist=std::sqrt(nearest);Vec3 to=target->pos-e.pos;to.y=0;Vec3 dir=normalize(to);
        bool los=lineOfSight(e.pos+Vec3(0,1,0),target->pos+Vec3(0,1,0));
        e.targetId=target->id;
        Vec3 facing=e.chargeT>0?e.chargeDir:e.atkT>0?e.atkAim-e.pos:dir;
        facing.y=0;if(length2(facing)>.0001f)e.yaw=std::atan2(-facing.x,-facing.z);
        int phase=e.health<e.maxHealth*.33f?2:(e.health<e.maxHealth*.66f?1:0);
        if(phase>e.exPhase&&e.creature>=XC_WARDEN){e.exPhase=phase;interruptExtractionAttack(e,2);extractionAttackEvent(EX_FX_PHASE,e.pos,3,e.creature,1.5f);summons.push_back(e.pos+Vec3(6,0,5));}
        e.exRecover=std::max(0.f,e.exRecover-dt);e.atkCd-=dt;e.groanT-=dt;
        if(e.groanT<=0&&dist<45){audio.playAt(e.creature==XC_SPITTER?SND_SPITTER:e.creature==XC_CHOIR||e.creature==XC_SIREN?SND_EX_CHOIR:e.creature>=XC_WARDEN?SND_BOSS_ROAR:SND_EX_STALKER,e.pos,cameraPos(),cameraRight(),.5f,.45f+.07f*e.creature);e.groanT=5+hashf(e.netId+(int)ex.elapsed)*6;}
        if(e.blindT>0)interruptExtractionAttack(e,.25f);
        if(e.chargeT>0) {
            const float chargeStep=std::min(dt,e.chargeT);
            e.chargeT=std::max(0.f,e.chargeT-chargeStep);Vec3 before=e.pos;
            moveCircle(e.pos,.45f*e.scale,e.chargeDir*(e.creature==XC_HARROW?15.f:12.f)*chargeStep,1.8f*e.scale);
            if(length(e.pos-before)<chargeStep*2)e.chargeT=0;
            // The rush hits the body corridor, not an invisible five-metre
            // sphere around a boss. A clear lateral dodge must actually work.
            const float radius=.70f*e.scale+.35f;
            if(!e.chargeHit)for(auto& p:team)if(p.alive&&length(p.pos-e.pos)<radius){extractionHitTeam(e.pos,radius,def.damage);e.chargeHit=true;extractionAttackEvent(EX_FX_CHARGE,e.pos,radius,e.creature,1.4f);break;}
            if(e.chargeT<=0){e.exRecover=e.exRecoverMax=2.8f;if(!e.chargeHit)extractionAttackEvent(EX_FX_CHARGE,e.pos,radius,e.creature,1.4f);}
        } else if(e.atkT>0) {
            e.atkT=std::max(0.f,e.atkT-dt);e.tele=1-e.atkT/std::max(.1f,e.exWindup);
            if(e.atkT<=0) {
                e.tele=0;e.exRecover=e.exRecoverMax=e.creature>=XC_WARDEN?2.2f:.65f;e.atkCd=def.cooldown*(1-e.exPhase*.13f);
                if(e.atkKind==2||e.atkKind==6){e.chargeDir=normalize(e.atkAim-e.pos);e.chargeDir.y=0;e.chargeT=.85f;e.chargeHit=false;}
                else if(e.atkKind==3){extractionLaunchToxic(e);}
                else if(e.atkKind==4){summons.push_back(e.pos+Vec3(3,0,4));e.rageT=5;extractionAttackEvent(EX_FX_SCREAM,e.pos,4,e.creature,.8f);}
                else if(e.atkKind==5){extractionHitTeam(e.pos,8+e.exPhase,def.damage);extractionAttackEvent(EX_FX_SLAM,e.pos,8+e.exPhase,e.creature,1.8f);for(int j=0;j<3+e.exPhase;j++){float a=j*2.4f+e.seed;extractionHazard(e.atkAim+Vec3(std::cos(a)*4,0,std::sin(a)*4),2.6f,18,1.4f,5,1);}}
                else {
                    // A locked telegraph is an aim region, not the attack origin.
                    // Recheck the creature's reach and solid cover at impact so
                    // dodging behind a wall or away from its body avoids the hit.
                    float damage=def.damage*extractionDamageScale(ex.participants)*(.75f+.25f*(int)difficulty);
                    bool connected=false;
                    for(const auto& p:team)if(p.alive&&length(p.pos-e.atkAim)<2.f&&canMelee(e.pos,e.scale,p.pos,1.45f*e.scale+.35f)) {
                        extractionLifeDamage(p.id,damage,e.pos);
                        connected=true;
                    }
                    if(connected)extractionAttackEvent(EX_FX_MELEE,e.pos+dir*(.8f*e.scale)+Vec3(0,.65f*e.scale,0),1.45f*e.scale+.35f,e.creature,e.creature==XC_BRUTE?1.3f:.7f);
                }
            }
        } else if(e.exRecover<=0) {
            bool lit=flashOn;Vec3 beam=cameraForward(),eye=cameraPos();
            if(net.active()&&target->id!=net.myId()) {NetPlayer* p=net.findById(target->id);lit=target->id<32&&exFlashLease[target->id]>0;if(p){beam={-std::sin(p->yaw)*std::cos(p->pitch),std::sin(p->pitch),-std::cos(p->yaw)*std::cos(p->pitch)};eye={p->x,p->y+1.65f,p->z};}}
            bool exposed=e.creature==XC_STALKER&&lit&&dist<12&&dot(beam,normalize(e.pos+Vec3(0,.7f,0)-eye))>.85f&&los;
            float range=e.creature==XC_LURKER?9:e.creature==XC_SPITTER?22:e.creature==XC_SIREN?19:e.creature>=XC_WARDEN?18:1.45f*e.scale+.35f;
            bool ambush=e.creature==XC_LURKER&&!e.alerted&&dist>10&&e.hearT<=0;
            if(!ambush)e.alerted=true;
            if(!ambush&&!exposed&&los&&dist<range&&e.atkCd<=0) {
                e.atkKind=e.creature==XC_LURKER?6:e.creature==XC_SPITTER?3:e.creature==XC_SIREN?4:e.creature==XC_CHOIR?5:e.creature==XC_HARROW?((e.atkKind==2||e.atkKind==6)?5:(e.exPhase==2?6:2)):e.creature==XC_WARDEN?(e.atkKind==2?5:2):1;
                e.atkAim=target->pos;e.atkT=e.exWindup=def.windup;e.tele=.01f;
                extractionAttackEvent(EX_FX_WINDUP,e.pos,range,e.creature,e.creature>=XC_WARDEN?1.8f:.8f);
            } else if(!ambush) {
                Vec3 goal=target->pos;
                if(los || e.hearT>0)e.lastSeen=target->pos;
                if(e.creature==XC_HUNTER && !los) {goal=e.lastSeen;if(length(goal-e.pos)<3)goal+=Vec3(std::sin(ex.elapsed*.3f)*8,0,std::cos(ex.elapsed*.3f)*8);}
                e.hearT=std::max(0.f,e.hearT-dt);
                if(exposed)goal=e.pos-dir*7;
                else if(e.creature==XC_STALKER&&dist>7)goal+=Vec3(-dir.z,0,dir.x)*(e.netId%2?5.f:-5.f);
                else if(e.creature==XC_SPITTER&&dist<9)goal=e.pos-dir*6;
                // Large bosses need room for their authored forward slam pose.
                // Stopping at a soldier's distance lets their chest engulf the
                // camera while merely waiting for the next attack cooldown.
                float standOff=e.creature>=XC_WARDEN?e.scale*1.7f:e.creature==XC_BRUTE?1.7f:1.3f;
                if(dist>standOff+.2f||exposed)aiMoveTo(e,goal,def.speed*(1+e.exPhase*.10f),dt,standOff);
            }
        }
        e.pos.z=std::max(e.pos.z,ex.gate()+1);
        settleOnGround(e.pos,.38f,dt);
        float moved=length(e.pos-old);e.walkPhase=oldPhase+moved*3.7f;e.animSpd=moved/std::max(.001f,dt);e.animPos=e.pos;
        if((int)(e.walkPhase/PI)!=(int)((e.walkPhase-moved*3.7f)/PI)&&dist<25)audio.playAt(SND_ENEMY_STEP,e.pos,cameraPos(),cameraRight(),e.creature>=XC_WARDEN?.7f:.20f,e.creature>=XC_WARDEN?.45f:.8f);
    }
    // Never mutate the vector while its creatures are being simulated.
    int living=0;for(const auto& pl:team)living+=pl.alive;
    for(const auto& p:summons)if(exBudget>0&&aliveEnemies()<extractionActiveCap(ex.stage,living)){
        Vec3 at=p;
        if(nav.ready()&&(!nav.nearestFree(p,at,6)||length(at-p)>3.5f))continue;
        if(at.z<ex.gate()+2||circleBlocked(at.x,at.z,at.y,.42f,1.8f,STEP_HEIGHT))continue;
        bool safe=true;const ExtractParticipant* target=nullptr;float closest=1e9f;
        for(const auto& pl:team)if(pl.alive){float d=length(pl.pos-at);if(d<5)safe=false;if(d<closest){closest=d;target=&pl;}}
        for(const auto& other:enemies)if(other.alive&&length(other.pos-at)<2.2f)safe=false;
        std::vector<Vec3> route;
        if(!safe||!target||(nav.ready()&&(!nav.findPath(at,target->pos,route)||nav.lastPathPartial())))continue;
        size_t before=enemies.size();extractionSpawn(XC_STALKER,at);
        // A caller cannot bypass the finite sector reserve by being kept alive.
        if(enemies.size()>before){exBudget--;exDirector.spawned++;}
    }
    for(auto& e:enemies)if(e.creature>=0)extractionAnimate(e,dt);
    enemies.erase(std::remove_if(enemies.begin(),enemies.end(),[](const Enemy& e){return !e.alive&&e.deathTime>9;}),enemies.end());
}
