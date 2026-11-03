#include "game.h"
#include "combat_reactions.h"
#include "models.h"
#include <algorithm>
#include <cmath>

namespace {
bool finitePoint(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<1.e12f;}
float rand01(uint32_t& seed){seed=hashU(seed+0x9e3779b9u);return (seed&0xffffff)/16777215.f;}
float range(uint32_t& seed,float lo,float hi){return lerpf(lo,hi,rand01(seed));}
}

float combatShockStrength(float distance,float radius,bool covered) {
    if(!std::isfinite(distance)||!std::isfinite(radius)||distance<0||radius<=0)return 0;
    const float reach=clampf(radius*5.5f,12.f,42.f);
    const float falloff=clampf(1.f-distance/reach,0.f,1.f);
    return .68f*falloff*falloff*(covered?.20f:1.f);
}

void combatImpactPose(Enemy& e,const Vec3& source,float damage,bool head,bool killed) {
    if(!finitePoint(source)||!finitePoint(e.pos)||!std::isfinite(damage)||damage<=0||e.rescuePose>0)return;
    Vec3 travel=e.pos-source;travel.y=0;
    if(length2(travel)<.0001f)travel={std::sin(e.yaw),0,std::cos(e.yaw)};
    travel=normalize(travel);
    const Vec3 right(std::cos(e.yaw),0,-std::sin(e.yaw)),back(std::sin(e.yaw),0,std::cos(e.yaw));
    const float bx=dot(travel,right),bz=dot(travel,back);
    e.flinchDir=std::atan2(bx,bz);
    const float heft=1.f/std::max(1.f,e.scale*e.scale);
    e.flinch=clampf((head?.78f:.30f)+damage*.009f,.3f,1.f)*heft;
    e.hitFlash=std::max(e.hitFlash,.12f);
    e.animHit=1.f;
    // Spring velocities accumulate only up to this envelope during automatic fire.
    e.animHdPV=clampf(e.animHdPV+1.9f*bz*e.flinch,-4.5f,4.5f);
    e.animSpYV=clampf(e.animSpYV+.85f*bx*e.flinch,-2.f,2.f);
    e.animHitSV=clampf(e.animHitSV+5.5f*e.flinch,0.f,9.f);
    e.animHitPrev=e.hitFlash; // Already delivered the impulse; the renderer must not deliver it again.
    if(head)e.headSnap=std::max(e.headSnap,e.flinch);
    if(!killed)return;
    e.deathKind=std::fabs(bx)>.65f?2:(bz>=0?0:1);
    e.deathSide=bx>=0?-1.f:1.f;
    e.deathRoll=e.deathSide*(.16f+.13f*std::fabs(bx));
    e.deathTime=0;
}

void Game::combatActorImpact(Enemy& e,const Vec3& source,float damage,bool head,bool killed) {
    if(!finitePoint(source)||!finitePoint(e.pos)||!std::isfinite(damage)||damage<=0||e.rescuePose>0)return;
    combatImpactPose(e,source,damage,head,killed);
    if(!killed||e.rescuePose>0||e.creature>=0)return;
    const Vec3 forward(-std::sin(e.yaw),0,-std::cos(e.yaw)),right(std::cos(e.yaw),0,-std::sin(e.yaw));
    const Vec3 axis=e.deathKind==0?-forward:(e.deathKind==1?forward:right*-e.deathSide);
    const float offsets[]={0,.55f,1.05f,1.55f};float floor[4];
    for(int i=0;i<4;i++)floor[i]=groundHeightAt(e.pos.x+axis.x*offsets[i],e.pos.z+axis.z*offsets[i],.22f,e.pos.y,1.4f)-e.pos.y;
    e.deathTilt=clampf(std::atan((floor[3]-floor[1])/(offsets[3]-offsets[1])),-.45f,.6f);
    float lift=0;
    for(int i=0;i<4;i++)lift=std::max(lift,floor[i]-offsets[i]*std::tan(e.deathTilt));
    e.deathLift=clampf(clampf(lift,0,.9f)+enemyRestSink(e),0,1.3f);
}

void Game::combatReset(){combat=CombatReactionState();}

void Game::combatBlast(const Vec3& pos,float radius) {
    if(!finitePoint(pos)||!std::isfinite(radius)||radius<=0)return;
    const Vec3 eye=cameraPos(),toward=eye-pos;const float distance=length(toward);
    float hit;Vec3 normal;
    const bool covered=distance>.2f&&rayWorld(pos,normalize(toward),distance-.12f,hit,normal);
    const float strength=combatShockStrength(distance,radius,covered);
    if(strength>.006f&&!gunshipActive()&&!freecam) {
        CombatShock shock;shock.delay=distance/95.f;shock.strength=strength;
        if(combat.shocks.size()<COMBAT_SHOCK_LIMIT)combat.shocks.push_back(shock);
        else {
            auto weak=std::min_element(combat.shocks.begin(),combat.shocks.end(),[](const CombatShock& a,const CombatShock& b){return a.strength<b.strength;});
            if(weak->strength<strength)*weak=shock;
        }
    }
    // Surface probes make fragments originate on real floor/wall/ceiling faces.
    // Existing particle dust and shock rings remain owned by explodeFx.
    const int cap=gfxQuality==0?36:(gfxQuality==1?64:COMBAT_DEBRIS_LIMIT);
    if(distance>75||combat.debris.size()>=(size_t)cap)return;
    uint32_t seed=hashU(++combat.serial);
    const Vec3 probes[]={{0,-1,0},{0,1,0},{1,.18f,0},{-1,.18f,0},{0,.18f,1},{0,.18f,-1}};
    for(const Vec3& raw:probes) {
        const Vec3 direction=normalize(raw);
        if(!rayWorld(pos,direction,clampf(radius*.9f,2.f,7.f),hit,normal))continue;
        const Vec3 surface=pos+direction*hit;
        const int material=surfaceKindAt(surface);
        if(material!=SURF_WOOD&&material!=SURF_CONCRETE&&material!=SURF_ASPHALT)continue;
        const int amount=gfxQuality==0?2:3;
        for(int i=0;i<amount&&combat.debris.size()<(size_t)cap;i++) {
            CombatDebris bit;bit.material=material;
            const bool wood=material==SURF_WOOD;
            bit.size=wood?Vec3(range(seed,.08f,.15f),range(seed,.035f,.07f),range(seed,.19f,.42f)):
                Vec3(range(seed,.07f,.18f),range(seed,.06f,.13f),range(seed,.08f,.18f));
            const float clearance=.55f*length(bit.size)+.025f;
            bit.pos=surface+normal*clearance;
            Vec3 outward=normalize(bit.pos-pos+normal*.45f);
            bit.vel=outward*range(seed,2.2f,5.5f)+normal*range(seed,.8f,2.f)+Vec3(range(seed,-1.f,1.f),normal.y<-.4f?-.5f:range(seed,1.2f,3.f),range(seed,-1.f,1.f));
            bit.angles={range(seed,-PI,PI),range(seed,-PI,PI),range(seed,-PI,PI)};
            bit.spin={range(seed,-9.f,9.f),range(seed,-11.f,11.f),range(seed,-8.f,8.f)};
            bit.lifetime=range(seed,4.f,6.f);combat.debris.push_back(bit);
        }
    }
}

void Game::combatUpdate(float dt) {
    if(!std::isfinite(dt)||dt<=0)return;dt=std::min(dt,.1f);
    combat.debrisSoundCooldown=std::max(0.f,combat.debrisSoundCooldown-dt);
    for(auto& shock:combat.shocks) {
        shock.delay-=dt;
        if(shock.delay<=0) {
            // Camera-only envelope; yaw/pitch, input, velocity and weapon recoil remain untouched.
            if(player.health>0&&!gunshipActive()&&!freecam)player.shake=std::max(player.shake,shock.strength);
        }
    }
    combat.shocks.erase(std::remove_if(combat.shocks.begin(),combat.shocks.end(),[](const CombatShock& s){return s.delay<=0;}),combat.shocks.end());
    const int steps=std::max(1,(int)std::ceil(dt/.0167f));const float step=dt/steps;
    for(auto& bit:combat.debris) {
        bit.age+=dt;
        if(bit.resting)continue;
        for(int n=0;n<steps;n++) {
            bit.vel.y-=14.f*step;bit.vel*=std::exp(-.35f*step);
            const Vec3 delta=bit.vel*step;const float travel=length(delta);
            const float skin=.5f*std::min(bit.size.x,std::min(bit.size.y,bit.size.z))+.012f;
            float hit;Vec3 normal;
            if(travel>.0001f&&rayWorld(bit.pos,delta/travel,travel+skin,hit,normal)) {
                bit.pos+=delta/travel*std::max(0.f,hit-skin);
                const float approach=dot(bit.vel,normal);
                if(approach<0)bit.vel-=normal*((1.f+(bit.material==SURF_WOOD?.24f:.18f))*approach);
                bit.vel*=.62f;bit.spin*=.52f;bit.bounces++;
                if(normal.y>.65f&&(std::fabs(approach)<1.5f||bit.bounces>=3)) {
                    bit.resting=true;bit.vel=Vec3();bit.spin=Vec3();
                    bit.angles.x=bit.angles.z=0;
                    // Rest on the exact hit plane, including every upper-floor slab.
                    bit.pos.y+=bit.size.y*.5f-skin;
                } else bit.pos+=normal*.008f;
                if(std::fabs(approach)>2.f&&combat.debrisSoundCooldown<=0&&length2(bit.pos-cameraPos())<625.f) {
                    audio.playAt(bit.material==SURF_WOOD?SND_IMPACT_WOOD:SND_IMPACT_CONCRETE,bit.pos,cameraPos(),cameraRight(),.11f,1.15f);
                    combat.debrisSoundCooldown=.075f;
                }
            } else bit.pos+=delta;
            bit.angles+=bit.spin*step;
            if(bit.resting)break;
        }
    }
    combat.debris.erase(std::remove_if(combat.debris.begin(),combat.debris.end(),[](const CombatDebris& b){return b.age>=b.lifetime||!finitePoint(b.pos)||b.pos.y< -150.f;}),combat.debris.end());
}

void Game::combatDrawWorld() {
    if(combat.debris.empty())return;
    static Mesh chip;
    if(!chip.indexCount) {
        MeshBuilder b;
        // Jagged convex shard: flat faces catch scene light instead of a billboard.
        const Vec3 p[]={{-.5f,-.5f,-.5f},{.5f,-.5f,-.4f},{.4f,-.5f,.5f},{-.4f,-.5f,.4f},
                        {-.28f,.5f,-.25f},{.32f,.22f,-.45f},{.22f,.38f,.4f},{-.44f,.17f,.2f}};
        const int faces[6][4]={{0,3,2,1},{4,5,6,7},{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7}};
        for(int i=0;i<6;i++) {
            const auto& f=faces[i];Vec3 a=p[f[0]],c=p[f[2]],d=p[f[3]],bb=p[f[1]];
            b.addQuad(a,bb,c,d,normalize(cross(bb-a,c-a)),{0,0},{1,0},{1,1},{0,1},Vec3(.82f+.03f*i));
        }
        chip=b.build();
    }
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    sceneShader.set1f("uHeat",0); // Shards remain cold in the C130 thermal view.
    sceneShader.set1f("uSpecular",.025f);sceneShader.set1f("uRoughness",.96f);
    for(const auto& bit:combat.debris) {
        if(length2(bit.pos-sceneFrame.camPos)>75.f*75.f)continue;
        const float fade=1.f-smoothstepf(bit.lifetime-.65f,bit.lifetime,bit.age);
        const Mat4 model=Mat4::translation(bit.pos)*Mat4::rotationY(bit.angles.y)*Mat4::rotationX(bit.angles.x)*Mat4::rotationZ(bit.angles.z)*Mat4::scaling(bit.size*fade);
        sceneShader.setMat4("uModel",model);
        sceneShader.set3f("uBaseColor",bit.material==SURF_WOOD?Vec3(.42f,.25f,.105f):Vec3(.47f,.44f,.38f));chip.draw();
    }
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);
}
