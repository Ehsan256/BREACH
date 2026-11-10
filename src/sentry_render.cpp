#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
struct SentryMeshes { Mesh base[3],head[3],rotor[3];bool built=false; } meshes;
void build(MeshBuilder* base,MeshBuilder* head,MeshBuilder* rotor) {
    const Vec3 dark(.18f,.21f,.22f),steel(.58f,.63f,.65f),plate(.34f,.38f,.37f);
    // An original three-legged mount with hinged outriggers and broad pads.
    for(int leg=0;leg<3;leg++) {
        const float a=leg*2*PI/3+PI/6;const Vec3 foot(std::cos(a)*.68f,.075f,std::sin(a)*.68f);
        const Vec3 upper(std::cos(a)*.14f,.63f,std::sin(a)*.14f);
        base[0].addCapsule(foot,upper,.042f,10,dark);
        base[1].addCapsule(foot+Vec3(0,.06f,0),lerp(foot,upper,.63f),.020f,8,steel);
        base[0].addRoundedBox(foot,{.24f,.08f,.18f},.025f,dark);
        base[1].addSphere(upper,{.075f,.065f,.065f},steel,10,6);
    }
    base[0].addCylinder({0,.52f,0},.15f,.35f,20,dark);
    base[1].addCylinder({0,.83f,0},.25f,.09f,24,steel);
    base[2].addCylinder({0,.91f,0},.21f,.07f,24,Vec3(1));
    base[0].addBox({0,1.02f,0},{.25f,.20f,.28f},dark);
    // Head-local +X is the firing axis; both barrel clusters pitch together.
    head[0].addRoundedBox({-.13f,.04f,0},{.56f,.32f,.63f},.065f,plate);
    head[0].addRoundedBox({-.42f,.035f,0},{.18f,.25f,.47f},.035f,dark);
    head[2].addBox({-.16f,.215f,0},{.39f,.035f,.49f},Vec3(1));
    head[1].addCapsule({-.30f,.24f,-.20f},{-.30f,.24f,.20f},.023f,10,steel);
    for(int side:{-1,1}) {
        head[0].addCylinderMat(Mat4::translation({-.28f,.015f,side*.35f})*Mat4::rotationX(PI*.5f),.185f,.16f,24,dark);
        head[1].addCylinderMat(Mat4::translation({-.28f,.015f,side*.43f})*Mat4::rotationX(PI*.5f),.15f,.018f,24,steel);
        head[2].addCylinderMat(Mat4::translation({-.28f,.015f,side*.445f})*Mat4::rotationX(PI*.5f),.075f,.02f,18,Vec3(1));
        head[0].addBox({.12f,.01f,side*.19f},{.20f,.24f,.25f},dark);
        for(int bolt=0;bolt<3;bolt++)head[1].addSphere({-.30f+bolt*.15f,.12f,side*.323f},{.017f,.017f,.012f},steel,8,5);
        // Segmented feed links connect each drum to its rotary receiver.
        for(int link=0;link<5;link++)head[1].addRoundedBox({-.12f+link*.05f,-.08f,side*(.34f-link*.026f)},{.035f,.085f,.04f},.008f,Vec3(.57f,.45f,.20f));
    }
    head[0].addBox({.11f,.22f,0},{.17f,.10f,.15f},dark);
    head[1].addSphere({.205f,.22f,0},{.016f,.03f,.03f},Vec3(.6f,.12f,.08f),12,8);
    for(int barrel=0;barrel<6;barrel++) {
        const float a=barrel*PI/3;const Vec3 offset(0,std::cos(a)*.074f,std::sin(a)*.074f);
        rotor[0].addCapsule(offset,offset+Vec3(.79f,0,0),.024f,10,dark);
        // Recessed dark bores and machined muzzle rings remain readable head-on.
        rotor[1].addCylinderMat(Mat4::translation(offset+Vec3(.785f,0,0))*Mat4::rotationZ(-PI*.5f),.029f,.035f,12,steel);
        rotor[0].addCylinderMat(Mat4::translation(offset+Vec3(.823f,0,0))*Mat4::rotationZ(-PI*.5f),.016f,.005f,12,Vec3(.025f));
    }
    for(float x:{.025f,.47f,.72f})rotor[1].addCylinderMat(Mat4::translation({x,0,0})*Mat4::rotationZ(-PI*.5f),.115f,.028f,24,steel);
}
Mat4 headMatrix(const ModeSentry& s){return Mat4::translation(s.pos+Vec3(0,1.13f,0))*Mat4::rotationY(-s.yaw)*Mat4::rotationZ(s.pitch);}
}
Vec3 sentryDirection(float yaw,float pitch){return {std::cos(yaw)*std::cos(pitch),std::sin(pitch),std::sin(yaw)*std::cos(pitch)};}
Vec3 sentryMuzzle(const ModeSentry& s,int barrel){return headMatrix(s).transformPoint({1.075f,.015f,barrel?-.19f:.19f});}
bool sentryBodyRay(const ModeSentry& s,const Vec3& origin,const Vec3& direction,float maximum,float& hit) {
    if(s.hp<=0)return false;
    // The armored receiver/servo is the vulnerable target. Thin tripod struts
    // do not create an oversized invisible bullet shield around the deployable.
    const Vec3 delta=origin-s.pos;const float c=std::cos(s.yaw),sn=std::sin(s.yaw);
    const Vec3 local(delta.x*c+delta.z*sn,delta.y,-delta.x*sn+delta.z*c);
    const Vec3 dir(direction.x*c+direction.z*sn,direction.y,-direction.x*sn+direction.z*c);
    float a,b;
    if(!rayAABB(local,dir,{{-.53f,.62f,-.51f},{.98f,1.58f,.51f}},a,b)||b<=.025f||a>maximum)return false;
    hit=std::max(.025f,a);return true;
}
bool sentryDamageAllowed(const ModeSentry& s,float damage,int attacker,const PvpMatch& match) {
    if(!std::isfinite(damage)||damage<=0||damage>10000||s.hp<=0)return false;
    const auto* p=match.find(attacker);if(!p||!p->present)return false;
    return !match.teamMode()||p->team!=s.team||match.friendlyFire;
}
void sentryRenderRelease(){for(int i=0;i<3;i++){meshes.base[i].destroy();meshes.head[i].destroy();meshes.rotor[i].destroy();}meshes.built=false;}
void Game::sentryDraw(const ModeSentry& sentry,float clock) {
    if(sentry.hp<=0||clock>=sentry.expire)return;
    if(!meshes.built){MeshBuilder base[3],head[3],rotor[3];build(base,head,rotor);for(int i=0;i<3;i++){meshes.base[i]=base[i].build();meshes.head[i]=head[i].build();meshes.rotor[i]=rotor[i].build();}meshes.built=true;}
    const int key=sentry.id>0?sentry.id:100000+sentry.owner;auto& visual=sentryRuntime.visuals[key];
    if(sentry.shots>visual.shots){visual.flashUntil=gameTime+.075f;visual.shots=sentry.shots;}
    const bool firing=gameTime<visual.flashUntil;const float elapsed=clampf(gameTime-visual.last,0,.1f);visual.last=gameTime;
    visual.spin+=elapsed*(firing?54.f:sentry.target>=0?12.f:1.f);
    const Vec3 stripe=sentry.team==1?Vec3(.72f,.18f,.13f):Vec3(.13f,.39f,.58f);
    const Mat4 base=Mat4::translation(sentry.pos),head=headMatrix(sentry);
    sceneShader.set1i("uUseTex",1);sceneShader.set1f("uRoughness",.40f);sceneShader.set1f("uSpecular",.34f);
    sceneShader.set1i("uBakedMap",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1i("uFaceMask",0);
    sceneShader.set1i("uUseNormal",matMaps[MAT_METAL].normal.id?1:0);sceneShader.set1i("uUseRough",matMaps[MAT_METAL].rough.id?1:0);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,matMaps[MAT_METAL].normal.id);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,matMaps[MAT_METAL].rough.id);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texMetal.id);
    for(int slot=0;slot<3;slot++) {
        sceneShader.set3f("uBaseColor",slot==2?stripe:Vec3(1));
        sceneShader.setMat4("uModel",base);meshes.base[slot].draw();
        sceneShader.setMat4("uModel",head);meshes.head[slot].draw();
        for(int side:{-1,1}){sceneShader.setMat4("uModel",head*Mat4::translation({.25f,.015f,side*.19f})*Mat4::rotationX(visual.spin*side));meshes.rotor[slot].draw();}
    }
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uEmissive",1);sceneShader.set1f("uSpecular",0);
    if(sentry.ammo>0) {
        const Vec3 origin=head.transformPoint({.24f,.22f,0}),dir=sentryDirection(sentry.yaw,sentry.pitch);
        float range=28,t;Vec3 normal;if(rayWorld(origin,dir,range,t,normal))range=t;
        float enemyT,mult;int index;if(rayEnemy(origin,dir,range,enemyT,index,mult))range=enemyT;
        const PlayerHit local=rayPlayer(origin,dir,range);if(local.hit)range=local.t;
        if(net.active())for(const auto& peer:net.players())if(!peer.local&&peer.alive) {
            float a,b;if(rayAABB(origin,dir,{{peer.x-.30f,peer.y+.15f,peer.z-.30f},{peer.x+.30f,peer.y+1.85f,peer.z+.30f}},a,b)&&a>.02f&&a<range)range=a;
        }
        const Vec3 color=sentry.team==1?Vec3(2.8f,.10f,.05f):Vec3(.15f,2.2f,.6f);
        // A thin emissive prism follows the same clipped trace as the target dot.
        sceneShader.set3f("uBaseColor",color);
        sceneShader.setMat4("uModel",Mat4::translation(origin)*Mat4::rotationY(-sentry.yaw)*Mat4::rotationZ(sentry.pitch)*Mat4::translation({range*.5f,0,0})*Mat4::scaling({range,.0045f,.0045f}));cubeMesh.draw();
        sceneShader.setMat4("uModel",Mat4::translation(origin+dir*std::max(0.f,range-.015f))*Mat4::scaling({.025f,.025f,.025f}));cubeMesh.draw();
        if(firing)for(int side=0;side<2;side++) {
            sceneShader.set3f("uBaseColor",{4,2.4f,.7f});
            sceneShader.setMat4("uModel",head*Mat4::translation({1.11f,.015f,side?-.19f:.19f})*Mat4::scaling({.20f,.09f,.09f}));cubeMesh.draw();
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uSpecular",.02f);sceneShader.set1f("uRoughness",.65f);sceneShader.set3f("uBaseColor",{1,1,1});
}

// Geometry tests stay CPU-only: building MeshBuilder vertices never requires GL.
bool sentryGeometryValid() {
    MeshBuilder base[3],head[3],rotor[3];build(base,head,rotor);
    size_t triangles=0;for(int i=0;i<3;i++){triangles+=base[i].indices.size()+head[i].indices.size()+rotor[i].indices.size();for(const auto* part:{&base[i],&head[i],&rotor[i]})for(const auto& v:part->vertices)if(!std::isfinite(v.pos.x+v.pos.y+v.pos.z))return false;}
    return triangles>6000&&head[0].vertices.size()>500&&rotor[0].vertices.size()>300;
}
