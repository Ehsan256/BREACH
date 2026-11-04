#include "game.h"
#include <algorithm>
#include <cmath>

// Original C130 gunship geometry, in metres, nose towards -Z. The round cargo
// fuselage, high straight wing, four turboprops and tall swept tail are separate
// volumes with closed surfaces and useful silhouettes from ground and orbit.
namespace {
void append(MeshBuilder& dst,const MeshBuilder& src,const Mat4& m) {
    const uint32_t first=(uint32_t)dst.vertices.size();
    for(auto v:src.vertices){v.pos=m.transformPoint(v.pos);v.normal=normalize(m.transformDir(v.normal));dst.vertices.push_back(v);}
    for(auto i:src.indices)dst.indices.push_back(first+i);
}
struct Ring { float z,y,rx,ry; };
void shell(MeshBuilder& b,const std::vector<Ring>& rings,Vec3 color,int sides=32) {
    std::vector<Vertex> grid;
    for(size_t i=0;i<rings.size();++i) {
        const auto& r=rings[i];const auto& a=rings[i?i-1:i];const auto& c=rings[std::min(i+1,rings.size()-1)];
        for(int j=0;j<=sides;j++) {
            float angle=j*2*PI/sides,cs=std::cos(angle),sn=std::sin(angle);
            Vec3 tangent(-(c.rx-a.rx)*cs,-(c.ry-a.ry)*sn-(c.y-a.y),c.z-a.z);
            Vec3 normal=normalize({cs/std::max(.03f,r.rx),sn/std::max(.03f,r.ry),
                (tangent.x*cs/std::max(.03f,r.rx)+tangent.y*sn/std::max(.03f,r.ry))/std::max(.01f,tangent.z)});
            float shade=.92f+.08f*sn;
            grid.push_back({{r.rx*cs,r.y+r.ry*sn,r.z},normal,{j/(float)sides,i/(float)(rings.size()-1)},color*shade});
        }
    }
    b.addGrid(grid,(int)rings.size(),sides+1);
}
void plate(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 normal,float thickness,Vec3 color) {
    Vec3 vertices[]={a,c,d,e};
    if(dot(cross(c-a,d-a),normal)<0)std::swap(vertices[1],vertices[3]);
    const Vec3 off=normal*thickness*.5f;
    b.addQuad(vertices[0]+off,vertices[1]+off,vertices[2]+off,vertices[3]+off,normal,{0,0},{1,0},{1,1},{0,1},color);
    b.addQuad(vertices[3]-off,vertices[2]-off,vertices[1]-off,vertices[0]-off,-normal,{0,1},{1,1},{1,0},{0,0},color*.78f);
    for(int i=0;i<4;++i){Vec3 p=vertices[i],q=vertices[(i+1)%4];b.addQuad(p-off,q-off,q+off,p+off,normalize(cross(q-p,normal)),{0,0},{1,0},{1,1},{0,1},color*.82f);}
}
void pod(MeshBuilder& b,Vec3 at,float radius,float length,Vec3 color) {
    MeshBuilder p;
    shell(p,{{-length*.55f,0,.04f,.04f},{-length*.48f,0,radius*.68f,radius*.68f},
        {-length*.36f,0,radius,radius},{length*.22f,0,radius*.90f,radius*.90f},{length*.5f,0,radius*.48f,radius*.48f},
        {length*.53f,0,.04f,.04f}},color,20);
    append(b,p,Mat4::translation(at));
}
void line(MeshBuilder& b,Vec3 a,Vec3 c,float width,Vec3 color) {b.addCapsule(a,c,width,8,color);}
void propeller(MeshBuilder& b) {
    const Vec3 graphite(.075f,.083f,.082f),tips(.72f,.73f,.65f);
    for(int i=0;i<4;++i) {
        MeshBuilder blade;
        plate(blade,{-.13f,.18f,0},{.20f,.30f,-.02f},{.22f,2.05f,.10f},{-.05f,2.18f,.09f},{0,0,-1},.055f,graphite);
        plate(blade,{-.05f,1.91f,.04f},{.22f,1.91f,.04f},{.22f,2.05f,.04f},{-.05f,2.18f,.04f},{0,0,-1},.06f,tips);
        append(b,blade,Mat4::rotationZ(i*PI*.5f));
    }
    pod(b,{},.25f,.65f,{.32f,.34f,.31f});
}
void identificationPaint(MeshBuilder& b) {
    // Broad underside and upper wing bands keep identification visible from the
    // ground as well as from a second gunship. Each owner gets the same palette
    // slot on every peer; glass, weapon metal and nav lights retain their finish.
    for(int s:{-1,1}) {
        const float x=(float)s;
        for(int surface:{-1,1}) {
            const float offset=surface*.188f;
            plate(b,{x*12.6f,1.428f+offset,-3.90f},{x*16.9f,1.459f+offset,-3.59f},
                {x*16.9f,1.429f+offset,-.42f},{x*12.6f,1.398f+offset,.02f},{0,(float)surface,0},.010f,{.90f,.90f,.90f});
        }
        plate(b,{s*.158f,3.60f,9.0f},{s*.158f,7.77f,10.65f},{s*.158f,7.60f,12.30f},{s*.158f,3.60f,12.62f},{(float)s,0,0},.012f,{.94f,.94f,.94f});
        // Long shoulder stripe wraps the lower fuselage flank.
        b.addRoundedBox({s*2.082f,-.49f,-1.7f},{.035f,.36f,6.2f},.014f,{.82f,.82f,.82f},2);
    }
}
}

void buildGunshipPlane(MeshBuilder& b) {
    const Vec3 paint(.27f,.30f,.29f),upper(.32f,.35f,.33f),panel(.17f,.20f,.19f),glass(.065f,.13f,.16f),metal(.12f,.14f,.14f);
    shell(b,{{-15,0,.03f,.03f},{-14.5f,.08f,.58f,.54f},{-13.5f,.25f,1.20f,1.05f},
        {-12,.26f,1.68f,1.55f},{-10.2f,.20f,1.96f,1.95f},{-8,0,2.06f,2.13f},
        {-4,0,2.08f,2.15f},{2,0,2.08f,2.15f},{5.5f,.10f,1.96f,2.02f},
        {8,.42f,1.65f,1.70f},{10.5f,.85f,1.18f,1.23f},{13,1.24f,.56f,.66f},{15,1.50f,.03f,.03f}},paint,36);
    // Cockpit windscreen panels follow the tapered upper nose, with visible mullions.
    for(int side:{-1,1}) {
        float s=(float)side;
        plate(b,{s*.11f,1.39f,-13.25f},{s*.98f,1.32f,-12.78f},{s*1.47f,1.79f,-11.40f},{s*.12f,2.05f,-11.55f},normalize({s*.3f,.7f,-.6f}),.045f,glass);
        plate(b,{s*1.04f,1.32f,-12.73f},{s*1.70f,1.12f,-11.62f},{s*1.83f,1.65f,-10.48f},{s*1.52f,1.80f,-11.34f},normalize({s*.9f,.3f,-.25f}),.045f,glass);
        line(b,{s*.99f,1.35f,-12.77f},{s*1.50f,1.82f,-11.36f},.055f,paint);
        // Closed tapered high wing and its recessed flap/aileron seams.
        plate(b,{s*1.55f,1.35f,-4.7f},{s*19.9f,1.48f,-3.4f},{s*20.0f,1.45f,-.75f},{s*1.55f,1.32f,1.1f},{0,1,0},.36f,upper);
        line(b,{s*3,1.54f,-.18f},{s*19.6f,1.66f,-1.18f},.027f,panel);
        for(float x:{5.8f,10.6f,15.7f})line(b,{s*x,1.59f,-3.9f},{s*x,1.60f,-1.15f},.018f,panel);
        // Main gear blisters, closed doors, access step and escape hatch.
        pod(b,{s*1.85f,-1.25f,1.65f},.60f,6.7f,paint*.92f);
        b.addBox({s*1.97f,-1.76f,1.3f},{.85f,.04f,3.65f},panel);
        b.addBox({s*2.064f,-.40f,-7.1f},{.035f,1.95f,1.03f},panel);
        b.addBox({s*2.086f,-.38f,-7.1f},{.025f,1.76f,.84f},paint);
        b.addBox({s*2.11f,-.07f,-7.35f},{.08f,.10f,.19f},metal);
        for(int j=0;j<5;j++)b.addSphere({s*2.075f,.32f,-5.3f+j*1.8f},{.035f,.22f,.23f},glass,12,8);
        // Horizontal stabilizer at the base of the vertical tail.
        plate(b,{s*.65f,2.0f,9.0f},{s*7.8f,2.30f,11.7f},{s*7.4f,2.25f,13.2f},{s*.6f,2.0f,12.6f},{0,1,0},.23f,upper);
        line(b,{s*.85f,2.15f,11.8f},{s*7.4f,2.43f,12.5f},.022f,panel);
        // Two independent nacelles per wing, intakes, exhaust outlets and pylons.
        for(float x:{5.0f,10.3f}) {
            pod(b,{s*x,.87f,-3.72f},.79f,6.25f,paint*.92f);
            b.addSphere({s*x,.30f,-6.04f},{.48f,.34f,.12f},metal,16,8);
            b.addSphere({s*x,.28f,-6.12f},{.34f,.21f,.07f},{.025f,.03f,.03f},14,8);
            b.addCylinderMat(Mat4::translation({s*x,.7f,-1.10f})*Mat4::rotationX(PI*.5f),.43f,.55f,18,metal);
            b.addSphere({s*x,.70f,-.61f},{.34f,.34f,.035f},{.035f,.03f,.025f},16,8);
        }
    }
    // Tall tapered swept fin; closed side faces distinguish it from a paper sprite.
    plate(b,{0,1.60f,6.35f},{0,8.30f,10.45f},{0,8.05f,13.15f},{0,1.65f,13.40f},{1,0,0},.28f,paint);
    for(int s:{-1,1}) {
        line(b,{s*.155f,2.45f,12.55f},{s*.155f,7.75f,12.37f},.025f,panel);
        b.addBox({s*.157f,5.9f,11.85f},{.025f,.18f,1.3f},{.52f,.54f,.47f});
        b.addBox({s*.157f,5.55f,11.85f},{.025f,.12f,.73f},{.52f,.54f,.47f});
    }
    // Belly sensor turret, antennae and prominent port-side gunship barrels.
    b.addSphere({0,-1.76f,-8.70f},{.63f,.71f,.64f},panel,20,12);
    b.addSphere({-.19f,-2.08f,-9.18f},{.22f,.24f,.12f},glass,16,10);
    b.addBox({0,2.45f,-1.8f},{.16f,.70f,1.1f},panel);
    b.addBoxMat(Mat4::translation({0,2.50f,5.0f})*Mat4::rotationX(-.35f),{.09f,.85f,.55f},panel);
    // Twin belly ejectors share their release sockets with authoritative bomb
    // planning. Recessed loading doors, rails and actuator shoes read from below.
    for(int side:{-1,1}) {
        b.addRoundedBox({side*1.f,-2.10f,1.5f},{.74f,.14f,3.05f},.06f,panel,3);
        b.addBox({side*1.f,-2.19f,1.5f},{.55f,.09f,2.72f},metal*.55f);
        for(int rail:{-1,1})b.addBox({side*1.f+rail*.24f,-2.38f,1.5f},{.075f,.34f,2.78f},paint*.8f);
        for(float z:{.62f,2.33f}) {
            b.addBox({side*1.f,-2.47f,z},{.55f,.10f,.16f},metal);
            b.addCylinder({side*1.f,-2.72f,z},.065f,.23f,14,panel);
        }
        for(int n=0;n<4;n++)b.addBox({side*1.f-.19f+n*.13f,-2.56f,.12f},{.075f,.016f,.10f},{.65f,.49f,.14f});
    }
    for(int i=0;i<2;i++) {
        const float z=i?3.7f:-2.2f;
        b.addSphere({-1.93f,-.45f,z},{.50f,.52f,.59f},panel,18,10);
        b.addCylinderMat(Mat4::translation({-1.9f,-.45f,z})*Mat4::rotationZ(PI*.5f),i?.18f:.11f,i?2.4f:1.7f,18,metal);
        b.addCylinderMat(Mat4::translation({i?-4.13f:-3.42f,-.45f,z})*Mat4::rotationZ(PI*.5f),i?.24f:.16f,.27f,18,panel);
    }
}

void buildGunshipController(MeshBuilder& b) {
    const Vec3 frame(.12f,.15f,.13f),rubber(.025f,.031f,.028f),screen(.18f,.65f,.48f);
    b.addRoundedBox({0,0,0},{.36f,.052f,.25f},.018f,frame,3);
    b.addRoundedBox({0,.031f,-.025f},{.235f,.014f,.15f},.009f,rubber,3);
    b.addBox({0,.039f,-.025f},{.214f,.002f,.128f},screen);
    for(int s:{-1,1}) {
        b.addRoundedBox({s*.18f,-.01f,.022f},{.061f,.069f,.15f},.024f,rubber,3);
        b.addCylinder({s*.135f,.028f,.065f},.018f,.015f,12,{.29f,.32f,.28f});
        b.addCylinder({s*.135f,.043f,.065f},.011f,.016f,12,rubber);
        b.addCapsule({s*.13f,0,-.124f},{s*.13f,.125f,-.16f},.006f,8,rubber);
    }
    // A simple readable map grid, status LEDs and targeting reticle on the screen.
    for(int i=-2;i<=2;i++)b.addBox({i*.04f,.041f,-.025f},{.0015f,.001f,.12f},{.06f,.23f,.16f});
    for(int i=-1;i<=1;i++)b.addBox({0,.042f,-.025f+i*.035f},{.21f,.001f,.0015f},{.06f,.23f,.16f});
    b.addBox({0,.043f,-.025f},{.036f,.001f,.003f},{.82f,1,.72f});
    b.addBox({0,.043f,-.025f},{.003f,.001f,.036f},{.82f,1,.72f});
    b.addSphere({.145f,.034f,-.08f},{.006f,.003f,.006f},{.25f,1,.3f},8,6);
    b.addSphere({.145f,.034f,-.06f},{.006f,.003f,.006f},{1,.38f,.08f},8,6);
}

namespace {
struct GunshipMeshes {Mesh aircraft,prop,paint,bomb;bool ready=false;};
GunshipMeshes& gunshipMeshes() {
    static GunshipMeshes m;if(!m.ready){MeshBuilder b,p,c,o;buildGunshipPlane(b);propeller(p);identificationPaint(c);buildAirBomb(o,true);m.aircraft=b.build();m.prop=p.build();m.paint=c.build();m.bomb=o.build();m.ready=true;}return m;
}
Mat4 ejectorPose(const Mat4& plane,int bomb,float remaining) {
    const float deployment=smoothstepf(0,.30f,.30f-remaining);
    return plane*Mat4::translation({bomb%2?1.f:-1.f,lerpf(-2.12f,-2.8f,deployment),1.5f})*Mat4::rotationX(PI*.5f)*Mat4::rotationY(PI);
}
}
void Game::gunshipDrawWorld() {
    if(gunship.flights.empty())return;auto& mesh=gunshipMeshes();
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uRoughness",.67f);sceneShader.set1f("uSpecular",.18f);sceneShader.set1f("uHeat",0);
    for(const auto& entry:gunship.flights) {
        const auto& f=entry.second;if(!f.active&&f.depart>=(f.destroyed?6.f:5.f))continue;
        const float flightTime=f.age+f.depart;
        // The sensor is mounted under this aircraft; its own fuselage is naturally
        // out of the targeting camera but is a full world model for every observer.
        const float crash=f.destroyed?f.depart:0;
        const Vec3 color=gunshipColor(f.colorSlot);
        Mat4 plane=gunshipPlaneTransform(f);
        sceneShader.set1f("uEmissive",clampf(f.damageFlash,0,1)*.12f);
        sceneShader.set3f("uBaseColor",f.destroyed?Vec3(.56f,.51f,.45f):lerp(Vec3(1),color,.13f));sceneShader.setMat4("uModel",plane);mesh.aircraft.draw();
        sceneShader.set3f("uBaseColor",color*(f.destroyed?.54f:1.f));mesh.paint.draw();
        sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",0);
        for(int side:{-1,1})for(float x:{5.0f,10.3f}) {
            const float spin=f.destroyed?f.age*102.f+std::min(crash,2.f)*25.f:flightTime*102.f;
            sceneShader.setMat4("uModel",plane*Mat4::translation({side*x,.87f,-7.15f})*Mat4::rotationZ(spin+x));mesh.prop.draw();
            sceneShader.set1f("uHeat",.55f);sceneShader.set3f("uBaseColor",.17f,.13f,.09f);
            sceneShader.setMat4("uModel",plane*Mat4::translation({side*x,.7f,-.59f})*Mat4::scaling({.31f,.31f,.045f}));sphereMesh.draw();
            sceneShader.set1f("uHeat",0);sceneShader.set3f("uBaseColor",1,1,1);
        }
        if(!f.destroyed)for(const auto& strike:air.strikes)if(strike.gunship&&strike.planned&&strike.flight==f.id&&strike.owner==f.owner&&strike.receivedMask==(1<<AIR_BOMB_COUNT)-1)for(int i=0;i<AIR_BOMB_COUNT;i++) {
            const auto& bomb=strike.bombs[i];const float remaining=bomb.releaseAt-strike.age;
            if(!bomb.valid||(strike.cancelMask&(1<<i))||remaining<=0||remaining>.30f)continue;
            sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",ejectorPose(plane,i,remaining));mesh.bomb.draw();
            sceneShader.set1f("uEmissive",1.1f);sceneShader.set3f("uBaseColor",1,.34f,.06f);
            sceneShader.setMat4("uModel",plane*Mat4::translation({i%2?1.f:-1.f,-2.60f,.03f})*Mat4::scaling({.13f,.035f,.12f}));cubeMesh.draw();sceneShader.set1f("uEmissive",0);
        }
        sceneShader.set1f("uEmissive",f.destroyed?.15f:1.4f);
        for(int side:{-1,1}) {
            sceneShader.set3f("uBaseColor",side<0?Vec3(1,.055f,.015f):Vec3(.1f,1,.3f));
            sceneShader.setMat4("uModel",plane*Mat4::translation({side*19.9f,1.52f,-1.4f})*Mat4::scaling({.17f,.11f,.20f}));sphereMesh.draw();
        }
        if(!f.destroyed&&std::fmod(flightTime,1.25f)<.13f) {
            sceneShader.set3f("uBaseColor",1,.22f,.1f);
            sceneShader.setMat4("uModel",plane*Mat4::translation({0,8.36f,11.4f})*Mat4::scaling({.14f,.09f,.14f}));sphereMesh.draw();
        }
        sceneShader.set1f("uEmissive",0);
        if(f.health<GUNSHIP_HEALTH*.7f||f.destroyed) {
            const float severity=f.destroyed?1.f:clampf(1-f.health/GUNSHIP_HEALTH,.2f,1);
            // Sample the shared flight trajectory for an exhaust wake. The same
            // bounded geometry is generated regardless of render frame rate.
            for(int i=0;i<13;i++) {
                const float lag=(i+.25f)*.14f;
                GunshipFlight old=f;
                if(f.destroyed)old.depart=std::max(0.f,f.depart-lag);
                else old.age=std::max(0.f,f.age-lag);
                Vec3 wake=gunshipPlanePosition(old);
                Mat4 orient=Mat4::rotationY(gunshipPlaneYaw(old));
                wake+=orient.transformDir({-5.f,.7f,-2.f})+Vec3(std::sin(i*2.7f+f.id)*.4f,lag*3.f,0);
                const float radius=(.5f+lag*1.4f)*severity;
                sceneShader.set3f("uBaseColor",.065f+lag*.035f,.063f+lag*.034f,.059f+lag*.032f);
                sceneShader.setMat4("uModel",Mat4::translation(wake)*Mat4::rotationY(i*.7f)*Mat4::scaling({radius*1.3f,radius,radius}));sphereMesh.draw();
            }
            if(f.destroyed) {
                sceneShader.set1f("uHeat",1);sceneShader.set1f("uEmissive",2.2f);
                for(int i=0;i<6;i++) {
                    float flicker=.8f+.2f*std::sin(gameTime*22+i*4.f),scale=(1.1f-i*.12f)*flicker;
                    sceneShader.set3f("uBaseColor",1,i%2?.23f:.49f,.025f);
                    sceneShader.setMat4("uModel",plane*Mat4::translation({-5.f+std::sin(i*3.f)*.35f,.7f+i*.1f,-2.f+i*.65f})*Mat4::scaling({scale,scale*.7f,scale*1.65f}));sphereMesh.draw();
                }
                sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",0);
            }
        }
    }
    sceneShader.set1f("uHeat",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::gunshipDrawShadows() {
    if(gunship.flights.empty())return;auto& mesh=gunshipMeshes();
    for(const auto& item:gunship.flights) {
        const auto& f=item.second;if(!f.active&&f.depart>=(f.destroyed?6.f:5.f))continue;
        const Mat4 plane=gunshipPlaneTransform(f);shadowShader.setMat4("uModel",plane);mesh.aircraft.draw();
        for(int side:{-1,1})for(float x:{5.f,10.3f}) {
            const float spin=f.destroyed?f.age*102.f+std::min(f.depart,2.f)*25.f:(f.age+f.depart)*102.f;
            shadowShader.setMat4("uModel",plane*Mat4::translation({side*x,.87f,-7.15f})*Mat4::rotationZ(spin+x));mesh.prop.draw();
        }
        if(!f.destroyed)for(const auto& strike:air.strikes)if(strike.gunship&&strike.planned&&strike.flight==f.id&&strike.owner==f.owner&&strike.receivedMask==(1<<AIR_BOMB_COUNT)-1)for(int i=0;i<AIR_BOMB_COUNT;i++) {
            const auto& bomb=strike.bombs[i];const float remaining=bomb.releaseAt-strike.age;
            if(!bomb.valid||(strike.cancelMask&(1<<i))||remaining<=0||remaining>.30f)continue;
            shadowShader.setMat4("uModel",ejectorPose(plane,i,remaining));mesh.bomb.draw();
        }
    }
}
