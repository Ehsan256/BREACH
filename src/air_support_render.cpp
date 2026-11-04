#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <array>
#include <map>

namespace {
void wing(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 color) {
    if(cross(c-a,d-a).y<0)std::swap(c,e);
    const Vec3 up(0,.055f,0),normal(0,1,0);
    Vec3 v[]={a,c,d,e};
    b.addQuad(a+up,c+up,d+up,e+up,normal,{0,0},{1,0},{1,1},{0,1},color);
    b.addQuad(e-up,d-up,c-up,a-up,-normal,{0,0},{1,0},{1,1},{0,1},color*.75f);
    for(int i=0;i<4;i++){Vec3 p=v[i],q=v[(i+1)%4];b.addQuad(p-up,q-up,q+up,p+up,normalize(cross(q-p,up)),{0,0},{1,0},{1,1},{0,1},color*.8f);}
}
void body(MeshBuilder& b,Vec3 at,float scale,Vec3 color) {
    MeshBuilder part;part.addLathe({{0,-4},{.22f,-3.4f},{.46f,-2.1f},{.50f,-.2f},{.36f,2.1f},{.14f,3.8f},{0,4}},20,color);
    const Mat4 m=Mat4::translation(at)*Mat4::rotationX(PI*.5f)*Mat4::scaling(Vec3(scale));
    const uint32_t offset=(uint32_t)b.vertices.size();
    for(auto v:part.vertices){v.pos=m.transformPoint(v.pos);v.normal=normalize(Vec3(v.normal.x,-v.normal.z,v.normal.y));b.vertices.push_back(v);}
    for(auto i:part.indices)b.indices.push_back(i+offset);
}
void finPlate(MeshBuilder& b,const Mat4& transform,Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 color) {
    Vec3 p[]={a,c,d,e};const Vec3 offset(0,0,.012f);
    if(cross(c-a,d-a).z<0)std::swap(p[1],p[3]);
    auto quad=[&](Vec3 v0,Vec3 v1,Vec3 v2,Vec3 v3,Vec3 normal,Vec3 tint){b.addQuad(transform.transformPoint(v0),transform.transformPoint(v1),transform.transformPoint(v2),transform.transformPoint(v3),normalize(transform.transformDir(normal)),{0,0},{1,0},{1,1},{0,1},tint);};
    quad(p[0]+offset,p[1]+offset,p[2]+offset,p[3]+offset,{0,0,1},color);
    quad(p[3]-offset,p[2]-offset,p[1]-offset,p[0]-offset,{0,0,-1},color*.88f);
    for(int i=0;i<4;i++)quad(p[i]-offset,p[(i+1)%4]-offset,p[(i+1)%4]+offset,p[i]+offset,normalize(cross(p[(i+1)%4]-p[i],offset)),color*1.15f);
}
struct AirMeshes {Mesh aircraft[2],bomb[2],marker,redMarker;bool ready=false;};
AirMeshes& airMeshes() {
    static AirMeshes m;if(m.ready)return m;
    MeshBuilder b;buildAirMarker(b);m.marker=b.build();
    for(auto& v:b.vertices)if(v.color.z>v.color.y*2)v.color={.76f,.045f,.018f};m.redMarker=b.build();
    for(int i=0;i<2;i++){MeshBuilder a,c;buildAirAircraft(a,i!=0);buildAirBomb(c,i==0);m.aircraft[i]=a.build();m.bomb[i]=c.build();}
    m.ready=true;return m;
}
constexpr int WARNING_POINTS=48;
struct GroundPoint {Vec3 pos,normal={0,1,0};bool valid=false;};
struct BombWarning {
    Vec3 impact;float radius=-1;bool sampled=false;
    std::array<GroundPoint,WARNING_POINTS> ring;
    Mesh dark,boundary,brackets;
    void destroy(){dark.destroy();boundary.destroy();brackets.destroy();}
};
struct StrikeWarning {int mask=-1;std::array<BombWarning,AIR_BOMB_COUNT> bomb;void destroy(){for(auto& b:bomb)b.destroy();}};
void groundStroke(MeshBuilder& mesh,const GroundPoint& a,const GroundPoint& b,float width,Vec3 color) {
    if(!a.valid||!b.valid||std::fabs(a.pos.y-b.pos.y)>1.0f)return;
    const Vec3 normal=normalize(a.normal+b.normal),side=normalize(cross(normal,b.pos-a.pos))*width*.5f;
    if(length2(side)<.0000001f)return;
    mesh.addQuad(a.pos+side,a.pos-side,b.pos-side,b.pos+side,normal,{0,0},{0,1},{1,1},{1,0},color);
}
void airTrail(MeshBuilder& mesh,const AirBomb& bomb,float age,const Vec3& camera) {
    const float elapsed=age-bomb.releaseAt;if(elapsed<=.16f||age>=bomb.impactAt)return;
    Vec3 head=airBombPosition(bomb,age);
    for(int i=0;i<5;i++) {
        const float lag=std::min(elapsed,(i+1)*.045f);
        Vec3 tail=airBombPosition(bomb,age-lag),axis=tail-head;
        if(length2(axis)<.0001f)continue;
        Vec3 width=normalize(cross(axis,camera-(head+tail)*.5f))*(.025f+i*.007f);
        const float fade=1-i/5.f;const Vec3 tint=Vec3(.075f,.083f,.088f)*fade;
        mesh.addQuad(head-width,tail-width,tail+width,head+width,normalize(camera-head),{0,0},{1,0},{1,1},{0,1},tint);
        head=tail;
    }
}
}
Mat4 airBombTransform(const AirBomb& bomb,float age) {
    const Vec3 position=airBombPosition(bomb,age);Vec3 velocity=airBombVelocity(bomb,age);
    if(length2(velocity)<.00001f)velocity={0,-1,0};
    const Vec3 tail=-normalize(velocity);Vec3 reference=normalize(cross(bomb.velocity,{0,1,0}));
    if(length2(reference)<.01f)reference={1,0,0};
    Vec3 right=reference-tail*dot(reference,tail);
    if(length2(right)<.0001f)right=cross(tail,{0,0,1});
    if(length2(right)<.0001f)right=cross(tail,{0,1,0});
    right=normalize(right);const Vec3 back=cross(right,tail);
    Mat4 result;result.m[0]=right.x;result.m[1]=right.y;result.m[2]=right.z;
    result.m[4]=tail.x;result.m[5]=tail.y;result.m[6]=tail.z;
    result.m[8]=back.x;result.m[9]=back.y;result.m[10]=back.z;
    result.m[12]=position.x;result.m[13]=position.y;result.m[14]=position.z;return result;
}
void buildAirMarker(MeshBuilder& b) {
    const Vec3 purple(.46f,.12f,.60f),metal(.19f,.22f,.20f);
    b.addLathe({{0,-.05f},{.031f,-.05f},{.034f,-.044f},{.034f,.040f},{.027f,.05f},{0,.05f}},18,metal);
    b.addCylinder({0,-.028f,0},.0345f,.046f,18,purple);
    b.addCylinder({0,.05f,0},.011f,.013f,12,{.38f,.39f,.35f});
    b.addBox({.034f,.012f,0},{.006f,.09f,.016f},{.30f,.32f,.27f});
    b.addBox({0,.020f,-.035f},{.041f,.009f,.002f},{.9f,.84f,.66f});
}
void buildAirAircraft(MeshBuilder& b,bool ww2) {
    Vec3 paint=ww2?Vec3(.25f,.29f,.20f):Vec3(.27f,.31f,.34f);
    body(b,{},1,paint);
    b.addSphere({0,.37f,-1.65f},{.31f,.27f,.86f},{.13f,.22f,.27f},14,8);
    for(int side:{-1,1}) {
        float s=(float)side;
        if(ww2) {
            wing(b,{s*.25f,0,-.85f},{s*5.7f,0,-.25f},{s*5.5f,0,1.05f},{s*.25f,0,1.1f},paint);
            body(b,{s*2.25f,-.05f,-.55f},.40f,paint*.85f);

        } else {
            wing(b,{s*.25f,0,-1.8f},{s*4.3f,0,1.65f},{s*3.9f,0,2.2f},{s*.25f,0,1.1f},paint);
            b.addCylinderMat(Mat4::translation({s*.40f,-.18f,.55f})*Mat4::rotationX(PI*.5f),.26f,1.8f,16,paint*.65f);
            b.addBox({s*1.9f,-.18f,.4f},{.12f,.4f,.8f},paint*.6f);
        }
        wing(b,{s*.12f,.12f,2.65f},{s*1.9f,.12f,3.30f},{s*1.8f,.12f,3.8f},{s*.1f,.12f,3.6f},paint);
    }
    b.addBoxMat(Mat4::translation({0,.65f,3.05f})*Mat4::rotationX(-.25f),{.12f,1.4f,1.15f},paint);
}
void buildAirBomb(MeshBuilder& b,bool missile) {
    // Full-scale closed ordnance, nose along -Y: ogive, welded casing, suspension
    // lugs and four swept fins. Guidance affects trajectory, never a flame sprite.
    const Vec3 paint=missile?Vec3(.30f,.33f,.27f):Vec3(.24f,.28f,.17f);
    const Vec3 steel(.31f,.34f,.33f),seam(.095f,.12f,.10f),warning(.76f,.59f,.13f);
    b.addLathe({{0,-1.22f},{.052f,-1.20f},{.11f,-1.09f},{.18f,-.92f},{.224f,-.68f},{.235f,-.44f},{.235f,.39f},{.22f,.53f},{.17f,.69f},{.105f,.87f},{.09f,1.10f},{0,1.10f}},32,paint);
    b.addLathe({{0,-1.32f},{.027f,-1.32f},{.043f,-1.27f},{.052f,-1.20f}},24,steel);
    for(float y:{-.40f,.37f})b.addCylinder({0,y,0},.237f,.018f,32,seam);
    b.addLathe({{.221f,-.70f},{.230f,-.63f},{.234f,-.59f}},32,warning,{},false,.3f);
    b.addCylinder({0,.74f,0},.133f,.035f,24,steel);
    for(int i=0;i<4;i++) {
        const Mat4 rotation=Mat4::rotationY(i*PI*.5f);
        finPlate(b,rotation,{.17f,.43f,0},{.47f,.72f,0},{.50f,1.15f,0},{.09f,1.10f,0},paint*.80f);
        b.addBoxMat(rotation*Mat4::translation({.14f,.80f,0}),{.08f,.45f,.046f},steel*.65f);
        if(missile)finPlate(b,rotation,{.22f,-.73f,0},{.33f,-.58f,0},{.31f,-.34f,0},{.23f,-.39f,0},steel*.72f);
    }
    for(float y:{-.22f,.25f}) {
        b.addRoundedBox({0,y,.247f},{.115f,.12f,.08f},.014f,steel,2);
        b.addCylinderMat(Mat4::translation({-.065f,y,.27f})*Mat4::rotationZ(-PI*.5f),.025f,.13f,12,seam);
    }
    // Restrained painted lot markings remain readable when the body turns.
    for(int side:{-1,1})for(int row=0;row<3;row++)for(int col=0;col<5;col++)if((row+col)%3)
        b.addBox({side*.2355f,-.18f+row*.046f,-.075f+col*.035f},{.003f,.022f,.019f},{.65f,.65f,.50f});
}
void Game::airDrawWorld() {
    static std::map<int,StrikeWarning> cache;static const Game* owner=nullptr;static int epoch=-1,map=-1;
    if(owner!=this||epoch!=throwEpoch||map!=mapIndex){for(auto& c:cache)c.second.destroy();cache.clear();owner=this;epoch=throwEpoch;map=mapIndex;}
    for(auto it=cache.begin();it!=cache.end();) {
        if(std::none_of(air.strikes.begin(),air.strikes.end(),[&](const AirStrike& s){return s.id==it->first&&s.gunship;})){it->second.destroy();it=cache.erase(it);}else ++it;
    }
    if(air.strikes.empty()||!airAvailable())return;
    auto& meshes=airMeshes();MeshBuilder trails;const Vec3 camera=sceneFrame.camPos;
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1i("uBakedMap",0);sceneShader.set1f("uHeat",0);sceneShader.set3f("uBaseColor",1,1,1);
    sceneShader.set1f("uRoughness",.55f);sceneShader.set1f("uSpecular",.16f);
    for(const auto& s:air.strikes) {
        sceneShader.setMat4("uModel",Mat4::translation(s.pos)*Mat4::scaling(Vec3(1.7f)));(s.gunship?meshes.redMarker:meshes.marker).draw();
        if(s.gunship) {
            if(!s.planned||s.receivedMask!=(1<<AIR_BOMB_COUNT)-1)continue;
            for(int i=0;i<AIR_BOMB_COUNT;i++) {
                const auto& bomb=s.bombs[i];if(!bomb.valid||(s.cancelMask&(1<<i))||s.age<bomb.releaseAt||s.age>=bomb.impactAt)continue;
                const Vec3 position=airBombPosition(bomb,s.age);if(length2(position-camera)>550.f*550.f)continue;
                sceneShader.setMat4("uModel",airBombTransform(bomb,s.age));meshes.bomb[0].draw();
                if(length2(position-camera)<220.f*220.f)airTrail(trails,bomb,s.age,camera);
            }
            continue;
        }
        const float travel=(s.age-AIR_WARNING)*26.f;
        if(s.age>AIR_WARNING-2&&s.age<AIR_WARNING+3) {
            Vec3 p=s.pos+Vec3(0,s.ww2?27.f:32.f,-travel);
            Mat4 plane=Mat4::translation(p)*Mat4::rotationZ(std::sin(s.age)*.035f);
            sceneShader.setMat4("uModel",plane);meshes.aircraft[s.ww2?1:0].draw();
            if(s.ww2)for(int side:{-1,1})for(int blade=0;blade<2;blade++){sceneShader.set3f("uBaseColor",.13f,.14f,.12f);sceneShader.setMat4("uModel",plane*Mat4::translation({side*2.25f,0,-2.2f})*Mat4::rotationZ(s.age*120+blade*PI*.5f)*Mat4::scaling({1.7f,.07f,.07f}));cubeMesh.draw();}sceneShader.set3f("uBaseColor",1,1,1);
        }
        for(int i=0;i<7;i++) {
            float remaining=AIR_WARNING+i*.34f-s.age;
            if(remaining<=0||remaining>1.2f)continue;
            float a=i*2.39996f,r=i?2.5f+(i%3)*2.1f:0;
            Vec3 at=s.pos+Vec3(std::cos(a)*r,0,std::sin(a)*r);float hit;Vec3 normal;
            if(!palaceAirTarget(at))continue;
            const Vec3 above=at+Vec3(0,90,0);if(airRay(above,{0,-1,0},100,hit,normal))at=above+Vec3(0,-hit+.12f,0);
            const bool missile=!s.ww2&&(i%2==1);
            Vec3 p=at+Vec3(missile?remaining*6:0,remaining*remaining*22,0);
            sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::rotationZ(missile?-.2f:0));meshes.bomb[missile?0:1].draw();
            if(missile) {
                sceneShader.set1f("uEmissive",2);sceneShader.set3f("uBaseColor",1,.40f,.10f);
                sceneShader.setMat4("uModel",Mat4::translation(p+Vec3(0,1.2f,0))*Mat4::scaling({.11f,.65f,.11f}));sphereMesh.draw();
                sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
            }
        }
    }
    // Ground samples are immutable for a designation. Only the boundary mesh is
    // rebuilt as individual impacts remove lobes from the remaining blast area.
    sceneShader.set1i("uThermal",0);sceneShader.setMat4("uModel",Mat4());glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1.f,-2.f);
    std::vector<const AirStrike*> warnings;
    for(const auto& s:air.strikes)if(s.gunship&&s.planned&&s.receivedMask==(1<<AIR_BOMB_COUNT)-1&&length2(s.pos-camera)<350.f*350.f)warnings.push_back(&s);
    std::stable_sort(warnings.begin(),warnings.end(),[&](const AirStrike* a,const AirStrike* b){return length2(a->pos-camera)<length2(b->pos-camera);});
    int projectionBudget=4; // At most 720 surface queries after a simultaneous full-lobby designation.
    for(const auto* strike:warnings) {const auto& s=*strike;
        int mask=0;for(int i=0;i<AIR_BOMB_COUNT;i++)if(airWarningStage(s,i)!=AIR_IMPACTED)mask|=1<<i;
        if(!mask)continue;auto& warning=cache[s.id];
        bool needsSamples=false;for(int i=0;i<AIR_BOMB_COUNT;i++)if(mask&(1<<i)){const auto& w=warning.bomb[i];needsSamples=needsSamples||!w.sampled||length2(w.impact-s.bombs[i].impact)>.0001f||std::fabs(w.radius-s.bombs[i].radius)>.001f;}
        if(needsSamples&&projectionBudget--<=0)continue;
        auto ground=[&](Vec3 p){GroundPoint point;const Vec3 start(p.x,std::max(p.y,s.pos.y)+120,p.z);float hit;Vec3 n;
            if(palaceAirTarget(p)&&airRay(start,{0,-1,0},260,hit,n)&&n.y>.20f&&std::fabs(start.y-hit-p.y)<=8.f){point.pos=start+Vec3(0,-hit,0)+n*.035f;point.normal=n;point.valid=true;}return point;};
        bool rebuild=warning.mask!=mask;
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(mask&(1<<i)) {
            auto& w=warning.bomb[i];const auto& bomb=s.bombs[i];
            if(!w.sampled||length2(w.impact-bomb.impact)>.0001f||std::fabs(w.radius-bomb.radius)>.001f) {
                w.sampled=true;w.impact=bomb.impact;w.radius=bomb.radius;rebuild=true;
                for(int j=0;j<WARNING_POINTS;j++){const float angle=2*PI*j/WARNING_POINTS;w.ring[j]=ground(bomb.impact+Vec3(std::cos(angle)*bomb.radius,0,std::sin(angle)*bomb.radius));}
                MeshBuilder marks;
                for(int x:{-1,1})for(int z:{-1,1}) {
                    const Vec3 corner=bomb.impact+Vec3(x*.72f,0,z*.72f);
                    const GroundPoint a=ground(corner),b=ground(corner-Vec3(x*.38f,0,0)),c=ground(corner-Vec3(0,0,z*.38f));
                    groundStroke(marks,a,b,.11f,Vec3(1));groundStroke(marks,a,c,.11f,Vec3(1));
                }
                w.brackets.upload(marks.vertices,marks.indices);
            }
        }
        if(rebuild) {
            warning.mask=mask;
            for(int i=0;i<AIR_BOMB_COUNT;i++)if(mask&(1<<i)) {
                auto& w=warning.bomb[i];MeshBuilder dark,line;
                for(int j=0;j<WARNING_POINTS;j++) {
                    const auto& a=w.ring[j];const auto& b=w.ring[(j+1)%WARNING_POINTS];const Vec3 midpoint=(a.pos+b.pos)*.5f;
                    bool inside=false;for(int other=0;other<AIR_BOMB_COUNT;other++)if(other!=i&&(mask&(1<<other))) {
                        const auto& impact=s.bombs[other];const Vec3 d=midpoint-impact.impact;
                        if(std::fabs(d.y)<2&&d.x*d.x+d.z*d.z<(impact.radius-.07f)*(impact.radius-.07f)){inside=true;break;}
                    }
                    if(inside)continue;
                    groundStroke(dark,a,b,.39f,Vec3(1));groundStroke(line,a,b,.14f,Vec3(1));
                }
                w.dark.upload(dark.vertices,dark.indices);w.boundary.upload(line.vertices,line.indices);
            }
        }
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(mask&(1<<i)) {
            const int stage=airWarningStage(s,i);const float frequency=stage==AIR_IMMINENT_STAGE?12.f:stage==AIR_INCOMING?5.5f:2.3f;
            const float pulse=.78f+.22f*std::sin(s.age*frequency);
            Vec3 tint=stage==AIR_ACQUIRED?Vec3(1,.56f,.12f):stage==AIR_IMMINENT_STAGE?lerp(Vec3(1,.07f,.018f),Vec3(1,.78f,.44f),pulse*.45f):Vec3(1,.17f,.035f);
            auto& w=warning.bomb[i];sceneShader.set1f("uEmissive",.75f);sceneShader.set3f("uBaseColor",.008f,.012f,.016f);w.dark.draw();
            sceneShader.set1f("uEmissive",1.1f+pulse*.55f);sceneShader.set3f("uBaseColor",tint);w.boundary.draw();
            sceneShader.set3f("uBaseColor",stage==AIR_IMMINENT_STAGE?Vec3(1,.85f,.58f):tint*.75f);w.brackets.draw();
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    if(!trails.indices.empty()) {
        static Mesh trail;trail.upload(trails.vertices,trails.indices);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",1);
        glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);trail.draw();glDisable(GL_BLEND);
    }
    glEnable(GL_CULL_FACE);glDepthMask(GL_TRUE);sceneShader.set1i("uThermal",sceneThermalActive()?1:0);
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::airDrawShadows() {
    if(air.strikes.empty()||!airAvailable())return;auto& meshes=airMeshes();
    for(const auto& s:air.strikes)if(s.gunship&&s.planned&&s.receivedMask==(1<<AIR_BOMB_COUNT)-1)for(int i=0;i<AIR_BOMB_COUNT;i++) {
        const auto& b=s.bombs[i];if(!b.valid||(s.cancelMask&(1<<i))||s.age<b.releaseAt||s.age>=b.impactAt)continue;
        shadowShader.setMat4("uModel",airBombTransform(b,s.age));meshes.bomb[0].draw();
    }
}
void Game::airDrawHud(const Mat4& vp) {
    if(air.strikes.empty()||!airAvailable()||state==ST_MENU)return;
    const float ui=hudLayout((float)width,(float)height).ui;const bool sensor=gunshipActive();
    const Vec3 camera=sensor?gunshipCameraPos():cameraPos();const int me=gunshipLocalId();
    const AirStrike* closest=nullptr;float nearestDistance=28.f;
    auto project=[&](Vec3 at,Vec2& out){Vec4 c=vp*Vec4(at,1);if(c.w<=.1f||c.z< -c.w||c.z>c.w)return false;out={(c.x/c.w*.5f+.5f)*width,(.5f-c.y/c.w*.5f)*height};return true;};
    auto visible=[&](Vec3 at){Vec3 d=at-camera;const float distance=length(d);float hit;Vec3 n;return distance>.05f&&!airRay(camera,d/distance,std::max(0.f,distance-.08f),hit,n);};
    const AirStrike* danger=nullptr;float priority=1e9f;std::vector<HudRect> labels;
    for(const auto& s:air.strikes)if(s.gunship&&s.planned&&s.receivedMask==(1<<AIR_BOMB_COUNT)-1) {
        int pending=0,stage=AIR_ACQUIRED,first=-1;float soon=1e6f,distance=1e6f;bool exposed=false;
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(airWarningStage(s,i)!=AIR_IMPACTED) {
            ++pending;stage=std::max(stage,airWarningStage(s,i));const auto& bomb=s.bombs[i];
            distance=std::min(distance,length(player.pos-bomb.impact));
            if(!sensor&&!exposed)exposed=airExposed(s,player.pos,&bomb);
            if(bomb.impactAt-s.age<soon){soon=bomb.impactAt-s.age;first=i;}
        }
        if(!pending)continue;
        // A closer but later designation must not hide an imminent warning.
        // Real exposure takes precedence, then the earliest pending impact.
        const float rank=sensor?(s.owner==me?soon:1000.f+distance):(exposed?0.f:1000.f)+std::max(0.f,soon);
        if((sensor||distance<32.f)&&rank<priority){priority=rank;danger=&s;}
        const Vec3 tint=stage==AIR_ACQUIRED?Vec3(1,.70f,.28f):stage==AIR_IMMINENT_STAGE?Vec3(1,.39f,.19f):Vec3(1,.55f,.31f);
        const auto& bomb=s.bombs[first];Vec2 p,tip;const Vec3 anchor=bomb.impact+bomb.normal*.14f;
        if(labels.size()<4&&project(anchor+Vec3(0,2.8f,0),p)&&project(anchor,tip)&&visible(anchor)&&p.x>125*ui&&p.x<width-125*ui&&p.y>120*ui&&p.y<height-160*ui) {
            const HudRect box{p.x-122*ui,p.y-38*ui,244*ui,30*ui};bool clear=true;
            const HudRect fireControl{width*.5f-195*ui,height*.5f+27*ui,390*ui,85*ui};
            if(sensor&&hudOverlap(box,fireControl))clear=false;
            for(const auto& previous:labels)if(hudOverlap(previous,box))clear=false;
            if(clear) {
                labels.push_back(box);hud.rect(box.x,box.y,box.w,box.h,{.014f,.021f,.024f,.84f});
                hud.rect(box.x,box.y,2*ui,box.h,Vec4(tint,1));char text[96];
                snprintf(text,sizeof text,"C130 %02d / %s / %.1fs",s.id%100,stage==AIR_ACQUIRED?"ACQUIRED":stage==AIR_IMMINENT_STAGE?"IMMINENT":"INCOMING",std::max(0.f,soon));
                hud.centered(fontSmall,p.x,box.y+5*ui,.29f*ui,Vec4(tint,1),text);
                hud.line(p.x,box.b(),tip.x,tip.y-4*ui,ui,Vec4(tint,.45f));
            }
        }
    }
    if(danger) {
        const auto& s=*danger;bool exposed=false;int stage=AIR_ACQUIRED;
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(airWarningStage(s,i)!=AIR_IMPACTED){stage=std::max(stage,airWarningStage(s,i));exposed=exposed||airExposed(s,player.pos,&s.bombs[i]);}
        const float remaining=airNextImpact(s),pulse=.82f+.18f*std::sin(s.age*(stage==AIR_IMMINENT_STAGE?12.f:4.f));
        const Vec4 accent=stage==AIR_ACQUIRED?Vec4(1,.69f,.25f,1):Vec4(1,.28f,.14f,pulse);
        const float sensorUi=std::min(width/1280.f,height/720.f);
        const float w=std::min(width-32*ui,438.f*ui),x=(width-w)*.5f,y=sensor?height-119*sensorUi-75*ui:height*.215f;
        hud.rect(x,y,w,75*ui,{.018f,.020f,.025f,.91f});hud.rect(x,y,3*ui,75*ui,accent);
        hud.rect(x,y,w,2*ui,accent);char text[128];
        snprintf(text,sizeof text,"C130 / %s / %.1fs",stage==AIR_ACQUIRED?"TARGET ACQUIRED":stage==AIR_IMMINENT_STAGE?"IMPACT IMMINENT":"BOMBS INCOMING",remaining);
        hud.centered(fontSmall,width*.5f,y+7*ui,.40f*ui,accent,text);
        const char* detail=sensor?"LIVE BLAST BOUNDARY / FRIENDLY FIRE ACTIVE":exposed?"DANGER / MOVE BEYOND THE BOUNDARY OR FIND HARD COVER":"STAY IN HARD COVER / KEEP CLEAR OF THE BLAST AREA";
        hud.centered(fontSmall,width*.5f,y+29*ui,.27f*ui,{.85f,.87f,.84f,1},detail);
        for(int i=0;i<AIR_BOMB_COUNT;i++) {
            const int warning=airWarningStage(s,i);const float cx=x+w*(i+.5f)/AIR_BOMB_COUNT;
            if(warning==AIR_IMPACTED)snprintf(text,sizeof text,"%02d / %s",i+1,(s.cancelMask&(1<<i))?"CANCELLED":"CLEAR");
            else snprintf(text,sizeof text,"%02d / %.1fs",i+1,std::max(0.f,s.bombs[i].impactAt-s.age));
            hud.centered(fontSmall,cx,y+51*ui,.30f*ui,warning==AIR_IMPACTED?Vec4(.49f,.57f,.57f,1):accent,text);
        }
    }
    // The original purple support retains its own independent rules and timing.
    for(const auto& s:air.strikes)if(!s.gunship&&s.age<AIR_WARNING+AIR_BARRAGE) {
        float dist=length(player.pos-s.pos);if(dist<nearestDistance){nearestDistance=dist;closest=&s;}
        const Vec4 tint=s.gunship?Vec4(1,.18f,.07f,.65f+.20f*std::sin(s.age*8)):Vec4(.80f,.30f,1,.55f+.20f*std::sin(s.age*8));
        for(int i=0;i<48;i++) {
            float a=2*PI*i/48,b=2*PI*(i+1)/48;Vec2 p,q;
            if(project(s.pos+Vec3(std::cos(a)*AIR_RADIUS,.12f,std::sin(a)*AIR_RADIUS),p)&&project(s.pos+Vec3(std::cos(b)*AIR_RADIUS,.12f,std::sin(b)*AIR_RADIUS),q))hud.line(p.x,p.y,q.x,q.y,1.5f*ui,tint);
        }
        Vec2 p;if(project(s.pos+Vec3(0,3.7f,0),p)&&p.x>40&&p.x<width-40&&p.y>30&&p.y<height-100){
            char txt[64];snprintf(txt,sizeof txt,s.age<AIR_WARNING?"AIR SUPPORT / %.1fs":"BARRAGE / CLEAR THE AREA",std::max(0.f,AIR_WARNING-s.age));
            hud.centered(fontSmall,p.x,p.y,.36f*ui,s.gunship?Vec4(1,.4f,.22f,1):Vec4(.94f,.63f,1,1),s.gunship?std::string("C130 / FRIENDLY FIRE / ")+txt:txt);
        }
    }
    if(!closest||danger)return;
    const auto& s=*closest;
    const auto* local=pvpm.find(me);const bool friendly=!s.gunship&&s.owner!=me&&((net.active()&&net.coop())||(pvpOn()&&pvpm.teamMode()&&local&&local->team==s.team));
    const bool exposed=!friendly&&airExposed(s,player.pos);
    const float x=width*.5f-190*ui,y=height*.20f,w=380*ui;
    hud.rect(x,y,w,57*ui,s.gunship?Vec4(.09f,.015f,.01f,.90f):Vec4(.06f,.015f,.08f,.90f));hud.rect(x,y,3*ui,57*ui,s.gunship?Vec4(1,.18f,.08f,1):Vec4(.85f,.3f,1,1));
    char text[80];snprintf(text,sizeof text,s.age<AIR_WARNING?"AIR SUPPORT INBOUND / %.1fs":"AIR SUPPORT / BOMBS FALLING",std::max(0.f,AIR_WARNING-s.age));
    hud.centered(fontSmall,width*.5f,y+7*ui,.46f*ui,s.gunship?Vec4(1,.55f,.35f,1):Vec4(1,.72f,1,1),text);
    std::string detail=s.gunship?(exposed?"C130 / RED ZONE / FRIENDLY FIRE / MOVE":"C130 / RED SMOKE / FRIENDLY FIRE"):friendly?"FRIENDLY AIR SUPPORT":exposed?"DANGER / LEAVE THE PURPLE ZONE":"KEEP CLEAR OF PURPLE SMOKE";
    hud.centered(fontSmall,width*.5f,y+29*ui,.34f*ui,exposed?Vec4(1,.34f,.25f,1):Vec4(.75f,.7f,.8f,1),detail);
}
