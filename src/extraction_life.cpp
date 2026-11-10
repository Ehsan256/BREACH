#include "game.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>

const Vec3 EX_MEDICINE[4]={{-27,0,-92},{25,0,-51},{-26,0,-190},{23,0,-299}};
int exLifeTick(ExLifeSlot& s,const ExLifeRules& r,double now,float dt,int rescuer) {
    if(s.status!=XL_DOWN)return 0;
    // A validated rescue freezes remaining bleed-out time for this simulation step.
    // An already expired casualty cannot be recovered by a late hold request.
    if(rescuer>=0 && now-dt<s.deadline)s.deadline+=dt;
    s.bleed=(float)std::max(0.0,s.deadline-now);
    if(now+1e-6>=s.deadline){s.status=XL_ELIMINATED;s.bleed=s.progress=0;s.reviver=-1;return 2;}
    if(rescuer<0){s.progress=0;s.reviver=-1;return 0;}
    if(s.reviver!=rescuer)s.progress=0;
    s.reviver=rescuer;s.progress+=dt/r.reviveSeconds;
    if(s.progress+1e-6f>=1){s.status=XL_ACTIVE;s.health=r.reviveHealth;s.armor=0;s.life++;s.progress=0;s.reviver=-1;s.recovery=1.1f;s.shield=r.protection;s.quiet=0;return 1;}
    return 0;
}
int Game::extractionLocalId() const {return net.active()?net.myId():1;}
bool Game::extractionActive(int id) const {
    return id>0&&id<32&&exLife.slots[id].present&&exLife.slots[id].status==XL_ACTIVE;
}
void Game::extractionLifeReset() {
    exLife=ExLifeState();
    if(!exSessionToken)exSessionToken=(GetTickCount64()<<24)^((unsigned long long)GetCurrentProcessId()<<8)^(uintptr_t)this;
    std::ifstream file("assets/extraction/survival.cfg");if(!file)file.open("../assets/extraction/survival.cfg");
    std::string line;while(std::getline(file,line)) {
        std::istringstream in(line);std::string k;float v;if(!(in>>k>>v)||!std::isfinite(v))continue;
        auto& r=exLife.rules;
        if(k=="revive_seconds")r.reviveSeconds=clampf(v,2,8);
        if(k=="revive_health")r.reviveHealth=clampf(v,20,60);
        if(k=="revive_protection")r.protection=clampf(v,0,1);
        if(k=="heal_seconds")r.healSeconds=clampf(v,1,5);
        if(k=="heal_amount")r.healAmount=clampf(v,15,50);
        if(k=="medical_charges")r.medicalCharges=clampInt((int)v,1,4);
        if(k=="carry_limit")r.carryLimit=clampInt((int)v,1,3);
    }
    exLife.medicine.fill(exLife.rules.medicalCharges);
    int me=extractionLocalId();if(me>0&&me<32){auto& s=exLife.slots[me];s.present=true;s.pos=player.pos;s.yaw=player.yaw;s.shield=spawnShield;}
    net.damageAuthority=[this](int id,float damage,float x,float z){
        if(gameMode!=MODE_EXTRACTION)return false;
        extractionLifeDamage(id,damage,{x,0,z});return true;
    };
}
void Game::extractionLifeDamage(int id,float damage,const Vec3& source) {
    if(gameMode!=MODE_EXTRACTION||ex.result||id<=0||id>=32||!std::isfinite(damage)||damage<=0)return;
    auto& s=exLife.slots[id];
    if(net.active()&&!net.isHost()) {
        // Only local environmental damage needs a request. Creature and blast hits
        // are evaluated on the host and arrive as vitals snapshots, never DMG.
        if(id==net.myId()&&s.status==XL_ACTIVE)net.sendModeInput("MI D "+std::to_string(ex.epoch)+" "+std::to_string(s.life)+" "+std::to_string(++exLife.request)+" "+std::to_string(std::min(damage,1000.f)));
        return;
    }
    if(!s.present){s=ExLifeSlot();s.present=true;s.shield=id==extractionLocalId()?spawnShield:5.f;}
    if(s.status!=XL_ACTIVE||s.shield>0)return;
    // All participants use the same host-owned protection clock, including the
    // host. Client-local immunity must never overrule authoritative health.
    if(id==extractionLocalId()) {s.pos=player.pos;s.yaw=player.yaw;}
    else if(auto* p=net.findById(id)){s.pos={p->x,p->y,p->z};s.yaw=p->yaw;}
    float soak=std::min(s.armor,damage*ARMOR_ABSORB);s.armor-=soak;s.health=std::max(0.f,s.health-damage+soak);s.quiet=0;s.heal=0;
    if(s.health<=0) {
        s.status=XL_DOWN;s.deadline=exLife.clock+20.0;s.bleed=20;s.age=0;s.progress=0;s.reviver=-1;s.holdTarget=-1;s.healHeld=false;
        // Pick an open fall direction without moving the body anchor through walls.
        float best=-1;for(int n=0;n<8;n++) {
            float yaw=s.yaw+n*PI*.25f;Vec3 d(std::sin(yaw),0,std::cos(yaw)),normal;float t=1.9f;
            rayWorld(s.pos+Vec3(0,.4f,0),d,1.9f,t,normal);
            if(t>best){best=t;s.tilt=0;s.lift=0;s.holdOrigin={yaw,0,0};}
        }
        s.yaw=s.holdOrigin.x;
        Vec3 d(std::sin(s.yaw),0,std::cos(s.yaw)),normal;float ground=2;
        if(rayWorld(s.pos+d*1.2f+Vec3(0,1.5f,0),{0,-1,0},3,ground,normal)) {
            float rise=1.5f-ground;s.tilt=clampf(std::atan2(rise,1.2f),-.3f,.3f);s.lift=std::max(0.f,rise*.25f);
        }
        logLine("[exlife] down id=%d life=%d deadline=%.3f",id,s.life,s.deadline);
    }
    if(id==extractionLocalId())hudFxPlayerHurt(damage,source);
    exLife.dirty=true;extractionLifeApply();
}
void Game::extractionLifeApply() {
    int me=extractionLocalId();
    for(int id=1;id<32;id++) {
        auto& s=exLife.slots[id];if(!s.present)continue;
        if(id<REVIVE_SLOTS){revive[id].downed=s.status==XL_DOWN;revive[id].bleed=s.bleed;revive[id].progress=s.progress;revive[id].reviver=s.reviver;revivePos[id]=s.pos;}
        if(auto* p=net.findById(id)){p->health=s.health;p->alive=s.status==XL_ACTIVE;if(!p->alive){p->x=s.pos.x;p->y=s.pos.y;p->z=s.pos.z;}}
        if(id!=me)continue;
        if(s.health<player.health){player.lastDamage=0;player.damageFlash=.35f;player.shake=.15f;audio.play(SND_HURT,.4f);}
        if(s.armor<player.armor)hfx.armorFlash=std::max(hfx.armorFlash,.4f);
        player.health=s.health;player.armor=s.armor;
        if(s.status!=XL_ACTIVE) {
            if(state!=ST_DEAD){player.deathTimer=0;captureMouse(false);}
            state=ST_DEAD;player.pos=s.pos;player.vel=Vec3(0,0,0);player.rootT=0;
            aiming=false;mouseDown[0]=false;meleeTimer=throwTimer=0;cooking=false;actQueue=ActionQueue();
            for(auto& w:weapons)w.reloading=false;
        } else if(state==ST_DEAD||(exLife.appliedLife>0&&s.life>exLife.appliedLife)) {
            // Apply an authoritative rescue atomically to the actual operator,
            // not only its visible corpse/vitals. Preserve scarce ammunition.
            state=ST_PLAY;player.pos=s.pos;player.vel=Vec3();player.launch=rpg::Launch();player.lastDamage=0;
            prt.camOn=false;prt.kc.skip();prt.kcPending.clear();prt.kcOffered=false;player.deathTimer=0;
            player.rootT=std::max(0.f,s.recovery);player.rootImmuneT=0;
            player.mantleT=player.mantleCd=0;player.eye=.4f;player.eyeV=0;
            player.crouched=player.sprinting=player.walking=crouchLatch=false;
            player.stamina=1;player.staminaDelay=0;player.landDip=player.landDipV=0;
            aiming=adsLatch=cooking=false;adsT=scopeFade=cookT=0;
            meleeTimer=throwTimer=lungeT=lungeLeft=0;wpnMenuOpen=wpnMenuSticky=false;upg.open=false;
            gadgetPickOpen=false;msUi.open=false;actQueue=ActionQueue();
            for(auto& w:weapons){reloadCancel(w);w.switchTimer=0;}
            spawnShield=0;clearGameplayInput();captureMouse(true);audio.play(SND_UI,.45f);
        }
        if(s.status==XL_ACTIVE)exLife.appliedLife=s.life;
    }
}
void Game::extractionLifeLine(const std::string& line) {
    std::istringstream in(line);std::string tag;int epoch,seq;
    if(!(in>>tag>>epoch>>seq)||epoch!=ex.epoch||seq<1)return;
    if(tag=="XV") {
        int id;ExLifeSlot s;
        if(!(in>>id>>s.status>>s.life>>s.health>>s.armor>>s.bleed>>s.progress>>s.reviver>>s.kits>>s.recovery>>s.age>>s.pos.x>>s.pos.y>>s.pos.z>>s.yaw>>s.tilt>>s.lift>>s.heal)||id<1||id>=32||seq<=exLife.slots[id].seen)return;
        for(float f:{s.health,s.armor,s.bleed,s.progress,s.recovery,s.age,s.pos.x,s.pos.y,s.pos.z,s.yaw,s.tilt,s.lift,s.heal})if(!std::isfinite(f)||std::fabs(f)>100000)return;
        if(s.status<0||s.status>3||s.life<1||s.health<0||s.health>100||(s.status==XL_ACTIVE&&s.health<=0)||s.armor<0||s.armor>100||s.bleed<0||s.bleed>20||s.progress<0||s.progress>1||s.kits<0||s.kits>3||s.reviver< -1||s.reviver>=32||s.recovery<0||s.recovery>1.1001f||s.life<exLife.slots[id].life)return;
        s.present=s.status!=XL_ABSENT;s.seen=seq;s.holdLease=exLife.slots[id].holdLease;exLife.slots[id]=s;
        if(!s.present&&id<REVIVE_SLOTS)reviveClear(revive[id]);
    } else if(tag=="XM"&&seq>exLife.medSeen) {
        auto r=exLife.rules;auto counts=exLife.medicine;
        for(int& c:counts)if(!(in>>c)||c<0||c>4)return;
        if(!(in>>r.reviveSeconds>>r.reviveHealth>>r.protection>>r.healSeconds>>r.healAmount>>r.carryLimit))return;
        if(!std::isfinite(r.reviveSeconds+r.reviveHealth+r.protection+r.healSeconds+r.healAmount)||r.reviveSeconds<2||r.reviveSeconds>8||r.healSeconds<1||r.healSeconds>5||r.carryLimit<1||r.carryLimit>3)return;
        exLife.rules=r;exLife.medicine=counts;exLife.medSeen=seq;
    }
}
void Game::extractionLifeUpdate(float dt) {
    bool host=!net.active()||net.isHost();int me=extractionLocalId();
    if(me<1||me>=32)return;
    auto& mine=exLife.slots[me];
    auto rescueInRange=[&](int a,int b){return a>0&&b>0&&a<32&&b<32&&extractionActive(a)&&!gunshipOperator(a)&&!antiAirOperator(a)&&exLife.slots[b].present&&exLife.slots[b].status==XL_DOWN&&a!=b&&length(exLife.slots[a].pos-exLife.slots[b].pos)<2.2f&&lineOfSight(exLife.slots[a].pos+Vec3(0,.6f,0),exLife.slots[b].pos+Vec3(0,.4f,0));};
    int target=-1;float closest=2.2f;
    for(int i=1;i<32;i++)if(rescueInRange(me,i)){float d=length(player.pos-exLife.slots[i].pos);if(d<closest){closest=d;target=i;}}
    bool can=state==ST_PLAY&&extractionActive(me)&&!gunshipOperator(me)&&!antiAirOperator(me)&&!wpnMenuOpen&&!upg.open&&!ex.result;
    int hold=can&&keys['F']?target:-1;bool heal=can&&keys['H'];
    if(target>=0&&can)pressed['F']=false;
    if(!host) {
        exLife.input-=dt;if(exLife.input<=0){net.sendModeInput("MI V "+std::to_string(ex.epoch)+" "+std::to_string(mine.life)+" "+std::to_string(++exLife.request)+" "+std::to_string(hold)+" "+std::to_string(heal?1:0)+" "+std::to_string(exSessionToken));exLife.input=.1f;}
        for(auto& s:exLife.slots){if(s.status==XL_DOWN&&s.reviver<0)s.bleed=std::max(0.f,s.bleed-dt);s.age+=dt;s.recovery=std::max(0.f,s.recovery-dt);}
        extractionLifeApply();return;
    }
    if(ex.result){extractionLifeApply();return;}
    exLife.clock+=dt;
    bool connected[32]={};if(!serverEnabled())connected[me]=true;
    for(auto& p:net.players())if(p.id>0&&p.id<32)connected[p.id]=true;
    for(int id=1;id<32;id++) {
        auto& s=exLife.slots[id];
        if(!connected[id]){if(s.present){s.present=false;s.status=XL_ABSENT;exLife.dirty=true;if(id<REVIVE_SLOTS)reviveClear(revive[id]);}continue;}
        if(!s.present&&s.status!=XL_ABSENT){s=ExLifeSlot();s.present=true;s.shield=5.f;exLife.dirty=true;}
        // A disconnected slot cannot obtain a new life by reconnecting this match.
        if(s.status==XL_ABSENT){s.present=true;s.status=XL_ELIMINATED;s.health=0;exLife.dirty=true;}
        if(s.status==XL_ACTIVE){if(id==me){s.pos=player.pos;s.yaw=player.yaw;}else if(auto* p=net.findById(id)){s.pos={p->x,p->y,p->z};s.yaw=p->yaw;}}
        s.age+=dt;s.shield=std::max(0.f,s.shield-dt);s.recovery=std::max(0.f,s.recovery-dt);s.quiet+=dt;s.holdLease=std::max(0.f,s.holdLease-dt);
        if(s.holdLease<=0||gunshipOperator(id)||antiAirOperator(id)){s.holdTarget=-1;s.healHeld=false;}
    }
    mine.holdTarget=hold;mine.healHeld=heal;mine.holdLease=.35f;
    for(auto& ev:net.evModeIn) {
        if(ev.player<=0||ev.player>=32)continue;
        auto& s=exLife.slots[ev.player];std::istringstream in(ev.line);std::string mi,op;int epoch,life,seq;
        if(!(in>>mi>>op>>epoch>>life>>seq)||mi!="MI"||(op!="V"&&op!="D")||epoch!=ex.epoch||life!=s.life||seq<1||!extractionActive(ev.player))continue;
        int& accepted=op=="D"?s.damageRequest:s.request;if(seq<=accepted)continue;accepted=seq;
        if(op=="V") {
            int t,h;unsigned long long token;
            if(in>>t>>h>>token&&token&&t>=-1&&t<32&&(h==0||h==1)) {
                if(!exLife.identities[ev.player]) {
                    for(int old=1;old<32;old++)if(old!=ev.player&&exLife.identities[old]==token){s.status=XL_ELIMINATED;s.health=0;s.kits=0;exLife.dirty=true;break;}
                    exLife.identities[ev.player]=token;
                }
                if(extractionActive(ev.player)&&!gunshipOperator(ev.player)&&!antiAirOperator(ev.player)){s.holdTarget=t;s.healHeld=h!=0;s.holdLease=.35f;}
            }
        }
        else {float dmg;if(in>>dmg&&std::isfinite(dmg)&&dmg>0&&dmg<=1000)extractionLifeDamage(ev.player,dmg,s.pos);}
    }
    for(int id=1;id<32;id++) {
        auto& s=exLife.slots[id];if(!s.present)continue;
        if(s.status==XL_DOWN) {
            int by=-1;
            if(rescueInRange(s.reviver,id)&&exLife.slots[s.reviver].holdTarget==id)by=s.reviver;
            else for(int j=1;j<32;j++)if(rescueInRange(j,id)&&exLife.slots[j].holdTarget==id){by=j;break;}
            if(by>=0){auto& helper=exLife.slots[by];if(s.reviver!=by)s.holdOrigin=helper.pos;else if(length(helper.pos-s.holdOrigin)>.45f)by=-1;}
            int event=exLifeTick(s,exLife.rules,exLife.clock,dt,by);
            if(event){exLife.dirty=true;logLine("[exlife] %s id=%d life=%d",event==1?"revived":"eliminated",id,s.life);}
        } else if(s.status==XL_ACTIVE) {
            if(s.quiet>12&&s.health<35)s.health=std::min(35.f,s.health+dt*1.5f);
            if(!gunshipOperator(id)&&!antiAirOperator(id)&&s.healHeld&&s.kits>0&&s.health<100&&s.holdTarget<0) {
                if(s.heal<=0)s.holdOrigin=s.pos;
                if(length(s.pos-s.holdOrigin)>.35f||s.quiet<.2f)s.heal=0;
                else s.heal+=dt/exLife.rules.healSeconds;
                if(s.heal>=1){s.kits--;s.health=std::min(100.f,s.health+exLife.rules.healAmount);s.heal=0;exLife.dirty=true;}
            } else s.heal=0;
            bool use=!gunshipOperator(id)&&!antiAirOperator(id)&&(id==me?can&&keys['E']:exUseLease[id]>0);
            if(use&&s.kits<exLife.rules.carryLimit)for(int i=0;i<4;i++)if(exLife.medicine[i]>0&&EX_MEDICINE[i].z>=ex.gate()&&length(s.pos-EX_MEDICINE[i])<2.3f&&lineOfSight(s.pos+Vec3(0,.8f,0),EX_MEDICINE[i]+Vec3(0,.4f,0))){s.kits++;exLife.medicine[i]--;exLife.dirty=true;
                int cache=i==0?2:i==2?6:-1;if(cache>=0&&!(ex.lootMask&(1u<<cache))){ex.lootMask|=1u<<cache;ex.caches++;exSyncT=0;}
                break;}
        }
    }
    extractionLifeApply();exLife.sync-=dt;
    bool joined=exLife.joined!=net.peersJoinedCount();exLife.joined=net.peersJoinedCount();
    if(net.active()&&(exLife.dirty||joined||exLife.sync<=0)) {
        bool reliable=exLife.dirty||joined;int seq=++exLife.sequence;
        for(int id=1;id<32;id++) {auto& s=exLife.slots[id];if(!s.present&&s.status!=XL_ABSENT)continue;
            std::ostringstream out;out.precision(5);out<<"XV "<<ex.epoch<<' '<<seq<<' '<<id<<' '<<s.status<<' '<<s.life<<' '<<s.health<<' '<<s.armor<<' '<<s.bleed<<' '<<s.progress<<' '<<s.reviver<<' '<<s.kits<<' '<<s.recovery<<' '<<s.age<<' '<<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<s.yaw<<' '<<s.tilt<<' '<<s.lift<<' '<<s.heal;
            net.sendExtraction(out.str(),reliable);
        }
        auto& r=exLife.rules;std::ostringstream out;out<<"XM "<<ex.epoch<<' '<<seq;for(int n:exLife.medicine)out<<' '<<n;
        out<<' '<<r.reviveSeconds<<' '<<r.reviveHealth<<' '<<r.protection<<' '<<r.healSeconds<<' '<<r.healAmount<<' '<<r.carryLimit;net.sendExtraction(out.str(),reliable);
        exLife.sync=.2f;exLife.dirty=false;
    }
}
void Game::extractionLifeCamera(float dt) {
    auto& s=exLife.slots[extractionLocalId()];
    prt.camOn=false;
    if(s.status==XL_DOWN) {
        player.yaw-=mouseDX*.0015f;player.pitch=clampf(player.pitch-mouseDY*.0015f,-.6f,.6f);mouseDX=mouseDY=0;
        player.eye=lerpf(1.7f,.34f,smoothstepf(0,1.15f,s.age));
        exLife.heartbeat-=dt;if(exLife.heartbeat<=0){audio.play(SND_HURT,.12f,0,.55f);exLife.heartbeat=2.3f;}
        return;
    }
    if(s.status!=XL_ELIMINATED)return;
    std::vector<int> targets;for(auto& p:net.players())if(!p.local&&extractionActive(p.id))targets.push_back(p.id);
    if(targets.empty())return;
    if(std::find(targets.begin(),targets.end(),prt.spec.target)==targets.end())prt.spec.target=targets.front();
    if(pressed['Q'])prt.spec.target=prog::specCycle(targets,prt.spec.target,-1);
    if(pressed['E'])prt.spec.target=prog::specCycle(targets,prt.spec.target,1);
    if(auto* p=net.findById(prt.spec.target)) {
        Vec3 eye(p->rx,p->ry+1.5f,p->rz),back(std::sin(p->rYaw),.25f,std::cos(p->rYaw));
        float dist=2.5f;while(dist>.2f&&!lineOfSight(eye,eye+back*dist))dist-=.15f;
        Vec3 at=eye+back*dist;prt.camOn=true;prt.camX=at.x;prt.camY=at.y;prt.camZ=at.z;prt.camYaw=p->rYaw;prt.camPitch=-.08f;
    }
}
