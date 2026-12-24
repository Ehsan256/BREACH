#include "armory_preview.h"
#include "game.h"
#include "models.h"
#include "models_arsenal.h"
#include "arsenal_model.h"
#include "weapon_presentation.h"
#include "game_shaders.h"
#include "material_loader.h"
#include "environment_probe.h"
#include "classic_ak.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

GLuint camoTextureId(int);

namespace {
Mesh classicAkOpticBridgeMesh;

float classicAkReceiverTop(float x,float z,float ceiling) {
    float top=-1.f;
    for(int part=0;part<3;++part) {
        MeshBuilder mesh;classicAkBuildPart(part,mesh);
        for(size_t i=0;i+2<mesh.indices.size();i+=3) {
            const Vec3 a=mesh.vertices[mesh.indices[i]].pos,b=mesh.vertices[mesh.indices[i+1]].pos,c=mesh.vertices[mesh.indices[i+2]].pos;
            const float det=(b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z);
            if(std::fabs(det)<1.e-10f)continue;
            const float u=((x-a.x)*(c.z-a.z)-(c.x-a.x)*(z-a.z))/det;
            const float v=((b.x-a.x)*(z-a.z)-(x-a.x)*(b.z-a.z))/det;
            if(u<-.00001f||v<-.00001f||u+v>1.00001f)continue;
            const float y=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if(y<=ceiling)top=std::max(top,y);
        }
    }
    return top;
}

MeshBuilder buildClassicAkOpticBridge() {
    MeshBuilder bridge;const auto* imported=classicAkGeometry();if(!imported)return bridge;
    const Vec3 mount=imported->optic,dark(.12f,.14f,.16f);
    // This removable sight adapter belongs only to an equipped optical sight.
    // Its feet meet the actual receiver, below the preserved rear iron sight.
    bridge.addBox(mount+Vec3(0,-.002f,0),{.038f,.004f,.096f},dark);
    for(float dz:{-.030f,.030f}) {
        const float receiver=classicAkReceiverTop(mount.x,mount.z+dz,mount.y);
        const float bottom=clampf(receiver-.001f,mount.y-.045f,mount.y-.006f);
        const float top=mount.y-.003f;
        bridge.addBox({mount.x,(bottom+top)*.5f,mount.z+dz},{.026f,top-bottom,.012f},dark);
    }
    return bridge;
}

const Mesh& classicAkOpticBridge() {
    if(!classicAkOpticBridgeMesh.indexCount)classicAkOpticBridgeMesh=buildClassicAkOpticBridge().build();
    return classicAkOpticBridgeMesh;
}

// Constants absent from the Windows OpenGL 1.1 header.
constexpr GLenum DRAW_FBO=0x8CA9, READ_FBO=0x8CA8, DRAW_BINDING=0x8CA6, READ_BINDING=0x8CAA;
constexpr GLenum CURRENT_PROGRAM=0x8B8D, ACTIVE_TEXTURE=0x84E0, VAO_BINDING=0x85B5, ARRAY_BINDING=0x8894;
constexpr GLenum FRAMEBUFFER_SRGB=0x8DB9;
constexpr GLenum CUBE_BINDING=0x8514;
Shader arsenalWorldShader;
HGLRC arsenalWorldContext=nullptr;
int arsenalWorldFrame=-1;
bool arsenalWorldAttempted=false;
struct GlassDraw {const Mesh* mesh;Mat4 model;float distance;};
std::vector<GlassDraw> worldGlass;
Game* glassOwner=nullptr;
struct GlassGLState {
    using Separate=void(APIENTRY*)(GLenum,GLenum,GLenum,GLenum);
    Separate separate=reinterpret_cast<Separate>(wglGetProcAddress("glBlendFuncSeparate"));
    GLint program=0,blend[4]={};GLboolean depthWrite=GL_TRUE,enabled=GL_FALSE,cull=GL_FALSE;
    GlassGLState(){glGetIntegerv(CURRENT_PROGRAM,&program);const GLenum states[]={0x80C9,0x80C8,0x80CB,0x80CA};for(int i=0;i<4;i++)glGetIntegerv(states[i],&blend[i]);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);enabled=glIsEnabled(GL_BLEND);cull=glIsEnabled(GL_CULL_FACE);}
    void begin(){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);}
    ~GlassGLState(){if(separate)separate(blend[0],blend[1],blend[2],blend[3]);glDepthMask(depthWrite);if(enabled)glEnable(GL_BLEND);else glDisable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);glUseProgram(program);}
};
bool prepareWorldWeaponShader() {
    if(!weaponPbrShaderReady()||getenv("MW4_SCENEFS")||getenv("MW4_OLDPBR")||getenv("MW4_NOWORLDWEAPONPBR"))return false;
    if(arsenalWorldContext!=wglGetCurrentContext()) {
        arsenalWorldShader=Shader();arsenalWorldContext=wglGetCurrentContext();arsenalWorldFrame=-1;arsenalWorldAttempted=false;
    }
    if(!arsenalWorldAttempted) {
        arsenalWorldAttempted=true;
        try {
            std::string source=loadGraphicsShader("shaders/scene.frag.glsl"),vertex=SCENE_VS,error;
            source.insert(source.find('\n')+1,"#define F_NORMAL\n#define F_LIGHTS\n#define F_PBR_ONLY\n#define F_WEAPON_MATERIAL\n");
            vertex.insert(vertex.find('\n')+1,"#define F_PBR_VERTEX\n");
            if(!arsenalWorldShader.compile(vertex.c_str(),source.c_str(),error))logLine("[weapon-pbr] world shader fallback: %s",error.c_str());
        }catch(const std::exception& e){logLine("[weapon-pbr] world shader fallback: %s",e.what());}
    }
    return arsenalWorldShader.prog!=0;
}

struct PreviewGLState {
    using BlendSeparate=void(APIENTRY*)(GLenum,GLenum,GLenum,GLenum);
    BlendSeparate blendSeparate=reinterpret_cast<BlendSeparate>(wglGetProcAddress("glBlendFuncSeparate"));
    GLint blend[4]={};
    GLint draw=0,read=0,program=0,vao=0,array=0,active=0,texture[5]={},cube[5]={},viewport[4]={},depthFunc=0,unpack=4,polygon[2]={};
    GLfloat clear[4]={}; GLdouble clearDepth=1,depthRange[2]={};
    GLboolean depthMask=0,colorMask[4]={};
    static constexpr GLenum caps[7]={GL_DEPTH_TEST,GL_BLEND,GL_CULL_FACE,GL_SCISSOR_TEST,FRAMEBUFFER_SRGB,GL_STENCIL_TEST,GL_POLYGON_OFFSET_FILL};
    GLboolean enabled[7]={};
    PreviewGLState() {
        glGetIntegerv(DRAW_BINDING,&draw);glGetIntegerv(READ_BINDING,&read);
        glGetIntegerv(CURRENT_PROGRAM,&program);glGetIntegerv(VAO_BINDING,&vao);glGetIntegerv(ARRAY_BINDING,&array);
        glGetIntegerv(ACTIVE_TEXTURE,&active);glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);
        glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);
        const GLenum blendState[]={0x80C9,0x80C8,0x80CB,0x80CA}; // source/destination RGB, source/destination alpha
        for(int i=0;i<4;i++)glGetIntegerv(blendState[i],&blend[i]);
        glGetIntegerv(GL_POLYGON_MODE,polygon);
        glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);glGetDoublev(GL_DEPTH_CLEAR_VALUE,&clearDepth);glGetDoublev(GL_DEPTH_RANGE,depthRange);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);
        for(int i=0;i<7;i++)enabled[i]=glIsEnabled(caps[i]);
        for(int i=0;i<5;i++){glActiveTexture(GL_TEXTURE0+i);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture[i]);glGetIntegerv(CUBE_BINDING,&cube[i]);}
    }
    ~PreviewGLState() {
        glBindFramebuffer(DRAW_FBO,draw);glBindFramebuffer(READ_FBO,read);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glClearColor(clear[0],clear[1],clear[2],clear[3]);glClearDepth(clearDepth);glDepthRange(depthRange[0],depthRange[1]);
        glDepthFunc(depthFunc);glDepthMask(depthMask);glColorMask(colorMask[0],colorMask[1],colorMask[2],colorMask[3]);
        if(blendSeparate)blendSeparate(blend[0],blend[1],blend[2],blend[3]);
        for(int i=0;i<7;i++){if(enabled[i])glEnable(caps[i]);else glDisable(caps[i]);}
        for(int i=0;i<5;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,texture[i]);glBindTexture(0x8513,cube[i]);}
        glActiveTexture(active);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,array);glUseProgram(program);
        glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);
        glPolygonMode(GL_FRONT_AND_BACK,polygon[0]);
    }
};

bool sameConfig(const armory::WeaponConfig& a,const armory::WeaponConfig& b) {
    return a.weapon==b.weapon&&a.attachments==b.attachments&&a.skin==b.skin&&a.charm==b.charm&&a.stickers==b.stickers;
}
float barrelScale(const armory::WeaponConfig& c) {
    return c.attachments[armory::BARREL]==armory::LONG_BARREL?1.5f:c.attachments[armory::BARREL]==armory::COMPACT_BARREL?.62f:1.f;
}
float stockScale(const armory::WeaponConfig& c) {
    return c.attachments[armory::STOCK]==armory::LIGHTWEIGHT_STOCK?.63f:c.attachments[armory::STOCK]==armory::STABLE_STOCK?1.12f:1.f;
}
Mat4 scaleAt(const Vec3& p,const Vec3& scale) { return Mat4::translation(p)*Mat4::scaling(scale)*Mat4::translation(-p); }
Mat4 barrelMatrix(const armory::WeaponConfig& c,float z) { return scaleAt({0,0,z},{1,1,barrelScale(c)}); }
Mat4 magazineMatrix(const armory::WeaponConfig& c,const ArmoryBounds& b) {
    if(reloadProfile(c.weapon).magKind==1)return Mat4(); // Internal feed capacity must never stretch loose cartridges.
    float s=c.attachments[armory::MAGAZINE]==armory::EXTENDED_MAG?1.4f:c.attachments[armory::MAGAZINE]==armory::QUICK_MAG?.8f:1.f;
    // Keep the feed lips seated, including during the magazine's animated hand transform.
    return scaleAt({0,b.valid()?b.hi.y:0,0},{1,s,1});
}
bool replaceOptic(const armory::WeaponConfig& c) {
    const auto* d=armory::attachmentDef(c.attachments[armory::OPTIC]);
    return d&&d->optic>=0&&d->optic!=weaponStockOptic(c.weapon);
}
bool bakedOptic(int w,const Vec3& p) {
    if(w==W_M4)return p.y>.0918f&&p.z>-.61f&&p.z<-.34f;
    if(w==W_MP7)return p.y>.060f&&p.z>-.39f&&p.z<-.19f;
    if(w==W_SPAS)return p.y>.068f&&p.z>-.31f&&p.z<-.25f;   // rear ghost ring would sit in front of an attached sight
    return false; // Signature/sniper scopes are fixed by the compatibility table.
}
Vertex interpolate(const Vertex& a,const Vertex& b,float t) {
    return {lerp(a.pos,b.pos,t),normalize(lerp(a.normal,b.normal,t)),a.uv+(b.uv-a.uv)*t,lerp(a.color,b.color,t)};
}
// Clip at the actual joint so scaling never opens a seam through a receiver triangle.
std::vector<Vertex> clipZ(const std::vector<Vertex>& in,float z,bool above) {
    std::vector<Vertex> out;
    for(size_t i=0;i<in.size();i++) {
        const Vertex& a=in[i];const Vertex& b=in[(i+1)%in.size()];
        // Half-open sides give faces lying on the joint exactly one owner.
        bool ia=above?a.pos.z>=z:a.pos.z<z,ib=above?b.pos.z>=z:b.pos.z<z;
        if(ia)out.push_back(a);
        if(ia!=ib) {
            Vertex cut=interpolate(a,b,(z-a.pos.z)/(b.pos.z-a.pos.z));
            cut.pos.z=z;
            out.push_back(cut);
        }
    }
    return out;
}
void polygon(MeshBuilder& b,const std::vector<Vertex>& p) {
    if(p.size()<3)return;
    uint32_t n=(uint32_t)b.vertices.size();b.vertices.insert(b.vertices.end(),p.begin(),p.end());
    for(size_t i=1;i+1<p.size();i++){b.indices.push_back(n);b.indices.push_back(n+(uint32_t)i);b.indices.push_back(n+(uint32_t)i+1);}
}
void partition(int w,const MeshBuilder& source,const ArmorySockets& sockets,MeshBuilder* out) {
    for(size_t i=0;i+2<source.indices.size();i+=3) {
        std::vector<Vertex> p={source.vertices[source.indices[i]],source.vertices[source.indices[i+1]],source.vertices[source.indices[i+2]]};
        if(bakedOptic(w,(p[0].pos+p[1].pos+p[2].pos)/3.f)){polygon(out[3],p);continue;}
        polygon(out[1],clipZ(p,sockets.stockZ,true));
        auto front=clipZ(p,sockets.stockZ,false);
        polygon(out[2],clipZ(front,sockets.barrelZ,false));
        polygon(out[0],clipZ(front,sockets.barrelZ,true));
    }
}
float actionBarrelJoint(int w,const ArmorySockets& s) { return w==W_M134?s.barrelZ+.70f:s.barrelZ; }
void addBounds(ArmoryBounds& b,const MeshBuilder& mesh,const Mat4& m=Mat4()) { for(const auto& v:mesh.vertices)b.add(m.transformPoint(v.pos)); }
void corners(ArmoryBounds& b,const ArmoryBounds& source,const Mat4& m) {
    if(!source.valid())return;
    for(int i=0;i<8;i++)b.add(m.transformPoint({i&1?source.hi.x:source.lo.x,i&2?source.hi.y:source.lo.y,i&4?source.hi.z:source.lo.z}));
}
void buildGlass(ArmoryGeometry& g,int w,int lod=0) {
    if(g.glassBuilt||!isArsenalWeapon(w))return;
    MeshBuilder body,magazine;
    for(const auto& p:arsenalModel(arsenalWeaponSpec(w),lod).parts)if(p.material==ARS_GLASS&&p.name!="Indicators") {
        if(p.name=="Magazine_Window")appendArsenalPart(magazine,p,false);else appendArsenalPart(body,p);
    }
    if(!body.indices.empty())g.glass=body.build();if(!magazine.indices.empty())g.magazineGlass=magazine.build();g.glassBuilt=true;
}
void buildGeometry(ArmoryGeometry& g,int w,int lod=0) {
    if(g.built)return;
    buildGlass(g,w,lod);
    auto sockets=armoryWeaponSockets(w);MeshBuilder base[VMM_COUNT];
    if(isArsenalWeapon(w))buildArsenalWeapon(w,base,lod);else buildWeaponModel(w,base);
    for(int k=0;k<3;k++) {
        MeshBuilder parts[4];
        if(isArsenalWeapon(w)) {
            for(const auto& source:arsenalModel(arsenalWeaponSpec(w),lod).parts)if(source.material==k&&source.name!="Magazine"&&source.name!="Cylinder_Crane"&&!arsenalPartIsAction(arsenalWeaponSpec(w),source.name)) {
                MeshBuilder mesh;appendArsenalPart(mesh,source);
                if(source.name=="Optic")appendArsenalPart(parts[3],source);
                else partition(w,mesh,sockets,parts);
            }
        } else partition(w,base[k],sockets,parts);
        g.body[k]=parts[0].build();g.stock[k]=parts[1].build();g.barrel[k]=parts[2].build();g.optic[k]=parts[3].build();
        addBounds(g.bounds,base[k]);
    }
    MeshBuilder mag,action,movingOptic,crane,indicators;
    if(isArsenalWeapon(w)){buildArsenalMagazine(mag,w,lod);buildArsenalAction(action,w,lod);buildArsenalCrane(crane,w,lod);}
    else {buildViewMagazine(mag,w);buildViewMag(action,w);}
    if(isArsenalRevolver(w)){MeshBuilder loader;buildArsenalLoader(loader,w);g.loader=loader.build();g.crane=crane.build();}
    if(isEnergyWeapon(w)){for(const auto& part:arsenalModel(arsenalWeaponSpec(w),lod).parts)if(part.name=="Indicators")appendArsenalPart(indicators,part);g.indicators=indicators.build();addBounds(g.bounds,indicators);}
    if(lod>0)g.magazineFull=mag.build();
    if(lod>0)g.actionFull=action.build();
    addBounds(g.magazine,mag);
    WorldWeaponPose p=worldWeaponPose(w,WeaponPresentation{});
    // Gun-space assembly bounds include moving parts in their complete resting pose.
    Mat4 gunInverse=Mat4::translation({-p.gun.m[12],-p.gun.m[13],-p.gun.m[14]});
    if(p.drawMagazine)addBounds(g.bounds,mag,gunInverse*p.magazine);
    if(isArsenalRevolver(w))addBounds(g.bounds,crane,gunInverse*p.crane);
    if(w!=W_MP7)addBounds(g.bounds,action,gunInverse*p.action); // MP7 extra is transparent optic glass.
    MeshBuilder a[2];float joint=actionBarrelJoint(w,sockets);
    for(size_t i=0;i+2<action.indices.size();i+=3) {
        std::vector<Vertex> tri={action.vertices[action.indices[i]],action.vertices[action.indices[i+1]],action.vertices[action.indices[i+2]]};
        polygon(a[0],clipZ(tri,joint,true));polygon(a[1],clipZ(tri,joint,false));
    }
    g.actionBody=a[0].build();g.actionBarrel=a[1].build();g.built=true;
}

void buildAccessories(ArmoryPreview& p) {
    if(p.accessoriesBuilt)return;
    const Vec3 steel(.60f,.63f,.66f),dark(.23f,.25f,.27f),gold(.95f,.65f,.26f);
    MeshBuilder sleeve;
    sleeve.addCylinderMat(Mat4::rotationX(-PI*.5f),.016f,.11f,20,steel,.12f);
    for(int i=0;i<4;i++)sleeve.addCylinderMat(Mat4::translation({0,0,-.015f-i*.025f})*Mat4::rotationX(-PI*.5f),.019f,.007f,20,dark,.12f);
    p.barrelSleeve=sleeve.build();
    MeshBuilder brake;
    brake.addLathe({{.024f,0},{.024f,.062f},{.010f,.062f},{.010f,0},{.024f,0}},20,steel,Vec3(),false,.12f);
    for(auto& v:brake.vertices){v.pos={v.pos.x,v.pos.z,-v.pos.y};v.normal={v.normal.x,v.normal.z,-v.normal.y};}
    for(int i=0;i<3;i++)for(int side:{-1,1})brake.addBox({side*.0225f,0,-.012f-i*.018f},{.003f,.020f,.008f},Vec3(.035f));
    p.compensator=brake.build();
    MeshBuilder cheek;cheek.addRoundedBox({0,.050f,-.15f},{.078f,.034f,.20f},.010f,dark,3);p.cheekRest=cheek.build();
    for(int c=0;c<8;c++) {
        MeshBuilder b;
        b.addCapsule({0,0,0},{0,-.032f,0},.0018f,8,steel);
        const Vec3 center(0,-.053f,0);
        if(c==0)b.addRoundedBox(center,{.026f,.036f,.004f},.006f,steel,3);
        else if(c==1){b.addCapsule({0,-.039f,0},{0,-.067f,0},.006f,12,gold);}
        else if(c==2||c==7){
            if(c==7)b.addSphere(center,{.019f,.025f,.010f},dark,14,10);
            b.addSphere(center,{.014f,.017f,.007f},steel,14,10);
            for(int side:{-1,1})b.addSphere({side*.0055f,-.052f,.006f},{.004f,.004f,.002f},Vec3(.02f),10,6);
            b.addBox({0,-.069f,0},{.016f,.009f,.009f},steel);
        } else if(c==3){
            for(int i=0;i<4;i++){float a=i*PI*.5f;b.addSphere(center+Vec3(std::cos(a)*.009f,std::sin(a)*.009f,0),{.009f,.009f,.004f},Vec3(.28f,.64f,.32f),12,8);}
        } else if(c==4){
            for(int i=0;i<5;i++){float a=i*PI*.4f;b.addCapsule(center,center+Vec3(std::sin(a)*.020f,std::cos(a)*.020f,0),.004f,8,gold);}
        } else if(c==5){
            b.addSphere(center,{.011f,.019f,.006f},Vec3(.85f,.27f,.07f),14,10);
            b.addCapsule(center,{.008f,-.026f,0},.004f,10,gold);
        } else {
            b.addBox(center,{.034f,.015f,.006f},gold);
            for(int i=-1;i<=1;i++)b.addCapsule(center+Vec3(i*.012f,0,0),center+Vec3(i*.016f,.019f,0),.003f,8,gold);
        }
        p.charms[c]=b.build();
    }
    p.accessoriesBuilt=true;
}
void material(Shader& shader,const GunMaterial& m,GLuint albedo,bool scene) {
    shader.set1f("uEmissive",0);
    shader.set1i("uUseRough",0); // reset the operator atlas path before every gun material
    shader.set1i("uUseTex",1);shader.set1i("uUseNormal",m.normal?1:0);shader.set3f("uBaseColor",{1,1,1});
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,albedo?albedo:m.albedo);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,m.normal);
    shader.set1i("uPhysicalMaterial",m.physical?1:0);shader.set1i("uNormalRG",m.normalRG?1:0);
    shader.set1i("uCamoAlbedo",albedo?1:0);
    if(m.physical){glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,m.orm);shader.set1i("uRoughMap",3);}
    if(scene){shader.set1i("uOperatorSurface",0);shader.set1i("uUseRough",0);shader.set1f("uRoughness",m.rough);shader.set1f("uSpecular",.25f+.5f*m.metal);}
    else{shader.set1i("uGlass",0);shader.set1f("uRough",m.rough);shader.set1f("uMetal",m.metal);}
}
}

void ArmoryBounds::add(const Vec3& p){lo=minv(lo,p);hi=maxv(hi,p);}
bool ArmoryBounds::valid() const{return std::isfinite(lo.x)&&std::isfinite(hi.x)&&lo.x<=hi.x&&lo.y<=hi.y&&lo.z<=hi.z;}

Vec3 armoryMuzzle(const armory::WeaponConfig& input) {
    auto c=input;armory::normalize(c);auto s=armoryWeaponSockets(c.weapon);
    Vec3 muzzle=barrelMatrix(c,s.barrelZ).transformPoint(s.muzzle);
    if(c.attachments[armory::MUZZLE]==armory::SUPPRESSOR)muzzle.z-=SUPPRESSOR_CAN_LEN;
    else if(c.attachments[armory::MUZZLE]==armory::COMPENSATOR)muzzle.z-=.062f;
    return muzzle;
}

void ArmoryPreview::destroy() {
    arsenalWorldShader.destroy();arsenalWorldContext=nullptr;arsenalWorldFrame=-1;arsenalWorldAttempted=false;
    if(fbo)glDeleteFramebuffers(1,&fbo);if(color)glDeleteTextures(1,&color);if(depth)glDeleteTextures(1,&depth);
    fbo=color=depth=0;width=height=0;valid=false;
    for(auto& item:pictures)glDeleteTextures(1,&item.texture);pictures.clear();
    auto release=[](ArmoryGeometry& g){for(int i=0;i<3;i++){g.body[i].destroy();g.stock[i].destroy();g.barrel[i].destroy();g.optic[i].destroy();}g.actionBody.destroy();g.actionBarrel.destroy();g.actionOptic.destroy();g.magazineFull.destroy();g.actionFull.destroy();g.loader.destroy();g.crane.destroy();g.indicators.destroy();g.glass.destroy();g.magazineGlass.destroy();g=ArmoryGeometry();};
    for(auto& g:geometry)release(g);
    for(auto& item:arsenalLods)release(item.second);arsenalLods.clear();
    barrelSleeve.destroy();compensator.destroy();cheekRest.destroy();for(auto& c:charms)c.destroy();accessoriesBuilt=false;
    classicAkOpticBridgeMesh.destroy();
    shader.destroy();
    worldGlass.clear();glassOwner=nullptr;
}

armory::WeaponConfig armoryAppearance(const WeaponState& state,int w) {
    if(state.armoryConfigured&&state.configuration.weapon==w)return state.configuration;
    // Legacy/special-mode cosmetics are snapshotted at spawn independently of gameplay attachments.
    bool snapshot=state.configuration.weapon==w;
    return armory::fromLegacy(w,state.optic,state.suppressor,state.grip,snapshot?state.configuration.skin:0,snapshot?state.configuration.charm:-1);
}

struct ArmoryPreviewAccess {
    static void glass(Game& game,Shader& shader,const Mat4& model,const armory::WeaponConfig& c,bool magazine) {
        static const bool enabled=getenv("MW4_NOARSENALGLASS")==nullptr;
        if(!enabled||!isArsenalWeapon(c.weapon)||(!magazine&&replaceOptic(c)))return;
        auto& g=game.armoryPreview.geometry[c.weapon];buildGlass(g,c.weapon);
        const Mesh& mesh=magazine?g.magazineGlass:g.glass;if(!mesh.indexCount)return;
        GlassGLState saved;if(!saved.separate)return;saved.begin();shader.use();
        shader.set1i("uGlass",1);shader.set3f("uGlassCam",{0,0,0});
        shader.setMat4("uModel",magazine?model*magazineMatrix(c,g.magazine):model);mesh.draw();shader.set1i("uGlass",0);
    }
    static void worldGlassFrame(Game& game) {
        static const bool enabled=getenv("MW4_NOARSENALGLASS")==nullptr;
        if(!enabled||glassOwner!=&game||worldGlass.empty())return;
        GlassGLState saved;if(!saved.separate)return;saved.begin();
        auto& shader=game.vmShader;shader.use();shader.setMat4("uVP",game.sceneFrame.vp);
        shader.set1i("uTex",0);shader.set1i("uNormalMap",2);shader.set1i("uRoughMap",3);shader.set1i("uIblCube",4);
        shader.set1i("uTonemap",!(game.postEnabled&&game.gfxQuality>0));shader.set1i("uGlass",1);shader.set3f("uGlassCam",game.sceneFrame.camPos);
        std::sort(worldGlass.begin(),worldGlass.end(),[](const GlassDraw& a,const GlassDraw& b){return a.distance>b.distance;});
        for(const auto& item:worldGlass){shader.setMat4("uModel",item.model);item.mesh->draw();}
        shader.set1i("uGlass",0);worldGlass.clear();
    }
    static void prepareArsenal(Game& game) {
        if(!glGenVertexArrays)return;
        prepareWorldWeaponShader();
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalWeapon(w)) {
            buildGlass(game.armoryPreview.geometry[w],w);
            for(int lod=1;lod<3;lod++)buildGeometry(game.armoryPreview.arsenalLods[{w,lod}],w,lod);
        }
    }
    static void draw(Game& game,Shader& shader,const Mat4& model,const armory::WeaponConfig& input,int slot,bool scene,bool depth=false) {
        armory::WeaponConfig c=input;armory::normalize(c);
        const int w=c.weapon;if(w<0||w>=WEAPON_COUNT||slot<0||slot>=WORLD_WEAPON_STRIDE)return;
        setGunMaterialQuality(game.gfxQuality);
        const int materialSlot=slot==3?(isArsenalWeapon(w)?0:2):slot>=4?0:slot;
        if(!depth&&scene&&isArsenalWeapon(w)&& &shader!=&arsenalWorldShader&&gunMaterial(w,materialSlot,slot>=4).physical&&prepareWorldWeaponShader()) {
            arsenalWorldShader.use();
            if(arsenalWorldFrame!=game.frameNo) {
                // Upload to the separate weapon program while leaving the actor
                // program and its per-soldier uniforms intact. No draws or shader
                // selection happen during this temporary frame-upload swap.
                int previousVariant=game.sceneVarCur;
                std::swap(game.sceneShader,arsenalWorldShader);game.sceneVarCur=4;
                game.sceneUploadFrame();
                std::swap(game.sceneShader,arsenalWorldShader);game.sceneVarCur=previousVariant;
                arsenalWorldFrame=game.frameNo;
            }
            arsenalWorldShader.set1i("uAntiTile",0);arsenalWorldShader.set1i("uWorldUV",0);
            draw(game,arsenalWorldShader,model,c,slot,true);shader.use();return;
        }
        if(!game.vm.extrasBuilt)game.buildViewmodelExtras();
        static const bool useLods=getenv("MW4_NOARSENALLOD")==nullptr;
        int lod=0;if(scene&&isArsenalWeapon(w)&&useLods) {
            Vec3 camera=game.gunshipActive()?game.gunshipCameraPos():game.cameraPos();
            float distance=length(Vec3(model.m[12],model.m[13],model.m[14])-camera);lod=distance>30?2:distance>12?1:0;
        }
        auto& preview=game.armoryPreview;auto& geo=lod?preview.arsenalLods[{w,lod}]:preview.geometry[w];
        if(!depth&&scene&&isArsenalWeapon(w)&&lod==0&&glassOwner==&game) {
            if(slot==3&&c.attachments[armory::MAGAZINE]!=0)buildGeometry(geo,w,lod);
            buildGlass(geo,w);
            const bool opticOwner=slot==0;
            const Mesh* glass=opticOwner&&!replaceOptic(c)?&geo.glass:slot==3?&geo.magazineGlass:nullptr;
            if(glass&&glass->indexCount) {
                const Mat4 transform=slot==3?model*magazineMatrix(c,geo.magazine):model;
                worldGlass.push_back({glass,transform,length2(Vec3(transform.m[12],transform.m[13],transform.m[14])-game.sceneFrame.camPos)});
            }
        }
        bool reshaped=lod>0||isArsenalHandgun(w)||isEnergyWeapon(w)||replaceOptic(c)||barrelScale(c)!=1||stockScale(c)!=1||c.attachments[armory::MAGAZINE]!=0;
        if(reshaped)buildGeometry(geo,w,lod);
        if(barrelScale(c)!=1||c.charm>=0||c.attachments[armory::MUZZLE]==armory::COMPENSATOR||c.attachments[armory::STOCK]==armory::STABLE_STOCK)buildAccessories(preview);
        const auto sockets=armoryWeaponSockets(w);
        auto draw=[&](const Mesh& mesh,const Mat4& m){if(mesh.indexCount){shader.setMat4("uModel",m);mesh.draw();}};
        auto applyMaterial=[&](const GunMaterial& value,GLuint overrideColor){if(!depth)material(shader,value,overrideColor,scene);};
        auto m=depth?GunMaterial():gunMaterial(w,slot==3?(isArsenalWeapon(w)?0:2):slot>=4?0:slot,slot>=4);
        auto accessoryMaterial=isArsenalWeapon(w)&&m.physical?gunMaterial(w,0,false):GunMaterial{game.texWhite.id,0,.44f,.45f};
        if(!depth&&slot==3&&(w==W_DEAGLE||(w==W_AK&&classicAkAvailable())))m=gunMaterial(w,0);
        GLuint camo=!depth&&!isWorldWarWeapon(w)?camoTextureId(c.skin):0;
        applyMaterial(m,camo);
        if(slot<3) {
            // Stock builds retain the exact engine mesh and its original draw count.
            if(lod==0&&!replaceOptic(c)&&barrelScale(c)==1&&stockScale(c)==1)draw(game.vmGun[w][slot],model);
            else {
                draw(geo.body[slot],model);
                draw(geo.stock[slot],model*scaleAt({0,0,sockets.stockZ},{1,1,stockScale(c)}));
                draw(geo.barrel[slot],model*barrelMatrix(c,sockets.barrelZ));
                if(!replaceOptic(c))draw(geo.optic[slot],model);
            }
        } else if(slot==3)draw(lod?geo.magazineFull:game.vmMag[w],model*magazineMatrix(c,geo.magazine));
        else if(slot==4) {
            if(w==W_MP7)return; // MP7 extra is glass, never an opaque moving action.
            if(barrelScale(c)!=1){draw(geo.actionBody,model);draw(geo.actionBarrel,model*barrelMatrix(c,actionBarrelJoint(w,sockets)));}
            else draw(lod?geo.actionFull:game.vmExtra[w],model);
        } else if(w==W_BASTION)draw(game.vmBastionCover,model);
        else if(slot==5&&isArsenalRevolver(w))draw(geo.loader,model);
        else if(slot==6&&isArsenalRevolver(w))draw(geo.crane,model);
        else if(slot==6&&isEnergyWeapon(w)&&!depth) {
            static const bool noEmission=getenv("MW4_NOARSENALEMISSION")!=nullptr;
            shader.set1f("uEmissive",noEmission?0.f:isChargeWeapon(w)&&!scene?1.f+7.f*clampf(game.weapons[w].charge/CHARGE_FULL_TIME,0,1):3.f);draw(geo.indicators,model);shader.set1f("uEmissive",0);
        }
        if(slot==4&&w==W_M134) {
            // Gatling accessories belong to the rotating barrel cluster, not its central axle.
            applyMaterial(accessoryMaterial,0);
            float end=barrelMatrix(c,actionBarrelJoint(w,sockets)).transformPoint({0,0,-.635f}).z;
            for(int i=0;i<6;i++) {
                float angle=i*PI/3;Vec3 muzzle(std::cos(angle)*.05f,std::sin(angle)*.05f,end);
                if(c.attachments[armory::MUZZLE]==armory::COMPENSATOR)draw(preview.compensator,model*Mat4::translation(muzzle));
                if(barrelScale(c)!=1)draw(preview.barrelSleeve,model*Mat4::translation(muzzle+Vec3(0,0,.11f)));
            }
        }
        if(slot!=0)return;
        if(!game.vm.attBuilt)game.buildAttachmentMeshes();
        applyMaterial(accessoryMaterial,0);
        if(replaceOptic(c)) {
            int optic=armory::attachmentDef(c.attachments[armory::OPTIC])->optic;
            if(w==W_AK&&classicAkAvailable()&&(optic==OPT_REDDOT||optic==OPT_ACOG))draw(classicAkOpticBridge(),model);
            if(optic==OPT_REDDOT||optic==OPT_ACOG)draw(game.vm.attOptic[optic==OPT_REDDOT?0:1],model*Mat4::translation(sockets.optic));
            else if(optic==OPT_IRON&&!isArsenalWeapon(w))draw(game.vm.attOptic[2],model*Mat4::translation(sockets.optic));
        }
        Vec3 muzzle=barrelMatrix(c,sockets.barrelZ).transformPoint(sockets.muzzle);
        if(c.attachments[armory::MUZZLE]==armory::SUPPRESSOR)draw(game.vm.attSupp,model*Mat4::translation(muzzle));
        if(c.attachments[armory::MUZZLE]==armory::COMPENSATOR&&w!=W_M134)draw(preview.compensator,model*Mat4::translation(muzzle));
        if(c.attachments[armory::UNDERBARREL]==armory::FOREGRIP)draw(game.vm.attGrip,model*Mat4::translation(sockets.grip));
        if(barrelScale(c)!=1&&w!=W_M134)draw(preview.barrelSleeve,model*Mat4::translation(muzzle+Vec3(0,0,.11f))*Mat4::scaling({1,1,barrelScale(c)>1?1.f:.7f}));
        if(c.attachments[armory::STOCK]==armory::STABLE_STOCK)draw(preview.cheekRest,model);
        if(c.charm>=0&&c.charm<8)draw(preview.charms[c.charm],model*Mat4::translation(sockets.charm)*Mat4::rotationY(-PI*.5f));
    }

    static ArmoryPreview& state(Game& game){return game.armoryPreview;}
    static GLuint target(Game& game){return game.armoryPreview.fbo;}
    static GLuint render(Game& game,const armory::WeaponConfig& input,float yaw,float pitch,float zoom,int width,int height,bool cutout=false) {
        if(!game.vmShader.prog)return 0;
        armory::WeaponConfig c=input;armory::normalize(c);
        yaw=std::isfinite(yaw)?std::remainder(yaw,PI*2):1.15f;
        pitch=std::isfinite(pitch)?clampf(pitch,-1.3f,1.3f):-.12f;
        zoom=std::isfinite(zoom)?clampf(zoom,.65f,1.8f):1.f;
        width=clampInt(width,64,1536);height=clampInt(height,64,1536);
        auto& p=game.armoryPreview;
        if(!cutout&&p.valid&&p.width==width&&p.height==height&&p.yaw==yaw&&p.pitch==pitch&&p.zoom==zoom&&sameConfig(p.configuration,c))return p.color;
        PreviewGLState saved;
        glActiveTexture(GL_TEXTURE0);
        if(!p.fbo)glGenFramebuffers(1,&p.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER,p.fbo);
        if(!p.color)glGenTextures(1,&p.color);if(!p.depth)glGenTextures(1,&p.depth);
        if(p.width!=width||p.height!=height) {
            glBindTexture(GL_TEXTURE_2D,p.color);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,p.color,0);
            glBindTexture(GL_TEXTURE_2D,p.depth);glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,p.depth,0);
            p.width=width;p.height=height;
        }
        glDrawBuffer(GL_COLOR_ATTACHMENT0);glReadBuffer(GL_COLOR_ATTACHMENT0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){p.valid=false;return 0;}
        glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        glDisable(FRAMEBUFFER_SRGB);glDisable(GL_STENCIL_TEST);glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);glDepthRange(0,1);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(.055f,.071f,.068f,cutout?0.f:1.f);glClearDepth(1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(!game.vmGun[c.weapon][0].indexCount&&!game.vmGun[c.weapon][2].indexCount)game.buildWeaponMesh(c.weapon);
        auto& geometry=p.geometry[c.weapon];buildGeometry(geometry,c.weapon);
        const auto sockets=armoryWeaponSockets(c.weapon);
        ArmoryBounds bounds=geometry.bounds;
        // Conservative full-build bounds keep the muzzle and extended magazine inside the orbit frame.
        bounds.add(barrelMatrix(c,sockets.barrelZ).transformPoint({bounds.lo.x,bounds.lo.y,bounds.lo.z}));
        bounds.add(scaleAt({0,0,sockets.stockZ},{1,1,stockScale(c)}).transformPoint({bounds.hi.x,bounds.hi.y,bounds.hi.z}));
        Vec3 muzzle=barrelMatrix(c,sockets.barrelZ).transformPoint(sockets.muzzle);
        if(c.attachments[armory::MUZZLE])bounds.add(muzzle+Vec3(0,0,c.attachments[armory::MUZZLE]==armory::SUPPRESSOR?-SUPPRESSOR_CAN_LEN:-.065f));
        WorldWeaponPose pose=worldWeaponPose(c.weapon,WeaponPresentation{});
        Mat4 inverseGun=Mat4::translation({-pose.gun.m[12],-pose.gun.m[13],-pose.gun.m[14]});
        if(pose.drawMagazine)corners(bounds,geometry.magazine,inverseGun*pose.magazine*magazineMatrix(c,geometry.magazine));
        if(c.charm>=0){bounds.add(sockets.charm+Vec3(-.012f,-.083f,-.022f));bounds.add(sockets.charm+Vec3(.012f,0,.022f));}
        Vec3 center=(bounds.lo+bounds.hi)*.5f;
        Mat4 orbit=Mat4::rotationX(pitch)*Mat4::rotationY(yaw)*Mat4::translation(-center);
        ArmoryBounds rotated;corners(rotated,bounds,orbit);
        const float aspect=(float)width/height,tanY=std::tan(deg2rad(32.f)*.5f);
        float fit=std::max((rotated.hi.x-rotated.lo.x)*.5f/(tanY*aspect),(rotated.hi.y-rotated.lo.y)*.5f/tanY);
        float distance=std::max(.35f,fit*1.18f/zoom+rotated.hi.z);
        Mat4 view=Mat4::translation({0,0,-distance})*orbit*inverseGun;
        if(!p.shader.prog){std::string error;if(!compileWeaponShader(p.shader,SCENE_VS,VM_FS,error)){logLine("armory preview shader: %s",error.c_str());p.valid=false;return 0;}}
        Shader& shader=p.shader;shader.use();shader.setMat4("uVP",Mat4::perspective(deg2rad(32.f),aspect,.015f,12.f));
        shader.set1i("uTex",0);shader.set1i("uNormalMap",2);shader.set1i("uTonemap",1);shader.set1i("uGlass",0);
        shader.set1i("uRoughMap",3);shader.set1i("uIblCube",4);shader.set1i("uIblOn",0);shader.set1i("uIblSpecular",0);
        shader.setMat4("uViewToWorld",Mat4());shader.set3f("uPbrLightDir",normalize(Vec3(.35f,.8f,.3f)));
        shader.set3f("uPbrLightColor",{2.1f,1.85f,1.55f});shader.set3f("uPbrAmbient",{.42f,.46f,.53f});
        // vmShader's neutral key, warm fill and cool rim are independent of map lighting.
        shader.set1f("uLightScale",2.1f);shader.set3f("uFlashPos",{0,0,0});shader.set3f("uFlashColor",{1,1,1});shader.set1f("uFlashIntensity",0);
        for(int slot=0;slot<3;slot++)draw(game,shader,view*pose.gun,c,slot,false);
        if(pose.drawMagazine)draw(game,shader,view*pose.magazine,c,3,false);
        draw(game,shader,view*pose.action,c,4,false);
        if(c.weapon==W_BASTION)draw(game,shader,view*pose.cover,c,5,false);
        if(pose.drawLoader)draw(game,shader,view*pose.loader,c,5,false);
        if(isArsenalRevolver(c.weapon))draw(game,shader,view*pose.crane,c,6,false);
        if(isEnergyWeapon(c.weapon))draw(game,shader,view*pose.gun,c,6,false);
        if(cutout)glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE); // glass keeps the coverage of what is behind it
        glass(game,shader,view*pose.gun,c,false);
        if(pose.drawMagazine)glass(game,shader,view*pose.magazine,c,true);
        p.configuration=c;p.yaw=yaw;p.pitch=pitch;p.zoom=zoom;p.valid=!cutout;++p.renders;
        return p.color;
    }
};

GLuint armoryPreviewTexture(Game& game,const armory::WeaponConfig& c,float yaw,float pitch,float zoom,int width,int height) {
    return ArmoryPreviewAccess::render(game,c,yaw,pitch,zoom,width,height);
}
bool armoryPicture(Game& game,const armory::WeaponConfig& c,int width,int height,std::vector<unsigned char>& rgba) {
    PreviewGLState saved;
    const int W=1152,H=W*height/width;
    if(!ArmoryPreviewAccess::render(game,c,-PI*.5f,.10f,1.12f,W,H,true))return false;
    std::vector<unsigned char> big(size_t(W)*H*4);
    glBindFramebuffer(READ_FBO,ArmoryPreviewAccess::target(game));
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,big.data());
    glPixelStorei(GL_PACK_ALIGNMENT,4);
    // Frame the gun itself so it fills the picture; small guns stop growing at 45% of the view.
    int x0=W,x1=-1,y0=H,y1=-1;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(big[(size_t(y)*W+x)*4+3]>8){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
    if(x1<0)return false;
    const float aspect=float(width)/height;
    const float cw=std::min(float(W),std::max(std::max((x1-x0+1)*1.06f,(y1-y0+1)*1.10f*aspect),W*.45f)),ch=cw/aspect;
    const float left=(x0+x1+1)*.5f-cw*.5f,low=(y0+y1+1)*.5f-ch*.5f;
    rgba.assign(size_t(width)*height*4,0);
    for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
        const int ax=int(std::floor(left+x*cw/width)),bx=std::max(ax+1,int(std::floor(left+(x+1)*cw/width)));
        const int ay=int(std::floor(low+(height-1-y)*ch/height)),by=std::max(ay+1,int(std::floor(low+(height-y)*ch/height)));
        int sum[4]={};
        for(int v=ay;v<by;v++)for(int u=ax;u<bx;u++)if(u>=0&&u<W&&v>=0&&v<H) {
            const unsigned char* s=&big[(size_t(v)*W+u)*4];
            for(int i=0;i<3;i++)sum[i]+=s[i]*s[3];
            sum[3]+=s[3];
        }
        unsigned char* d=&rgba[(size_t(y)*width+x)*4];
        if(sum[3])for(int i=0;i<3;i++)d[i]=(unsigned char)(sum[i]/sum[3]);
        d[3]=(unsigned char)(sum[3]/((bx-ax)*(by-ay)));
    }
    return true;
}
GLuint armoryThumbnail(Game& game,HUD& hud,const armory::WeaponConfig& input) {
    constexpr size_t KEEP=96;
    constexpr double SPACING=.004;                      // at most one new picture per 4 ms of wall time, a handful per frame
    auto& p=ArmoryPreviewAccess::state(game);
    armory::WeaponConfig c=input;armory::normalize(c);c.stickers={};
    for(auto& item:p.pictures)if(sameConfig(item.configuration,c)){item.used=++p.pictureClock;return item.texture;}
    LARGE_INTEGER now,rate;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&rate);
    const double at=double(now.QuadPart)/double(rate.QuadPart);
    if(at-p.pictureAt<SPACING)return 0;
    hud.flush();
    std::vector<unsigned char> rgba;
    if(!armoryPicture(game,c,384,192,rgba))return 0;
    if(p.pictures.size()>=KEEP) {
        auto oldest=std::min_element(p.pictures.begin(),p.pictures.end(),[](const auto& a,const auto& b){return a.used<b.used;});
        glDeleteTextures(1,&oldest->texture);p.pictures.erase(oldest);
    }
    ArmoryPreview::Picture item;item.configuration=c;item.used=++p.pictureClock;
    {PreviewGLState keep;item.texture=createTextureRGBA(384,192,rgba.data(),false,true);}
    p.pictures.push_back(item);
    QueryPerformanceCounter(&now);p.pictureAt=double(now.QuadPart)/double(rate.QuadPart);
    return item.texture;
}
void drawArmoryWeaponPart(Game& game,Shader& shader,const Mat4& model,const armory::WeaponConfig& c,int slot,bool scene) {
    ArmoryPreviewAccess::draw(game,shader,model,c,slot,scene);
}
void drawArmoryWeaponShadow(Game& game,Shader& shader,const Mat4& model,const armory::WeaponConfig& c,int slot) {
    ArmoryPreviewAccess::draw(game,shader,model,c,slot,true,true);
}
void prepareArsenalWorldLods(Game& game){ArmoryPreviewAccess::prepareArsenal(game);}
void drawArmoryWeaponGlass(Game& game,Shader& shader,const Mat4& model,const armory::WeaponConfig& c,bool magazine){ArmoryPreviewAccess::glass(game,shader,model,c,magazine);}
void beginArmoryGlassFrame(Game& game){worldGlass.clear();glassOwner=&game;}
void drawArmoryGlassFrame(Game& game){ArmoryPreviewAccess::worldGlassFrame(game);}

int runArmoryPreviewTests(Game& game) {
    int failures=0,checks=0,testWeapon=-1;
    auto check=[&](bool ok,const char* name){++checks;if(!ok){++failures;
        if(testWeapon>=0)logLine("[armory-preview-test] FAIL weapon=%d (%s): %s",testWeapon,armory::weaponName(testWeapon),name);
        else logLine("[armory-preview-test] FAIL %s",name);
    }};
    auto area=[](const MeshBuilder& b){double sum=0;for(size_t i=0;i+2<b.indices.size();i+=3){
        Vec3 a=b.vertices[b.indices[i]].pos,c=b.vertices[b.indices[i+1]].pos,d=b.vertices[b.indices[i+2]].pos;
        sum+=length(cross(c-a,d-a))*.5;}return sum;};
    for(int w=0;w<WEAPON_COUNT;w++) {
        testWeapon=w;
        MeshBuilder original[VMM_COUNT];buildWeaponModel(w,original);auto sockets=armoryWeaponSockets(w);
        if(w==W_AK&&classicAkAvailable()) {
            const auto* imported=classicAkGeometry();const auto bridge=buildClassicAkOpticBridge();ArmoryBounds mount;
            addBounds(mount,bridge);
            check(mount.valid()&&std::fabs(mount.hi.y-imported->optic.y)<.00001f,"imported AK optic adapter meets the sight base");
            bool supports=true;
            for(float dz:{-.030f,.030f}) {
                const float receiver=classicAkReceiverTop(imported->optic.x,imported->optic.z+dz,imported->optic.y);
                supports&=receiver>imported->optic.y-.044f&&receiver<imported->optic.y-.005f;
            }
            check(supports,"imported AK optic adapter feet reach actual receiver surfaces");
        }
        ArmoryBounds bounds;double before=0,after=0;int opticTriangles=0;
        for(int i=0;i<3;i++) {
            MeshBuilder parts[4];partition(w,original[i],sockets,parts);
            double sourceArea=area(original[i]),partitionArea=0;
            for(const auto& part:parts)partitionArea+=area(part);
            before+=sourceArea;after+=partitionArea;
            if(std::fabs(sourceArea-partitionArea)>=std::max(.00001,sourceArea*.0001))
                logLine("[armory-preview-test] partition weapon=%d (%s) material=%d stockZ=%.9g barrelZ=%.9g before=%.12g after=%.12g",
                    w,armory::weaponName(w),i,sockets.stockZ,sockets.barrelZ,sourceArea,partitionArea);
            opticTriangles+=(int)parts[3].indices.size()/3;addBounds(bounds,original[i]);
        }
        check(bounds.valid()&&length(bounds.hi-bounds.lo)>.1f&&length(bounds.hi-bounds.lo)<3.f,"actual mesh bounds");
        check(std::fabs(before-after)<std::max(.00001,before*.0001),"partition preserves authored surface area");
        if(w==W_M4||w==W_MP7)check(opticTriangles>20,"baked optic is removable");
        armory::WeaponConfig c;c.weapon=w;c.attachments[armory::BARREL]=armory::LONG_BARREL;
        check(length(barrelMatrix(c,sockets.barrelZ).transformPoint({0,0,sockets.barrelZ})-Vec3(0,0,sockets.barrelZ))<.00001f,"barrel joint fixed");
        check(barrelMatrix(c,sockets.barrelZ).transformPoint(sockets.muzzle).z<sockets.muzzle.z,"long barrel moves muzzle forward");
        c.attachments[armory::BARREL]=armory::COMPACT_BARREL;
        check(barrelMatrix(c,sockets.barrelZ).transformPoint(sockets.muzzle).z>sockets.muzzle.z,"compact barrel moves muzzle back");
        MeshBuilder magazine;buildViewMagazine(magazine,w);ArmoryBounds mag;addBounds(mag,magazine);
        if(mag.valid()&&reloadProfile(w).magKind==0) {
            c.attachments[armory::MAGAZINE]=armory::EXTENDED_MAG;Mat4 scale=magazineMatrix(c,mag);
            check(std::fabs(scale.transformPoint({0,mag.hi.y,0}).y-mag.hi.y)<.00001f,"extended magazine feed lips anchored");
            check(scale.transformPoint(mag.lo).y<mag.lo.y,"extended magazine grows below seat");
        }
    }
    testWeapon=-1;
    const float clipCases[][3]={{0,0,0},{0,0,-1},{0,0,1},{0,-1,1}};
    for(const auto& zs:clipCases) {
        std::vector<Vertex> triangle={{{0,0,zs[0]},{0,0,1},{0,0},{1,1,1}},
            {{1,0,zs[1]},{0,0,1},{1,0},{1,1,1}},{{0,1,zs[2]},{0,0,1},{0,1},{1,1,1}}};
        MeshBuilder source,above,below;polygon(source,triangle);
        polygon(above,clipZ(triangle,0,true));polygon(below,clipZ(triangle,0,false));
        check(std::fabs(area(source)-area(above)-area(below))<.00001,"clipping preserves plane faces, edges and vertices");
        if(zs[1]==0&&zs[2]==0)check(above.indices.size()==3&&below.indices.empty(),"coplanar face has exactly one owner");
    }
    armory::WeaponConfig a,b;check(sameConfig(a,b),"equal inputs reuse cache");
    for(int slot=0;slot<armory::SLOT_COUNT;slot++){b=a;b.attachments[slot]=1;check(!sameConfig(a,b),"every attachment invalidates cache");}
    b=a;b.skin=1;check(!sameConfig(a,b),"skin invalidates cache");b=a;b.charm=0;check(!sameConfig(a,b),"charm invalidates cache");
    if(game.vmShader.prog&&wglGetCurrentContext()) {
        {
            PreviewGLState restored;
            using ReadUniform=void(APIENTRY*)(GLuint,GLint,GLfloat*);
            auto read=reinterpret_cast<ReadUniform>(wglGetProcAddress("glGetUniformfv"));
            Shader probe;std::string error;
            const char* vertex="#version 330 core\nlayout(location=0) in vec3 p;void main(){gl_Position=vec4(p,1);}";
            const char* fragment="#version 330 core\nuniform vec3 uTint;uniform float uScalar;uniform vec4 uArray[2];out vec4 f;void main(){f=vec4(uTint*uScalar,1)+uArray[0]+uArray[1];}";
            bool linked=probe.compile(vertex,fragment,error);check(linked&&read,"uniform cache probe compiles and exposes native uniform readback");
            if(linked&&read) {
                probe.use();probe.set3f("uTint",1,0,0);Shader alias=probe;
                alias.set3f("uTint",0,1,0);probe.set3f("uTint",1,0,0);
                GLfloat value[4]={};read(probe.prog,glGetUniformLocation(probe.prog,"uTint"),value);
                check(value[0]==1&&value[1]==0,"copies of one program share uniform changes instead of retaining stale independent values");
                probe.set4f("uArray[1]",1,0,0,1);
                const GLfloat raw[]={0,0,1,1,0,1,0,1};glUniform4fv(probe.u("uArray[0]"),2,raw);
                probe.set4f("uArray[1]",1,0,0,1);read(probe.prog,glGetUniformLocation(probe.prog,"uArray[1]"),value);
                check(value[0]==1&&value[1]==0,"raw array writes invalidate cached tail elements before a later scalar update");
                probe.destroy();linked=probe.compile(vertex,fragment,error);probe.use();probe.set1f("uScalar",.375f);
                read(probe.prog,glGetUniformLocation(probe.prog,"uScalar"),value);
                check(linked&&value[0]==.375f,"relinked programs receive their first uniform values after cache reset");
            }
            probe.destroy();
        }
        int weapon=game.curWeapon,mag=game.weapons[weapon].mag,reserve=game.weapons[weapon].reserve;
        float yaw=game.player.yaw,pitch=game.player.pitch;
        PreviewGLState before;glActiveTexture(before.active);
        GLuint first=armoryPreviewTexture(game,a,1.15f,-.12f,1,320,240);unsigned renders=game.armoryPreview.renders;
        GLuint second=armoryPreviewTexture(game,a,1.15f,-.12f,1,320,240);
        check(first&&first==second&&renders==game.armoryPreview.renders,"identical preview performs no second render");
        if(first) {
            std::vector<unsigned char> pixels(320*240*4);
            glBindFramebuffer(READ_FBO,game.armoryPreview.fbo);glReadPixels(0,0,320,240,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            glBindFramebuffer(READ_FBO,before.read);
            int covered=0;for(size_t i=0;i<pixels.size();i+=4)if(pixels[i]>30||pixels[i+1]>34||pixels[i+2]>34)++covered;
            check(covered>500,"material-lit actual geometry reaches the preview target");
        }
        armoryPreviewTexture(game,a,1.25f,-.12f,1,320,240);check(game.armoryPreview.renders==renders+1,"orbit invalidates render");
        PreviewGLState after;
        check(before.draw==after.draw&&before.read==after.read&&before.program==after.program&&before.vao==after.vao&&before.array==after.array&&
            before.active==after.active&&before.depthFunc==after.depthFunc&&before.depthMask==after.depthMask&&before.unpack==after.unpack&&
            before.polygon[0]==after.polygon[0]&&before.polygon[1]==after.polygon[1]&&
            before.clearDepth==after.clearDepth&&std::equal(before.texture,before.texture+5,after.texture)&&std::equal(before.cube,before.cube+5,after.cube)&&
            std::equal(before.blend,before.blend+4,after.blend)&&
            std::equal(before.viewport,before.viewport+4,after.viewport)&&std::equal(before.enabled,before.enabled+7,after.enabled)&&
            std::equal(before.colorMask,before.colorMask+4,after.colorMask)&&std::equal(before.clear,before.clear+4,after.clear)&&
            std::equal(before.depthRange,before.depthRange+2,after.depthRange),"preview restores framebuffer, textures, buffers and raster state");
        check(game.curWeapon==weapon&&game.weapons[weapon].mag==mag&&game.weapons[weapon].reserve==reserve&&game.player.yaw==yaw&&game.player.pitch==pitch,"preview leaves gameplay and camera untouched");
    }
    logLine("[armory-preview-test] %d checks, %d failures",checks,failures);return failures;
}
