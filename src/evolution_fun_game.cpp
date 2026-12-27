// Evolution fun rules in the running game: the host decides here, every screen presents. Pure rules: evolution_fun.cpp.
#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
Vec3 flatDir(const Vec3& a,const Vec3& b){Vec3 d=b-a;d.y=0;const float l=length(d);return l>.001f?d/l:Vec3(0,0,-1);}
unsigned mixed(unsigned x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
}

bool Game::evoFunOn()const{return pvpEvolutionOn()&&!pvpm.over&&evoFun.epoch==pvpm.epoch;}
bool Game::evoFunFx(int id,int fx)const{return evoFunOn()&&evoFx(evoFun,pvpm,id,fx);}
bool Game::evoFunGolden(int id)const{
    const auto* p=pvpm.find(id);return evoFunOn()&&(evoFun.rules&EVO_RULE_GOLD)&&p&&pvpEvolutionKatanaMarked(pvpm,*p);
}
float Game::evoFunSpeed(int id)const{
    float s=pvpm.evolutionRushScale(id);if(!evoFunOn())return s;
    if(evoFunGolden(id))s=std::max(s,PVP_EVO_GOLD_SPEED);
    if(evoFunFx(id,EFX_SPEED))s*=1.25f;
    if(evoFunFx(id,EFX_TURBO))s*=1.2f;
    return std::min(s,1.5f);
}
float Game::evoFunGravity(int id)const{
    const float base=evolutionChaosGravityScale();
    return evoFunFx(id,EFX_MOON)?std::min(base,.35f):base;
}
float Game::evoFunReloadMul(int id)const{return evoFunFx(id,EFX_TURBO)?1.3f:1.f;}
float Game::evoFunBodyScale(int id)const{return evoFunFx(id,EFX_TINY)?.6f:1.f;}
float Game::evoFunHeadScale(int id)const{return evoFunFx(id,EFX_BIGHEAD)?2.2f:1.f;}
bool Game::evoFunSoftLanding(int id)const{
    if(id==pvpLocalId()&&gameTime<evoLocal.softUntil)return true;
    for(int fx:{EFX_JUMPS,EFX_MOON,EFX_JETPACK,EFX_HICCUP})if(evoFunFx(id,fx))return true;
    return false;
}
void Game::evoFunShape(int id,BodyHit& body,float& scale)const{
    scale=evoFunBodyScale(id);const float k=evoFunHeadScale(id);
    if(k>1){const Vec3 neck=body.torso.at({0,.51f,0});body.head=neck+(body.head-neck)*k;body.headR=BODY_HEAD_R*k;}
}
void Game::evoFunSound(int sound,float volume,const Vec3* at){
    if(sound<0||!audio.ready())return;float pan=0;
    if(at){
        const Vec3 d=*at-cameraPos();const float r=length(d);if(r>60)return;
        volume*=1/(1+r*r*.006f);if(r>.5f)pan=clampf(dot(d/r,cameraRight()),-1,1)*.8f;
    }
    audio.playModeSample(evoSoundPcm(sound),EVO_SOUND_RATE,200+sound,volume,pan,0);
}

// ---- setup ----
void Game::evoFunReset(){
    evoMsg=EvoMsgBoard();evoLocal=EvoFunLocal();
    evoFunBegin(evoFun,pvpEvolutionOn()?pvpm.epoch:0,pvpm.evolutionSeed,pvpEvolutionOn()?pvpm.evolutionFun:0,pvpm.t);
    pvpm.evolutionShuffle=0;
    if(!pvpEvolutionOn())return;
    evoMsg.rng^=pvpm.evolutionSeed*31u+(unsigned)pvpLocalId()*7919u;
    if((!net.active()||net.isHost())&&(pvpm.evolutionFun&EVO_RULE_BOX))evoFunBuildSpots();
}
// A full-width walk from `from` to `to`. Everything the box stands on, and every hop it makes, can be walked by everybody.
bool Game::evoFunWalk(const Vec3& from,const Vec3& to,Vec3& at)const{
    const int n=std::max(1,(int)std::ceil(length(to-from)/.45f));at=from;
    for(int i=1;i<=n;i++){
        Vec3 next=lerp(from,to,(float)i/n);next.y=groundHeightAt(next.x,next.z,.38f,at.y,STEP_HEIGHT);
        if(!std::isfinite(next.y)||next.x<bounds.minX+1.6f||next.x>bounds.maxX-1.6f||next.z<bounds.minZ+1.6f||next.z>bounds.maxZ-1.6f||
           std::fabs(next.y-at.y)>.5f||circleBlocked(next.x,next.z,next.y,.38f,1.9f,0)||trav.waterAt(next))return false;
        for(const auto& volume:trav.kills){const auto& b=volume.box;
            if(next.x+.8f>b.mn.x&&next.x-.8f<b.mx.x&&next.z+.8f>b.mn.z&&next.z-.8f<b.mx.z&&next.y+1.9f>b.mn.y&&next.y<b.mx.y)return false;}
        at=next;
    }
    return true;
}
bool Game::evoFunOpenFloor(const Vec3& p,float room)const{
    for(int i=0;i<10;i++){
        const float a=i*PI/5;const Vec3 q=p+Vec3(std::sin(a)*room,0,std::cos(a)*room);
        if(std::fabs(groundHeightAt(q.x,q.z,.3f,p.y,.2f)-p.y)>.25f||circleBlocked(q.x,q.z,p.y,.3f,1.9f,0)||trav.waterAt(q))return false;
    }
    return !circleBlocked(p.x,p.z,p.y,room-.1f,1.9f,0)&&ceilingHeightAt(p.x,p.z,.5f,p.y+.05f)>p.y+2.4f;
}
void Game::evoFunBuildSpots(){
    if(!pvpm.rules)return;
    std::vector<Vec3> spawn;for(const auto& p:pvpm.rules->ffa)spawn.push_back(p.pos);
    if(spawn.empty())for(int team=0;team<2;team++)for(const auto& p:pvpm.rules->team[team])spawn.push_back(p.pos);
    if(spawn.empty())return;
    std::vector<Vec3> covered;
    // Roomy places first; container yards and mazes get closer ones, so every arena has its box.
    for(int tight=0;tight<3&&evoFun.spots.size()+covered.size()<4;tight++)
    for(int attempt=0;attempt<220&&evoFun.spots.size()<14;attempt++){
        const float fromSpawn=tight==0?3.5f:tight==1?2.f:1.2f,between=tight==0?8.f:4.5f;
        Vec3 at=spawn[evoFun.roll((unsigned)spawn.size())];
        const int legs=1+(int)evoFun.roll(3);float heading=evoFun.roll(6283)*.001f;bool ok=false;
        for(int leg=0;leg<legs;leg++){
            const float step=(tight?1.5f:5.f)+evoFun.roll(tight?500:600)*.01f;Vec3 next;
            if(evoFunWalk(at,at+Vec3(std::sin(heading)*step,0,std::cos(heading)*step),next)){at=next;ok=true;}
            heading+=.6f+evoFun.roll(200)*.01f;
        }
        if(!ok||!evoFunOpenFloor(at,tight==2?.75f:1.1f))continue;
        bool apart=true;
        for(const auto& s:spawn)if(length2(at-s)<fromSpawn*fromSpawn)apart=false;
        for(const auto* list:{&evoFun.spots,&covered})for(const auto& s:*list)if(length2(at-s)<between*between)apart=false;
        if(!apart)continue;
        // Open sky looks best for a falling box; roofed places are the fallback.
        if(ceilingHeightAt(at.x,at.z,.6f,at.y+.05f)>at.y+15)evoFun.spots.push_back(at);else covered.push_back(at);
    }
    if(evoFun.spots.size()<4)for(const auto& p:covered)if(evoFun.spots.size()<8)evoFun.spots.push_back(p);
    logLine("[evolution-fun] %d box places on map %d",(int)evoFun.spots.size(),mapIndex);
}

// ---- authority ----
void Game::evoFunPlace(int id,const Vec3& pos,float yaw){
    auto* p=pvpm.find(id);if(!p)return;
    p->pos=pos;
    for(auto& e:enemies)if(e.pvpBotId==id){e.pos=pos;e.yaw=yaw;e.vel=Vec3();e.path.clear();e.pathGoal=pos;return;}
    auto& f=evoFun.get(id);if(f.life!=p->life){f.life=p->life;f.bubble=0;for(float& u:f.until)u=0;}
    ++f.warp;f.warpAt=pos;f.warpYaw=yaw;f.warpTime=pvpm.t;++f.rev;f.dirty=true;
}
void Game::evoFunSwap(int a){
    // Only with somebody who stands on solid ground, is not protected and is not falling: both ends are proven places.
    auto grounded=[&](int id,Vec3& pos){
        const auto* p=pvpm.find(id);if(!p||!p->alive||p->health<=0||!p->present||!p->connected)return false;
        pos=id==pvpLocalId()?player.pos:p->pos;const float floor=groundHeightAt(pos.x,pos.z,.36f,pos.y+.2f,STEP_HEIGHT);
        if(std::fabs(floor-pos.y)>1.2f)return false;pos.y=floor;return !circleBlocked(pos.x,pos.z,pos.y,.34f,1.8f,STEP_HEIGHT);
    };
    Vec3 from;if(!grounded(a,from))return;
    std::vector<std::pair<int,Vec3>> list;Vec3 pos;
    for(const auto& p:pvpm.pl)if(p.id!=a&&!pvpm.isProtected(p.id)&&grounded(p.id,pos))list.push_back({p.id,pos});
    if(list.empty())return;
    const auto pick=list[evoFun.roll((unsigned)list.size())];
    evoFunPlace(a,pick.second,evoFun.roll(628)*.01f);evoFunPlace(pick.first,from,evoFun.roll(628)*.01f);
}
void Game::evoFunChickenTick(float dt){
    auto& c=evoFun.chicken;const auto* target=pvpm.find(c.target);
    if(c.until<=pvpm.t||!target)return;
    c.at=pvpm.t;
    if(!target->alive||target->health<=0)return;     // it waits for the leader to come back
    const Vec3 goal=c.target==pvpLocalId()?player.pos:target->pos;
    if(pvpm.t-evoFun.routeAt>.6f||evoFun.routeAt>pvpm.t){
        evoFun.routeAt=pvpm.t;evoFun.route.clear();
        if(nav.ready())nav.findPath(c.pos,goal,evoFun.route);
    }
    while(!evoFun.route.empty()&&length2(Vec3(evoFun.route[0].x-c.pos.x,0,evoFun.route[0].z-c.pos.z))<.35f)evoFun.route.erase(evoFun.route.begin());
    const Vec3 next=evoFun.route.empty()?goal:evoFun.route[0];
    const Vec3 to(next.x-c.pos.x,0,next.z-c.pos.z);const float ahead=length(to);
    const float reach=length(Vec3(goal.x-c.pos.x,0,goal.z-c.pos.z));
    if(reach>.9f&&ahead>.01f){const float step=std::min(ahead,5.6f*dt);c.pos+=to/ahead*step;c.yaw=std::atan2(-to.x,-to.z);}
    const float floor=groundHeightAt(c.pos.x,c.pos.z,.2f,std::max(c.pos.y,next.y)+.3f,.6f);
    c.pos.y+=(floor-c.pos.y)*std::min(1.f,dt*12);
    // Pecks annoy, they never kill, and spawn protection holds.
    if(reach<1.3f&&std::fabs(goal.y-c.pos.y)<1.8f&&pvpm.t>=evoFun.peckAt&&!pvpm.isProtected(c.target)){
        evoFun.peckAt=pvpm.t+.5f;auto* v=pvpm.find(c.target);
        if(v->health>25&&!evoFunFx(c.target,EFX_BUBBLE)){v->health=std::max(25.f,v->health-2.4f);pvpSyncVitals(c.target,true,c.pos,2.4f,false,false);}
    }
}
void Game::evoFunHost(float dt){
    const auto hop=[&](const Vec3& from,const Vec3& away,Vec3& out){
        const Vec3 d=flatDir(away,from);const float base=std::atan2(d.x,d.z);
        for(int i=0;i<9;i++){
            const float a=base+(i%2?1.f:-1.f)*((i+1)/2)*.42f,r=4.5f+evoFun.roll(250)*.01f;Vec3 at;
            if(evoFunWalk(from,from+Vec3(std::sin(a)*r,0,std::cos(a)*r),at)&&evoFunOpenFloor(at)){out=at;return true;}
        }
        return false;
    };
    evoFun.rules=pvpm.evolutionFun;
    const int item=evoBoxTick(evoFun,pvpm,hop);
    if(item>=0){
        const int opener=evoFun.box.opener;const auto give=evoItemGive(evoFun,pvpm,item,opener);
        for(int id:give.vitals)pvpSyncVitals(id);
        if(give.swapA)evoFunSwap(give.swapA);
        if(give.ladder)pvpSyncT=0;
    }
    evoBoostTick(evoFun,pvpm);
    evoFunPlayersTick(evoFun,pvpm);
    evoFunChickenTick(dt);
    if(!net.isHost()){evoFun.repeat.clear();return;}
    // Every line is a full state: sent reliably on change, repeated so a lost packet or a late join heals by itself.
    if(evoFun.dirty||pvpm.t-evoFun.sentAt>1.2f||pvpm.t<evoFun.sentAt){net.sendPvp(evoFunEncodeWorld(evoFun),evoFun.dirty);evoFun.dirty=false;evoFun.sentAt=pvpm.t;}
    for(auto& p:evoFun.players)if(p.rev>0&&(p.dirty||pvpm.t-p.sentAt>1.2f||pvpm.t<p.sentAt)){net.sendPvp(evoFunEncodePlayer(evoFun,p),p.dirty);p.dirty=false;p.sentAt=pvpm.t;}
    auto& c=evoFun.chicken;
    if(c.serial>0&&(pvpm.t-evoFun.chickenSent>(c.until>pvpm.t?.12f:1.2f)||pvpm.t<evoFun.chickenSent)){net.sendPvp(evoFunEncodeChicken(evoFun),false);evoFun.chickenSent=pvpm.t;}
    for(auto it=evoFun.repeat.begin();it!=evoFun.repeat.end();)if(pvpm.t-it->at>.45f){net.sendPvp(evoFunEncodeKill(pvpm.epoch,*it),false);it=evoFun.repeat.erase(it);}else ++it;
}
void Game::evoFunSendAll(){
    if(!net.isHost()||!evoFunOn())return;
    net.sendPvp(evoFunEncodeWorld(evoFun),true);
    for(const auto& p:evoFun.players)if(p.rev>0)net.sendPvp(evoFunEncodePlayer(evoFun,p),true);
    if(evoFun.chicken.until>pvpm.t)net.sendPvp(evoFunEncodeChicken(evoFun),false);
}
float Game::evoFunAbsorb(int victim,float damage){return evoFunOn()?evoBubbleAbsorb(evoFun,pvpm,victim,damage):damage;}
void Game::evoFunOnKill(const PvpKillResult& kr,int event,int killer,int victim,int weapon,bool head){
    if(!pvpEvolutionOn()||(net.active()&&!net.isHost()))return;
    if(evoFun.epoch!=pvpm.epoch)evoFunReset();
    const auto* k=pvpm.find(killer);const auto* v=pvpm.find(victim);
    bool reloading=false;
    if(victim==pvpLocalId())reloading=curWeapon>=0&&curWeapon<WEAPON_COUNT&&weapons[curWeapon].reloading;
    else if(const auto bot=pvpBotWeapons.find(victim);bot!=pvpBotWeapons.end())reloading=bot->second.reloading;
    else if(const auto* peer=net.findById(victim))reloading=(peer->presentation.flags&WP_RELOAD)!=0;
    const auto fact=evoFunFact(evoFun,pvpm,kr,event,killer,victim,weapon,head,k&&v?length(k->pos-v->pos):0,reloading);
    if(kr.slap)if(const auto bot=pvpBotWeapons.find(killer);bot!=pvpBotWeapons.end()){
        const int gun=pvpm.evolutionGun(*k);reloadCancel(bot->second);bot->second.mag=WEAPONS[gun].magSize;
    }
    if(net.isHost()){net.sendPvp(evoFunEncodeKill(pvpm.epoch,fact),true);evoFun.repeat.push_back(fact);}
    evoFunTell(fact);
}

// ---- clients ----
bool Game::evoFunRead(const std::string& line){
    if(line.rfind("EF ",0)!=0)return false;
    if(net.isHost()||!pvpEvolutionOn())return true;
    if(evoFun.epoch!=pvpm.epoch)evoFunReset();
    EvoKillFact fact;
    if(!evoFunDecode(evoFun,line,&fact))return true;
    if(line[3]=='S'){pvpm.evolutionFun=evoFun.rules;matchApplied.setEvolutionFun(evoFun.rules);}
    else if(line[3]=='K')evoFunTell(fact);
    return true;
}

// ---- messages ----
std::string Game::evoFunName(int id)const{const auto* p=pvpm.find(id);return evoMsgName(p?p->name:std::string());}
void Game::evoFunCard(int kind,const EvoMsgVars& vars,const std::string& tag){
    auto m=evoMsgMake(evoMsg,kind,vars);m.tag=tag;evoMsgPush(evoMsg,m,gameTime);
}
void Game::evoFunFeedLine(int kind,const EvoMsgVars& vars){evoMsgFeed(evoMsg,evoMsgMake(evoMsg,kind,vars),gameTime);}
void Game::evoFunTell(const EvoKillFact& f){
    if(std::find(evoMsg.heard.begin(),evoMsg.heard.end(),f.event)!=evoMsg.heard.end())return;
    evoMsg.heard.push_back(f.event);if(evoMsg.heard.size()>64)evoMsg.heard.pop_front();
    if(std::fabs(pvpm.t-f.at)>3.5f)return;                            // old news after a stall or a late join
    const int me=pvpLocalId();const bool mine=f.killer==me&&!(f.flags&EVF_SELF);
    if(mine&&(f.flags&EVF_SLAP)&&curWeapon>=0&&curWeapon<WEAPON_COUNT&&curWeapon!=W_KATANA){cancelReload();weapons[curWeapon].mag=WEAPONS[curWeapon].magSize;}
    const int card=evoMsgForKill(f,me);
    if(card>=0){
        EvoMsgVars v;v.name=evoFunName(mine?f.victim:f.killer);
        v.n=card==EVM_LONG_SHOT?f.metres:card==EVM_REPEAT||card==EVM_KILLED_AGAIN?f.pair:card==EVM_STREAK?f.streak:f.multi;
        std::string tag;
        if(mine)tag=f.flags&EVF_SLAP?"+50 HP / FULL MAGAZINE":f.flags&EVF_SKIPPED?"TWO GUNS UP":f.flags&EVF_BOUNTY?"+50 HP":"+25 HP";
        evoFunCard(card,v,tag);
    }
    const int feed=evoMsgFeedForKill(f,me);
    if(feed>=0){EvoMsgVars v;v.name=evoFunName(f.killer);v.gun=evoFunName(f.victim);evoFunFeedLine(feed,v);}
    if((f.flags&EVF_SLAP)&&!mine&&f.victim!=me)if(const auto* p=pvpm.find(f.victim)){const Vec3 at=p->pos+Vec3(0,1.4f,0);evoFunSound(EVS_SLAP,.7f,&at);}
    if((f.flags&EVF_SLAP)&&f.victim==me)evoLocal.squash=gameTime;
}
void Game::evoFunPresent(float dt){
    const int me=pvpLocalId();auto& local=evoLocal;const auto& box=evoFun.box;const float now=pvpm.t;
    const auto* p=pvpm.find(me);if(!p)return;
    const bool golden=(evoFun.rules&EVO_RULE_GOLD)!=0;
    // The ladder.
    const auto news=evoMsgStages(evoMsg.watch,pvpm,me);
    const bool quiet=!golden;
    for(int kind:news.mine){
        EvoMsgVars v;v.name=evoFunName(news.passedBy);evoFunCard(kind,v,"");
        if(kind==EVM_GOLD_ME&&quiet)for(auto& m:evoMsg.queue)if(m.kind==kind){m.head="YOU HAVE THE KATANA";m.line="One katana kill wins. It takes two clean hits.";}
    }
    if(news.goldOther){
        EvoMsgVars v;v.name=evoFunName(news.goldOther);evoFunCard(EVM_GOLD_OTHER,v,"");
        if(quiet)for(auto& m:evoMsg.queue)if(m.kind==EVM_GOLD_OTHER){m.line="One katana kill ends the match. Follow the red drone.";m.head="KATANA: "+v.name;for(char& c:m.head)if(c>='a'&&c<='z')c-=32;}
    }
    // The box. A phase that is already over is not announced again.
    if(!local.started){local.started=true;if(box.phase==EVB_LANDED){local.boxSerial=box.serial;local.boxPhase=box.phase;}for(const auto& f:evoFun.players)local.boosts[f.id]=f.boostSerial;}
    if(box.serial!=local.boxSerial||box.phase!=local.boxPhase){
        const int before=box.serial==local.boxSerial?local.boxPhase:EVB_NONE;const bool fresh=now-box.at<3;
        local.boxSerial=box.serial;local.boxPhase=box.phase;EvoMsgVars v;v.name=evoFunName(box.opener);
        const Vec3 at=box.place(now);
        if(box.phase==EVB_FALLING&&fresh){local.hops=0;evoFunFeedLine(EVM_F_BOX_DROP,v);evoFunSound(EVS_WHISTLE,.5f,nullptr);}
        else if(box.phase==EVB_LANDED&&fresh){evoFunSound(EVS_LAND,.9f,&at);evoFunBurst(at+Vec3(0,.1f,0),14,false);}
        else if(box.phase==EVB_ROLL&&fresh){local.tick=-1;if(box.opener!=me)evoFunFeedLine(EVM_F_BOX_OPEN,v);}
        else if(box.phase==EVB_NONE&&before==EVB_LANDED){evoFunFeedLine(EVM_F_BOX_GONE,v);evoFunSound(EVS_BOING,.4f,&box.pos);}
        else if(box.phase==EVB_RESULT&&fresh){
            const auto& item=evoItem(box.item);const bool party=item.kind==EVK_PARTY,lost=box.openerLife==0&&!party;
            v.gun=item.name;evoFunBurst(at+Vec3(0,.6f,0),box.item==EVI_CONFETTI?90:26,true);
            if(box.item==EVI_CONFETTI)evoFunSound(EVS_CONFETTI,1,&at);
            if(lost){if(box.opener==me)evoFunCard(EVM_BOX_LOST,v,"");}
            else if(box.opener==me||party){
                EvoMsg m;m.kind=EVM_BOX;m.icon=item.icon;m.color=evoItemColor(item.kind);m.priority=7;m.head=item.name;m.line=item.line;
                m.label=party?(box.opener==me?"YOU OPENED THE BOX FOR EVERYBODY":v.name+" OPENED THE BOX"):item.kind==EVK_GIFT?"MYSTERY BOX / LUCKY YOU":item.kind==EVK_TRAP?"MYSTERY BOX / OH NO":"MYSTERY BOX";
                for(char& c:m.label)if(c>='a'&&c<='z')c-=32;
                m.sound=party?EVS_FANFARE:item.kind==EVK_GIFT?EVS_JINGLE:item.kind==EVK_TRAP?EVS_SAD:EVS_POP;m.seconds=3.f;
                if(item.seconds>0){char n[16];std::snprintf(n,sizeof n,"%d SECONDS",(int)item.seconds);m.tag=n;}
                evoMsgPush(evoMsg,m,gameTime);
            } else evoFunFeedLine(EVM_F_BOX_ITEM,v);
        }
    }
    if(box.hops>local.hops){local.hops=box.hops;const Vec3 at=box.pos;evoFunSound(EVS_BOING,.8f,&at);}
    if(box.phase==EVB_ROLL&&box.opener==me){                            // ticks slow down with the roulette
        const float u=clampf((now-box.at)/EVB_ROLL_TIME,0,1);const int tick=(int)(evoFunRollOffset(u)+.5f);
        if(tick!=local.tick){local.tick=tick;evoFunSound(EVS_TICK,.5f,nullptr);}
    }
    // Boosts.
    for(const auto& f:evoFun.players)if(f.boostSerial!=local.boosts[f.id]){
        local.boosts[f.id]=f.boostSerial;if(f.boost<0||now-f.boostAt>3)continue;
        const auto& b=evoBoost(f.boost);
        if(f.id==me){
            EvoMsg m;m.kind=EVM_BOOST;m.icon=b.icon;m.color=Vec3(.52f,.95f,.56f);m.priority=6;m.label="UNDERDOG BOOST";m.head=b.name;m.line=b.line;m.sound=EVS_JINGLE;m.seconds=3.f;
            char n[16];std::snprintf(n,sizeof n,"%d SECONDS",(int)b.seconds);m.tag=n;evoMsgPush(evoMsg,m,gameTime);
        }else{EvoMsgVars v;v.name=evoFunName(f.id);v.gun=b.name;evoFunFeedLine(EVM_F_BOOST,v);}
    }
    // Marks through walls are pings, not a live wallhack: a holder can still break away.
    for(const auto& q:pvpm.pl){
        if(q.id==me||evoFunMark(q.id)<0){local.pings.erase(q.id);continue;}
        auto& ping=local.pings[q.id];if(gameTime-ping.at>1.5f||gameTime<ping.at){ping.at=gameTime;ping.pos=q.pos;}
    }
    // Swapped places.
    if(const auto* f=evoFun.find(me))if(f->warp>local.warp){
        local.warp=f->warp;
        if(f->life==p->life&&p->alive&&player.health>0&&state!=ST_DEAD&&now-f->warpTime<4){
            player.pos=f->warpAt;player.vel=Vec3();player.yaw=f->warpYaw;player.onGround=true;local.softUntil=gameTime+3;
            evoFunSound(EVS_WHISTLE,.5f,nullptr);evoFunBurst(player.pos+Vec3(0,1,0),20,true);
        }
    }
    // The chicken walks smoothly between its reports.
    const auto& c=evoFun.chicken;
    if(c.until>now&&c.serial>0){
        if(local.chickenSerial!=c.serial||length2(local.chicken-c.pos)>16){local.chickenSerial=c.serial;local.chicken=c.pos;local.chickenYaw=c.yaw;}
        const float k=1-std::exp(-dt*10);local.chicken=lerp(local.chicken,c.pos,k);local.chickenYaw+=std::remainder(c.yaw-local.chickenYaw,2*PI)*k;
        if(gameTime>=local.cluckAt){local.cluckAt=gameTime+.9f+.7f*rnd01();evoFunSound(EVS_CLUCK,.9f,&local.chicken);}
    }
    if(evoFun.shuffle>0&&evoFun.shuffleUntil>now&&local.shuffleSeen!=(float)evoFun.shuffle){local.shuffleSeen=(float)evoFun.shuffle;audio.play(SND_EQUIP,.6f,0,.8f);}
    if(evoFunFx(me,EFX_DISCO)){if(gameTime-local.discoAt>=4.06f||gameTime<local.discoAt){local.discoAt=gameTime;evoFunSound(EVS_DISCO,.55f,nullptr);}}
    else if(local.discoAt>0)local.discoAt=-100;
    evoFunSparkle(dt);
    if(evoMsgTick(evoMsg,gameTime))evoFunSound(evoMsg.card.sound,evoMsg.card.priority>=8?.75f:.5f,nullptr);
}
void Game::evoFunUpdate(float dt){
    if(!pvpEvolutionOn()){if(evoFun.epoch){evoFunReset();}return;}
    if(evoFun.epoch!=pvpm.epoch)evoFunReset();
    if(pvpm.over){
        if(!evoLocal.overTold){
            evoLocal.overTold=true;evoMsg.queue.clear();evoMsg.card=EvoMsg();evoMsg.feed.clear();
            EvoMsgVars v;v.name=evoFunName(pvpm.winnerPlayer);const bool won=pvpm.winnerPlayer==pvpLocalId();
            evoLocal.verdict=evoMsgMake(evoMsg,won?EVM_VICTORY:EVM_DEFEAT,v);evoFunSound(evoLocal.verdict.sound,.7f,nullptr);
        }
        if(!net.active()||net.isHost())evoFunPlayersTick(evoFun,pvpm);
        return;
    }
    if(!net.active()||net.isHost())evoFunHost(dt);
    pvpm.evolutionShuffle=evoFun.shuffle;pvpm.evolutionShuffleFrom=evoFun.shuffleFrom;pvpm.evolutionShuffleUntil=evoFun.shuffleUntil;
    evoFunPresent(dt);
}
// Which mark this screen shows for somebody: 0 golden katana, 1 famous, 2 leader tracker, 3 spy satellite, -1 none.
int Game::evoFunMark(int id)const{
    const auto* p=pvpm.find(id);if(!evoFunOn()||!p||!p->present||!p->alive||p->health<=0||id==pvpLocalId()||pvpm.isProtected(id))return -1;
    if(evoFunGolden(id))return 0;
    if(evoFunFx(id,EFX_FAMOUS))return 1;
    if(evoFunFx(pvpLocalId(),EFX_TRACK)){
        int best=0,who=0;for(const auto& q:pvpm.pl)if(q.present&&q.alive&&q.id!=pvpLocalId()&&(!who||q.evolutionStage>best)){best=q.evolutionStage;who=q.id;}
        if(who==id)return 2;
    }
    return evoFunFx(pvpLocalId(),EFX_SPY)?3:-1;
}

// ---- the local body ----
void Game::evoFunMove(float dt,bool jumpEdge,bool jumpHeld,float jumpSpeed){
    if(!evoFunOn()||player.health<=0||player.rootT>0||player.launch.active)return;
    const int me=pvpLocalId();auto& local=evoLocal;
    if(player.onGround){local.airJumps=0;local.jetFloor=player.pos.y;}
    if(evoFunFx(me,EFX_JUMPS)||evoFunFx(me,EFX_MOON)||evoFunFx(me,EFX_JETPACK)||evoFunFx(me,EFX_HICCUP))local.softUntil=gameTime+3;
    if(evoFunFx(me,EFX_JUMPS)&&jumpEdge&&!player.onGround&&local.airJumps<2){
        ++local.airJumps;player.vel.y=std::max(player.vel.y,0.f)*.2f+jumpSpeed;evoFunSound(EVS_BOING,.45f,nullptr);
        evoFunBurst(player.pos,8,false);
    }
    if(evoFunFx(me,EFX_JETPACK)&&jumpHeld){
        // Up to eight metres above the last floor, so nobody leaves the arena.
        if(player.pos.y<local.jetFloor+8&&!(jumpEdge&&player.onGround)){
            player.onGround=false;player.vel.y=std::min(5.5f,player.vel.y+46.f*dt);
            if(gameTime>=local.jetSound){local.jetSound=gameTime+.24f;evoFunSound(EVS_JET,.35f,nullptr);evoFunBurst(player.pos+Vec3(0,.3f,0),3,false);}
        }
    }
    if(evoFunFx(me,EFX_HICCUP)&&gameTime>=local.hiccupAt){
        local.hiccupAt=gameTime+1.1f+rnd01()*1.1f;evoFunSound(EVS_HIC,.8f,nullptr);
        if(player.onGround){player.vel.y=4.2f;player.onGround=false;}
        if(!g_set.reduceMotion)player.shake=std::min(1.f,player.shake+.18f);
    }
}
float Game::evoFunGrip(int id)const{return evoFunFx(id,EFX_ICE)?.14f:1.f;}

// ---- bots. Small nudges only: aiming, fighting and walking stay in pvp_bots.cpp. ----
bool Game::evoFunBotGoal(const PvpPlayer& bot,bool fighting,float nearest,Vec3& goal){
    if(!evoFunOn())return false;
    const auto& box=evoFun.box;const unsigned mood=mixed((unsigned)bot.id*7919u+(unsigned)box.serial*131u+evoFun.epoch);
    const bool up=box.phase==EVB_LANDED||(box.phase==EVB_FALLING&&pvpm.t-box.at>1.5f);
    if(up&&mood%100<45&&(!fighting||nearest>16)&&length(box.pos-bot.pos)<45){goal=box.pos;return true;}
    if(fighting)return false;
    const PvpPlayer* gold=nullptr;float best=1e9f;
    for(const auto& p:pvpm.pl)if(p.id!=bot.id&&evoFunGolden(p.id)&&!pvpm.isProtected(p.id)){const float d=length(p.pos-bot.pos);if(d<best){best=d;gold=&p;}}
    if(gold&&mixed((unsigned)bot.id*31u+(unsigned)bot.life)%2==0){
        auto& ping=evoLocal.pings[-gold->id];if(gameTime-ping.at>1.5f||gameTime<ping.at){ping.at=gameTime;ping.pos=gold->pos;}   // the same delayed ping people get
        goal=ping.pos;return true;
    }
    return false;
}
float Game::evoFunBotLift(const PvpPlayer& bot,bool grounded,bool moving,float dt){
    if(!evoFunOn()||!grounded||!moving)return 0;
    const bool hic=evoFunFx(bot.id,EFX_HICCUP),jet=evoFunFx(bot.id,EFX_JETPACK),jumps=evoFunFx(bot.id,EFX_JUMPS),moon=evoFunFx(bot.id,EFX_MOON);
    if(!hic&&!jet&&!jumps&&!moon)return 0;
    const float rate=hic?.6f:.45f;
    if((int)((pvpm.t+bot.id)*rate)==(int)((pvpm.t-dt+bot.id)*rate)||ceilingHeightAt(bot.pos.x,bot.pos.z,.34f,bot.pos.y+.05f)<bot.pos.y+4.4f)return 0;
    if(hic){const Vec3 at=bot.pos+Vec3(0,1.5f,0);evoFunSound(EVS_HIC,.7f,&at);return 3.6f;}
    return jet?9.f:jumps?8.2f:6.5f;
}
// A gun butt to the face when somebody stands that close. Weaker players miss more, as with the knife.
bool Game::evoFunBotSlap(Enemy& e,const PvpPlayer& bot,const PvpPlayer* target,float nearest,bool facing,float hitChance,float dt){
    if(!evoFunOn()||!(evoFun.rules&EVO_RULE_SLAP)||bot.evolutionStage>=pvpm.evolutionStageCount()-1)return false;
    e.attackT=std::max(0.f,e.attackT-dt);
    if(e.attackT>0){e.presentation.flags=WP_MELEE;e.presentation.actionU=(int)(1000*(1-e.attackT/.55f));return true;}
    if(!target||!facing||nearest>2.1f||e.reaction>0||pvpm.isProtected(target->id)||std::fabs(target->pos.y-e.pos.y)>1.3f||
       !lineOfSight(e.pos+Vec3(0,1.2f,0),actorPoint(target->id,target->pos,AP_CENTRE)))return false;
    pvpm.noteFire(bot.id,false,false);e.attackT=.55f;e.reaction=.75f+.35f*rnd01();
    audio.playAt(SND_BASH_HIT,e.pos,cameraPos(),cameraRight(),.5f);
    if(rnd01()<hitChance)pvpDamage(bot.id,target->id,55,false,e.pos,-2);
    e.presentation.flags=WP_MELEE;e.presentation.actionU=0;return true;
}
