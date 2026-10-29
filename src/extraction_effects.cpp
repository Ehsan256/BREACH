#include "game.h"
#include "extraction_effects.h"
#include "extraction_combat.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
struct FxRandom {
    unsigned state;
    explicit FxRandom(unsigned seed):state(seed?seed:1){}
    float unit(){state=hashU(state+0x9e3779b9u);return float(state&0xffffffu)/16777216.f;}
    float range(float a,float b){return lerpf(a,b,unit());}
};
bool finitePoint(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
int particleCap(int quality){return quality<=0?180:quality==1?280:420;}
Particle particle(Vec3 pos,Vec3 velocity,Vec3 color,float life,float start,float end,float alpha,int shape=3,bool additive=false){
    Particle p;p.pos=pos;p.vel=velocity;p.color=color;p.life=p.maxLife=life;p.size0=start;p.size1=end;
    p.alpha=alpha;p.texKind=shape;p.additive=additive?1:0;return p;
}
bool heavy(int kind){return kind==EX_FX_SLAM||kind==EX_FX_ERUPTION||kind==EX_FX_CHARGE;}
float effectDuration(int kind){
    switch(kind){case EX_FX_POISON_IMPACT:return .8f;case EX_FX_SLAM:return 1.f;case EX_FX_ERUPTION:return .85f;
    case EX_FX_CHARGE:return .55f;case EX_FX_SCREAM:return .72f;case EX_FX_PHASE:return 1.05f;default:return .3f;}
}
}

void Game::extractionPresentAttack(const ExAttackEvent& event) {
    if(gameMode!=MODE_EXTRACTION||event.kind<0||event.kind>=EX_FX_COUNT||!finitePoint(event.pos)||
       !std::isfinite(event.radius)||!std::isfinite(event.intensity)||!exEffects.claim(event.id))return;
    const Vec3 view=cameraPos();float distance=length(view-event.pos);
    if(distance>90)return;
    const int kind=event.kind;float radius=clampf(event.radius,.2f,24.f),intensity=clampf(event.intensity,.25f,2.f);
    const bool visible=lineOfSight(view,event.pos+Vec3(0,.12f,0));
    float occlusion=visible?1.f:.30f;
    SoundId sound=SND_EX_HEAVY_IMPACT;float volume=.58f,pitch=1;
    switch(kind){
    case EX_FX_WINDUP:sound=SND_EX_ATTACK_VOICE;volume=.48f;pitch=.90f;break;
    case EX_FX_POISON_LAUNCH:sound=SND_EX_TOXIC_LAUNCH;volume=.64f;break;
    case EX_FX_POISON_IMPACT:sound=SND_EX_TOXIC_SPLASH;volume=.67f;break;
    case EX_FX_SLAM:sound=SND_EX_SLAM;volume=.87f;pitch=.88f;break;
    case EX_FX_ERUPTION:sound=SND_EX_SLAM;volume=.73f;pitch=1.17f;break;
    case EX_FX_CHARGE:sound=SND_EX_HEAVY_IMPACT;volume=.78f;pitch=.76f;break;
    case EX_FX_SCREAM:sound=SND_EX_CHOIR;volume=.56f;pitch=1.12f;break;
    case EX_FX_PHASE:sound=SND_BOSS_ROAR;volume=.65f;pitch=.8f;break;
    default:break;
    }
    bool vocal=kind==EX_FX_WINDUP||kind==EX_FX_SCREAM||kind==EX_FX_PHASE;
    if(exEffects.sound(vocal))audio.playAt(sound,event.pos,view,cameraRight(),volume*occlusion*std::min(1.2f,intensity),pitch);
    // Anticipation is already shown by the rig and the gameplay telegraph. It
    // must not produce an impact flash or shake before the authoritative strike.
    if(kind==EX_FX_WINDUP)return;
    if(distance<65)exEffects.pulse(event.id,kind,event.pos,radius,intensity,effectDuration(kind));
    if(heavy(kind)&&visible&&distance<20&&player.health>0) {
        float proximity=1-distance/20;
        float amount=(kind==EX_FX_SLAM?.32f:kind==EX_FX_ERUPTION?.24f:.16f)*proximity*proximity*std::min(intensity,1.35f);
        player.shake=std::min(.72f,player.shake+amount); // camera-effects slider is applied by cameraPos/cameraView
    }
    if(distance>60)return;
    const bool poison=kind==EX_FX_POISON_IMPACT||kind==EX_FX_POISON_LAUNCH;
    FxRandom random(unsigned(event.id)*7919u+unsigned(kind)*17u);
    const Vec3 toxic(.22f,.37f,.065f),dust(.27f,.245f,.20f);
    int wanted=kind==EX_FX_POISON_LAUNCH?6:kind==EX_FX_POISON_IMPACT?25:kind==EX_FX_SLAM?43:
               kind==EX_FX_ERUPTION?35:kind==EX_FX_CHARGE?23:kind==EX_FX_MELEE?8:13;
    int count=exEffects.particles(fxCount(wanted),(int)fx.ps.size(),particleCap(gfxQuality));
    for(int i=0;i<count;i++) {
        float angle=random.range(0,2*PI);Vec3 outward(std::cos(angle),0,std::sin(angle));
        float speed=random.range(.8f,heavy(kind)?4.8f:2.6f)*std::min(1.3f,radius*.3f);
        bool debris=i%3==0&&kind!=EX_FX_SCREAM&&kind!=EX_FX_PHASE;
        Vec3 origin=event.pos+Vec3(0,heavy(kind)?.12f:0,0);
        Particle p;
        if(debris) {
            Vec3 color=poison?Vec3(.30f,.46f,.075f):Vec3(.28f,.25f,.20f);
            p=particle(origin,outward*speed+Vec3(0,random.range(1.0f,4.7f),0),color,
                       random.range(.35f,.85f),poison?.045f:.055f,poison?.022f:.035f,.85f,0);
            p.gravity=12;p.bounce=1;p.streak=poison?.10f:0;
        } else {
            Vec3 color=poison?toxic:kind==EX_FX_SCREAM||kind==EX_FX_PHASE?Vec3(.32f,.39f,.46f):dust;
            p=particle(origin+outward*random.range(0,.25f),outward*speed+Vec3(0,random.range(.1f,.65f),0),color,
                       random.range(.45f,poison?1.25f:1.f),poison?.18f:.27f,poison?.75f:1.25f,poison?.23f:.25f);
            p.drag=2.4f;p.rot=random.range(0,2*PI);p.rotVel=random.range(-.6f,.6f);
        }
        // The launch is a brief mouth puff, never a persistent fake hazard.
        if(kind==EX_FX_POISON_LAUNCH){p.life=p.maxLife=.24f;p.size1*=.45f;p.alpha*=.7f;}
        fx.ps.push_back(p);
    }
    if(heavy(kind)||kind==EX_FX_POISON_IMPACT) {
        float t=0;Vec3 normal;
        if(rayWorld(event.pos+Vec3(0,.3f,0),Vec3(0,-1,0),2.5f,t,normal)&&fx.decals.size()<(size_t)std::min(fx.decalCap,128)) {
            Decal mark;mark.pos=event.pos+Vec3(0,.3f-t+.008f,0);mark.normal=normal;mark.kind=poison?2:1;
            mark.color=poison?Vec3(.10f,.15f,.035f):Vec3(.095f,.085f,.07f);mark.alpha=poison?.45f:.32f;
            mark.size=std::min(radius*.55f,1.8f);mark.rot=random.range(0,2*PI);mark.life=mark.maxLife=poison?4.f:8.f;
            fx.decals.push_back(mark);
        }
    }
    if(visible&&lightFx.size()<12&&(heavy(kind)||kind==EX_FX_POISON_IMPACT||kind==EX_FX_POISON_LAUNCH)) {
        LightFx light;light.pos=event.pos+Vec3(0,.22f,0);light.color=poison?Vec3(.28f,.65f,.10f):Vec3(.75f,.57f,.33f);
        light.radius=poison?4.5f:8.f;light.t=light.maxT=poison?.10f:.13f;lightFx.push_back(light);
    }
}

void Game::extractionUpdateCombatEffects(float dt) {
    if(gameMode!=MODE_EXTRACTION||!std::isfinite(dt)||dt<=0)return;
    exEffects.advance(dt);if(ex.result)return;
    Vec3 view=cameraPos();int used=0;
    for(const auto& projectile:exCombat.projectiles) {
        if(used>=ExCombatEffects::TRAIL_CAP)break;
        if(projectile.id<=0||projectile.life<=0||!finitePoint(projectile.pos)||length2(projectile.pos-view)>65*65)continue;
        used++;auto& trail=exEffects.trail(projectile.id,projectile.pos);trail.emit+=std::min(dt,.1f);
        Vec3 previous=trail.previous;trail.previous=projectile.pos;
        if(trail.emit<.045f)continue;trail.emit=0;
        // Snapshot corrections/teleports never draw a trail through intervening walls.
        float travel=length(projectile.pos-previous);if(travel>3)continue;
        int wanted=travel>.65f?2:1;
        int count=exEffects.particles(wanted,(int)fx.ps.size(),particleCap(gfxQuality));
        for(int i=0;i<count;i++) {
            Vec3 p=lerp(previous,projectile.pos,(i+.5f)/std::max(1,count));
            Particle vapor=particle(p,Vec3(0,.16f,0)-projectile.vel*.025f,{.21f,.31f,.075f},.40f,.10f,.40f,.19f);
            vapor.drag=1.9f;vapor.rot=hashf(unsigned(projectile.id)*37u+unsigned(gameTime*20))*PI*2;fx.ps.push_back(vapor);
        }
    }
}

void Game::extractionDrawCombatEffects() {
    if(gameMode!=MODE_EXTRACTION)return;
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uRoughness",.67f);sceneShader.set1f("uSpecular",.055f);
    Vec3 view=cameraPos();int used=0;
    if(!ex.result)for(const auto& projectile:exCombat.projectiles) {
        if(used>=ExCombatEffects::TRAIL_CAP)break;
        if(projectile.life<=0||!finitePoint(projectile.pos)||length2(projectile.pos-view)>75*75)continue;
        used++;Vec3 direction=normalize(projectile.vel);float yaw=std::atan2(direction.x,direction.z);
        float pitch=-std::atan2(direction.y,std::sqrt(direction.x*direction.x+direction.z*direction.z));
        sceneShader.set1f("uEmissive",.32f);sceneShader.set3f("uBaseColor",{.38f,.60f,.10f});
        Mat4 aim=Mat4::rotationY(yaw)*Mat4::rotationX(pitch);
        sceneShader.setMat4("uModel",Mat4::translation(projectile.pos)*aim*Mat4::scaling({.13f,.13f,.24f}));sphereMesh.draw();
        sceneShader.set1f("uEmissive",.08f);sceneShader.set3f("uBaseColor",{.18f,.30f,.055f});
        for(int i=1;i<=2;i++) {
            float r=.09f-.022f*i;
            sceneShader.setMat4("uModel",Mat4::translation(projectile.pos-direction*(i*.18f))*aim*Mat4::scaling({r,r,r*1.5f}));sphereMesh.draw();
        }
    }
    for(const auto& pulse:exEffects.pulses)if(pulse.active()&&length2(pulse.pos-view)<75*75) {
        float t=clampf(pulse.age/pulse.duration,0,1),fade=1-t;
        if(heavy(pulse.kind)||pulse.kind==EX_FX_SCREAM||pulse.kind==EX_FX_PHASE) {
            Vec3 color=heavy(pulse.kind)?Vec3(.52f,.39f,.23f):Vec3(.26f,.47f,.49f);
            sceneShader.set1f("uEmissive",fade*.45f);sceneShader.set3f("uBaseColor",color*(.3f+.7f*fade));
            float radius=pulse.radius*(.12f+.88f*std::sqrt(t));
            sceneShader.setMat4("uModel",Mat4::translation(pulse.pos+Vec3(0,.065f,0))*Mat4::scaling({radius,1,radius}));exRing.draw();
            if(heavy(pulse.kind)) {
                FxRandom random(unsigned(pulse.id)*577u);int shards=gfxQuality<=0?3:6;
                for(int i=0;i<shards;i++) {
                    float angle=random.range(0,2*PI),speed=random.range(.7f,1.5f)*std::min(3.f,pulse.radius*.5f);
                    float age=pulse.age,height=std::max(.025f,(random.range(2.1f,3.8f)*age-5*age*age));
                    Vec3 pos=pulse.pos+Vec3(std::cos(angle)*speed*age,height,std::sin(angle)*speed*age);
                    float size=random.range(.055f,.13f)*(.2f+.8f*fade);
                    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",{.20f,.18f,.14f});
                    sceneShader.setMat4("uModel",Mat4::translation(pos)*Mat4::rotationX(age*7+i)*Mat4::rotationZ(age*11)*Mat4::scaling({size,size*.7f,size*1.3f}));cubeMesh.draw();
                }
            }
        }
        if(heavy(pulse.kind)&&pulse.age<.10f) {
            float flash=1-pulse.age/.10f;sceneShader.set1f("uEmissive",1.1f*flash);
            sceneShader.set3f("uBaseColor",Vec3(.88f,.70f,.43f)*flash);
            sceneShader.setMat4("uModel",Mat4::translation(pulse.pos+Vec3(0,.12f,0))*Mat4::scaling({.3f+(.6f*(1-flash)),.10f,.3f+(.6f*(1-flash))}));sphereMesh.draw();
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.75f);sceneShader.set1f("uSpecular",.08f);
    sceneShader.set3f("uBaseColor",Vec3(1));
}

int runExtractionEffectsTests(Game& game) {
    int failures=0,checks=0;
    auto check=[&](bool condition,const char* name){checks++;if(!condition){failures++;printf("[ex-effects] FAIL %s\n",name);}};
    ExCombatEffects state;
    check(state.claim(7)&&!state.claim(7),"event replay suppressed");
    check(state.claim(5)&&!state.claim(5),"unseen reordered event accepted once");
    check(!state.claim(0)&&!state.claim(-1),"invalid event ids rejected");
    for(int i=8;i<180;i++)state.claim(i);
    check(!state.claim(7)&&!state.claim(100),"old events outside bounded window rejected");
    for(int i=0;i<200;i++)state.pulse(i,EX_FX_SLAM,{0,0,0},3,1,1);
    int active=0;for(auto& p:state.pulses)if(p.active())active++;
    check(active==ExCombatEffects::PULSE_CAP,"fixed pulse storage under event flood");
    state.advance(2);active=0;for(auto& p:state.pulses)if(p.active())active++;
    check(active==0,"all effect pulses expire after hitch");
    state.reset();check(state.particles(200,0,420)==96&&state.particles(1,0,420)==0,"particle burst bounded");
    state.advance(.1f);check(state.particles(100,418,420)==2,"shared particle headroom honored");
    check(state.particles(10,999,420)==0,"overfull particle pool admits nothing");
    state.reset();for(int i=0;i<4;i++)check(state.sound(),"sound burst admitted");
    check(!state.sound(),"sound burst capped");state.advance(.15f);check(state.sound(),"sound budget refills");
    state.reset();check(state.sound(true)&&!state.sound(true),"vocals have cooldown");
    auto& trail=state.trail(1,{1,2,3});trail.emit=.02f;
    check(state.trail(1,{3,2,1}).emit==.02f,"trail state reused");state.advance(.4f);
    check(state.trails[0].id==0,"missing projectile trails expire");
    state.pulse(1,0,{},1,1,1);float tokens=state.soundTokens;state.advance(-1);
    check(state.pulses[0].age==0&&state.soundTokens==tokens,"invalid time cannot refill or age effects");
    // Exercise the actual presentation entry point with a valid on-map position.
    // A replay cannot add particles, light, sound tokens or camera shake.
    auto oldEffects=game.exEffects;auto oldParticles=game.fx.ps;auto oldDecals=game.fx.decals;auto oldLights=game.lightFx;
    int oldMode=game.gameMode;float hp=game.player.health,shake=game.player.shake;
    game.gameMode=MODE_EXTRACTION;game.exEffects.reset();game.fx.ps.clear();game.fx.decals.clear();game.lightFx.clear();
    ExAttackEvent e;e.id=1;e.kind=EX_FX_SLAM;e.pos=game.player.pos+Vec3(0,0,2);e.radius=4;e.intensity=1;
    game.extractionPresentAttack(e);size_t particles=game.fx.ps.size(),lights=game.lightFx.size();float firstShake=game.player.shake;
    game.extractionPresentAttack(e);
    check(game.fx.ps.size()==particles&&game.lightFx.size()==lights&&game.player.shake==firstShake,"presentation replay has no duplicate side effects");
    check(game.player.health==hp,"presentation never applies damage");
    game.exEffects=oldEffects;game.fx.ps=oldParticles;game.fx.decals=oldDecals;game.lightFx=oldLights;game.gameMode=oldMode;game.player.shake=shake;
    printf("[ex-effects] %d checks, %d failures\n",checks,failures);return failures;
}
