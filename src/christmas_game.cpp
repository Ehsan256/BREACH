#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

std::vector<std::string> christmasPackets(const ChristmasState& s){
    const auto body=christmasEncode(s);std::vector<std::string> out;
    const int count=int((body.size()+799)/800);
    if(body.size()>14000||count<1||count>18)return out;
    for(int i=0;i<count;++i)out.push_back("CX "+std::to_string(s.epoch)+" "+std::to_string(s.seq)+" "+std::to_string(i)+" "+std::to_string(count)+" "+body.substr(i*800,800));
    return out;
}
bool ChristmasAssembly::accept(const std::string& line,int currentEpoch,std::string& completed){
    completed.clear();if(line.size()>900)return false;
    std::istringstream in(line);std::string tag;int ep,n,part,count;
    if(!(in>>tag>>ep>>n>>part>>count)||tag!="CX"||ep!=currentEpoch||n<=0||n>10000000||count<1||count>18||part<0||part>=count)return false;
    char separator=0;in.get(separator);if(separator!=' ')return false;std::string payload;std::getline(in,payload);
    if(payload.empty()||payload.size()>800)return false;
    if(epoch==ep&&n<seq)return false;
    if(epoch!=ep||n>seq){epoch=ep;seq=n;total=count;pieces.assign(count,{});age=0;}
    if(total!=count||pieces.size()!=size_t(count))return false;
    if(!pieces[part].empty()&&pieces[part]!=payload)return false;
    pieces[part]=payload;
    for(const auto& piece:pieces)if(piece.empty())return false;
    for(const auto& piece:pieces)completed+=piece;
    return completed.size()<=14000;
}
namespace {
bool isBot(const std::vector<matchset::BotSlot>& roster,int id){return std::any_of(roster.begin(),roster.end(),[&](const auto& b){return b.id==id;});}
bool snowPile(const Vec3& pos){for(const auto& pile:christmasSnowPiles())if(length(pos-pile)<3.2f)return true;return false;}
}
bool Game::christmasOn()const{return pvpOn()&&pvpm.mode==PVP_CHRISTMAS;}
bool Game::christmasSanta(int id)const{return christmasOn()&&christmas.isSanta(id<0?pvpLocalId():id);}
bool Game::christmasCanFire(int id)const{
    // A joining client cannot trace against an incomplete building baseline.
    // The host remains authoritative for every remote player's attacks.
    return (!net.active()||net.isHost()||christmasStructures.ready)&&christmasSanta(id)&&christmas.fighting()&&christmas.santaFreeze<=0&&!pvpm.over;
}
void Game::christmasReset(){christmas=ChristmasState();christmasRt=ChristmasRuntime();}

bool Game::christmasRequest(int sender,const std::string& line){
    if(christmasCombatRequest(sender,line))return true;
    if(line.rfind("MI CS ",0)!=0)return false;
    if(!christmasOn()||(net.active()&&!net.isHost()))return true;
    std::istringstream in(line);std::string mi,cs,extra;int ep,life,stage,request,kind;Vec3 direction;
    if(!(in>>mi>>cs>>ep>>life>>stage>>request>>kind>>direction.x>>direction.y>>direction.z)||in>>extra||ep!=pvpm.epoch||stage!=christmas.stageSerial)return true;
    const auto* cp=christmas.find(sender);const auto* body=pvpm.find(sender);
    if(!cp||!body||!cp->connected||cp->life!=life||body->life!=life||!body->alive||!christmas.alive(sender)||request<=cp->lastRequest||request>10000000)return true;
    if(christmas.isSanta(sender)){
        if(kind==7&&christmas.throwDog(sender,request,direction)){
            christmasRt.throwAnim=.45f;audio.playAt(SND_WHIZ,cp->pos,cameraPos(),cameraRight(),.5f);
        }
        if(auto* current=christmas.find(sender))current->lastRequest=std::max(current->lastRequest,request);
        return true;
    }
    auto los=[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);};
    if(kind==0&&cp->cookieGun==0)christmas.throwSnow(sender,request,cp->pos+Vec3(0,1.4f,0),direction,los);
    else if(kind==1&&request>cp->lastRequest&&request<=10000000&&snowPile(cp->pos)){
        if(christmas.refillSnow(sender))christmas.find(sender)->lastRequest=request;
    }
    else if(kind==2||kind==3)christmas.useAbility(sender,request,kind);
    else if(kind==6)christmasHouseInteract(sender,request);
    // A refused click is still consumed: retransmission cannot activate it
    // later after a cooldown, refill, or movement into interaction range.
    if(auto* current=christmas.find(sender))current->lastRequest=std::max(current->lastRequest,request);
    return true;
}
bool Game::christmasRead(const std::string& line){
    if(!christmasOn()||!net.active()||net.isHost())return false;
    std::string complete;
    if(!christmasRt.assembly.accept(line,pvpm.epoch,complete))return false;
    if(!christmasDecode(complete,pvpm.epoch,christmas))return false;
    christmasReconcile();return true;
}
void Game::christmasControls(float dt){
    if(!christmasOn())return;
    thermalEnabled=false;christmasRt.throwAnim=std::max(0.f,christmasRt.throwAnim-dt);
    if(net.active()&&!net.isHost()&&!christmasStructures.ready){christmasRt.refillHold=0;wpnMenuOpen=false;return;}
    if(!net.active()||net.isHost())christmas.pose(pvpLocalId(),player.pos);
    christmasCombatControls(dt);
    const auto* cp=christmas.find(pvpLocalId());if(!cp||christmas.phase!=CHRISTMAS_ACTIVE||christmas.paused||state!=ST_PLAY||cp->status!=CHRISTMAS_ALIVE)return;
    auto submit=[&](int kind){
        const Vec3 direction=cameraForward();char line[180];
        snprintf(line,sizeof line,"MI CS %d %d %d %d %d %.6f %.6f %.6f",pvpm.epoch,cp->life,christmas.stageSerial,++christmasRt.request,kind,direction.x,direction.y,direction.z);
        if(net.active()&&!net.isHost())net.sendModeInput(line);else christmasRequest(pvpLocalId(),line);
    };
    if(christmasSanta()){if(pressed['G']&&christmas.stage==CHRISTMAS_HUNT&&christmas.dogCharges>0)submit(7);return;}
    if(mousePressed[0]&&christmas.stage!=CHRISTMAS_SIEGE&&cp->cookieGun==0&&cp->snowballs>0&&cp->throwReady<=0){submit(0);christmasRt.throwAnim=.45f;audio.play(SND_WHIZ,.45f);}
    if(pressed['E']&&cp->guardCooldown<=0)submit(3);
    if(pressed['F']&&!christmasHousePrompt(cp->id).empty())submit(6);
    if(keys['F']&&snowPile(player.pos)&&length(player.vel)<1.5f){
        christmasRt.refillHold+=dt;
        if(christmasRt.refillHold>=.6f){submit(1);christmasRt.refillHold=0;}
    }else christmasRt.refillHold=0;
    wpnMenuOpen=false;
}
bool Game::christmasMoveLocal(float){
    if(!christmasOn())return false;
    const auto* cp=christmas.find(pvpLocalId());
    const bool awaitingBuildings=net.active()&&!net.isHost()&&!christmasStructures.ready;
    const bool flying=christmasSanta()&&christmas.stage==CHRISTMAS_HUNT;
    const bool stop=awaitingBuildings||!cp||christmas.phase!=CHRISTMAS_ACTIVE||christmas.paused||flying||(christmasSanta()&&christmas.prepLeft>0)||cp->status!=CHRISTMAS_ALIVE;
    if(!stop){player.stamina=1;return false;}
    if(flying)player.pos=net.active()&&!net.isHost()?christmas.renderSleigh:christmas.sleighPos;
    else if(cp)player.pos=cp->pos;
    player.vel={};player.onGround=true;player.walking=player.sprinting=player.crouched=false;
    player.eye=player.eyeTarget=flying?1.25f:1.7f;player.eyeV=0;player.camBob=player.camRoll=0;
    return true;
}

void Game::christmasReconcile(){
    if(!christmasOn()||christmas.epoch!=pvpm.epoch)return;
    // A snapshot can skip retirement and already contain a new admission for
    // the same ID. Never carry the retired record's shot or cooldown cursors
    // into that new record, while preserving ordinary reconnect/life cursors.
    auto retireAbsent=[this](auto& entries){for(auto it=entries.begin();it!=entries.end();){
        const auto* cp=christmas.find(it->first);const auto seen=christmasRt.admissions.find(it->first);
        if(!cp||(seen!=christmasRt.admissions.end()&&seen->second!=cp->admission))it=entries.erase(it);else ++it;
    }};
    retireAbsent(christmasRt.teleports);retireAbsent(christmasRt.shotsSeen);retireAbsent(christmasRt.teleportPending);retireAbsent(christmasRt.teleportMoveSeq);
    retireAbsent(christmasRt.botWaypoint);retireAbsent(christmasRt.botWait);retireAbsent(christmasRt.remoteShotReady);retireAbsent(christmasRt.renderPositions);
    retireAbsent(christmasStructures.shooters);retireAbsent(christmasStructures.requests);retireAbsent(christmasStructures.defenseRequests);retireAbsent(christmasStructures.defenseCooldown);
    retireAbsent(christmasRt.admissions);
    for(const auto& cp:christmas.players)christmasRt.admissions[cp.id]=cp.admission;
    const bool authority=!net.active()||net.isHost();
    pvpm.t=christmas.clock;pvpm.timeLeft=christmas.phaseLeft;
    pvpm.over=christmas.phase==CHRISTMAS_FINISHED;pvpm.winnerPlayer=christmas.winner;pvpm.winnerTeam=-1;
    if(christmasRt.appliedTurn!=christmas.turn){
        christmasRt.appliedTurn=christmas.turn;christmasRt.botWaypoint.clear();christmasRt.botWait.clear();christmasRt.shotsSeen.clear();christmasRt.teleports.clear();christmasRt.teleportPending.clear();christmasRt.teleportMoveSeq.clear();
        for(const auto& cp:christmas.players)christmasRt.shotsSeen[cp.id]=cp.gunShot;
        christmasStructureReset();
        grenadesList.clear();pvpSpawnResend.clear();rpgs.shotRate.clear();
        for(auto& w:weapons){w=WeaponState();}
        for(int w=0;w<WEAPON_COUNT;++w){weapons[w].mag=WEAPONS[w].magSize;weapons[w].reserve=WEAPONS[w].maxReserve;}
        curWeapon=lastWeapon=W_M4;actQueue=ActionQueue();vm.poseValid=false;wpnMenuOpen=false;
        christmasRt.announcement=3;christmasRt.announcementText=christmasSanta()?"YOU ARE SANTA - YOHOHOHO!":
            christmas.stage==CHRISTMAS_HUNT?"RUN TO THE CHRISTMAS HOUSE":christmas.stage==CHRISTMAS_SIEGE?"ARM UP AND DEFEND THE HOUSE":"REACH THE HONEY LAKE";
    }
    if(christmasRt.appliedStage!=christmas.stageSerial){
        christmasRt.appliedStage=christmas.stageSerial;christmasRt.botWaypoint.clear();christmasRt.triggerWait=0;christmasRt.remoteShotReady.clear();
        // Projectiles cannot carry the Hunt's explosive arsenal into a house
        // siege or the pistol-only pursuit. Health and life remain untouched.
        grenadesList.clear();pvpSpawnResend.clear();rpgs.shotRate.clear();
        actQueue=ActionQueue();wpnMenuOpen=false;vm.poseValid=false;
        aiming=adsLatch=false;adsT=scopeFade=0;vm.scoped=false;vm.fovBase=vm.zoomFov=g_set.fov;
        player.recoilPitch=player.recoilYaw=vmKick=0;christmasRt.throwAnim=0;
        if(christmasSanta()&&christmas.stage!=CHRISTMAS_HUNT){
            curWeapon=lastWeapon=christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE;
            weapons[curWeapon]=WeaponState();weapons[curWeapon].mag=WEAPONS[curWeapon].magSize;weapons[curWeapon].reserve=WEAPONS[curWeapon].maxReserve;
        }
    }
    christmasSiegeWorldUpdate(0);
    for(const auto& cp:christmas.players){
        if(cp.id==pvpLocalId())christmasRt.request=std::max(christmasRt.request,cp.lastRequest);
        // Ordinary find() hides absent players. Reuse their retained record so
        // every disconnected snapshot cannot append another invisible body.
        auto record=std::find_if(pvpm.pl.begin(),pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==cp.id;});
        auto* q=record!=pvpm.pl.end()?&*record:nullptr;
        if(!q)q=&pvpm.addPlayer(cp.id,christmas.isSanta(cp.id)?1:0,cp.bot?"BOT "+std::to_string(cp.id-matchset::BOT_ID_BASE+1):"COOKIE");
        if(!q)continue;
        q->connected=cp.connected;q->present=cp.connected;q->team=christmas.isSanta(cp.id)?1:0;
        q->score=cp.score;q->objective=cp.escapes;q->kills=cp.kills;q->deaths=cp.deaths;
        const bool fresh=cp.life>q->life;
        if(fresh){q->life=cp.life;q->health=pvpMaxHealth(cp.id);q->armor=0;q->lastDamage=99;q->vitalSeq=q->hitFeedbackSeq=q->impactSeq=q->impactLife=0;q->impactDamage=0;q->impactHead=false;q->impactSource={};q->protectUntil=pvpm.t+3;q->alive=true;q->respawnAt=-1;}
        if(christmas.isSanta(cp.id)&&!authority&&q->vitalSeq==0)q->health=christmas.santaHealth;
        q->pos=cp.pos;
        if(cp.status==CHRISTMAS_RESPAWNING||cp.status==CHRISTMAS_ELIMINATED){q->alive=false;q->health=0;q->respawnAt=-1;}
        else if(cp.life>0)q->alive=cp.connected;
        if(!cp.connected)q->alive=false;
        if(auto* peer=net.findById(cp.id)){
            if(authority&&peer->team!=q->team)net.setAssignedTeam(cp.id,q->team);else if(!authority)net.applyPvpTeam(cp.id,q->team);
            peer->pvpLife=cp.life;peer->alive=q->alive;peer->health=q->health;
            if((christmas.isSanta(cp.id)&&christmas.stage==CHRISTMAS_HUNT)||fresh){peer->x=peer->rx=cp.pos.x;peer->y=peer->ry=cp.pos.y;peer->z=peer->rz=cp.pos.z;}
        }
        if(cp.id==pvpLocalId()&&cp.life>pvpAppliedLife&&cp.status==CHRISTMAS_ALIVE&&!pvpm.over){
            pvpSpawn={cp.pos,christmas.isSanta(cp.id)?christmas.sleighYaw:PI};pvpGrant=true;pvpGrantLife=cp.life;msPendingLocalRespawn=false;
            respawnPlayer();player.health=q->health;player.armor=0;spawnShield=3;
            grenades=flashGren=smokeGren=0;gunship.charges=0;thermalEnabled=false;
            if(christmas.isSanta(cp.id)&&christmas.stage!=CHRISTMAS_HUNT)curWeapon=lastWeapon=christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE;
        } else if(authority&&fresh&&net.active()&&cp.id!=pvpLocalId()){
            // Late Siege/Kingdom joins receive a life for synchronization,
            // but remain eliminated until the next turn. Never grant that
            // spectator life an independently deliverable live spawn.
            if(cp.connected&&cp.status==CHRISTMAS_ALIVE){
                const auto line=pvpEncodeSpawn(cp.id,{cp.pos,christmas.isSanta(cp.id)?christmas.sleighYaw:PI},3,pvpm.epoch,cp.life);net.sendPvp(line,true);pvpQueueSpawnResend(cp.id,cp.life,line);
            }
            pvpSyncVitals(cp.id);
        }
        if(cp.id==pvpLocalId()&&christmas.isSanta(cp.id)&&christmas.stage==CHRISTMAS_HUNT){
            player.pos=net.active()&&!net.isHost()?christmas.renderSleigh:christmas.sleighPos;player.vel={};
        }
        if(christmasRt.teleports[cp.id]!=cp.teleportSerial){
            christmasRt.teleports[cp.id]=cp.teleportSerial;
            christmasRt.teleportPending[cp.id]=authority&&net.active()&&cp.id!=pvpLocalId()&&!isBot(botRoster,cp.id);
            if(cp.id==pvpLocalId()){player.pos=cp.pos;player.vel={};player.onGround=true;player.yaw=PI;player.pitch=0;player.mantleT=player.slideT=player.rootT=0;}
            if(auto* peer=net.findById(cp.id)){christmasRt.teleportMoveSeq[cp.id]=peer->moveSeq;peer->x=peer->rx=cp.pos.x;peer->y=peer->ry=cp.pos.y;peer->z=peer->rz=cp.pos.z;}
            christmasRt.renderPositions[cp.id]=cp.pos;
        }
        if(cp.id==pvpLocalId()&&cp.status==CHRISTMAS_ELIMINATED&&state!=ST_DEAD)pvpApplyVitals(0,0,false,cp.pos);
        if(isBot(botRoster,cp.id)){
            if(fresh){christmasRt.botWaypoint[cp.id]=0;christmasRt.botWait[cp.id]=0;}
            auto it=std::find_if(enemies.begin(),enemies.end(),[&](const Enemy& e){return e.pvpBotId==cp.id;});
            if(it==enemies.end()){Enemy e;e.pvpBotId=cp.id;e.passive=true;e.operatorId=0;e.operatorWeapon=W_M4;e.netId=99000+cp.id;enemies.push_back(e);it=enemies.end()-1;}
            it->pos=cp.pos;it->alive=q->alive;it->health=q->health;it->maxHealth=pvpMaxHealth(cp.id);it->pvpBotLife=cp.life;it->scale=1;
        }
        auto& rendered=christmasRt.renderPositions[cp.id];
        if(fresh||length2(rendered-cp.pos)>900)rendered=cp.pos;
    }
}

// A bot Santa shoots like the other bots: bursts, pauses, and an aim that has to settle and never becomes certain.
bool ChristmasRuntime::botShotLands(int target,int skill,float distance,float interval){
    const auto& s=botSkillDef(skill);
    if(target!=botTarget){botTarget=target;botSettle=0;}else botSettle+=interval;
    if(botBurst<=0)botBurst=s.burstMin+int(hashf(++botDice*6151u)*(s.burstMax-s.burstMin+.99f));
    botShot=interval+(--botBurst<=0?lerpf(s.pauseMin,s.pauseMax,hashf(++botDice*3571u))*1.6f:0.f);
    const float settled=1-.8f*std::exp(-botSettle/s.settle);
    return hashf(++botDice*7919u)<.62f*s.maxHit*settled*clampf(1.25f-distance/150,.35f,1);
}
void Game::christmasBots(float dt){
    if(christmas.phase!=CHRISTMAS_ACTIVE||christmas.paused||dt<=0)return;
    if(christmas.stage!=CHRISTMAS_HUNT){christmasGroundBots(dt);return;}
    for(auto& cp:christmas.players)if(cp.connected&&isBot(botRoster,cp.id)&&!christmas.isSanta(cp.id)&&cp.status==CHRISTMAS_ALIVE){
        auto& way=christmasRt.botWaypoint[cp.id];auto& wait=christmasRt.botWait[cp.id];
        const auto& route=christmasRoute();const Vec3 target=route[std::min(size_t(way),route.size()-1)];
        if(wait>0){wait-=dt;continue;}
        Vec3 delta=target-cp.pos;delta.y=0;
        if(length(delta)<1.2f&&size_t(way)+1<route.size()){const bool shelter=way>=2&&way<=14&&way%3==2;++way;if(shelter){wait=1.8f;christmas.refillSnow(cp.id);}continue;}
        const Vec3 dir=length2(delta)>.01f?normalize(delta):Vec3();
        if(cp.guardCooldown<=0&&length(christmas.sleighPos-cp.pos)<60&&lineOfSight(christmas.sleighPos,cp.pos+Vec3(0,1,0)))christmas.useAbility(cp.id,cp.lastRequest+1,3);
        Vec3 pos=cp.pos;moveCircle(pos,.36f,dir*std::min(length(delta),7.8f*christmas.moveScale(cp.id)*dt),1.8f);
        if(length2(pos-cp.pos)<.01f*dt*dt){Vec3 side{-dir.z,0,dir.x};if(cp.id%2)side=side*-1;moveCircle(pos,.36f,side*(7.f*dt),1.8f);}
        pos.y=groundHeightAt(pos.x,pos.z,.36f,pos.y,.5f);christmas.pose(cp.id,pos);
        for(auto& e:enemies)if(e.pvpBotId==cp.id){if(length2(dir)>.01f)e.yaw=std::atan2(-dir.x,-dir.z);break;}
        if(cp.throwReady<=0&&cp.snowballs>0&&length(christmas.sleighPos-cp.pos)<60&&christmas.blur<.3f&&int(christmas.clock*3)%7==cp.id%7){
            const Vec3 origin=cp.pos+Vec3(0,1.4f,0);Vec3 aim=christmas.sleighPos+Vec3(0,1,0)+christmas.sleighVel*.35f-origin;aim.y+=3;
            christmas.throwSnow(cp.id,cp.lastRequest+1,origin,normalize(aim),[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
        }
    }
    if(isBot(botRoster,christmas.santaId)&&christmas.santaFreeze<=0){
        christmasRt.botShot-=dt;
        if(christmasRt.botShot<=0){
            christmasRt.botShot=.25f;const ChristmasPlayer* target=nullptr;float closest=160,impactDistance=0;int blockingStructure=-1;
            const Vec3 muzzle=christmas.sleighPos+Vec3(0,1.4f,0);
            for(const auto& cp:christmas.players)if(cp.connected&&!christmas.isSanta(cp.id)&&cp.status==CHRISTMAS_ALIVE&&!christmasHouseContains(cp.pos)){
                const Vec3 aimPoint=cp.pos+Vec3(0,1,0);const float distance=length(aimPoint-muzzle);
                if(distance>=closest)continue;
                const Vec3 direction=normalize(aimPoint-muzzle);float world=distance,structureDistance=distance;Vec3 normal;
                rayBallistic(muzzle,direction,distance,world,normal);
                const int structure=structureRay(muzzle,direction,std::min(distance,world+.003f),structureDistance);
                if(structure<0&&!lineOfSight(muzzle,aimPoint))continue;
                closest=distance;target=&cp;blockingStructure=structure;impactDistance=structure>=0?structureDistance:distance;
            }
            if(target){
                Vec3 aim=normalize(target->pos+Vec3(0,1,0)-muzzle);
                const bool lands=christmasRt.botShotLands(target->id,pvpBotSkill(christmas.santaId),closest,.55f);
                if(!lands&&blockingStructure<0){aim=normalize(aim+Vec3(-aim.z,0,aim.x)*((christmasRt.botDice&1?1.4f:-1.4f)/std::max(4.f,closest)));impactDistance=closest+4;}
                addTracer(muzzle,muzzle+aim*impactDistance);
                for(auto& e:enemies)if(e.pvpBotId==christmas.santaId){e.yaw=std::atan2(-aim.x,-aim.z);e.operatorPitch=std::asin(clampf(aim.y,-1,1));break;}
                audio.playAt(SND_RIFLE,muzzle,cameraPos(),cameraRight(),.65f);
                if(christmas.blur<=0&&christmas.santaFreeze<=0){
                    // The pre-shot first blocker owns this hit. A shot opening
                    // one layer never also hurts the cookie behind that layer.
                    if(blockingStructure>=0){if(structureDamage(blockingStructure,18,muzzle))structureSync(true);}
                    else if(lands)pvpDamage(christmas.santaId,target->id,18,false,muzzle,0);
                }
            }
        }
    }
}
void Game::christmasUpdate(float dt){
    if(!christmasOn()||!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.25f);
    christmasRt.announcement=std::max(0.f,christmasRt.announcement-dt);
    if(net.active()&&!net.isHost()){
        christmas.receivedAge+=dt;
        if(!christmas.paused)for(auto& dog:christmas.dogs){dog.age=std::min(CHRISTMAS_DOG_SECONDS,dog.age+dt);dog.renderPos=lerp(dog.renderPos,dog.pos,1-std::exp(-dt*20));}
        christmas.renderSleigh=lerp(christmas.renderSleigh,christmas.sleighPos+christmas.sleighVel*std::min(.08f,christmas.receivedAge),1-std::exp(-dt*18));
        if(!christmas.paused){christmas.blur=std::max(0.f,christmas.blur-dt);christmas.santaFreeze=std::max(0.f,christmas.santaFreeze-dt);}
        if(christmas.fighting())for(auto& cp:christmas.players){cp.rushLeft=std::max(0.f,cp.rushLeft-dt);cp.rushCooldown=std::max(0.f,cp.rushCooldown-dt);cp.guardLeft=std::max(0.f,cp.guardLeft-dt);cp.guardCooldown=std::max(0.f,cp.guardCooldown-dt);cp.guardPulse=std::max(0.f,cp.guardPulse-dt);if(cp.guardLeft<=0)cp.guardHealth=0;}
        for(const auto& cp:christmas.players)christmasRt.renderPositions[cp.id]=lerp(christmasRt.renderPositions[cp.id],cp.pos,1-std::exp(-dt*16));
        christmasCombatUpdate(dt);christmasSiegeWorldUpdate(dt);
        return;
    }
    if(christmas.epoch!=pvpm.epoch){
        christmas.reset(pvpm.epoch,unsigned(GetTickCount())^unsigned(pvpm.epoch*7919));
        christmas.stageSelection=matchApplied.christmasStageSelection;
    }
    if(!christmas.started){
        int count=std::min(clampInt(pvpBotCount,0,7),matchset::botCap(matchApplied.maxPlayers,msHumanCount()));
        if(!net.active())count=std::max(count,1);
        if(!botRosterCustom&&botRoster.empty())for(int i=0;i<count;++i){matchset::BotSlot b;b.id=matchset::BOT_ID_BASE+i;b.team=0;botRoster.push_back(b);}
        for(const auto& bot:botRoster)if(!pvpm.find(bot.id))pvpm.addPlayer(bot.id,0,"COOKIE "+std::to_string(bot.id-matchset::BOT_ID_BASE+1));
    }
    if(!christmas.started){std::vector<int> roster;for(const auto& p:pvpm.pl)if(p.present&&p.connected)roster.push_back(p.id);
        if(christmas.start(roster))for(auto& p:christmas.players)p.bot=isBot(botRoster,p.id);}
    if(!christmas.started)return;
    for(const auto& p:pvpm.pl){if(p.present&&p.connected)christmas.admit(p.id,p.life,isBot(botRoster,p.id));}
    for(auto& cp:christmas.players){
        const auto* q=pvpm.find(cp.id);const auto* peer=net.findById(cp.id);
        if(cp.id!=pvpLocalId()&&!isBot(botRoster,cp.id)&&(!q||!q->present||!q->connected||(net.active()&&!peer))){christmas.disconnect(cp.id);continue;}
        // Preserve the last authoritative body while the transport proves its
        // retained identity. It can still be hit; stale poses cannot move it.
        if(peer&&peer->disconnected)continue;
        if(!q||cp.life!=q->life||isBot(botRoster,cp.id)||(christmas.isSanta(cp.id)&&christmas.stage==CHRISTMAS_HUNT))continue;
        Vec3 pos=cp.id==pvpLocalId()?player.pos:q->pos;
        if(christmasRt.teleportPending[cp.id]){
            if(!peer||peer->ownerLife!=cp.life||peer->moveSeq==christmasRt.teleportMoveSeq[cp.id]||length2(Vec3(peer->x,peer->y,peer->z)-cp.pos)>64)continue;
            christmasRt.teleportPending[cp.id]=false;
            pos={peer->x,peer->y,peer->z};
        }
        // The normal network owns cookie movement. Mode progress accepts only
        // bounded bodies from the current life, never stale respawn packets.
        if(!peer||peer->ownerLife==cp.life)christmas.pose(cp.id,pos);
    }
    for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();)if(christmasRequest(it->player,it->line))it=net.evModeIn.erase(it);else ++it;
    christmasSiegeWorldUpdate(dt);christmasBots(dt);christmasCombatUpdate(dt);const int event=christmas.event;
    // Host-owned trackers use the same world collision as players.
    // The initial throw falls from the sleigh; grounded dogs steer around cover.
    if(christmas.fighting())for(auto& dog:christmas.dogs){
        const auto* target=christmas.find(dog.target);if(!target||!christmas.alive(dog.target)||target->life!=dog.life)continue;
        const int steps=std::max(1,int(std::ceil(dt/.025f)));const float step=dt/steps;
        for(int i=0;i<steps;++i){
            Vec3 toward=target->pos-dog.pos;toward.y=0;const float distance=length(toward);if(distance>.02f)toward=toward/distance;
            const float floor=groundHeightAt(dog.pos.x,dog.pos.z,.23f,dog.pos.y,.25f);
            if(dog.pos.y>floor+.08f){
                dog.vel.x=lerpf(dog.vel.x,toward.x*24,step*3);dog.vel.z=lerpf(dog.vel.z,toward.z*24,step*3);dog.vel.y=std::max(-60.f,dog.vel.y-38*step);
                const Vec3 delta=dog.vel*step;float hit=length(delta);Vec3 normal;
                if(hit>.001f&&rayBallistic(dog.pos+Vec3(0,.3f,0),delta/hit,hit,hit,normal)){dog.pos+=normalize(delta)*std::max(0.f,hit-.03f);dog.vel={};}
                else dog.pos+=delta;
                const float ground=groundHeightAt(dog.pos.x,dog.pos.z,.23f,dog.pos.y,.3f);if(dog.pos.y<ground){dog.pos.y=ground;dog.vel={};}
            }else{
                dog.pos.y=floor;dog.vel={};Vec3 best=dog.pos;float progress=-1e20f;
                for(float angle:{0.f,.65f,-.65f,1.3f,-1.3f}){Vec3 dir=Mat4::rotationY(angle).transformDir(toward),trial=dog.pos;moveCircle(trial,.23f,dir*std::min(std::max(0.f,distance-.8f),20.f*step),1.5f,.3f);const float gain=dot(trial-dog.pos,toward);if(gain>progress){progress=gain;best=trial;}}
                dog.pos=best;dog.pos.y=groundHeightAt(best.x,best.z,.23f,best.y,.3f);
            }
            if(distance>.02f)dog.yaw=std::atan2(-toward.x,-toward.z);
            dog.pos.x=clampf(dog.pos.x,-CHRISTMAS_WORLD_HALF_X,CHRISTMAS_WORLD_HALF_X);dog.pos.z=clampf(dog.pos.z,-CHRISTMAS_WORLD_HALF_Z,CHRISTMAS_HOUSE_BACK_Z);dog.pos.y=clampf(dog.pos.y,0,65);
        }
    }
    const bool healing=christmas.fighting()&&christmas.stage!=CHRISTMAS_HUNT;
    const float beforeTick=christmas.clock;
    christmas.tick(dt,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
    if(healing&&christmas.fighting())for(auto& p:pvpm.pl){
        const auto* cookie=christmas.find(p.id);
        if(!cookie||christmas.isSanta(p.id)||!christmas.alive(p.id)||p.life!=cookie->life||p.health<=0)continue;
        const float elapsed=christmas.clock-beforeTick;
        const float timeToHeal=std::max(0.f,CHRISTMAS_COOKIE_REGEN_DELAY-p.lastDamage);
        p.lastDamage=std::min(99.f,p.lastDamage+elapsed);
        if(p.health>=100||elapsed<=timeToHeal)continue;
        p.health=std::min(100.f,p.health+CHRISTMAS_COOKIE_REGEN_RATE*(elapsed-timeToHeal));
        if(p.id==pvpLocalId())pvpApplyVitals(p.health,p.armor,false,p.pos);
    }
    christmasReconcile();
    christmasRt.send-=dt;
    unsigned critical=hashU(unsigned(christmas.turn*31+christmas.stageSerial*101+christmas.phase*13+int(christmas.paused)));
    critical=hashU(critical^unsigned(christmas.dogCharges*73+christmas.dogs.size()*199));
    critical=hashU(critical^unsigned(christmas.siegeSantaKills*43+christmas.siegeCookieKills*137));
    for(const auto& cp:christmas.players)critical=hashU(critical^unsigned(cp.id*17+cp.life*131+cp.status*7+cp.teleportSerial*19+cp.arrivalSerial*37+cp.lootMask*41+int(cp.connected)));
    if(net.isHost()&&(christmasRt.send<=0||critical!=christmasRt.lastCritical)){
        // Shots and particles are presentation snapshots, capped at 10 Hz.
        // Only durable transitions need immediate reliable retransmission.
        const bool reliable=critical!=christmasRt.lastCritical;christmasRt.lastCritical=critical;++christmas.seq;
        for(const auto& packet:christmasPackets(christmas))net.sendPvp(packet,reliable);
        // PH can arrive before the matching role/life CX during a rotation.
        // Periodic authoritative vitals repair that ordering without resetting
        // any same-life health or replaying damage.
        if(christmas.seq%5==0)for(const auto& cp:christmas.players)if(cp.connected)pvpSyncVitals(cp.id);
        christmasRt.send=.1f;christmasRt.lastEvent=christmas.event;
    }
}
