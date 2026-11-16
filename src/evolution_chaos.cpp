#include "evolution_chaos.h"
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace {
unsigned mix(unsigned x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
bool finite(float n){return std::isfinite(n)&&std::fabs(n)<2000000.f;}
Vec3 tint(int kind){return kind==EVO_CHAOS_GRAVITY?Vec3(.32f,.77f,1):kind==EVO_CHAOS_PADS?Vec3(.78f,.39f,1):Vec3(1,.66f,.16f);}
}

int EvoChaosState::phase()const {
    if(!enabled||kind==EVO_CHAOS_NONE)return 0;
    return clock>=warningAt&&clock<beginsAt?1:clock>=beginsAt&&clock<endsAt?2:0;
}
const char* evolutionChaosName(int kind){
    switch(kind){case EVO_CHAOS_GRAVITY:return "LOW GRAVITY";case EVO_CHAOS_PADS:return "LAUNCH PADS";case EVO_CHAOS_OVERCLOCK:return "OVERCLOCK";default:return "ARENA CHAOS";}
}
const char* evolutionChaosHint(int kind){
    switch(kind){case EVO_CHAOS_GRAVITY:return "LONGER JUMPS / SOFTER DESCENTS";case EVO_CHAOS_PADS:return "VIOLET FLOOR RINGS LAUNCH EVERYONE";case EVO_CHAOS_OVERCLOCK:return "FASTER RELOADS FOR EVERY PLAYER";default:return "SHARED EVENTS / NO DAMAGE BONUSES";}
}
void evolutionChaosBegin(EvoChaosState& s,int epoch,unsigned seed,bool enabled,float now){
    s=EvoChaosState();s.epoch=epoch;s.seed=seed;s.enabled=enabled;s.clock=std::max(0.f,now);
    s.nextAt=s.clock+45.f+(float)(mix(seed)%12);s.sendAt=s.clock;
}
bool evolutionChaosTick(EvoChaosState& s,float now){
    if(!finite(now)||now<s.clock)return false;
    const int before=s.phase();s.clock=now;
    if(!s.enabled)return false;
    bool changed=false;
    if(now>=s.nextAt){
        ++s.serial;s.kind=1+(int)((mix(s.seed)+s.serial-1)%3);
        // Maps with no safe launch volume still get a useful event. We never
        // place an unsafe pad just to fulfil an arbitrary pad count.
        if(s.kind==EVO_CHAOS_PADS&&s.pads.empty())s.kind=EVO_CHAOS_OVERCLOCK;
        s.warningAt=now;s.beginsAt=now+EVO_CHAOS_WARNING;s.endsAt=s.beginsAt+EVO_CHAOS_DURATION;
        s.nextAt=now+70.f+(float)(mix(s.seed+(unsigned)s.serial)%17);s.leases.clear();changed=true;
    }
    return changed||before!=s.phase();
}
std::string evolutionChaosEncode(const EvoChaosState& s){
    std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"EC "<<s.epoch<<' '<<(s.enabled?1:0)<<' '<<s.seed<<' '<<s.serial<<' '<<s.kind<<' '
        <<s.clock<<' '<<s.warningAt<<' '<<s.beginsAt<<' '<<s.endsAt<<' '<<s.nextAt<<' '<<s.pads.size();
    for(const auto& p:s.pads)out<<' '<<p.x<<' '<<p.y<<' '<<p.z;
    return out.str();
}
bool evolutionChaosDecode(const std::string& line,int epoch,EvoChaosState& s){
    if(line.size()>1000)return false;
    EvoChaosState d;std::string tag,extra;int enabled=0,count=0;
    std::istringstream in(line);
    if(!(in>>tag>>d.epoch>>enabled>>d.seed>>d.serial>>d.kind>>d.clock>>d.warningAt>>d.beginsAt>>d.endsAt>>d.nextAt>>count)||tag!="EC"||d.epoch!=epoch||epoch<=0||enabled<0||enabled>1||d.serial<0||d.serial>100000||d.kind<0||d.kind>3||count<0||count>6)return false;
    d.enabled=enabled!=0;
    for(float t:{d.clock,d.warningAt,d.beginsAt,d.endsAt,d.nextAt})if(!finite(t)||t<0)return false;
    if(d.kind&&(std::fabs(d.beginsAt-d.warningAt-EVO_CHAOS_WARNING)>.02f||std::fabs(d.endsAt-d.beginsAt-EVO_CHAOS_DURATION)>.02f||d.nextAt<d.endsAt))return false;
    if((d.serial==0)!=(d.kind==EVO_CHAOS_NONE))return false;
    for(int i=0;i<count;i++){Vec3 p;if(!(in>>p.x>>p.y>>p.z)||!finite(p.x)||!finite(p.y)||!finite(p.z)||std::fabs(p.x)>20000||std::fabs(p.y)>2000||std::fabs(p.z)>20000)return false;d.pads.push_back(p);}
    if(in>>extra)return false;
    if(s.epoch==epoch&&(d.serial<s.serial||d.clock<s.receivedAt-.001f))return false;
    if(s.epoch==epoch&&d.serial==s.serial&&s.serial>0&&(d.kind!=s.kind||std::fabs(d.beginsAt-s.beginsAt)>.02f))return false;
    d.receivedAt=d.clock;
    // The render/simulation clock may have advanced between UDP heartbeats.
    // Never resurrect an expired effect by rewinding to an older send time.
    if(s.epoch==epoch)d.clock=std::max(d.clock,s.clock);
    d.heardSerial=s.heardSerial;d.heardPhase=s.heardPhase;
    if(s.epoch==epoch&&d.serial==s.serial)d.leases=std::move(s.leases);
    s=std::move(d);return true;
}

void Game::evolutionChaosReset(){
    const bool enabled=pvpEvolutionOn()&&matchApplied.evolutionChaos&&(!net.active()||net.isHost());
    evolutionChaosBegin(evoChaos,pvpEvolutionOn()?pvpm.epoch:0,pvpm.evolutionSeed,enabled,pvpm.t);
    if(!enabled||!pvpm.rules)return;
    // Build at most four pads once per match. Every candidate is connected to
    // an authored low-floor spawn by a full-width walking sweep. Nothing is
    // placed on a roof, in a spawn volume, over water, on a cliff or under a low
    // ceiling. Imported and procedural maps use the same collision queries.
    std::vector<Vec3> spawn;
    for(const auto& p:pvpm.rules->ffa)spawn.push_back(p.pos);
    if(spawn.empty())for(int team=0;team<2;team++)for(const auto& p:pvpm.rules->team[team])spawn.push_back(p.pos);
    if(spawn.empty())return;
    float low=spawn[0].y;for(const auto& p:spawn)low=std::min(low,p.y);
    auto dangerous=[&](const Vec3& p,float radius,float height){
        for(const auto& volume:trav.kills){const auto& b=volume.box;
            if(p.x+radius>b.mn.x&&p.x-radius<b.mx.x&&p.z+radius>b.mn.z&&p.z-radius<b.mx.z&&p.y+height>b.mn.y&&p.y<b.mx.y)return true;}
        return false;
    };
    auto walk=[&](Vec3 from,Vec3 to,Vec3& at){
        const int n=std::max(1,(int)std::ceil(length(to-from)/.45f));at=from;
        for(int i=1;i<=n;i++){
            Vec3 next=lerp(from,to,(float)i/n);next.y=groundHeightAt(next.x,next.z,.38f,at.y,STEP_HEIGHT);
            if(next.x<bounds.minX+1.1f||next.x>bounds.maxX-1.1f||next.z<bounds.minZ+1.1f||next.z>bounds.maxZ-1.1f||
                std::fabs(next.y-at.y)>.5f||circleBlocked(next.x,next.z,next.y,.38f,1.9f,0)||trav.waterAt(next)||dangerous(next,.4f,1.9f))return false;
            at=next;
        }return true;
    };
    const unsigned rotation=mix(evoChaos.seed);
    for(int attempt=0;attempt<160&&evoChaos.pads.size()<4;attempt++){
        const auto& anchor=spawn[(attempt+(rotation%spawn.size()))%spawn.size()];if(anchor.y>low+1.f)continue;
        const float angle=(float)(mix(rotation+attempt)%6283)*.001f;
        const float radius=5.f+(float)(mix(rotation+attempt*47)%650)*.01f;
        Vec3 p; if(!walk(anchor,anchor+Vec3(std::sin(angle)*radius,0,std::cos(angle)*radius),p)||std::fabs(p.y-low)>1.f)continue;
        if(p.x<bounds.minX+2.8f||p.x>bounds.maxX-2.8f||p.z<bounds.minZ+2.8f||p.z>bounds.maxZ-2.8f||dangerous(p,1.6f,4.6f))continue;
        bool safe=true;
        for(const auto& s:spawn)if(length2(p-s)<4.f*4.f){safe=false;break;}
        for(const auto& s:evoChaos.pads)if(length2(p-s)<9.f*9.f){safe=false;break;}
        if(!safe)continue;
        for(int i=0;i<12&&safe;i++){
            const float a=(float)i*PI/6;const Vec3 q=p+Vec3(std::sin(a)*1.55f,0,std::cos(a)*1.55f);
            if(std::fabs(groundHeightAt(q.x,q.z,.38f,p.y,0)-p.y)>.08f||circleBlocked(q.x,q.z,p.y,.4f,4.6f,0)||trav.waterAt(q)||ceilingHeightAt(q.x,q.z,.4f,p.y+.05f)<p.y+4.6f)safe=false;
        }
        if(safe&&!circleBlocked(p.x,p.z,p.y,1.4f,4.6f,0))evoChaos.pads.push_back(p);
    }
}
void Game::evolutionChaosUpdate(float dt){
    if(!pvpEvolutionOn()||pvpm.over){evoChaos.enabled=false;evoChaos.leases.clear();return;}
    if(evoChaos.epoch!=pvpm.epoch)evolutionChaosReset();
    if(!net.active()||net.isHost()){
        const bool changed=evolutionChaosTick(evoChaos,pvpm.t);
        if(net.isHost()&&(changed||pvpm.t>=evoChaos.sendAt)){
            net.sendPvp(evolutionChaosEncode(evoChaos),changed);evoChaos.sendAt=pvpm.t+1.f;
        }
    }else evoChaos.clock+=std::max(0.f,std::min(dt,.25f));
    const int phase=evoChaos.phase();
    if(evoChaos.enabled&&(phase!=evoChaos.heardPhase||evoChaos.serial!=evoChaos.heardSerial)){
        if(phase==1){audio.play(SND_UI,.58f,0,.78f);addFeed(std::string("ARENA CHAOS: ")+evolutionChaosName(evoChaos.kind)+" IN 4 SECONDS",tint(evoChaos.kind));}
        if(phase==2){audio.play(SND_EQUIP,.7f,0,1.3f);audio.play(SND_UI,.46f,0,1.5f);}
        if(phase==0&&evoChaos.heardPhase==2)audio.play(SND_UI,.25f,0,.75f);
    }
    evoChaos.heardPhase=phase;evoChaos.heardSerial=evoChaos.serial;
}
bool Game::evolutionChaosRead(const std::string& line){
    if(line.rfind("EC ",0)!=0)return false;
    if(net.isHost()||!pvpEvolutionOn()||pvpm.over)return true;
    if(evolutionChaosDecode(line,pvpm.epoch,evoChaos))matchApplied.evolutionChaos=evoChaos.enabled;
    return true;
}
float Game::evolutionChaosGravityScale()const{
    return pvpEvolutionOn()&&!pvpm.over&&evoChaos.active(EVO_CHAOS_GRAVITY)?.65f:1.f;
}
float Game::evolutionChaosReloadMul()const{
    return pvpEvolutionOn()&&!pvpm.over&&evoChaos.active(EVO_CHAOS_OVERCLOCK)?1.25f:1.f;
}
float Game::evolutionChaosPadImpulse(int id,int life,const Vec3& feet,bool grounded){
    if(!pvpEvolutionOn()||pvpm.over||!evoChaos.active(EVO_CHAOS_PADS)||!grounded)return 0;
    const auto* p=pvpm.find(id);if(!p||!p->alive||!p->present||p->life!=life)return 0;
    bool inside=false;for(const auto& pad:evoChaos.pads){Vec3 d=feet-pad;if(std::fabs(d.y)<.18f&&d.x*d.x+d.z*d.z<EVO_CHAOS_PAD_RADIUS*EVO_CHAOS_PAD_RADIUS){inside=true;break;}}
    if(!inside||std::fabs(groundHeightAt(feet.x,feet.z,.36f,feet.y,0)-feet.y)>.08f||circleBlocked(feet.x,feet.z,feet.y,.36f,4.4f,0)||ceilingHeightAt(feet.x,feet.z,.36f,feet.y+.05f)<feet.y+4.4f)return 0;
    auto lease=std::find_if(evoChaos.leases.begin(),evoChaos.leases.end(),[&](const EvoChaosPadLease& l){return l.id==id;});
    if(lease!=evoChaos.leases.end()&&lease->life==life&&lease->until>evoChaos.clock)return 0;
    if(lease==evoChaos.leases.end()){evoChaos.leases.push_back({id,life,0});lease=evoChaos.leases.end()-1;}
    lease->life=life;lease->until=evoChaos.clock+1.3f;
    if(id==pvpLocalId())audio.play(SND_JUMP,.55f,0,1.4f);
    return EVO_CHAOS_PAD_IMPULSE;
}
void Game::evolutionChaosDrawWorld(){
    if(!pvpEvolutionOn()||pvpm.over||evoChaos.kind!=EVO_CHAOS_PADS||evoChaos.phase()==0)return;
    if(!wglGetCurrentContext())return;
    static Mesh ringMesh,arrowMesh;static HGLRC context=nullptr;
    if(context!=wglGetCurrentContext()){ringMesh=Mesh();arrowMesh=Mesh();context=wglGetCurrentContext();}
    if(!ringMesh.indexCount){
        MeshBuilder ring,arrow;
        for(int i=0;i<24;i++){
            const float a=i*PI/12;
            ring.addBoxMat(Mat4::translation(Vec3(std::sin(a),0,std::cos(a)))*Mat4::rotationY(a),Vec3(.16f,.025f,.04f),Vec3(1));
        }
        for(int sign:{-1,1})arrow.addBoxMat(Mat4::translation(Vec3(sign*.11f,0,0))*Mat4::rotationZ(sign*-.7f),Vec3(.22f,.035f,.065f),Vec3(1));
        ringMesh=ring.build();arrowMesh=arrow.build();
    }
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uRoughness",.35f);sceneShader.set1f("uRough",.35f);sceneShader.set1f("uSpecular",.2f);sceneShader.set1f("uMetal",0);sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",1.2f);
    const float power=evoChaos.phase()==1?.25f+.15f*std::sin(evoChaos.clock*9):.78f+.18f*std::sin(evoChaos.clock*5);
    const Vec3 c=tint(EVO_CHAOS_PADS)*power;sceneShader.set3f("uBaseColor",c.x,c.y,c.z);
    for(const auto& p:evoChaos.pads){
        if(length2(p-cameraPos())>90*90)continue;
        for(int ring=0;ring<2;ring++){
            const float r=ring?.98f:1.25f;
            sceneShader.setMat4("uModel",Mat4::translation(p+Vec3(0,.045f+ring*.025f,0))*Mat4::rotationY((ring?1:-1)*evoChaos.clock*.7f)*Mat4::scaling(Vec3(r,1,r)));ringMesh.draw();
        }
        for(int i=0;i<3;i++){
            const float h=.12f+std::fmod(evoChaos.clock*.9f+i*.3f,.9f),w=1-h*.45f;
            sceneShader.setMat4("uModel",Mat4::translation(p+Vec3(0,h,0))*Mat4::scaling(Vec3(w,w,1)));arrowMesh.draw();
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uRough",.55f);sceneShader.set1f("uSpecular",.02f);sceneShader.set3f("uBaseColor",1,1,1);
}
void Game::evolutionChaosDrawHud(){
    if(!pvpEvolutionOn()||pvpm.over||!evoChaos.enabled)return;
    const int phase=evoChaos.phase();if(!phase)return;
    const auto layout=hudLayout((float)width,(float)height);
    const float ui=layout.ui,w=300*ui,x=width-w-22*ui,y=layout[HE_STATS].b()+10*ui;
    const Vec3 c=tint(evoChaos.kind);const float pulse=phase==1?.68f+.32f*std::fabs(std::sin(evoChaos.clock*6)):1;
    hud.rect(x,y,w,85*ui,Vec4(.018f,.025f,.04f,.9f));hud.rect(x,y,4*ui,85*ui,Vec4(c.x,c.y,c.z,pulse));
    char label[100];const float remaining=phase==1?evoChaos.beginsAt-evoChaos.clock:evoChaos.endsAt-evoChaos.clock;
    std::snprintf(label,sizeof(label),"%s  /  %02d",phase==1?"CHAOS INCOMING":"ARENA CHAOS",(int)std::ceil(remaining));
    hud.text(fontSmall,x+15*ui,y+10*ui,.32f*ui,Vec4(c.x,c.y,c.z,1),label);
    hud.text(fontSmall,x+15*ui,y+30*ui,.53f*ui,Vec4(1,1,1,1),evolutionChaosName(evoChaos.kind));
    const std::string hint=evolutionChaosHint(evoChaos.kind);
    hud.text(fontSmall,x+15*ui,y+54*ui,hudFit(.32f*ui,fontSmall.measure(hint,.32f*ui),w-30*ui),Vec4(.75f,.81f,.9f,1),hint);
    const float frac=clampf(remaining/(phase==1?EVO_CHAOS_WARNING:EVO_CHAOS_DURATION),0,1);
    hud.rect(x+15*ui,y+75*ui,(w-30*ui)*frac,3*ui,Vec4(c.x,c.y,c.z,.9f));
    if(phase==1){
        const float n=remaining-std::floor(remaining),r=(19.f+8.f*(1-n))*ui;
        for(int i=0;i<24;i++){
            const float a=i*PI/12,b=(i+.72f)*PI/12;
            hud.line(x+w-37*ui+std::sin(a)*r,y+39*ui+std::cos(a)*r,x+w-37*ui+std::sin(b)*r,y+39*ui+std::cos(b)*r,2*ui,Vec4(c.x,c.y,c.z,.45f+.35f*n));
        }
    }
}

// Native renderer fixture: each capture is an isolated process. Gameplay
// tests above exercise the physics; this stages the actual map, pads and HUD
// with normal scene lighting so their readability can also be inspected.
void evolutionChaosNativeProbe(Game& g,float dt){
    const char* requested=std::getenv("MW4_EVO_CHAOS_PROBE");if(!requested||!*requested)return;
    static bool initialized=false,reported=false;static Vec3 camera,pad;static float elapsed=0;
    const std::string scene=requested;
    const int kind=scene=="gravity"?EVO_CHAOS_GRAVITY:scene=="overclock"?EVO_CHAOS_OVERCLOCK:EVO_CHAOS_PADS;
    if(!initialized){
        initialized=true;g.pvpStop();g.matchApplied.evolutionChaos=true;g.pvpBotCount=0;g.state=ST_PLAY;g.clearGameplayInput();
        if(!g.pvpStart(PVP_EVOLUTION)||g.evoChaos.pads.empty()){logLine("[evolution-chaos-probe] FAILED no playable launch floor");return;}
        pad=g.evoChaos.pads[0];camera=pad+Vec3(0,0,6);
        for(int i=0;i<16;i++){
            const float a=i*PI/8;Vec3 p=pad+Vec3(std::sin(a)*5.5f,0,std::cos(a)*5.5f);
            p.y=g.groundHeightAt(p.x,p.z,.36f,pad.y,STEP_HEIGHT);
            if(std::fabs(p.y-pad.y)<.3f&&!g.circleBlocked(p.x,p.z,p.y,.36f,1.9f,0)&&g.lineOfSight(p+Vec3(0,1.6f,0),pad+Vec3(0,.3f,0))){camera=p;break;}
        }
        g.evoChaos.pads={pad};g.pvpm.t=60;g.evoChaos.serial=1;g.evoChaos.kind=kind;g.evoChaos.enabled=true;
        g.evoChaos.warningAt=scene=="warning"?59:55;g.evoChaos.beginsAt=g.evoChaos.warningAt+4;g.evoChaos.endsAt=g.evoChaos.beginsAt+14;g.evoChaos.nextAt=130;
        g.enemies.clear();g.evolutionPromoteT=0;
        logLine("[evolution-chaos-probe] initialized scene=%s pads=%d mode=%d",requested,(int)g.evoChaos.pads.size(),g.pvpm.mode);
    }
    elapsed+=dt;g.clearGameplayInput();g.state=ST_PLAY;g.player.health=100;g.player.pos=camera;g.player.vel={};g.player.onGround=true;
    Vec3 look=pad+Vec3(0,.25f,0)-(camera+Vec3(0,1.66f,0));g.player.yaw=std::atan2(-look.x,-look.z);g.player.pitch=std::atan2(look.y,std::sqrt(look.x*look.x+look.z*look.z));
    g.evoChaos.clock=scene=="warning"?60.5f:61.5f;g.pvpm.t=g.evoChaos.clock;
    if(!reported&&elapsed>1){reported=true;logLine("[evolution-chaos-probe] scene=%s capture=%d phase=%d gravity=%.2f reload=%.2f pads=%d",requested,g.pvpEvolutionOn()&&g.evoChaos.phase()>0?1:0,g.evoChaos.phase(),g.evolutionChaosGravityScale(),g.evolutionChaosReloadMul(),(int)g.evoChaos.pads.size());}
}
