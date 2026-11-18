#include "game.h"
#include "air_effects.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

int runAirEffectsTests(Game&) {
    int passed=0,failed=0;
    auto ck=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[air-fx-test] %s %s",ok?"PASS":"FAIL",name);};
    {
        auto fixture=std::make_unique<Game>();auto& lights=*fixture;
        lights.pointLimit=12;lights.lampGain=1;
        for(int i=0;i<16;i++)lights.lamps.push_back({{float(i),2,0},{1,.8f,.5f}});
        const int limits[]={2,4,6,12};bool capped=true;
        for(int quality=0;quality<4;quality++){lights.gfxQuality=quality;lights.updatePointLights();capped&=lights.pointCount==limits[quality];}
        ck("graphics tiers bound local lights to 2/4/6/12 while retaining nearest lamps",capped);
        lights.gfxQuality=1;lights.muzzleLightT=.05f;lights.muzzleLightPos={31,7,19};lights.muzzleLightRadius=6;
        lights.updatePointLights();
        ck("transient weapon lights keep priority ahead of static lamps",lights.pointCount==4&&lights.pointPos[0]==31&&lights.pointPos[1]==7&&lights.pointPos[2]==19);
        lights.pointLimit=0;lights.updatePointLights();
        ck("day maps retain transient lights with no static lamp budget",lights.pointCount==1&&lights.pointPos[0]==31);
    }
    AirEffectRecipe recipe;recipe.pos={0,9,0};recipe.seed=871;recipe.distance=5;
    std::vector<Particle> nearbyParticles,mid,distantParticles,none,late;
    airBuildImpactParticles(recipe,0,nearbyParticles);
    recipe.distance=75;airBuildImpactParticles(recipe,0,mid);
    recipe.distance=180;airBuildImpactParticles(recipe,0,distantParticles);
    recipe.distance=241;airBuildImpactParticles(recipe,0,none);
    ck("actual impact recipe reduces detail with camera distance",nearbyParticles.size()>mid.size()&&mid.size()>distantParticles.size()&&!distantParticles.empty()&&none.empty()&&nearbyParticles.size()<=48);
    recipe.distance=5;recipe.quality=0;std::vector<Particle> low;airBuildImpactParticles(recipe,0,low);
    ck("low graphics quality retains the flash smoke and dust with a smaller budget",low.size()==distantParticles.size()&&low.size()<nearbyParticles.size());
    recipe.quality=2;
    bool finite=true,flash=false,smoke=false,dust=false,ember=false,ring=false;
    for(const auto& p:nearbyParticles) {
        finite&=std::isfinite(p.pos.x+p.pos.y+p.pos.z+p.vel.x+p.vel.y+p.vel.z+p.life+p.delay+p.size1+p.alpha)&&p.life>0&&p.life+p.delay<12&&p.alpha>0&&p.alpha<=.7f;
        flash|=p.texKind==2&&p.life<.1f;
        smoke|=p.texKind==3&&p.life>6&&p.vel.y>1;
        dust|=p.texKind==3&&p.life<3&&length2(Vec3(p.vel.x,0,p.vel.z))>30;
        ember|=p.texKind==5&&p.delay>=.5f&&p.life>2;
        ring|=p.texKind==4&&p.orient==1&&p.size1<=recipe.radius*2;
    }
    ck("detonation has coordinated flash rising plume radial dust fire and bounded ground front",flash&&smoke&&dust&&ember&&ring&&finite);
    airBuildImpactParticles(recipe,3.5f,late);
    ck("aged reconstruction restores aftermath without replaying flash or blast front",!late.empty()&&std::none_of(late.begin(),late.end(),[](const Particle& p){return p.texKind==2||p.texKind==4;})&&std::all_of(late.begin(),late.end(),[](const Particle& p){return p.delay==0&&p.life<p.maxLife;}));
    std::vector<Particle> expired;airBuildImpactParticles(recipe,12,expired);
    ck("all authored particle layers expire",expired.empty());
    AirEffectRecipe wall=recipe;wall.normal={1,0,0};std::vector<Particle> wallParts;airBuildImpactParticles(wall,0,wallParts);
    ck("wall impacts do not project a horizontal ground ring",std::none_of(wallParts.begin(),wallParts.end(),[](const Particle& p){return p.orient==1;}));
    AirEffectRecipe other=recipe;other.seed++;std::vector<Particle> varied;airBuildImpactParticles(other,0,varied);
    ck("separate bombs have deterministic but distinct plume silhouettes",varied.size()==nearbyParticles.size()&&length2(varied[2].pos-nearbyParticles[2].pos)>.001f);
    bool rejected=true;
    for(int invalid=0;invalid<4;invalid++) {
        AirEffectRecipe broken=recipe;float age=0;if(invalid==0)broken.pos.x=NAN;if(invalid==1)broken.radius=-1;if(invalid==2)broken.distance=INFINITY;if(invalid==3)age=NAN;
        std::vector<Particle> result;airBuildImpactParticles(broken,age,result);rejected&=result.empty();
    }
    ck("invalid effects cannot introduce nonfinite particles",rejected);
    AirEffectState claims;
    ck("release incoming and impact each play once per bomb",claims.claim(1,0,0)&&claims.claim(1,0,1)&&claims.claim(1,0,2)&&!claims.claim(1,0,2)&&claims.claim(1,1,2));
    ck("invalid effect event IDs and stages are rejected",!claims.claim(0,0,0)&&!claims.claim(1,8,0)&&!claims.claim(1,0,3));
    for(int id=2;id<=300;id++)claims.claim(id,0,2);
    ck("presentation deduplication storage is bounded",claims.claims.size()==AIR_EFFECT_CLAIM_LIMIT);
    for(int i=0;i<200;i++){AirEffectSound sound;sound.sound=SND_AIR_RUMBLE;sound.volume=.5f;sound.delay=.5f;sound.priority=i;claims.queue(sound);}
    ck("delayed sound queue keeps its cap and preserves nearer louder cues",claims.sounds.size()==AIR_EFFECT_SOUND_LIMIT&&std::all_of(claims.sounds.begin(),claims.sounds.end(),[](const AirEffectSound& cue){return cue.priority>=176;}));

    // Exercise the same Game entry points used by authoritative collision events.
    // Isolate these checks from the rest of the alltests runner's mutable game.
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.gfxQuality=2;g.player.health=100;g.player.pos={0,9,6};g.netDeaths=0;
    g.colliders.push_back({{-100,8,-100},{100,9,100},MAT_CONCRETE});g.buildCollisionGrid();
    AirStrike strike;strike.id=201;strike.owner=1;strike.gunship=true;
    AirBomb bomb;bomb.valid=true;bomb.impact={0,9,0};bomb.normal={0,1,0};bomb.radius=8;bomb.release={0,80,-15};bomb.releaseAt=1;bomb.flightTime=4;bomb.impactAt=5;
    g.airBombCue(strike,bomb,0,false);g.airBombCue(strike,bomb,0,false);g.airBombCue(strike,bomb,0,true);
    ck("production release and incoming audio use independent deduplicated timeline events",g.airEffects.sounds.size()==2);
    g.airEffectsReset();g.airBombImpact(strike,bomb,0,0);
    const auto particleCount=g.fx.ps.size(),soundCount=g.airEffects.sounds.size(),debrisCount=g.combat.debris.size();
    const auto shockCount=g.combat.shocks.size();const float shock=shockCount?g.combat.shocks[0].strength:0;
    ck("actual impact emits layers sound colliding surface fragments and bounded camera shock",particleCount>10&&soundCount==3&&debrisCount>0&&shockCount==1&&shock>0&&shock<=.68f);
    ck("aftermath decal is on the actual elevated collision plane",!g.fx.decals.empty()&&std::fabs(g.fx.decals[0].pos.y-9.012f)<.001f&&g.fx.decals[0].normal.y>.99f);
    g.airBombImpact(strike,bomb,0,0);
    ck("duplicate impact cannot repeat particles sound debris or camera impulses",g.fx.ps.size()==particleCount&&g.airEffects.sounds.size()==soundCount&&g.combat.debris.size()==debrisCount&&g.combat.shocks.size()==shockCount);
    ck("effects do not alter damage position velocity or aim",g.player.health==100&&length2(g.player.pos-Vec3(0,9,6))<.001f&&length2(g.player.vel)<.001f&&g.player.yaw==0&&g.player.pitch==0);
    g.airEffectsReset();g.combatReset();g.fx.clear();g.lightFx.clear();
    g.airBombImpact(strike,bomb,1,3.5f);
    ck("late impact reconstruction never replays sound shock or physical debris",g.airEffects.sounds.empty()&&g.combat.shocks.empty()&&g.combat.debris.empty()&&!g.fx.ps.empty()&&g.lightFx.empty());
    g.airEffectsReset();g.combatReset();g.fx.clear();g.lightFx.clear();
    g.colliders.push_back({{-5,9,2},{5,15,3},MAT_CONCRETE});g.buildCollisionGrid();
    g.airBombImpact(strike,bomb,0,0);
    ck("solid cover attenuates the real camera shock",g.combat.shocks.size()==1&&g.combat.shocks[0].strength<shock*.25f);
    g.colliders.resize(1);g.buildCollisionGrid();g.airEffectsReset();g.combatReset();g.fx.clear();g.lightFx.clear();
    GunshipFlight flight;flight.owner=1;flight.life=1;flight.id=1;flight.active=true;g.gunship.flights[1]=flight;
    g.airBombImpact(strike,bomb,0,0);
    ck("remote aircraft operator camera is not shaken by a blast beside the seated body",g.gunshipActive()&&g.combat.shocks.empty());
    g.gunship.flights.clear();
    bool bounded=true;
    for(int quality=0;quality<=2;quality++) {
        g.gfxQuality=quality;g.airEffectsReset();g.combatReset();g.fx.clear();g.lightFx.clear();
        for(int id=1;id<=32;id++)for(int index=0;index<3;index++) {
            strike.id=300+id;g.airBombImpact(strike,bomb,index,0);
            bounded&=g.fx.ps.size()<=size_t(airEffectParticleCap(quality))&&g.airEffects.sounds.size()<=AIR_EFFECT_SOUND_LIMIT&&g.combat.debris.size()<=COMBAT_DEBRIS_LIMIT&&g.combat.shocks.size()<=COMBAT_SHOCK_LIMIT&&g.lightFx.size()<=16&&g.fx.decals.size()<=size_t(g.fx.decalCap);
        }
    }
    ck("32 simultaneous three-bomb strikes respect particle audio light debris and shock budgets",bounded);
    for(int step=0;step<320;step++)g.updateFX(.1f);
    ck("repeated strike aftermath and all queued local state expire",g.fx.ps.empty()&&g.fx.decals.empty()&&g.combat.debris.empty()&&g.combat.shocks.empty()&&g.airEffects.sounds.empty()&&g.airEffects.claims.empty()&&g.lightFx.empty());
    // The outcome branch calls updateFX without gameplay updateTimers. A lethal
    // final strike must not leave its light or shake frozen behind the results.
    LightFx lastLight;lastLight.t=lastLight.maxT=.5f;lastLight.radius=10;g.lightFx.push_back(lastLight);
    g.player.shake=.5f;g.pvpm.active=true;g.pvpm.over=true;
    for(int step=0;step<12;step++)g.updateFX(.1f);
    ck("final-kill light and camera shake expire on the results-screen FX path",g.lightFx.empty()&&g.player.shake==0);
    g.pvpm.active=false;g.pvpm.over=false;
    g.airEffects.claim(88,0,0);g.airEffectsReset();
    ck("round reset clears presentation claims and pending sounds",g.airEffects.claims.empty()&&g.airEffects.sounds.empty()&&g.airEffects.engineClock==0);
    ck("all original aircraft cues have finite varied bounded samples at both supported test rates",airAudioRegression());
    // Exercise the shipping spatial mixer, not just the unattenuated source bank.
    // No device is opened: the same voices and limiter render to a PCM buffer.
    Audio mixer;const bool offline=mixer.initOffline(false,false);
    struct Signal {double rms=0,brightness=0,left=0,right=0;};
    auto spatial=[&](SoundId id,Vec3 pos,float covered) {
        Signal result;if(!offline)return result;
        mixer.resetVoices();mixer.playAt(id,pos,Vec3(),{1,0,0},.85f,1,covered);
        const int frames=int(mixer.sampleRateHz()*1.8f);std::vector<short> pcm(size_t(frames)*2);
        mixer.renderOffline(pcm.data(),frames);
        double energy=0,difference=0;float previous=0;
        for(int i=0;i<frames;i++) {
            const float left=pcm[i*2]/32768.f,right=pcm[i*2+1]/32768.f,mono=(left+right)*.5f;
            energy+=mono*mono;difference+=(mono-previous)*(mono-previous);previous=mono;
            result.left+=left*left;result.right+=right*right;
        }
        result.rms=std::sqrt(energy/frames);result.brightness=std::sqrt(difference/std::max(energy,1.e-12));
        return result;
    };
    const Signal close=spatial(SND_AIR_IMPACT,{0,0,-6},0),distant=spatial(SND_AIR_IMPACT,{0,0,-120},0);
    const Signal covered=spatial(SND_AIR_IMPACT,{0,0,-6},1),right=spatial(SND_AIR_IMPACT,{8,0,-3},0);
    ck("actual PCM impact is substantially quieter at 120m than 6m",offline&&close.rms>.005&&distant.rms>0&&distant.rms<close.rms*.45);
    ck("actual covered impact is quieter and spectrally muffled",offline&&covered.rms>0&&covered.rms<close.rms*.50&&covered.brightness<close.brightness*.65);
    ck("actual spatial impact pans toward its world position",offline&&right.right>right.left*1.5);
    const Signal nearAircraft=spatial(SND_AIR_ENGINE,{0,0,-20},0),farAircraft=spatial(SND_AIR_ENGINE,{0,0,-200},0);
    ck("actual aircraft output also attenuates with distance",offline&&nearAircraft.rms>.002&&farAircraft.rms>0&&farAircraft.rms<nearAircraft.rms*.5);
    mixer.shutdown();
    logLine("[air-fx-test] %d passed, %d failed",passed,failed);return failed;
}
