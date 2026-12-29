#include "game.h"
#include "extraction_assets.h"

// Render once from the actual textured, animated creatures. Portraits therefore
// always match the equipped model and require no extra downloaded artwork.
void Game::infectionPreparePortraits() {
    if(infectionPortraits[0] || !glrc)return;
    static const char* vs=R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aColor;
uniform mat4 uVP,uModel;
out vec3 normal,color;out vec2 uv;
void main(){gl_Position=uVP*uModel*vec4(aPos,1);normal=mat3(uModel)*aNormal;uv=aUV;color=aColor;}
)";
    static const char* fs=R"(#version 330 core
in vec3 normal,color;in vec2 uv;
uniform sampler2D uTex;uniform vec3 uBaseColor,uPortraitRim;uniform int uUseTex;uniform float uEmissive;uniform int uFaceProjection;
out vec4 frag;
void main(){vec3 n=normalize(normal);vec3 albedo=uBaseColor*color*(uUseTex!=0?texture(uTex,uv).rgb:vec3(1));
if(uFaceProjection==1)albedo=uBaseColor*mix(texture(uTex,vec2(.40+.15*uv.x,.06+.18*uv.y)).rgb,texture(uTex,uv).rgb,smoothstep(0.0,1.0,color.r));
float key=max(0,dot(n,normalize(vec3(-.55,.65,.7))));
float rim=pow(max(0,dot(n,normalize(vec3(.7,.25,-.7)))),2);
vec3 lit=albedo*(.34+key*.95)+uPortraitRim*rim+albedo*uEmissive;
frag=vec4(pow(clamp(lit,0.,1.),vec3(1./2.2)),1);}
)";
    Shader shader;std::string error;
    if(!shader.compile(vs,fs,error)){logLine("infection portrait shader: %s",error.c_str());return;}
    GLint oldFbo,viewport[4];glGetIntegerv(0x8CA6,&oldFbo);glGetIntegerv(GL_VIEWPORT,viewport);
    GLuint fbo=0,depth=0;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glGenTextures(1,&depth);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,depth);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,384,512,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
    extractionPrepareInfectionAssets();
    glViewport(0,0,384,512);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
    for(int kind=0;kind<INFECTION_CLASS_COUNT;++kind) {
        auto& texture=infectionPortraits[kind];glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,384,512,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){glDeleteTextures(1,&texture);texture=0;continue;}
        glClearColor(.016f,.029f,.032f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        shader.use();shader.set1i("uTex",0);
        const bool harpy=kind==INFECTION_HARPY||kind==INFECTION_STALKER;
        shader.setMat4("uVP",Mat4::perspective(deg2rad(35.f),.75f,.05f,20.f)*Mat4::lookAt(harpy?Vec3(0,.76f,2.5f):Vec3(0,1.25f,3.7f),harpy?Vec3(0,.58f,0):Vec3(0,1.05f,0),{0,1,0}));
        shader.set3f("uPortraitRim",harpy||kind==INFECTION_KNIGHTMARE||kind==INFECTION_TELEPORTER?Vec3(.12f,.12f,.13f):Vec3(.12f,.30f,.27f));
        Enemy e;e.netId=-9000-kind;e.creature=kind==INFECTION_RUNNER?XC_HUNTER:infectionClassDef(kind).creature;
        e.mindForm=kind==INFECTION_MIND_CONTROLLER;
        e.shifterForm=kind==INFECTION_SHAPE_SHIFTER;
        e.swapperForm=kind==INFECTION_SWAPPER;
        e.listenerForm=kind==INFECTION_PUTRID;
        e.knightmareForm=kind==INFECTION_KNIGHTMARE;
        e.knightmareGlow=e.knightmareForm?1.f:0.f;
        e.teleportForm=kind==INFECTION_TELEPORTER;
        e.flightForm=kind==INFECTION_HARPY;e.flightPose=0;
        e.screamForm=kind==INFECTION_SCREAMER;e.stalkerForm=kind==INFECTION_STALKER;
        e.alive=true;e.pos={};e.yaw=PI+.16f;e.scale=.92f;e.seed=171+kind;
        extractionDrawImported(e,1.f,shader,false);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,oldFbo);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
    glDeleteTextures(1,&depth);glDeleteFramebuffers(1,&fbo);shader.destroy();
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,0);
}
