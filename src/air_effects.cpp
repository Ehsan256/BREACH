#include "game.h"
#include "air_effects.h"
#include <algorithm>
#include <cmath>

namespace {
bool finitePoint(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<1.e12f;}
struct EffectRandom {
    uint32_t seed;
    float unit(){seed=hashU(seed+0x9e3779b9u);return float(seed&0xffffff)/16777216.f;}
    float range(float a,float b){return lerpf(a,b,unit());}
};
Particle makeParticle(Vec3 pos,Vec3 vel,Vec3 color,float life,float start,float end,float alpha,int texture,bool additive=false) {
    Particle p;p.pos=pos;p.vel=vel;p.color=color;p.life=p.maxLife=life;p.size0=start;p.size1=end;
    p.alpha=alpha;p.texKind=texture;p.additive=additive?1:0;return p;
}
// Reconstruct already elapsed presentation after an authoritative time correction.
// No collision debris is reconstructed here: that is the bounded combat pool.
void appendAged(std::vector<Particle>& out,Particle p,float age) {
    if(age<p.delay){p.delay-=age;out.push_back(p);return;}
    age-=p.delay;p.delay=0;
    if(age>=p.life)return;
    p.life-=age;p.rot+=p.rotVel*age;
    if(p.drag>.001f) {
        const float decay=std::exp(-p.drag*age),integral=(1-decay)/p.drag;
        p.pos+=p.vel*integral;
        p.pos.y-=p.gravity*(age-integral)/p.drag;
        p.vel*=decay;p.vel.y-=p.gravity*integral;
    } else {p.pos+=p.vel*age-Vec3(0,.5f*p.gravity*age*age,0);p.vel.y-=p.gravity*age;}
    out.push_back(p);
}
}

bool AirEffectState::claim(int strike,int bomb,int stage) {
    if(strike<=0||bomb<0||bomb>=8||stage<0||stage>=3)return false;
    auto it=claims.find(strike);
    if(it==claims.end()) {
        if(claims.size()>=AIR_EFFECT_CLAIM_LIMIT)return false;
        it=claims.emplace(strike,AirEffectClaim()).first;
    }
    const unsigned bit=1u<<(bomb*3+stage);
    if(it->second.mask&bit)return false;
    it->second.mask|=bit;it->second.remaining=24;return true;
}
void AirEffectState::queue(const AirEffectSound& sound) {
    if(!finitePoint(sound.pos)||!std::isfinite(sound.delay+sound.volume+sound.pitch+sound.priority)||sound.volume<=0||sound.delay<0||sound.delay>2.f)return;
    if(sounds.size()<AIR_EFFECT_SOUND_LIMIT){sounds.push_back(sound);return;}
    auto quiet=std::min_element(sounds.begin(),sounds.end(),[](const AirEffectSound& a,const AirEffectSound& b){return a.priority<b.priority;});
    if(quiet->priority<sound.priority)*quiet=sound;
}
int airEffectParticleCap(int quality){return quality<=0?150:quality==1?220:280;}
int airEffectLod(float distance,int quality) {
    if(!std::isfinite(distance)||distance<0||distance>240)return -1;
    if(distance>105||quality<=0)return 0;
    if(distance>48||quality==1)return 1;
    return 2;
}

void airBuildImpactParticles(const AirEffectRecipe& recipe,float age,std::vector<Particle>& out) {
    if(!finitePoint(recipe.pos)||!finitePoint(recipe.normal)||!finitePoint(recipe.dust)||!std::isfinite(recipe.radius)||recipe.radius<=0||!std::isfinite(age)||age<0||age>12)return;
    const int lod=airEffectLod(recipe.distance,recipe.quality);if(lod<0)return;
    const float radius=clampf(recipe.radius,2.f,12.f),scale=radius/8.f;
    const Vec3 normal=length2(recipe.normal)>.01f?normalize(recipe.normal):Vec3(0,1,0);
    const Vec3 side=normalize(cross(normal,std::fabs(normal.y)>.9f?Vec3(0,0,1):Vec3(0,1,0))),forward=cross(side,normal);
    EffectRandom random{recipe.seed};const Vec3 at=recipe.pos+normal*.06f;
    auto add=[&](Particle p){appendAged(out,p,age);};

    // A single short pressure flash. No full-screen overlay or stacked white spheres.
    add(makeParticle(at+normal*.18f,{},Vec3(1,.86f,.61f),.085f,2.8f*scale,6.8f*scale,.68f,2,true));
    Particle core=makeParticle(at+normal*.75f,normal*1.8f,{1,.49f,.11f},.46f,2.3f*scale,6.4f*scale,.63f,5,true);
    core.drag=2.5f;add(core);

    // Smoke is allocated before decorative detail so a busy barrage retains its
    // readable rising aftermath even when the global budget trims later layers.
    const int smokeCount=lod==2?9:lod==1?6:3;
    for(int i=0;i<smokeCount;i++) {
        const float angle=random.range(0,2*PI),spread=random.range(.12f,.65f)*scale;
        const Vec3 radial=side*std::cos(angle)+forward*std::sin(angle);
        const float grey=random.range(.105f,.19f);
        Particle smoke=makeParticle(at+radial*spread+normal*random.range(.35f,1.2f),
            radial*random.range(.25f,.85f)+Vec3(.30f,random.range(1.8f,3.3f),.12f),
            Vec3(grey,grey*.96f,grey*.89f),random.range(6.5f,9.2f),random.range(.8f,1.5f)*scale,
            random.range(4.f,6.f)*scale,lod==0?.38f:.49f,3);
        smoke.delay=.16f+i*.095f;smoke.drag=.26f;smoke.gravity=-.12f;
        smoke.rot=random.range(0,2*PI);smoke.rotVel=random.range(-.24f,.24f);add(smoke);
    }
    const int lobes=lod==2?6:lod==1?4:2;
    for(int i=0;i<lobes;i++) {
        const float angle=i*2.39996f+random.range(-.2f,.2f);
        const Vec3 radial=side*std::cos(angle)+forward*std::sin(angle);
        Particle flame=makeParticle(at+normal*random.range(.2f,.8f)+radial*.35f*scale,
            radial*random.range(2.5f,4.8f)*scale+normal*random.range(2.f,4.3f),
            {1,random.range(.27f,.46f),.055f},random.range(.42f,.70f),1.2f*scale,random.range(2.8f,3.6f)*scale,.52f,5,true);
        flame.delay=random.range(.025f,.14f);flame.drag=2.3f;flame.rot=random.range(0,2*PI);flame.rotVel=random.range(-1.5f,1.5f);add(flame);
    }
    // A short broken ground front, followed by slower, irregular dust tongues.
    // Only horizontal surfaces receive a projected ring; wall impacts use their tangent plane.
    if(normal.y>.65f) {
        Particle ring=makeParticle(at,{},recipe.dust*1.5f,.56f,.8f,radius*1.95f,.24f,4);
        ring.orient=1;ring.rot=random.range(0,2*PI);add(ring);
    }
    const int dustCount=lod==2?10:lod==1?6:3;
    for(int i=0;i<dustCount;i++) {
        const float angle=2*PI*(i+random.range(-.18f,.18f))/dustCount;
        const Vec3 radial=side*std::cos(angle)+forward*std::sin(angle);
        Particle dust=makeParticle(at+radial*.35f+normal*.12f,radial*random.range(7.f,10.5f)*scale+normal*random.range(.18f,.70f),
            recipe.dust,random.range(1.5f,2.8f),.65f*scale,random.range(2.6f,3.6f)*scale,.34f,3);
        dust.drag=1.35f;dust.delay=random.range(.035f,.14f);dust.rot=random.range(0,2*PI);dust.rotVel=random.range(-.4f,.4f);add(dust);
    }
    const int sparks=lod==2?10:lod==1?5:0;
    for(int i=0;i<sparks;i++) {
        const float angle=random.range(0,2*PI);Vec3 radial=side*std::cos(angle)+forward*std::sin(angle);
        Particle spark=makeParticle(at+normal*.25f,radial*random.range(3.5f,7.5f)*scale+normal*random.range(3.f,8.f),
            {1,random.range(.46f,.72f),.14f},random.range(.28f,.65f),.028f,.012f,.62f,0,true);
        spark.streak=.22f;spark.gravity=8.f;spark.drag=.8f;add(spark);
    }
    // Small, short residual hot spots. These are presentation, never invisible fire damage.
    const int embers=lod==2?3:lod==1?2:1;
    for(int i=0;i<embers;i++) {
        Vec3 radial=side*random.range(-.75f,.75f)+forward*random.range(-.75f,.75f);
        Particle ember=makeParticle(at+radial*scale+normal*.15f,normal*.22f,{.71f,.17f,.025f},random.range(2.1f,3.5f),.55f*scale,1.15f*scale,.27f,5,true);
        ember.delay=.55f+i*.15f;ember.drag=.9f;ember.rot=random.range(0,2*PI);add(ember);
    }
}

void Game::airEffectsReset(){airEffects=AirEffectState();}

void Game::airBombCue(const AirStrike& strike,const AirBomb& bomb,int index,bool incoming) {
    if(!bomb.valid||!finitePoint(bomb.release)||!finitePoint(bomb.impact)||!airEffects.claim(strike.id,index,incoming?1:0))return;
    Vec3 pos=incoming?airBombPosition(bomb,std::max(bomb.releaseAt,bomb.impactAt-.8f)):bomb.release;
    const Vec3 eye=gunshipActive()?gunshipCameraPos():cameraPos();
    const float distance=length(pos-eye);if(distance>220)return;
    AirEffectSound cue;cue.pos=pos;cue.sound=incoming?SND_AIR_INCOMING:SND_AIR_RELEASE;
    cue.volume=incoming?.61f:.39f;cue.pitch=1.f+float(index-1)*.025f;
    // Incoming warning must finish by collision, so only the physical release
    // receives propagation delay. Host event time, not a new timer, owns warning timing.
    cue.delay=incoming?0.f:std::min(.4f,distance/343.f);cue.priority=cue.volume/(1+distance*.035f);airEffects.queue(cue);
}

void Game::airBombImpact(const AirStrike& strike,const AirBomb& bomb,int index,float effectAge) {
    if(!bomb.valid||!finitePoint(bomb.impact)||!finitePoint(bomb.normal)||!std::isfinite(bomb.radius)||bomb.radius<=0||!std::isfinite(effectAge)||effectAge<0||!airEffects.claim(strike.id,index,2))return;
    const Vec3 eye=gunshipActive()?gunshipCameraPos():cameraPos();const float distance=length(bomb.impact-eye);
    const Vec3 normal=length2(bomb.normal)>.01f?normalize(bomb.normal):Vec3(0,1,0);
    const Vec3 origin=bomb.impact+normal*.10f;
    // A time correction can restore lingering smoke but cannot replay an old
    // blast, camera impulse, physical debris burst or loud impact sound.
    if(effectAge<.25f) {
        combatBlast(origin,bomb.radius);
        auto queue=[&](SoundId sound,float volume,float delay,float pitch) {
            if(distance>260)return;
            AirEffectSound cue;cue.pos=origin;cue.sound=sound;cue.volume=volume;cue.pitch=pitch;
            cue.delay=std::max(0.f,distance/343.f+delay-effectAge);cue.priority=volume/(1+distance*.035f);airEffects.queue(cue);
        };
        queue(SND_AIR_IMPACT,.92f,0,1.f+index*.018f);
        queue(SND_AIR_RUMBLE,.60f,.055f,.96f+index*.015f);
        if(distance<65)queue(SND_AIR_DEBRIS,.32f,.24f,1.f+index*.045f);
    }
    if(airEffectLod(distance,gfxQuality)<0)return;
    AirEffectRecipe recipe;recipe.pos=origin;recipe.normal=normal;recipe.radius=bomb.radius;recipe.distance=distance;recipe.quality=gfxQuality;
    recipe.seed=hashU(uint32_t(strike.id)*7919u+uint32_t(index)*877u);
    const int material=surfaceKindAt(bomb.impact);
    if(material==SURF_WOOD)recipe.dust={.32f,.235f,.145f};
    else if(material==SURF_CONCRETE||material==SURF_ASPHALT)recipe.dust={.36f,.35f,.32f};
    else if(material==SURF_SAND)recipe.dust={.43f,.36f,.24f};
    else if(material==SURF_METAL)recipe.dust={.29f,.30f,.31f};
    std::vector<Particle> particles;particles.reserve(48);airBuildImpactParticles(recipe,effectAge,particles);
    const size_t available=std::max(0,airEffectParticleCap(gfxQuality)-int(fx.ps.size()));
    fx.ps.insert(fx.ps.end(),particles.begin(),particles.begin()+std::min(available,particles.size()));
    if(effectAge<.09f&&lightFx.size()<16) {
        LightFx flash;flash.pos=origin+normal*.75f;flash.color={1,.79f,.43f};flash.radius=std::min(22.f,bomb.radius*2.2f);
        flash.maxT=.12f;flash.t=.12f-effectAge;lightFx.push_back(flash);
    }
    if(effectAge<.55f&&distance<100&&lightFx.size()<16) {
        LightFx glow;glow.pos=origin+normal*.4f;glow.color={.90f,.25f,.055f};glow.radius=std::min(10.f,bomb.radius);
        glow.maxT=.68f;glow.t=.68f-effectAge;lightFx.push_back(glow);
    }
    // The collision plane supplies the exact ground/roof/wall, not a ground-y guess.
    if(effectAge<25&&fx.decals.size()<size_t(std::max(0,fx.decalCap))) {
        Decal scorch;scorch.kind=1;scorch.pos=bomb.impact+normal*.012f;scorch.normal=normal;
        scorch.size=clampf(bomb.radius*.43f,1,4.f);scorch.rot=float(recipe.seed&65535)/65535.f*2*PI;
        scorch.color={.047f,.040f,.033f};scorch.alpha=.72f;scorch.maxLife=28;scorch.life=28-effectAge;
        fx.decals.push_back(scorch);
    }
}

void Game::airEffectsUpdate(float dt) {
    if(!std::isfinite(dt)||dt<=0)return;dt=std::min(dt,.25f);
    for(auto it=airEffects.claims.begin();it!=airEffects.claims.end();) {
        it->second.remaining-=dt;if(it->second.remaining<=0)it=airEffects.claims.erase(it);else ++it;
    }
    const bool operatorView=gunshipActive();
    const Vec3 eye=operatorView?gunshipCameraPos():cameraPos(),right=operatorView?gunshipCameraRight():cameraRight();
    auto occlusion=[&](const Vec3& pos) {
        const Vec3 delta=eye-pos;const float distance=length(delta);float hit;Vec3 normal;
        return distance>.2f&&airRay(pos,delta/distance,distance-.15f,hit,normal)?1.f:0.f;
    };
    for(auto& cue:airEffects.sounds) {
        cue.delay-=dt;
        if(cue.delay<=0)audio.playAt(SoundId(cue.sound),cue.pos,eye,right,cue.volume,cue.pitch,occlusion(cue.pos));
    }
    airEffects.sounds.erase(std::remove_if(airEffects.sounds.begin(),airEffects.sounds.end(),[](const AirEffectSound& cue){return cue.delay<=0;}),airEffects.sounds.end());
    airEffects.engineClock-=dt;if(airEffects.engineClock>0)return;
    airEffects.engineClock=1.03f;
    // Result/menu branches keep aging FX while aircraft gameplay is stopped.
    // Finish the final impact's queued sound, but never loop a frozen aircraft.
    if(state==ST_MENU||!airAvailable())return;
    // At most two nearby aircraft are audible at once. Refresh from their real
    // moving positions rather than looping a source at the target marker.
    std::vector<const GunshipFlight*> nearby;
    for(const auto& entry:gunship.flights) {
        const auto& flight=entry.second;
        if(!flight.destroyed&&(flight.active||flight.depart<6)&&length2(gunshipPlanePosition(flight)-eye)<240.f*240.f)nearby.push_back(&flight);
    }
    std::sort(nearby.begin(),nearby.end(),[&](const GunshipFlight* a,const GunshipFlight* b){return length2(gunshipPlanePosition(*a)-eye)<length2(gunshipPlanePosition(*b)-eye);});
    for(size_t i=0;i<std::min(size_t(2),nearby.size());i++) {
        const auto& flight=*nearby[i];const Vec3 pos=gunshipPlanePosition(flight);
        GunshipFlight future=flight;future.age+=.1f;if(!future.active)future.depart+=.1f;
        const float approach=(length(pos-eye)-length(gunshipPlanePosition(future)-eye))/.1f;
        const float pitch=clampf(343.f/(343.f-approach),.88f,1.12f);
        const float depart=flight.active?1.f:1.f-smoothstepf(2.5f,6.f,flight.depart);
        audio.playAt(SND_AIR_ENGINE,pos,eye,right,(operatorView?.22f:.48f)*depart,pitch,occlusion(pos)*.65f);
    }
}
