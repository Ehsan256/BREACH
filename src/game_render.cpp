#include "game.h"
#include "phase4.h"
#include "death_race_cockpit.h"
#include "screen_ao.h"
#include "hunt_props.h"
#include "classic_dust2.h"
#include "material_loader.h"
#include "depth_mesh.h"
#include "vegetation.h"
#include "sky_environment.h"
#include "environment_probe.h"
#include "terrain_render.h"
#include "water_surface.h"
#include "frame_constants.h"
#include "cascaded_shadow.h"
#include "graphics_capture.h"
#include "weather.h"
#include "hud_layout.h"
#include "pad.h"
#include "models.h"
#include "extraction_assets.h"
#include "gfx_perf.h"
#include "phase7.h"
#include "instance_batch.h"
#include "dshk.h"
#include "level_kit.h"
#include "pvp_visibility.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <algorithm>
#include <map>

static const Vec4 C_WHITE(0.92f, 0.94f, 0.93f, 1.0f);
static const Vec4 C_DIM(0.62f, 0.68f, 0.66f, 0.9f);
static const Vec4 C_ACCENT(0.98f, 0.72f, 0.24f, 1.0f);
static const Vec4 C_RED(0.95f, 0.25f, 0.18f, 1.0f);
static const Vec4 C_PANEL(0.03f, 0.045f, 0.045f, 0.58f);

static std::string num(int v) {
    char b[32];
    sprintf(b, "%d", v);
    return std::string(b);
}

// ---- view-frustum culling (enemy bounding spheres in the colour pass and in the shadow pass)
struct Frustum {
    float p[6][4];
    void set(const Mat4& v) {       // Gribb-Hartmann planes from a column-major view-projection matrix
        const float* m = v.m;
        auto row = [&](int r, float* o) { o[0] = m[r]; o[1] = m[4 + r]; o[2] = m[8 + r]; o[3] = m[12 + r]; };
        float r3[4], rr[4];
        row(3, r3);
        for (int k = 0; k < 3; k++) {
            row(k, rr);
            for (int j = 0; j < 4; j++) { p[k * 2][j] = r3[j] + rr[j]; p[k * 2 + 1][j] = r3[j] - rr[j]; }
        }
        for (int i = 0; i < 6; i++) {
            float l = std::sqrt(p[i][0] * p[i][0] + p[i][1] * p[i][1] + p[i][2] * p[i][2]);
            if (l > 1e-8f) for (int j = 0; j < 4; j++) p[i][j] /= l;
        }
    }
    bool sphere(const Vec3& c, float r) const {
        for (int i = 0; i < 6; i++) if (p[i][0] * c.x + p[i][1] * c.y + p[i][2] * c.z + p[i][3] < -r) return false;
        return true;
    }
    bool box(const Vec3& mn, const Vec3& mx) const {      // AABB vs planes (positive-vertex test)
        for (int i = 0; i < 6; i++) {
            float x = p[i][0] > 0 ? mx.x : mn.x, y = p[i][1] > 0 ? mx.y : mn.y, z = p[i][2] > 0 ? mx.z : mn.z;
            if (p[i][0] * x + p[i][1] * y + p[i][2] * z + p[i][3] < 0) return false;
        }
        return true;
    }
};
static Frustum g_camFrustum, g_shadowFrustum;
static VegetationFrame g_vegetationFrame;
static TerrainFrame g_terrainFrame;

// conservative enemy bounds: feet position + a body-sized sphere (covers death rolls and swinging limbs), scaled for heavies / bosses
static bool enemyInFrustum(const Frustum& f, const Enemy& e) {
    float s = e.scale > 0.1f ? e.scale : 1.0f;
    return f.sphere(e.pos + Vec3(0, 0.95f * s, 0), 2.2f * s + 0.3f);
}

// camera-fit sun shadow box: a (2R)^2 ortho box around the player, shifted a little forward, snapped to whole shadow texels in light
// space so the shadow map content never swims when the camera moves. Small maps (box already <= 2R) keep the static fit.
void Game::fitShadowToCamera(const Vec3& cam, const Vec3& fwd) {
    float R = shadowFitRadius;
    static int noFit = getenv("MW4_NOFIT") ? 1 : 0;          // A/B aid: keep the static map-wide box
    if (noFit || !shadow.tex || shadow.size <= 0 || 2.0f * R >= shadowSpanM - 1.0f) {
        shadowFitOn = false; shadowFitSpan = shadowSpanM;
        return;
    }
    Vec3 sd = normalize(sunDir);
    Vec3 fh(fwd.x, 0, fwd.z);
    float fl = std::sqrt(fh.x * fh.x + fh.z * fh.z);
    if (fl > 1e-4f) fh = fh * (1.0f / fl); else fh = Vec3(0, 0, 0);
    Vec3 c(cam.x + fh.x * 0.30f * R, std::max(0.0f, cam.y - 1.6f), cam.z + fh.z * 0.30f * R);
    const float dist = 90.0f;
    Mat4 lv0 = Mat4::lookAt(sd * dist, Vec3(0, 0, 0), Vec3(0, 1, 0));
    float texel = 2.0f * R / (float)shadow.size;
    float cx = lv0.m[0] * c.x + lv0.m[4] * c.y + lv0.m[8] * c.z;      // light-space x / y of the centre (translation-free)
    float cy = lv0.m[1] * c.x + lv0.m[5] * c.y + lv0.m[9] * c.z;
    float sx = std::floor(cx / texel + 0.5f) * texel, sy = std::floor(cy / texel + 0.5f) * texel;
    Vec3 rgt(lv0.m[0], lv0.m[4], lv0.m[8]), upv(lv0.m[1], lv0.m[5], lv0.m[9]);
    c = c + rgt * (sx - cx) + upv * (sy - cy);
    Mat4 lv = Mat4::lookAt(c + sd * dist, c, Vec3(0, 1, 0));
    Mat4 lp = Mat4::ortho(-R, R, -R, R, 1.0f, 220.0f);
    shadowVP = lp * lv;
    shadowFitOn = true;
    shadowFitSpan = 2.0f * R;
    shadowTexelCm = texel * 100.0f;
}

void Game::sceneSelect(int v) {
    if(v==sceneVarCur)return;
    Shader& target=v<4?sceneVar[v]:physicalSceneShader(v-4);
    if(!target.prog)return;
    Shader& current=sceneVarCur<4?sceneVar[sceneVarCur]:physicalSceneShader(sceneVarCur-4);
    std::swap(sceneShader,current);
    std::swap(sceneShader,target);
    sceneVarCur = v;
}

// everything the scene shader needs once per frame; re-sent whenever the variant (a different program) is switched in
void Game::sceneUploadFrame() {
    Shader& S = sceneShader;
    const bool sharedFrame=frameConstantsBound(S.prog);
    const Vec3 L = normalize(sunDir);
    const int tier = clampInt(gfxQuality, 0, 3);
    static const float nrmD[4] = {24.0f, 32.0f, 38.0f, 50.0f}, detD[4] = {16.0f, 24.0f, 30.0f, 40.0f};
    static const float lodA[4] = {22.0f, 22.0f, 28.0f, 34.0f}, lodB[4] = {45.0f, 45.0f, 55.0f, 70.0f};
    S.setMat4("uVP", sceneFrame.vp);
    S.setMat4("uModel", Mat4());
    S.set1i("uTex", 0);
    const float blackout=worldBlackoutBlend();
    const float honey=christmasOn()&&christmas.stage==CHRISTMAS_KINGDOM?clampf((sceneFrame.camPos.z-CHRISTMAS_HOUSE_BACK_Z)/35.f,0,1):0;
    const Vec3 stageSun=lerp(sunColor,Vec3(1.15f,.82f,.39f),honey),stageAmbient=lerp(ambient,Vec3(.24f,.19f,.105f),honey),stageFog=lerp(fogColor,Vec3(.34f,.23f,.095f),honey);
    const Vec3 worldAmbient = infectionOn() ? g_vegetationFrame.ambient :
        lerp(stageAmbient*waveEncounterLight(),Vec3(.0035f,.0050f,.0080f),blackout);
    S.set1f("uFogMax",infectionOn()?1.f:.88f);
    S.set1i("uPhysicalMaterial",0);
    S.set1i("uLegacyShading",getenv("MW4_OLDPBR")?1:0);
    S.set1i("uAntiTile",gfxQuality>0&&!getenv("MW4_NOTILING")?1:0);
    if(!sharedFrame){
        S.set3f("uLightDir", L);
        S.set3f("uBounceDir", normalize(Vec3(-L.x, 0.15f, -L.z)));
        S.set3f("uLightColor", stageSun*(waveEncounterLight()*lerpf(1.f,.006f,blackout)));
        S.set3f("uAmbient", worldAmbient);
    }
    bindEnvironmentProbe(S,worldAmbient);
    screenAoBind(S);
    cascadedShadowUniforms(S,g_vegetationFrame.cascades);
    if(!sharedFrame){
        S.set3f("uViewPos", sceneFrame.camPos);
        S.set3f("uFogColor", infectionOn() ? g_vegetationFrame.fogColor : lerp(stageFog,Vec3(.002f,.0035f,.006f),blackout));
        S.set1f("uFogDensity", infectionOn() ? g_vegetationFrame.fogDensity : lerpf(waveEncounterFog(),.0042f,honey));
        S.setMat4("uShadowVP", shadowVP);
        S.set1i("uShadowOn", (shadow.tex && !noSun && (!infectionOn()||infectionDrawDistance()>100)) ? 1 : 0);
        S.set1f("uShadowTexel", shadow.size > 0 ? 1.0f / (float)shadow.size : 1.0f / 1024.0f);
        S.set1f("uShadowSpan", shadowFitSpan);
        S.set1f("uShadowFit", shadowFitOn ? 1.0f : 0.0f);
    }
    S.set2f("uShadowLod", lodA[tier], lodB[tier]);
    S.set1f("uNormalDist", nrmD[tier]);
    S.set1f("uDetailDist", detD[tier]);
    S.set1f("uEmissive", 0.0f);
    if(!sharedFrame){
        S.set1i("uShadowTaps", tier >= 2 ? 8 : (tier == 1 ? 4 : 1));
        S.set1i("uTonemap", postEnabled && (gfxQuality > 0 || infectionVisionActive()) ? 0 : 1);
        S.set1i("uThermal",sceneThermalActive()?1:0);
    }
    S.set1f("uHeat", 0.f);
    S.set1i("uFaceMask", 0);
    if (!sharedFrame&&(sceneVarCur == 0 || sceneVarCur == 2 || sceneVarCur == 4)) {    // dark maps: nearest lamps / muzzle flashes as real point lights, plus the flashlight cone
        int pc = sceneFrame.pc;
        S.set1i("uPointCount", pc);
        if (pc > 0) {
            glUniform4fv(S.u("uPointPos"), pc, pointPos);
            glUniform3fv(S.u("uPointColor"), pc, pointColor);
        }
        const float light = infectionOn() ? g_terrainFrame.spotIntensity : flashLevel;
        S.set1f("uSpotRange", infectionOn() ? g_terrainFrame.spotRange : 0);
        if (light > 0.01f && state != ST_MENU && !gunshipActive()) {
            Vec3 f = cameraForward(), r = cameraRight(), u = cross(r, f);
            S.set3f("uSpotPos", infectionOn() ? g_terrainFrame.spotPosition : sceneFrame.camPos+r*.16f-u*.14f+f*.25f);
            S.set3f("uSpotDir", infectionOn() ? g_terrainFrame.spotDirection : f);
            S.set1f("uSpotI", light);
        } else {
            S.set1f("uSpotI", 0.0f);
        }
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_vegetationFrame.shadowTexture);
    S.set1i("uShadowMap", 1);
    glActiveTexture(GL_TEXTURE2);
    S.set1i("uNormalMap", 2);
    glActiveTexture(GL_TEXTURE3);
    S.set1i("uRoughMap", 3);
    glActiveTexture(GL_TEXTURE0);
}

void Game::render() {
    // Sunscorch's living sandstorm thickens the air around the camera for this frame only.
    struct StormFog{Vec3& color;float& density;const Vec3 c;const float d;~StormFog(){color=c;density=d;}} stormFog{fogColor,fogDensity,fogColor,fogDensity};
    if(deathRaceOn()&&raceRt.storm>0){fogColor=lerp(fogColor,Vec3(.62f,.40f,.19f),raceRt.storm);fogDensity=lerpf(fogDensity,.05f,raceRt.storm);}
    graphicsCaptureCamera(freecamPos,freecamYaw,freecamPitch,freecam,shotPath,shotFrame,frameNo);
    static const bool profileStalls=getenv("MW4_PERF")!=nullptr;
    LARGE_INTEGER stageStart{};
    if(profileStalls)QueryPerformanceCounter(&stageStart);
    auto stage=[&](const char* name){
        if(!profileStalls)return;
        LARGE_INTEGER end{};QueryPerformanceCounter(&end);
        const double ms=1000.0*(end.QuadPart-stageStart.QuadPart)/(double)perfFreq.QuadPart;
        if(ms>50)logLine("cpu-stall: frame=%d %s %.3f ms",frameNo,name,ms);
        stageStart=end;
    };
    gfxperf::frameBegin();
    sceneShader.use();
    sceneShader.set1i("uOperatorSurface", 0);
    bool usePost = post.enabled && ((postEnabled && (gfxQuality > 0 || renderScale < .999f)) || infectionVisionActive());
    const bool aerial=gunshipActive() && state!=ST_MENU;
    static int dbg = -1;   // MW4_DBG bits for profiling: 4 = skip shadow pass, 8 = skip level, 16 = skip enemies
    if (dbg < 0) { const char* d = getenv("MW4_DBG"); dbg = d ? atoi(d) : 0; }

    // ---- camera (first: the camera-fit shadow box and the frustum culling need it)
    Mat4 proj;
    Mat4 view;
    Vec3 camPos;
    Vec3 fwd;

    if (state == ST_MENU) {
        // slow pendulum sweep around the compound (menuAngle advances 0.055 rad/s)
        float a = menuAngle;
        float th = 0.12f + 0.43f * (0.5f - 0.5f * std::cos(a * 1.3f));   // 0.12 .. 0.55 rad, one-sided (the other side runs into a building)
        camPos = Vec3(-8.0f + std::sin(th) * 26.0f, 3.9f + 0.9f * (0.5f - 0.5f * std::cos(th * 2.0f)) + 0.25f * std::sin(a * 0.9f), 30.0f - (1.0f - std::cos(th)) * 14.0f);
        Vec3 look(-20.0f - std::sin(th) * 34.0f, 0.9f, -10.0f);
        fwd = normalize(look - camPos);
        proj = Mat4::perspective(deg2rad(62.0f), (float)width / height, 0.08f, 400.0f);
    } else {
        // A render-only camera: AI, incoming hits and physics continue to use
        // the seated operator's ordinary camera/body position on the ground.
        camPos = aerial?gunshipCameraPos():cameraPos();
        fwd = aerial?gunshipCameraForward():cameraForward();
        if(deathRaceOn()&&state==ST_PLAY&&!aerial&&!freecam){
            if(const auto* car=deathRaceVehicle(pvpLocalId(),true)){
                // rayBallistic (world geometry), not lineOfSight: smoke must not shove the camera.
                const auto cam=deathRaceViewCamera(*car,race.roleOf(pvpLocalId()),player.yaw,player.pitch,camPos,fwd,
                    [this](const Vec3& o,const Vec3& d,float m,float& t){Vec3 n;return rayBallistic(o,d,m,t,n);});
                camPos=cam.pos;fwd=cam.forward;
            }
        }
        proj = Mat4::perspective(deg2rad(evoReplayActive()&&evoReplay.ready&&evoReplay.started?58.f:aerial?gunshipFov():fovNow), (float)width / height, aerial?.3f:.045f, christmasOn()?1450.f:aerial?800.f:infectionOn()?std::max(54.f,infectionDrawDistance()):400.f);
    }
    Vec3 camUp(0, 1, 0);
    const float camRollNow = evoReplayActive()?0:player.camRoll + (state == ST_PLAY && !aerial && !freecam ? (deathRaceOn()?raceRt.viewRoll:rpg::cameraRoll(player.launch)*g_set.fxScale) : 0.0f);
    if (!evoReplayActive() && state == ST_PLAY && !aerial && !freecam && std::fabs(rpg::cameraPitch(player.launch)) > 1e-4f) {
        Vec3 rr = normalize(cross(fwd, Vec3(0, 1, 0)));
        fwd = normalize(fwd + normalize(cross(rr, fwd)) * (rpg::cameraPitch(player.launch) * g_set.fxScale));
    }
    if (state != ST_MENU && !aerial && !freecam && std::fabs(camRollNow) > 1e-5f) {      // subtle strafe roll
        Vec3 rr = normalize(cross(fwd, Vec3(0, 1, 0)));
        camUp = normalize(Vec3(0, 1, 0) * std::cos(camRollNow) + rr * std::sin(camRollNow));
    }
    view = Mat4::lookAt(camPos, camPos + fwd, camUp);
    Mat4 vp = proj * view;
    g_camFrustum.set(vp);
    if (!noSun) fitShadowToCamera(aerial?player.pos+Vec3(0,1.7f,0):camPos, fwd);        // keep the shadow box on the terrain
    g_shadowFrustum.set(shadowVP);
    const float blackout=worldBlackoutBlend();
    g_vegetationFrame.vp=vp;g_vegetationFrame.shadowVP=shadowVP;
    g_vegetationFrame.camera=camPos;g_vegetationFrame.lightDir=sunDir;
    g_vegetationFrame.lightColor=sunColor*(waveEncounterLight()*lerpf(1.f,.006f,blackout));
    g_vegetationFrame.ambient=lerp(ambient*waveEncounterLight(),Vec3(.0035f,.0050f,.0080f),blackout);
    g_vegetationFrame.fogColor=lerp(fogColor,Vec3(.002f,.0035f,.006f),blackout);g_vegetationFrame.fogDensity=waveEncounterFog();
    const bool survivorView = infectionOn() && !infectionInfected(pvpLocalId());
    if (infectionOn()) {
        const auto light = infectionLightingForLocal();
        g_vegetationFrame.fogDensity = light.fogDensity;
        if(nightCityOn()&&survivorView){g_vegetationFrame.ambient={.0002f,.0003f,.0006f};g_vegetationFrame.fogColor={0,0,0};g_vegetationFrame.lightColor={0,0,0};}
        if(infectionVisionActive()){g_vegetationFrame.ambient=Vec3(.12f,.19f,.12f);g_vegetationFrame.fogColor=Vec3(.005f,.015f,.007f);}
        if(infectionMindVision()){g_vegetationFrame.ambient={.32f,.29f,.29f};g_vegetationFrame.fogColor={.018f,.004f,.007f};}
        if (!survivorView) {
            g_vegetationFrame.fogColor = Vec3(.045f,.063f,.060f);
            g_vegetationFrame.ambient = Vec3(.17f,.23f,.21f);
        }
    }
    if(christmasOn()&&christmas.stage==CHRISTMAS_KINGDOM){
        const float honey=clampf((camPos.z-CHRISTMAS_HOUSE_BACK_Z)/35.f,0,1);
        g_vegetationFrame.lightColor=lerp(g_vegetationFrame.lightColor,Vec3(1.15f,.82f,.39f),honey);
        g_vegetationFrame.ambient=lerp(g_vegetationFrame.ambient,Vec3(.24f,.19f,.105f),honey);
        g_vegetationFrame.fogColor=lerp(g_vegetationFrame.fogColor,Vec3(.34f,.23f,.095f),honey);
        g_vegetationFrame.fogDensity=lerpf(g_vegetationFrame.fogDensity,.0042f,honey);
    }
    g_vegetationFrame.time=gameTime;g_vegetationFrame.quality=gfxQuality;
    g_vegetationFrame.wind=weatherWind(mapIndex,gameTime);
    g_vegetationFrame.shadowTexture=shadow.tex;g_vegetationFrame.shadowSize=shadow.size;
    g_vegetationFrame.shadowSpan=shadowFitSpan;g_vegetationFrame.shadowFit=shadowFitOn?1.f:0.f;
    g_vegetationFrame.shadowTaps=gfxQuality>=2?8:gfxQuality==1?4:1;
    g_vegetationFrame.sun=!noSun;g_vegetationFrame.tonemap=!(postEnabled&&(gfxQuality>0||infectionVisionActive()));
    g_vegetationFrame.thermal=sceneThermalActive();
    GLuint cascadeTexture=cascadedShadowPrepare(mapIndex,gfxQuality,!noSun,camPos,fwd,camUp,1.f/proj.m[0],1.f/proj.m[5],sunDir,g_vegetationFrame.cascades);
    if(cascadeTexture)g_vegetationFrame.shadowTexture=cascadeTexture;
    static_cast<VegetationFrame&>(g_terrainFrame)=g_vegetationFrame;
    stage("camera");

    // ---- shadow pass (renders into its own target)
    gfxperf::passBegin(GP_SHADOW);
    if(cascadeTexture) {
        Mat4 singleVP=shadowVP;
        cascadedShadowBegin();
        for(int i=0;i<g_vegetationFrame.cascades.count;i++) {
            cascadedShadowTile(i);shadowVP=g_vegetationFrame.cascades.matrices[i];
            g_vegetationFrame.shadowCascade=g_terrainFrame.shadowCascade=i;
            g_vegetationFrame.shadowVP=g_terrainFrame.shadowVP=shadowVP;g_shadowFrustum.set(shadowVP);
            if(!(dbg&4)&&(!infectionOn()||infectionDrawDistance()>100))drawShadowCasters();
        }
        cascadedShadowEnd(width,height);
        shadowVP=singleVP;g_vegetationFrame.shadowVP=g_terrainFrame.shadowVP=singleVP;g_shadowFrustum.set(singleVP);
        g_vegetationFrame.shadowCascade=g_terrainFrame.shadowCascade=-1;
    } else {
        shadow.begin();
        if (!(dbg & 4) && !noSun && (!infectionOn()||infectionDrawDistance()>100)) drawShadowCasters();       // indoor maps have no sun: nothing to shadow
        shadow.end(width, height);
    }
    gfxperf::passEnd(GP_SHADOW);
    stage("shadow");

    if (usePost) {
        // dynamic resolution = a sub-viewport of targets allocated once at the window size (no FBO re-creation per governor step)
        int rw = std::max(320, (int)(width * renderScale + 0.5f));
        int rh = std::max(180, (int)(height * renderScale + 0.5f));
        post.outW = width;
        post.outH = height;
        post.quality = infectionVisionActive()?std::max(1,gfxQuality):gfxQuality;
        if (post.w != width || post.h != height) post.resize(width, height);
        {   // item 28: the separate FSR1-style upscale pass only where the governor / settings dropped the scale below 0.85 (hysteresis); MW4_FSR=0/1 forces it
            static int force = getenv("MW4_FSR") ? atoi(getenv("MW4_FSR")) : -1;
            static bool on = false;
            if (renderScale < 0.84f) on = true; else if (renderScale > 0.87f) on = false;
            post.upscaleOn = force >= 0 ? force != 0 : on;
        }
        post.setRect(rw, rh);
        post.begin();
        if (post.rw < post.w || post.rh < post.h) { glEnable(GL_SCISSOR_TEST); glScissor(0, 0, post.rw, post.rh); }   // clear only the used rect
    } else {
        glViewport(0, 0, width, height);
    }
    if(profileStalls){
        static int lastW=0,lastH=0,lastQ=-1,lastOutW=0,lastOutH=0;
        const int expectedW=usePost?post.rw:width,expectedH=usePost?post.rh:height;
        if(lastW!=expectedW||lastH!=expectedH||lastQ!=gfxQuality||lastOutW!=width||lastOutH!=height){
            GLint viewport[4]={};glGetIntegerv(GL_VIEWPORT,viewport);
            logLine("render-target: output=%dx%d viewport=%dx%d quality=%d hdr=%d",width,height,viewport[2],viewport[3],gfxQuality,usePost&&gfxQuality>0?1:0);
            lastW=expectedW;lastH=expectedH;lastQ=gfxQuality;lastOutW=width;lastOutH=height;
        }
    }
    const Vec3 frameFog=g_vegetationFrame.fogColor;
    if(aerial)glClearColor(.02f,.035f,.05f,1.f);else glClearColor(frameFog.x, frameFog.y, frameFog.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    // ---- world (sky is drawn last, only where nothing covers it: saves a full-screen cloud shader)
    updatePointLights();
    g_terrainFrame.pointCount=pointCount;
    g_terrainFrame.pointPositions=pointPos;g_terrainFrame.pointColors=pointColor;
    g_terrainFrame.spotIntensity=0;
    g_terrainFrame.spotRange=infectionOn() ? infectionConfig().flashlightRange : 0;
    const float spotIntensity=infectionOn() ? infectionFlashlightIntensity() : flashLevel;
    if(spotIntensity>.01f&&state!=ST_MENU&&!gunshipActive()) {
        Vec3 forward=cameraForward(),right=cameraRight(),up=cross(right,forward);
        g_terrainFrame.spotPosition=camPos+right*.16f-up*.14f+forward*.25f;
        g_terrainFrame.spotDirection = survivorView ? normalize(forward-up*infectionConfig().flashlightDownTilt) : forward;
        g_terrainFrame.spotIntensity=spotIntensity;
    }
    g_vegetationFrame=g_terrainFrame;
    frameConstantsUpdate(g_terrainFrame);
    sceneFrame.vp=vp;sceneFrame.camPos=camPos;
    beginArmoryGlassFrame(*this);
    gfxperf::passBegin(GP_DEPTH);
    // Phase 4 (#16): depth prepass skipped on LOW/MEDIUM when perf scaling
    // is on (host toggle). AO below already follows its quality policy.
    const p4::PerfTier p4Tier = p4::perfTier(gfxQuality, matchApplied.perfScaling);
    if(!(dbg&8) && p4Tier.depthPrepass) {
        const bool aerialBsp=aerial&&dust2Active();
        if(aerialBsp)glDisable(GL_CULL_FACE);
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        shadowShader.use();shadowShader.setMat4("uVP",vp);shadowShader.setMat4("uModel",Mat4());
        if(!g_levelChunks.empty()) {
            for(auto& chunk:g_levelChunks)if(chunk.m.indexCount&&g_camFrustum.box(chunk.mn,chunk.mx))drawMeshDepth(chunk.m);
        } else for(int material=0;material<MAT_COUNT;material++)if(levelMeshes[material].indexCount)drawMeshDepth(levelMeshes[material]);
        terrainDrawDepth(g_terrainFrame,shadowShader,false);waterSurfaceDrawDepth(g_terrainFrame,shadowShader);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        if(aerialBsp)glEnable(GL_CULL_FACE);
    }
    gfxperf::passEnd(GP_DEPTH);
    gfxperf::passBegin(GP_AO);
    screenAoRender(usePost?post.sceneFbo:0,usePost&&!(dbg&8)?post.sceneDepth:0,
                   usePost?post.w:width,usePost?post.h:height,usePost?post.rw:width,usePost?post.rh:height,proj,p4Tier.ao?gfxQuality:0);
    gfxperf::passEnd(GP_AO);
    gfxperf::passBegin(GP_WORLD);
    if (!(dbg & 8)) drawScene(vp, view, camPos);
    gfxperf::passEnd(GP_WORLD);
    stage("world");
    gfxperf::passBegin(GP_ENEMY);
    if (!(dbg & 16)) drawEnemies(vp, false);
    gfxperf::passEnd(GP_ENEMY);
    stage("actors");
    gfxperf::passBegin(GP_SKY);
    drawSky(fwd);
    gfxperf::passEnd(GP_SKY);
    stage("sky");

    if (!(dbg & 8)) dust2DrawTranslucent(vp,camPos,infectionOn()?g_vegetationFrame.fogColor:fogColor,infectionOn()?g_vegetationFrame.fogDensity:fogDensity,
                                       sceneThermalActive(),!(postEnabled&&(gfxQuality>0||infectionVisionActive())));

    Vec3 right = aerial?gunshipCameraRight():cameraRight();
    Vec3 up = normalize(cross(right, fwd));
    if (state == ST_MENU) {
        right = normalize(cross(fwd, Vec3(0, 1, 0)));
        up = normalize(cross(right, fwd));
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gfxperf::passBegin(GP_FX);
    if (!(dbg & 128)) {
        fx.camPos = camPos;
        static int fxTime = -1;      // MW4_FXTIME=1: log the cost of the decal + particle pass (glFinish-bracketed, so it is GPU+CPU wall time)
        if (fxTime < 0) fxTime = getenv("MW4_FXTIME") ? 1 : 0;
        LARGE_INTEGER t0, t1;
        if (fxTime) { glFinish(); QueryPerformanceCounter(&t0); }
        { static const int capQ[4] = {48, 128, 256, 256}; fx.decalCap = capQ[clampInt(gfxQuality, 0, 3)]; }   // decal ring size per quality preset
        fx.drawDecals(vp, texHole.id);
        if(!evoReplayActive())fx.draw(vp, right, up, texSoft.id, texMuzzle.id, texFlash.id, texWhite.id);
        if (fxTime) {
            glFinish(); QueryPerformanceCounter(&t1);
            static double acc = 0; static int cnt = 0, pMax = 0;
            acc += (double)(t1.QuadPart - t0.QuadPart) / (double)perfFreq.QuadPart;
            pMax = std::max(pMax, (int)fx.ps.size());
            if (++cnt == 240) {
                logLine("fxtime: decal+particle pass avg %.3f ms over %d frames (max particles %d, decals now %d)", acc / cnt * 1000.0, cnt, pMax, (int)fx.decals.size());
                acc = 0; cnt = 0; pMax = 0;
            }
        }
    }

    if (!(dbg&128)&&state != ST_MENU && !aerial && !infectionOn()) {
        WeatherView weatherView;weatherView.vp=vp;weatherView.camera=camPos;weatherView.right=right;weatherView.up=up;weatherView.tonemap=!(postEnabled&&(gfxQuality>0||infectionVisionActive()));
        weatherDraw(mapIndex,renderScale<.7f?0:gfxQuality,gameTime,float(width)/height,ambient*lerpf(1.f,.035f,blackout),weatherView);
    }
    drawArmoryGlassFrame(*this);
    gfxperf::passEnd(GP_FX);
    stage("effects");

    // ---- viewmodel
    gfxperf::passBegin(GP_VM);
    vmShader.use();vmShader.set1f("uBlackout",blackout);
    if (!evoReplayActive() && !aerial && (state == ST_PLAY || state == ST_PAUSE) && !(dbg & 32) && !(huntOn()&&huntPlayerDisguised(hunt,pvpLocalId()))) {
        if(antiAirHandsBusy()||antiAir.equipBlend>.02f)antiAirDrawViewmodel();else if(!dshk.on)drawViewmodel(proj);
    }
    gfxperf::passEnd(GP_VM);
    stage("viewmodel");

    if (usePost) {
        gfxperf::passBegin(GP_POST);
        post.quality = infectionVisionActive()?std::max(1,gfxQuality):gfxQuality;
        // Keep the local fireball vivid without letting bloom wash out the
        // whole night scene; exposure is never boosted to compensate for dark.
        post.bloomAmt = aerial ? std::min(.12f,gfxBloom) : lerpf(gfxBloom,std::min(.12f,gfxBloom),blackout);
        const bool nightVision=infectionVisionActive();
        const float savedGrain=post.grain;
        if(nightVision)post.grain=infectionMindVision()?.065f:.14f;
        if(infectionMindVision())post.end(Vec4(.95f,.04f,.07f,.85f),Vec3(.055f,0,.008f),.46f,gameTime,2.f);
        else if(nightVision)post.end(Vec4(.035f,1.f,.08f,1.f),Vec3(.005f,.02f,.008f),.58f,gameTime,2.2f);
        else post.end(Vec4(1.0f, 1.0f, 1.0f, aerial?1.f:1.0f-lowHealthDesat()), Vec3(0.02f, 0.02f, 0.03f), aerial?.20f:gfxVignette, gameTime, aerial?1.f:gfxExposure);
        post.grain=savedGrain;
        glViewport(0, 0, width, height);
        glEnable(GL_DEPTH_TEST);
        gfxperf::passEnd(GP_POST);
    }

    // Display-only victory rigs use no live battlefield positions or gameplay camera changes.
    if(huntResultActive())huntResultDraw();
    stage("post");

    if(mu.operatorChoosing && mu.infectedChoosing)infectionPreparePortraits();
    christmasPost();
    // ---- hud
    if (!(dbg & 64)) {
        hud.begin(width, height);
        const bool fixedUi=aerial||antiAirHandsBusy()||(pvpOn()&&pvpm.over)||state==ST_MENU||state==ST_PAUSE||state==ST_DEAD||wpnMenuOpen||armoryVisible();
        hud.userAlpha = fixedUi?1.f:g_set.hudOpacity;
        g_hudScale = fixedUi?1.f:g_set.hudScale; // Sensor markers and menu hit targets share client coordinates.
        const bool modalPanel=upg.open||gadgetPickOpen||msUi.open||waveSupport.open||coopTactics.wheel;   // fixed columns, like menus
        g_hudTextScale = fixedUi||modalPanel?1.f:g_set.hudTextSize;
        if((state==ST_DEAD&&deathLoadoutOpen)||(pvpPost.loadouts&&armoryVisible()))arsenalDraw();else drawHUD(vp);
        if (!aerial && state != ST_MENU && !pauseMenuOpen() && !deathLoadoutOpen && !(gameMode == MODE_EXTRACTION && ex.result)) drawBossBar();
        drawMatchChange();
        drawFps();               // menu.cpp: FPS / ping line (stats zone), drawn with the rest of the HUD so it scales with it
        g_hudTextScale = 1.0f;   // developer overlays keep their fixed columns
        drawPerfGraph();         // gfx_perf.cpp: F3 frametime graph
        drawNetDiagnostics();
        hud.flush(); hud.userAlpha = 1.0f; g_hudScale = 1.0f;
        if (deployFade > 0 && state == ST_PLAY) {
            float a = smoothstepf(0, .55f, deployFade);
            hud.rect(0, 0, (float)width, (float)height, { .018f, .022f, .026f, a });
        }
        hud.end();
    }
    stage("hud");
}

void Game::drawSky(const Vec3& fwd) {
    Vec3 right = normalize(cross(fwd, Vec3(0, 1, 0)));
    Vec3 up = normalize(cross(right, fwd));
    float tanHalf = std::tan(deg2rad(evoReplayActive()&&evoReplay.ready&&evoReplay.started?58.f:gunshipActive()?gunshipFov():fovNow) * 0.5f);
    if (state == ST_MENU) tanHalf = std::tan(deg2rad(62.0f) * 0.5f);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    skyShader.use();
    bindSkyEnvironment(skyShader);
    skyShader.set1i("uIblCapture",0);
    skyShader.set3f("uCamRight", right);
    skyShader.set3f("uCamUp", up);
    skyShader.set3f("uCamForward", fwd);
    skyShader.set1f("uTanHalfFov", tanHalf);
    skyShader.set1f("uAspect", (float)width / height);
    skyShader.set1f("uTime", gameTime);
    Vec3 cloudTravel=weatherWindTravel(mapIndex,gameTime)*.013f;
    skyShader.set2f("uCloudTravel",cloudTravel.x,cloudTravel.z);
    skyShader.set3f("uSunDir", sunDir);
    skyShader.set1i("uTonemap", postEnabled && (gfxQuality > 0 || infectionVisionActive()) ? 0 : 1);
    skyShader.set1f("uNight", skyNight);
    skyShader.set1f("uKingdom",mapIndex==cookieLandMapId()?1.f:christmasOn()&&christmas.stage==CHRISTMAS_KINGDOM?clampf((cameraPos().z-CHRISTMAS_HOUSE_BACK_Z+18.f)/45.f,0,1):0.f);
    skyShader.set1f("uBlackout",worldBlackoutBlend());
    skyShader.set1i("uThermal",sceneThermalActive()?1:0);
    skyShader.set1i("uClassic",dust2Active()?1:0);
    skyShader.set1i("uClassicSky",0);
    if(dust2Active()){glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,dust2Sky().id);}
    glBindVertexArray(skyVao);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void Game::drawShadowCasters() {
    shadowShader.use();
    shadowShader.setMat4("uVP", shadowVP);
    christmasDrawShadows(shadowShader);evoDogsDraw(shadowShader,true);
    airDrawShadows();
    gunshipDrawShadows();
    structureDrawShadows();riotCoverDrawShadows();trainDrawShadows();deathRaceDraw(true);
    if(huntOn()){
        huntDrawFixtureShadows(shadowShader,mapIndex,huntWorld);
        for(const auto& h:hunt.players)if(huntPlayerDisguised(hunt,h.id)){
            if(h.id==pvpLocalId())huntDrawProp(shadowShader,h,player.pos,hunt.clock,true);
            else if(const auto* p=net.findById(h.id)){
                if(!p->huntVisible||(!net.isHost()&&netSnapshotAge(p->huntSeen)>.6f)||!huntCanObserve(pvpLocalId(),h.id))continue;
                huntDrawProp(shadowShader,h,{p->rx,p->ry,p->rz},hunt.clock,true);
            }
            else if(!net.active()||net.isHost()){   // bot prop: authoritative body, host/solo only
                if(const auto* q=pvpm.find(h.id))huntDrawProp(shadowShader,h,q->pos,hunt.clock,true);
            }
        }
    }
    Mat4 id;
    // shadows use the plain (unsplit, no AO) level meshes: fewer triangles
    shadowShader.setMat4("uModel",id);
    const bool batched=g_vegetationFrame.shadowCascade>=0&&drawShadowDepthBatches(shadowVP,g_vegetationFrame.cascades,
        g_vegetationFrame.shadowCascade,g_vegetationFrame.camera,sunDir);
    if(!batched)for (int i = 0; i < MAT_COUNT; i++) {
        if (!levelMeshes[i].indexCount) continue;
        shadowShader.setMat4("uModel", id);
        drawMeshDepth(levelMeshes[i]);
    }
    const Vec3 cp = cameraPos();
    terrainDrawDepth(g_terrainFrame,shadowShader,true);
    vegetationDrawShadow(g_vegetationFrame,shadowShader);
    shadowShader.use();
    if(evoReplayActive())evoReplayDrawActors(true);
    if(!evoReplayActive()&&!christmasOn())for (auto& e : enemies) {

        if (!enemyInFrustum(g_shadowFrustum, e)) continue;                  // outside the shadow box: cannot shade anything visible
        float casterScale=e.scale>.1f?e.scale:1.f,casterRadius=2.2f*casterScale+.3f;
        Vec3 casterCenter=e.pos+Vec3(0,.95f*casterScale,0);
        if(!cascadedShadowCasterVisible(g_vegetationFrame.cascades,g_vegetationFrame.shadowCascade,g_vegetationFrame.camera,sunDir,
                                       casterCenter-Vec3(casterRadius),casterCenter+Vec3(casterRadius),-2.f))continue;
        if(extractionDrawImported(e,gameTime,shadowShader,true))continue;
        const float dx = e.pos.x - cp.x, dz = e.pos.z - cp.z;
        const bool farCaster = dx * dx + dz * dz > 40.0f * 40.0f;           // small bits do not show in a distant shadow
        drawEnemyParts(e, [&](const Mat4& m, int mat) {
            if (mat == ENEMY_FLASH_ID) return;
            int sl = enemyMeshSlot(mat);
            if (sl == SL_GEAR || sl == SL_GLOVE || sl == SL_METAL) return;   // cheap shadows
            if (farCaster && (sl == SL_BOOT || sl == SL_ACCENT || sl == SL_GUN)) return;
            shadowShader.setMat4("uModel", m);
            if(mat>=WORLD_WEAPON_ID&&mat<WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE) {
                int w=(mat-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,s=(mat-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;
                if(isArsenalWeapon(w)) {
                    auto config=e.presentation.armoryConfigured&&e.presentation.configuration.weapon==w?e.presentation.configuration:armory::fromLegacy(w,-1,false,false,e.presentation.camo);
                    drawArmoryWeaponShadow(*this,shadowShader,m,config,s);return;
                }
                if(s<3)vmGun[w][s].draw();else if(s==3)vmMag[w].draw();else if(s==4)vmExtra[w].draw();else vmBastionCover.draw();return;
            }
            enemyDrawMesh(mat);
        });
    }
}

void Game::drawScene(const Mat4& vp, const Mat4& view, const Vec3& camPos) {
    (void)view;
    const int pc = pointCount;
    const bool flash = (infectionOn() ? infectionFlashlightIntensity() : flashLevel) > 0.01f && state != ST_MENU;
    const bool lite = pc == 0 && !flash;          // day maps: the point-light / flashlight code is compiled out of the shader variant
    sceneFrame.vp = vp; sceneFrame.camPos = camPos; sceneFrame.pc = pc;
    sceneSelect(lite ? 1 : 0);                    // level variant: normal / roughness maps + micro detail
    sceneShader.use();
    sceneUploadFrame();

    // Opaque depth has already been drawn before the optional screen AO pass.
    // Classic BSP ceilings have inward-facing surfaces. From the aircraft,
    // show their reverse side too so covered rooms remain visually occluded.
    const bool aerialBsp=gunshipActive()&&dust2Active();
    if(aerialBsp)glDisable(GL_CULL_FACE);
    const bool chunked = !g_levelChunks.empty();
    sceneShader.use();
    glDepthFunc(GL_LEQUAL);

    static const float specs[MAT_COUNT] = {0.02f, 0.10f, 0.03f, 0.46f, 0.02f, 0.01f, 0.34f};
    const float wet = weatherWet(mapIndex, gfxQuality);
    for (int i = 0; i < MAT_COUNT; i++) {
        if (!levelMeshes[i].indexCount) continue;
        MatMaps& maps=(gameMode==MODE_EXTRACTION && (i==MAT_CONCRETE||i==MAT_METAL) && exMaterials[i==MAT_METAL?1:0].albedo.id)?exMaterials[i==MAT_METAL?1:0]:matMaps[i];
        const bool classic=dust2Active();
        int variant=!classic&&maps.physical?(lite?5:4):(lite?1:0);
        if(sceneVarCur!=variant){sceneSelect(variant);sceneShader.use();sceneUploadFrame();}
        glActiveTexture(GL_TEXTURE0);
        sceneShader.set1i("uBakedMap",classic?1:0);
        glBindTexture(GL_TEXTURE_2D,classic?dust2Atlas(i).id:maps.albedo.id);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, maps.normal.id);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, maps.rough.id);
        glActiveTexture(GL_TEXTURE0);
        sceneShader.set1i("uUseTex", 1);
        int hasMaps = !graphicsVeryLow() && !classic && (i != MAT_WHITE) && maps.normal.id && maps.rough.id;
        sceneShader.set1i("uUseNormal", hasMaps ? 1 : 0);
        sceneShader.set1i("uUseRough", hasMaps ? 1 : 0);
        sceneShader.set1i("uPhysicalMaterial",!classic&&maps.physical?1:0);
        sceneShader.set1i("uNormalRG",maps.normalRG?1:0);
        sceneShader.set1i("uWorldUV",materialDesc(i).worldUV?1:0);
        bool homogeneous=i==MAT_DESERT_SAND||i==MAT_DRY_SOIL||i==MAT_GRAVEL||i==MAT_MUD||i==MAT_GRASS_DIRT||i==MAT_STUCCO||i==MAT_PLASTER;
        int tileMode=gfxQuality==1&&homogeneous&&!getenv("MW4_FULLTILING")?2:1;
        sceneShader.set1i("uAntiTile",gfxQuality>0&&materialDesc(i).worldUV&&!getenv("MW4_NOTILING")?tileMode:0);
        sceneShader.set1f("uRepeatMeters",materialDesc(i).repeatMeters);
        sceneShader.set1f("uDetail", hasMaps ? 0.6f : 0.0f);
        sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
        sceneShader.set1f("uSpecular", specs[i] + wet * (i == MAT_ASPHALT ? 0.30f : i == MAT_GROUND || i == MAT_CONCRETE || i == MAT_SAND ? 0.16f : 0.08f));
        sceneShader.set1f("uRoughness", materialDesc(i).roughness * (1.0f - 0.45f * wet));
        sceneShader.setMat4("uModel", Mat4());
        if (chunked) { for (auto& c : g_levelChunks) if (c.mat == i && c.m.indexCount && g_camFrustum.box(c.mn, c.mx)) c.m.draw(); }
        else levelMeshes[i].draw();
    }

    terrainDraw(g_terrainFrame);
    waterSurfaceDraw(g_terrainFrame);
    sceneShader.use();
    glDepthFunc(GL_LESS);
    if(aerialBsp)glEnable(GL_CULL_FACE);
    sceneShader.set1i("uBakedMap",0);
    sceneSelect(lite ? 3 : 2);                    // actor variant for props / enemies / net players: skin + fabric break-up, no bump mapping
    sceneShader.use();
    sceneUploadFrame();
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uDetail", 0.0f);
    sceneShader.set1f("uSpecular", 0.02f);
    sceneShader.set1f("uRoughness", 0.88f);

    if(vegetationUseInstances()) {
        vegetationDraw(g_vegetationFrame,sceneShader);
        sceneShader.use();sceneUploadFrame();
    }

    auto drawCube = [&](const Vec3& c, const Vec3& s, const Vec3& col, float ry = 0.0f) {
        Mat4 m = Mat4::translation(c) * Mat4::rotationY(ry) * Mat4::scaling(s);
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };

    if (experience.rallyActive && state == ST_PLAY) {
        const Vec3 at = experience.rally;
        const Vec3 trim = experience.rallyContested ? Vec3(1,.72f,.18f) : Vec3(.25f,.85f,1);
        // Compact field case; visual only so an objective cannot block a narrow route.
        drawCube(at + Vec3(0,.17f,0), {.52f,.30f,.40f}, {.12f,.20f,.22f});
        drawCube(at + Vec3(0,.34f,0), {.56f,.06f,.44f}, {.28f,.36f,.34f});
        for (float x : {-.18f,.18f})
            drawCube(at + Vec3(x,.19f,0), {.045f,.34f,.42f}, trim);
        if (!experience.scavenger) {
            drawCube(at + Vec3(.20f,.65f,.12f), {.025f,.58f,.025f}, {.32f,.38f,.40f});
            drawCube(at + Vec3(.20f,.96f,.12f), {.08f,.06f,.08f}, trim);
        }
    }

    for (auto& p : pickups) {
        float bob = std::sin(gameTime * 2.0f + p.phase) * 0.07f;
        float spin = gameTime * 1.2f + p.phase;
        if (p.type == 0) {
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.34f, 0.22f, 0.24f), Vec3(0.28f, 0.34f, 0.20f), spin);
            drawCube(p.pos + Vec3(0, bob + 0.12f, 0), Vec3(0.20f, 0.03f, 0.14f), Vec3(0.95f, 0.76f, 0.18f), spin);
        } else if (p.type == 1) {
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.32f, 0.24f, 0.28f), Vec3(0.82f, 0.84f, 0.80f), spin);
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.24f, 0.09f, 0.30f), Vec3(0.78f, 0.12f, 0.10f), spin);
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.09f, 0.24f, 0.30f), Vec3(0.78f, 0.12f, 0.10f), spin);
        } else if (p.type == 3) {          // armor vest: dark plate carrier with a blue trim
            drawCube(p.pos + Vec3(0, bob + 0.06f, 0), Vec3(0.42f, 0.40f, 0.20f), Vec3(0.16f, 0.22f, 0.34f), spin);
            drawCube(p.pos + Vec3(0, bob + 0.08f, 0), Vec3(0.30f, 0.26f, 0.24f), Vec3(0.30f, 0.52f, 0.95f), spin);
            drawCube(p.pos + Vec3(0, bob + 0.28f, 0), Vec3(0.36f, 0.04f, 0.22f), Vec3(0.55f, 0.78f, 1.0f), spin);
        } else {
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.46f, 0.30f, 0.38f), Vec3(0.24f, 0.32f, 0.22f), spin);
            drawCube(p.pos + Vec3(0, bob + 0.16f, 0), Vec3(0.30f, 0.03f, 0.22f), Vec3(0.96f, 0.74f, 0.18f), spin);
            drawCube(p.pos + Vec3(0, bob, 0), Vec3(0.10f, 0.30f, 0.38f), Vec3(0.90f, 0.68f, 0.15f), spin);
            if (p.armor > 0.0f) drawCube(p.pos + Vec3(0, bob + 0.22f, 0), Vec3(0.20f, 0.07f, 0.16f), Vec3(0.40f, 0.65f, 1.0f), spin);   // blue plate = armor inside
        }
    }

    rpgDrawRockets();
    if(!evoReplayActive())for (auto& g : grenadesList) {
        if(g.rocket)continue;
        if(g.type==GT_AIR){static Mesh marker;if(!marker.indexCount){MeshBuilder b;buildAirMarker(b);marker=b.build();}sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::translation(g.pos)*Mat4::rotationZ(gameTime*4)*Mat4::scaling(Vec3(1.7f)));marker.draw();continue;}
        Mat4 m = Mat4::translation(g.pos) * (g.impact ? Mat4::scaling(Vec3(0.055f, 0.055f, 0.10f)) : Mat4::scaling(Vec3(0.11f, 0.13f, 0.11f)));
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", Vec3(0.20f, 0.24f, 0.16f));
        sphereMesh.draw();
    }
    drawKnives();           // throwing_knife.cpp: blades in flight, stuck in walls, lying on the floor

    if (!evoReplayActive()&&!casings.empty()) {
        // per-weapon spent-case meshes (lathes about +Y, vertex-coloured brass / red hull), built once on first use
        static Mesh casMesh[CAS_COUNT];
        static bool casBuilt = false;
        if (!casBuilt) {
            casBuilt = true;
            const Vec3 brass(1.0f, 0.74f, 0.28f), brassDk(0.80f, 0.55f, 0.18f), red(0.78f, 0.07f, 0.05f);
            auto lathe = [](MeshBuilder& mb, const std::vector<Vec2>& prof, const Vec3& col) { mb.addLathe(prof, 10, col, Vec3(0, 0, 0), true, 0.05f); };
            { MeshBuilder mb;   // rifle brass: rimmed base, tapered neck, bullet-less mouth
                lathe(mb, {Vec2(0.0f, -0.026f), Vec2(0.0072f, -0.026f), Vec2(0.0072f, -0.024f), Vec2(0.0062f, -0.0235f), Vec2(0.0062f, 0.008f), Vec2(0.0042f, 0.020f), Vec2(0.0042f, 0.026f), Vec2(0.0034f, 0.026f), Vec2(0.0034f, 0.021f), Vec2(0.0f, 0.021f)}, brass);
                casMesh[CAS_RIFLE] = mb.build(); }
            { MeshBuilder mb;   // pistol brass: short straight case
                lathe(mb, {Vec2(0.0f, -0.0105f), Vec2(0.0068f, -0.0105f), Vec2(0.0068f, -0.0095f), Vec2(0.0060f, -0.009f), Vec2(0.0060f, 0.0105f), Vec2(0.0052f, 0.0105f), Vec2(0.0052f, 0.0085f), Vec2(0.0f, 0.0085f)}, brass);
                casMesh[CAS_PISTOL] = mb.build(); }
            { MeshBuilder mb;   // 12 gauge: brass base cup + red plastic hull
                lathe(mb, {Vec2(0.0f, -0.035f), Vec2(0.0150f, -0.035f), Vec2(0.0150f, -0.032f), Vec2(0.0132f, -0.031f), Vec2(0.0132f, -0.006f), Vec2(0.0f, -0.006f)}, brass);
                lathe(mb, {Vec2(0.0f, -0.006f), Vec2(0.0130f, -0.006f), Vec2(0.0130f, 0.033f), Vec2(0.0118f, 0.035f), Vec2(0.0f, 0.035f)}, red);
                casMesh[CAS_SHOTGUN] = mb.build(); }
            { MeshBuilder mb;   // 40mm launcher case: wide and stubby
                lathe(mb, {Vec2(0.0f, -0.030f), Vec2(0.0230f, -0.030f), Vec2(0.0230f, -0.027f), Vec2(0.0205f, -0.026f), Vec2(0.0205f, 0.028f), Vec2(0.0185f, 0.030f), Vec2(0.0185f, 0.026f), Vec2(0.0f, 0.026f)}, brassDk);
                casMesh[CAS_40MM] = mb.build(); }
            { MeshBuilder mb;   // heavy pistol / sniper case: thicker, longer
                lathe(mb, {Vec2(0.0f, -0.030f), Vec2(0.0115f, -0.030f), Vec2(0.0115f, -0.028f), Vec2(0.0100f, -0.0275f), Vec2(0.0100f, 0.012f), Vec2(0.0072f, 0.024f), Vec2(0.0072f, 0.030f), Vec2(0.0060f, 0.030f), Vec2(0.0060f, 0.025f), Vec2(0.0f, 0.025f)}, brass);
                casMesh[CAS_HEAVY] = mb.build(); }
        }
        sceneShader.set1i("uUseTex", 0);
        sceneShader.set3f("uBaseColor", Vec3(1.0f, 1.0f, 1.0f));
        sceneShader.set1f("uSpecular", 0.55f);
        for (auto& c : casings) {
            Mat4 m;
            if (c.rest) m = Mat4::translation(c.pos) * Mat4::rotationY(c.rot.y) * Mat4::rotationX(1.5708f);   // lying flat
            else m = Mat4::translation(c.pos) * Mat4::rotationX(c.rot.x) * Mat4::rotationY(c.rot.y) * Mat4::rotationZ(c.rot.z);
            sceneShader.setMat4("uModel", m);
            casMesh[clampInt(c.kind, 0, CAS_COUNT - 1)].draw();
        }
        sceneShader.set1f("uSpecular", 0.02f);
    }
    glBindTexture(GL_TEXTURE_2D, texMetal.id);
    sceneShader.set1i("uUseTex", 1);
    drawDroppedMags();      // viewmodel.cpp

    sceneShader.set1i("uUseTex", 0);
    const float lampGain = infectionOn() ? infectionLightingForLocal().mapLampGain : 1-worldBlackoutBlend();
    for (auto& l : lamps) {
        if(nightCityOn())continue;
        if(length2(l.color)<.000001f)continue;
        if(huntOn()){bool own=false;for(const auto& item:huntWorld.items)if(item.lamp>=0&&item.lamp<(int)lamps.size()&& &lamps[item.lamp]==&l){own=true;break;}if(own)continue;}
        Mat4 m = Mat4::translation(l.pos) * Mat4::scaling(Vec3(0.22f, 0.13f, 0.22f));
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", Vec3(2.7f, 2.05f, 1.15f)*lerpf(.01f,1.f,lampGain));
        cubeMesh.draw();
    }

    dshkDraw();             // dshk.cpp: the emplaced DShK 38 while the player is on it
    modesDrawWorld();
    nmDrawWorld();
    p6DrawWorld();   // Phase 6 case/truck/cars/event markers
    p5DrawWorld();   // Phase 5 ring/ropes/big heads/decoys
    p7DrawWorld();   // Phase 7 emote poses + editor layout pieces/ghost
    waveSupportDrawWorld();
    coopTacticsDrawWorld();

    // fake lights: additive pools / cones / halos / beams built by the level (night and indoor maps), unlit, no depth writes
    if (glowMesh.indexCount && !sceneThermalActive() && lampGain > .001f) {
        sceneShader.set1f("uEmissive", 1.0f);
        sceneShader.set3f("uBaseColor", Vec3(lampGain));
        sceneShader.setMat4("uModel", Mat4());
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        glowMesh.draw();
        glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        sceneShader.set1f("uEmissive", 0.0f);
    }
}

void Game::drawEnemies(const Mat4& vp, bool shadowPass) {
    if(evoReplayActive()){
        if(!shadowPass){evoReplayDrawActors(false);structureDrawWorld();riotCoverDrawWorld();trainDrawWorld();deathRaceDraw();palaceDrawWorld();}
        return;
    }
    if (shadowPass) return;
    const int actorVariant=sceneVarCur;
    auto actorShader=[&](int variant){if(sceneVarCur!=variant){sceneSelect(variant);sceneShader.use();sceneUploadFrame();}};
    sceneShader.use();
    sceneShader.setMat4("uVP", vp);
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uDetail", 0.0f);

    // (enemy animation state is advanced in updateEnemies - logic tick, so stride follows real distance travelled)
    const Vec3 ecam = gunshipActive()?gunshipCameraPos():cameraPos();
    // Phase 7 #15 enemy draw-call merge: collect soldier parts, group by
    // (mesh, slot, texture, surface, heat, quantized colour) and issue one
    // instanced draw per group. Held weapons / muzzle flash / creature and
    // signature meshes stay individual fallback draws. Toggle OFF restores
    // the per-part path (with the old far LOD only).
    struct P7Part { p7::DrawKey key; Mat4 model; Vec3 col; };
    std::vector<P7Part> p7Parts;
    int p7Fallback = 0;
    const bool p7Batch = matchApplied.enemyBatching;
    for (auto& e : enemies) {
        if(christmasOn()&&e.pvpBotId)continue;
        // Bot props have no net peer to carry their disguise mesh: draw the
        // prop here and never the operator body underneath it.
        if(huntOn()&&e.pvpBotId&&huntPlayerDisguised(hunt,e.pvpBotId)){
            if(e.alive&&enemyInFrustum(g_camFrustum,e))huntDrawProp(sceneShader,*hunt.find(e.pvpBotId),e.pos,hunt.clock);
            continue;
        }
        if (!enemyInFrustum(g_camFrustum, e)) continue;
        if(e.creature>=0) {
            actorShader(actorVariant==3?1:0);
            sceneShader.set1f("uHeat",e.alive?1.f:0.f);
            if(extractionDrawImported(e,gameTime,sceneShader,false))continue;
        }
        actorShader(actorVariant);
        sceneShader.set1f("uHeat",e.alive?1.f:0.f);
        sceneShader.set1i("uUseRough",0);
        sceneShader.set1f("uDetail",0.f);
        const float edx = e.pos.x - ecam.x, edz = e.pos.z - ecam.z;
        const float eDist = std::sqrt(edx * edx + edz * edz);
        const bool farE = eDist > 45.0f;
        EnemyLook look = enemyLookForEnemy(e);
        if (e.zombie) {
            bool brute = e.zKind == 2;
            if (e.zKind <= ZK_BRUTE) {
                look.col[SL_SKIN] = brute ? Vec3(0.30f, 0.33f, 0.26f) : Vec3(0.33f, 0.42f, 0.30f);
                look.col[SL_UNI] = brute ? Vec3(0.22f, 0.16f, 0.14f) : Vec3(0.20f, 0.21f, 0.17f);
            }
            look.col[SL_UNI2] = Vec3(0.15f, 0.16f, 0.13f);
            look.col[SL_VEST] = Vec3(0.13f, 0.13f, 0.12f);
            look.col[SL_BOOT] = Vec3(0.09f, 0.08f, 0.07f);
            look.col[SL_GEAR] = Vec3(0.12f, 0.11f, 0.10f);
            look.col[SL_GLOVE] = look.col[SL_SKIN];
            if(e.zVariant==2){look.col[SL_UNI]={.32f,.36f,.38f};look.col[SL_VEST]={.42f,.46f,.48f};look.col[SL_SKIN]={.25f,.31f,.22f};}
            if(e.zVariant==3)look.col[SL_ACCENT]={1.2f,.35f,.08f};
        }
        if (!e.alive) look.col[SL_ACCENT] = look.col[SL_ACCENT] * 0.12f;
        else if (e.tele > 0.0f || e.swell > 0.0f) {
            float pulse = 0.5f + 0.5f * std::sin(gameTime * (e.swell > 0.0f ? 26.0f : 34.0f));
            look.col[SL_ACCENT] = look.col[SL_ACCENT] * (1.0f + 1.6f * std::max(e.tele, e.swell) * (0.5f + pulse));
        }
        float flash = e.hitFlash > 0.0f ? clampf(e.hitFlash / 0.12f, 0.0f, 1.0f) * 0.75f : 0.0f;
        bool dead = !e.alive;
        drawEnemyParts(e, [&](const Mat4& m, int id) {
            if(drawHeldWeaponPart(m,id,e.presentation)){p7Fallback++;return;}
            if (id == ENEMY_FLASH_ID) {
                sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uOperatorSurface",0);
                sceneShader.setMat4("uModel", m);
                sceneShader.set3f("uBaseColor", Vec3(4.0f, 2.8f, 1.2f));
                sphereMesh.draw();
                p7Fallback++;
                return;
            }
            int slot = enemyMeshSlot(id);
            if (e.zombie && (slot == SL_GUN || slot == SL_METAL || slot == SL_HELM)) return;
            if (p7Batch ? p7::enemySlotLodSkip(slot, eDist)
                        : (farE && (slot == SL_GLOVE || slot == SL_METAL || slot == SL_GEAR))) return;
            GLuint headTex = operatorHeadTextureForMesh(id);
            bool cloth = !e.zombie && (slot==SL_UNI || slot==SL_UNI2 || slot==SL_VEST || slot==SL_HELM);
            GLuint surfaceTex = headTex ? headTex : (cloth && e.worldWarFaction<0 ? texCamo.id : 0);
            int surf = 0;
            if (slot == SL_SKIN) surf = 1;
            else if (slot == SL_UNI || slot == SL_UNI2 || slot == SL_VEST) surf = 2;
            if (e.operatorId >= 0 && slot != SL_ACCENT && slot != SL_SKIN) surf = 2;
            if(headTex && slot==SL_HELM) surf=3;
            if(id>=SIGNATURE_WORLD_ID && id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3) surf=0;
            Vec3 col = (e.creature>=0 || headTex || (id>=SIGNATURE_WORLD_ID && id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3)) ? Vec3(1,1,1) : look.col[slot];
            if (dead) col = col * 0.72f;
            if (flash > 0.0f && slot != SL_METAL && slot != SL_GUN) col = lerp(col, Vec3(0.95f, 0.22f, 0.16f), flash);
            if (p7Batch && enemyMeshForId(id)) {
                P7Part part;
                part.key.mesh = id; part.key.slot = slot;
                part.key.tex = surfaceTex; part.key.surface = surf;
                part.key.heat = e.alive ? 1 : 0;
                part.key.normalOn = (cloth && matMaps[MAT_SAND].normal.id) ? 1 : 0;
                part.key.colQ[0] = p7::quantizeColor(col.x);
                part.key.colQ[1] = p7::quantizeColor(col.y);
                part.key.colQ[2] = p7::quantizeColor(col.z);
                part.model = m; part.col = col;
                p7Parts.push_back(part);
                return;
            }
            sceneShader.setMat4("uModel", m);
            sceneShader.set1i("uUseTex",surfaceTex ? 1 : 0);
            if(surfaceTex) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,surfaceTex); }
            sceneShader.set1i("uUseNormal",cloth && matMaps[MAT_SAND].normal.id ? 1 : 0);
            if(cloth) { glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D,matMaps[MAT_SAND].normal.id); }
            sceneShader.set1i("uOperatorSurface", surf);
            EnemySurface surface = enemySurfaceForSlot(slot);
            sceneShader.set1f("uRoughness", surface.roughness);
            sceneShader.set1f("uSpecular", surface.specular);
            sceneShader.set3f("uBaseColor", col);
            enemyDrawMesh(id);
            p7Fallback++;
        });
    }
    {
        std::vector<p7::DrawKey> keys;
        keys.reserve(p7Parts.size());
        for (const auto& part : p7Parts) keys.push_back(part.key);
        const p7::MergeCount merged = p7::mergeCount(keys, p7Fallback);
        gfxperf::enemyDrawsBefore = merged.before;
        gfxperf::enemyDrawsAfter = merged.after;
        std::sort(p7Parts.begin(), p7Parts.end(),
                  [](const P7Part& a, const P7Part& b) { return a.key < b.key; });
        static std::map<int, InstanceBatch> p7Batches;   // one buffer per mesh id
        for (size_t i = 0; i < p7Parts.size();) {
            size_t j = i;
            std::vector<InstanceData> instances;
            while (j < p7Parts.size() && p7Parts[j].key == p7Parts[i].key) {
                InstanceData inst;
                inst.model = p7Parts[j].model;
                instances.push_back(inst);
                j++;
            }
            const P7Part& first = p7Parts[i];
            actorShader(actorVariant);
            sceneShader.set1f("uHeat", first.key.heat ? 1.f : 0.f);
            sceneShader.set1i("uUseRough", 0);
            sceneShader.set1f("uDetail", 0.f);
            sceneShader.set1i("uUseTex", first.key.tex ? 1 : 0);
            if (first.key.tex) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, first.key.tex); }
            sceneShader.set1i("uUseNormal", first.key.normalOn);
            if (first.key.normalOn) { glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, matMaps[MAT_SAND].normal.id); }
            sceneShader.set1i("uOperatorSurface", first.key.surface);
            EnemySurface surface = enemySurfaceForSlot(first.key.slot);
            sceneShader.set1f("uRoughness", surface.roughness);
            sceneShader.set1f("uSpecular", surface.specular);
            sceneShader.set3f("uBaseColor", first.col);
            InstanceBatch& batch = p7Batches[first.key.mesh];
            batch.upload(instances);
            batch.draw(*enemyMeshForId(first.key.mesh), sceneShader);
            i = j;
        }
        sceneShader.set1i("uInstanced", 0);
    }

    actorShader(actorVariant);
    sceneShader.set1i("uUseTex",0);
    sceneShader.set1i("uUseNormal",0);
    sceneShader.set1i("uUseRough",0);
    sceneShader.set1i("uOperatorSurface", 0);
    sceneShader.set1f("uHeat",0.f);
    drawNetPlayers();
    infectionDrawLighting();nightCityDraw();infectionDrawSpit();infectionGrappleDraw();
    juggernautDrawWorld();rocketRiotDrawWorld();knockoutDrawWorld();christmasDrawWorld();
    sceneShader.set1f("uHeat",0.f);
    pvpDrawDroneWorld();evoDogsDraw(sceneShader);evoDecoyDrawWorld();evolutionChaosDrawWorld();
    airDrawWorld();
    gunshipDrawWorld();
    antiAirDrawWorld();
    structureDrawWorld();riotCoverDrawWorld();trainDrawWorld();deathRaceDraw();palaceDrawWorld();huntWorldDraw();
    if(huntOn()&&huntPlayerDisguised(hunt,pvpLocalId())){
        huntDrawProp(sceneShader,*hunt.find(pvpLocalId()),player.pos,hunt.clock);
        sceneShader.setMat4("uModel",Mat4());sceneShader.set1f("uSpecular",.02f);sceneShader.set1f("uRoughness",.88f);
    }
    castelDrawWorld();
    combatDrawWorld();
    sceneShader.set1f("uRoughness", 0.88f);
    sceneShader.set1f("uSpecular", 0.02f);
    if(gameMode==MODE_EXTRACTION) extractionDrawWorld();
    drawSpecialsWorld();       // enemy_types.cpp: sniper lasers, acid globs / pools, rockets, power-up pickups

    // Thermal surfaces use the actual head geometry. The legacy face decals'
    // alpha mask belongs to the normal shader path, so they would otherwise
    // become opaque cold patches over a warm body.
    if (faceSheetOk && !sceneThermalActive()) {
        actorShader(actorVariant);
        sceneShader.set1i("uOperatorSurface",0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, faceSheet.id);
        sceneShader.set1i("uUseTex", 1);
        sceneShader.set1i("uUseNormal", 0);
        sceneShader.set1i("uUseRough", 0);
        sceneShader.set1f("uDetail", 0.0f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        sceneShader.set1f("uRoughness", 0.82f);
        sceneShader.set1f("uSpecular", 0.025f);
        sceneShader.set1i("uFaceMask", 1);
        for (auto& e : enemies) {
        if(christmasOn()&&e.pvpBotId)continue;
        if(huntOn()&&e.pvpBotId&&huntPlayerDisguised(hunt,e.pvpBotId))continue;
            if (e.operatorId >= 0 || e.creature>=0) continue;
            if (!enemyInFrustum(g_camFrustum, e)) continue;
            int fid = clampInt(enemyFaceFor(e), 0, FACE_COUNT - 1);
            if (!faceMeshes[fid].indexCount) continue;
            Mat4 m = enemyHeadMatrix(e, gameTime);
            Vec3 tint(1.02f, 1.0f, 0.97f);
            if (e.zombie) {
                static const Vec3 zt[ZK_COUNT] = { Vec3(0.72f, 0.86f, 0.64f), Vec3(0.72f, 0.86f, 0.64f), Vec3(0.62f, 0.70f, 0.54f),
                                                   Vec3(0.78f, 1.00f, 0.50f), Vec3(0.60f, 0.62f, 0.56f), Vec3(1.00f, 0.82f, 0.48f),
                                                   Vec3(0.78f, 0.84f, 0.62f), Vec3(0.70f, 0.78f, 0.55f), Vec3(1.00f, 0.70f, 0.40f),
                                                   Vec3(0.55f, 0.50f, 0.70f), Vec3(0.70f, 0.55f, 1.00f) };
                tint = zt[clampInt(e.zKind, 0, ZK_COUNT - 1)];
            }
            if (e.hitFlash > 0.0f)
                tint = lerp(tint, Vec3(1.0f, 0.30f, 0.22f), clampf(e.hitFlash / 0.12f, 0.0f, 1.0f) * 0.85f);
            if (!e.alive) tint *= 0.6f;
            sceneShader.setMat4("uModel", m);
            sceneShader.set3f("uBaseColor", tint);
            faceMeshes[fid].draw();
        }
        sceneShader.set1i("uFaceMask", 0);
        glDisable(GL_BLEND);
        sceneShader.set1i("uUseTex", 0);
    }
}

void Game::drawEnemyParts(Enemy& e, const std::function<void(const Mat4&, int)>& part) {
    enemyEmitParts(e, gameTime, !faceSheetOk, part);
}

// drawViewmodel lives in viewmodel.cpp

void Game::drawHUD(const Mat4& vp) {
    (void)vp;
    float W = (float)width, H = (float)height;
    float cx = W * 0.5f, cy = H * 0.5f;

    if (state == ST_MENU) {
        drawMenu();
        return;
    }
    if (p7.photo) { p7Hud(); return; }   // Phase 7: HUD hidden in photo mode
    if(pvpOn()&&pvpm.over){
        if(p5.potmPlaying){   // Phase 5 ghost replay owns the screen, summary after
            const float ui=hudUi((float)width,(float)height);
            hud.rect(width*.5f-260*ui,54*ui,520*ui,58*ui,Vec4(.02f,.03f,.03f,.55f));
            hud.centered(fontBig,width*.5f,60*ui,.45f*ui,Vec4(.96f,.94f,.88f,1),"PLAY OF THE MATCH");
            hud.centered(fontSmall,width*.5f,92*ui,.42f*ui,Vec4(.95f,.62f,.24f,1),p5.potmName+"  -  SPACE TO SKIP");
            return;
        }
        if(christmasOn())christmasHud();else if(evoReplayActive())evoReplayDrawHud();else if(trainOn()&&trainRt.resultAge<3.2f)trainDrawHud(vp);else if(pvpEvolutionOn()&&evolutionVictoryT>gameTime)pvpEvolutionHud();else pvpDrawSummary();return;}
    if (pauseMenuOpen() && !(gameMode==MODE_EXTRACTION && ex.result)) {
        drawPause();
        if (keys[VK_TAB]) drawScoreboard();
        return;
    }
    if (gameMode == MODE_EXTRACTION && ex.result) { extractionDrawHud(vp); return; }
    // NO HUD mutator: keep only damage feedback (flash, direction arcs via
    // drawHudFx) and the scoreboard; pause/summary above already returned.
    if (mutatorOn(mutators::NO_HUD) && state == ST_PLAY) {
        if (player.damageFlash > 0.001f) hud.rect(0, 0, W, H, Vec4(0.55f, 0.04f, 0.02f, player.damageFlash * 0.30f));
        drawLowHealthFx();
        drawHudFx(vp);
        if (keys[VK_TAB]) drawScoreboard();
        return;
    }
    if(gunshipActive()){gunshipDrawHud(vp);if(keys[VK_TAB])drawScoreboard();return;}
    auto thermalHint=[&]() {
        if(!thermalActive()||scopeFade>.5f||wpnMenuOpen)return;
        const HudLayout layout=hudLayout(W,H);const float u=layout.ui;
        const HudRect& compass=layout[HE_COMPASS];
        const std::string label="THERMAL ON / ["+keyName(g_set.key[ACT_THERMAL])+"] TOGGLE";
        float scale=.36f*u,glyphHeight=0;
        for(unsigned char c:label)if(c>=32&&c<=126)glyphHeight=std::max(glyphHeight,fontSmall.glyphs[c-32].h);
        glyphHeight*=g_hudTextScale;
        float bw=fontSmall.measure(label,scale)+16*u,bh=glyphHeight*scale+8*u;
        float x=compass.x-bw-10*u,y=compass.y;
        const float leftEdge=huntOn()?262*u:layout[HE_MINIMAP].r();
        if(x<leftEdge+10*u) {
            // At narrow resolutions the top margin is free in every mode;
            // keep the badge out of the Hunt and Evolution objective stack.
            scale=std::min(.30f*u,12*u/std::max(1.f,glyphHeight));
            bw=fontSmall.measure(label,scale)+12*u;bh=glyphHeight*scale+6*u;
            x=cx-bw*.5f;y=std::max(2*u,compass.y-bh-3*u);
        }
        hud.rect(x,y,bw,bh,{.015f,.03f,.04f,.88f});
        hud.rect(x,y,2*u,bh,{1,.35f,.16f,.95f});
        hud.centered(fontSmall,x+bw*.5f,y+(bh-glyphHeight*scale)*.5f,scale,{1,.75f,.55f,1},label);
    };
    const bool pvpHud=pvpHudEnabled(pvpOn(),net.active(),net.coop(),gameMode==MODE_EXTRACTION);

    // damage flash and low health edges
    if (player.damageFlash > 0.001f) {
        hud.rect(0, 0, W, H, Vec4(0.55f, 0.04f, 0.02f, player.damageFlash * 0.30f));
    }
    drawLowHealthFx();      // hud_fx.cpp: pulsing red vignette (heartbeat), pickup flashes
    { extern void tutorialDraw(Game&); tutorialDraw(*this); }   // tutorial prompt in the HUD prompt zone (tutorial_game.cpp)
    if(antiAirHandsBusy()&&state==ST_PLAY) {
        drawMinimap();hudDrawScoreBar();antiAirDrawHud(vp);drawHudFx(vp);airDrawHud(vp);
        if(pvpOn()&&!christmasOn()){pvpDrawHud();nmHud();p5Hud();p6Hud();p7Hud();pvpDrawDroneHud(vp);}else{p6Hud();p7Hud();}
        if(gameMode==MODE_EXTRACTION)extractionDrawHud(vp);
        thermalHint();
        if(keys[VK_TAB])drawScoreboard();return;
    }
    experienceDraw(vp);

    drawAdsOverlay();       // viewmodel.cpp: ADS vignette, red dot, scope mask + reticle
    // through a scope lens the peripheral HUD (compass, minimap, vitals, ammo, slot bar, score) is hidden: it would sit on the black surround
    const bool lens = scopeFade > 0.5f || (pvpOn() && state == ST_DEAD && prt.kc.active);   // the killcam owns the screen too
    if (!lens) {
        if(!huntOn())drawCompass();
        if (!wpnMenuOpen && !christmasOn() && !deathRaceOn()) drawMinimap();      // the X menu owns the left column
    }

    hudNameplates(vp);      // hud_nameplates (hud_widgets.cpp)

    // ------------------------------------------------------------------------------------------------------------------
    //  Anchored HUD (hud_layout.h): every element below draws inside its named zone, nothing floats at a hard-coded pixel.
    // ------------------------------------------------------------------------------------------------------------------
    const HudLayout HL = hudLayout(W, H);
    const float ui = HL.ui;
    auto T = [&](const Font& f, float x, float y, float s, const Vec4& c, const std::string& t) { hud.text(f, x, y, s * ui, c, t); };
    auto TR_ = [&](const Font& f, float xr, float y, float s, const Vec4& c, const std::string& t) { hud.text(f, xr - f.measure(t, s * ui), y, s * ui, c, t); };
    auto TC_ = [&](const Font& f, float xc, float y, float s, const Vec4& c, const std::string& t) { hud.text(f, xc - f.measure(t, s * ui) * 0.5f, y, s * ui, c, t); };

    // ---- under the minimap: score / timer bar; right side: scorestreaks
    if (!lens && !deathRaceOn()) { hudDrawScoreBar(); hudDrawStreaks(); }

    // ---- TOP CENTRE: wave / hostiles remaining / mode (PvP draws its own strip into the same zone: pvpDrawHud)
    if (!lens && !pvpOn()) {
        const HudRect& S = HL[HE_STATUS];
        hud.rect(S.x, S.y, S.w, S.h, C_PANEL);
        hud.rect(S.x, S.b() - 1.5f * ui, S.w, 1.5f * ui, Vec4(0.95f, 0.62f, 0.24f, 0.55f));
        const int alive=aliveEnemies();
        const bool waves = gameMode == MODE_SURVIVAL || gameMode == MODE_ZOMBIE;
        float c1 = S.x + S.w * 0.27f, c2 = S.x + S.w * 0.73f;
        const float grow = (g_hudTextScale - 1.0f) * 6.0f * ui;      // larger text: label and value move apart
        if (waves) {
            TC_(fontSmall, c1, S.y + 3 * ui - grow * 0.5f, 0.42f, C_DIM, gameMode == MODE_ZOMBIE ? "ROUND" : "WAVE");
            TC_(fontBig, c1, S.y + 13 * ui + grow, 0.40f, C_ACCENT, num(wave));
            TC_(fontSmall, c2, S.y + 3 * ui - grow * 0.5f, 0.42f, C_DIM, gameMode == MODE_ZOMBIE ? "ZOMBIES LEFT" : "HOSTILES LEFT");
            TC_(fontBig, c2, S.y + 13 * ui + grow, 0.40f, C_WHITE, num(alive + std::max(0, toSpawn)));
        } else if (gameMode == MODE_DEATHMATCH) {
            TC_(fontSmall, c1, S.y + 3 * ui - grow * 0.5f, 0.42f, C_DIM, "TARGET");
            TC_(fontBig, c1, S.y + 13 * ui + grow, 0.40f, C_ACCENT, num(kills) + "/" + num(killGoal));
            TC_(fontSmall, c2, S.y + 3 * ui - grow * 0.5f, 0.42f, C_DIM, "HOSTILES");
            TC_(fontBig, c2, S.y + 13 * ui + grow, 0.40f, C_WHITE, num(alive));
        } else {
            TC_(fontSmall, S.cx(), S.y + 3 * ui - grow * 0.5f, 0.42f, C_DIM, gameMode==MODE_EXTRACTION?"CONTAINMENT STATUS":"FREE ROAM");
            std::string status=gameMode==MODE_PRACTICE&&!pvpOn()?num(alive)+(alive==1?" TRAINING TARGET":" TRAINING TARGETS"):hostilesEnabled?num(alive)+" HOSTILES":"NO HOSTILES";
            TC_(fontBig, S.cx(), S.y + 13 * ui + grow, hudFit(0.40f * ui, fontBig.measure(status, 0.40f * ui), S.w - 12 * ui) / ui, C_WHITE, status);
        }
    }

    // Compact squad status and contextual markers share the existing left column.
    if (!lens) squadDraw(vp);

    // ---- BOTTOM LEFT: vitals (health, armor plates, sprint charge)
    if (!lens && state != ST_DEAD) hudDrawVitals();   // dead: the class row owns the bottom edge

    // ---- BOTTOM RIGHT: slot bar / ammo panel / grenade selector (stacked, separated, never overlapping)
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];
    if (!lens && state != ST_DEAD && !knifeModeOn() && !dshk.on && !infectionInfected(pvpLocalId()) && !(christmasOn()&&!christmas.isSanta(pvpLocalId()))) {   // cookies have their own ammo card // Mounted DShK replaces carried slots/ammo with its belt, heat and durability panel.
        // slot bar: digits only (the equipped weapon is named in the ammo panel); the equipped slot is bright with a 0.6 s flash after any switch
        const HudRect& SL = HL[HE_SLOTS];
        float fl = clampf(wpnSlotFlash / 0.6f, 0.0f, 1.0f), cw = SL.w / weaponRows();
        if(huntOn()) {
            const auto* me=hunt.find(pvpLocalId());
            const HuntKit kit=huntKit(hunt.hunter(pvpLocalId()),me?me->klass:HUNT_SCOUT);
            for(int row=0;row<2;row++) {
                const int weapon=row==0?kit.primary:kit.secondary;const float x=SL.x+row*SL.w*.5f,cell=SL.w*.5f;
                const bool selected=curWeapon==weapon;
                hud.rect(x+ui,SL.y,cell-2*ui,SL.h,selected?Vec4(.16f,.28f,.29f,.92f):C_PANEL);
                if(selected)hud.rect(x+ui,SL.b()-2*ui,cell-2*ui,2*ui,Vec4(.4f,.9f,.8f,1));
                const std::string label=std::to_string(row+1)+"  "+WEAPON_SHORT[weapon];
                const float sc=hudFit(.40f*ui,fontSmall.measure(label,.40f*ui),cell-12*ui);
                hud.centered(fontSmall,x+cell*.5f,SL.y+5*ui,sc,selected?C_WHITE:C_DIM,label);
            }
        } else if(pvpEvolutionOn())T(fontSmall,SL.x+8*ui,SL.y+6*ui,.35f,C_DIM,"EVOLUTION / ASSIGNED WEAPON");
        if((juggernautOn()||deathRaceOn())&&!loadoutCarryActive())T(fontSmall,SL.x+8*ui,SL.y+6*ui,.35f,C_DIM,"X / ALL "+num(WEAPON_COUNT)+" WEAPONS  -  SCROLL TO SELECT");
        if(rocketArenaOn())T(fontSmall,SL.x+8*ui,SL.y+6*ui,.35f,C_DIM,"RPG-7 ONLY / UNLIMITED RESERVE");
        for (int row=0;!christmasOn()&&!huntOn()&&!pvpEvolutionOn()&&!deathRaceOn()&&(!juggernautOn()||loadoutCarryActive())&&!rocketArenaOn()&&row<weaponRows();row++) {
            int i=weaponSlot(row);
            float x = SL.x + row * cw;
            bool cur = i == curWeapon;
            hud.rect(x + 1 * ui, SL.y, cw - 2 * ui, SL.h, cur ? Vec4(0.95f, 0.62f, 0.24f, 0.30f + 0.30f * fl) : C_PANEL);
            if (cur) hud.rect(x + 1 * ui, SL.b() - 2 * ui, cw - 2 * ui, 2 * ui, Vec4(0.98f, 0.74f, 0.30f, 1));
            std::string d=loadoutCarryActive()?std::to_string(i==carry.primary?1:i==carry.secondary?2:i==carry.melee?3:4+int(std::find(carry.extra.begin(),carry.extra.end(),i)-carry.extra.begin())):worldWarOn()?std::to_string(row+1):row<10?std::string(1,row<9?char('1'+row):'0'):isSignatureWeapon(i)?keyName(g_set.key[ACT_SIGNATURE]):"X";
            TC_(fontSmall, x + cw * 0.5f, SL.y + 4 * ui, 0.50f, cur ? Vec4(1.0f, 0.95f, 0.70f, 1) : C_DIM, d);
        }

        // ammo panel
        const HudRect& A = HL[HE_AMMO];
        float ar = A.r() - 10 * ui;
        hud.rect(A.x, A.y, A.w, A.h, C_PANEL);
        Vec4 gold(1.0f, 0.84f, 0.32f, 1.0f);
        std::string at;
        static const char* ON[OPT_COUNT] = {"IRON", "RED DOT", "ACOG", "SCOPE"};
        if (isSignatureWeapon(curWeapon)) at = curWeapon==W_SPECTRE ? "QUIET" : (curWeapon==W_THUNDER ? "DRUM" : (curWeapon==W_BASTION ? "BELT" : "SCOPE"));
        if (def.kind == 0 && weaponOpticMask(curWeapon)) at += std::string(ON[opticNow()]);
        if (w.suppressor && weaponCanSuppress(curWeapon)) at += at.empty() ? "SUPP" : "  SUPP";
        if (w.grip && weaponCanGrip(curWeapon)) at += at.empty() ? "GRIP" : "  GRIP";
        if (def.kind == 0) at += std::string(at.empty() ? "" : "  ") + (def.automatic ? "AUTO" : "SEMI");
        float nameS = hudFit(0.55f * ui, fontSmall.measure(upgWeaponName(curWeapon), 0.55f * ui), A.w * 0.55f);
        hud.text(fontSmall, ar - fontSmall.measure(upgWeaponName(curWeapon), nameS), A.y + 22 * ui, nameS, (gunsUpgraded || upgIsMax(curWeapon)) ? gold : C_WHITE, upgWeaponName(curWeapon));
        if (!at.empty()) hud.text(fontSmall, A.x + 10 * ui, A.y + 25 * ui, hudFit(0.38f * ui, fontSmall.measure(at, 0.38f * ui), A.w - 28 * ui - fontSmall.measure(upgWeaponName(curWeapon), nameS)),
                                  Vec4(0.55f, 0.80f, 0.95f, 0.9f), at);
        if (def.kind == 1) {
            TR_(fontBig, ar, A.y + 40 * ui, 0.56f, C_WHITE, "MELEE");
            std::string power=katanaDashCooldown>0?"POWER IN "+num((int)std::ceil(katanaDashCooldown))+"S":player.stamina<.2f?"POWER NEEDS 20% STAMINA":keyName(g_set.key[ACT_AIM])+" POWER DASH / 20% STAMINA";
            TR_(fontSmall, ar, A.y + 88 * ui, 0.32f, C_DIM, power);
        } else {
            const bool infiniteReserve=(infectionOn()&&!infectionInfected(pvpLocalId())) || ((pvpEvolutionOn()||rocketArenaOn())&&def.kind==2);
            std::string mags = num(w.mag), rest = " / " + (infiniteReserve?std::string("INF"):num(w.reserve));
            float ms = 0.78f * ui, rs = 0.72f * ui;
            float mw = fontBig.measure(mags, ms), rw = fontSmall.measure(rest, rs);
            float axx = ar - mw - rw;
            Vec4 magCol = gunsUpgraded ? gold : C_WHITE;
            if (w.mag == 0) magCol = Vec4(C_RED.x, C_RED.y, C_RED.z, std::fmod(gameTime, 0.7f) < 0.4f ? 1.0f : 0.35f);
            else if (def.magSize > 1 && w.mag < def.magSize * 0.25f) {
                float pulse = 0.5f + 0.5f * std::sin(lowAmmoPulse * 7.5f);
                magCol = Vec4(lerpf(1.0f, C_RED.x, pulse), lerpf(0.72f, C_RED.y, pulse), lerpf(0.18f, C_RED.z, pulse), 1.0f);
                hud.rect(A.x, A.y, A.w, A.h, Vec4(1.0f, 0.45f, 0.10f, 0.05f + 0.13f * pulse));
            }
            hud.text(fontBig, axx, A.y + 38 * ui, ms, magCol, mags);
            hud.text(fontSmall, axx + mw + 6 * ui, A.y + 70 * ui, rs, C_DIM, rest);
            if (!infiniteReserve && w.mag == 0 && w.reserve == 0) {
                const std::string out = pvpEvolutionOn()?"OUT OF AMMO - RESUPPLY ON RESPAWN":"OUT OF AMMO - FIND SUPPLIES";
                hud.text(fontSmall, A.x + 10 * ui, A.y + 4 * ui, hudFit(0.44f * ui, fontSmall.measure(out, 0.44f * ui), A.w - 20 * ui), C_RED, out);
            }
        }
        if (gunsUpgraded && def.kind != 1 && !(w.mag == 0 && w.reserve == 0) && !w.reloading) {
            char upTxt[48];
            snprintf(upTxt, sizeof upTxt, "UPGRADED  +%d%% DAMAGE", (int)std::lround((zbal::tierDamageMul(gunUpgradeTier) - 1.0f) * 100.0f));
            hud.text(fontSmall, A.x + 10 * ui, A.y + 4 * ui, hudFit(0.40f * ui, fontSmall.measure(upTxt, 0.40f * ui), A.w - 20 * ui),
                     Vec4(1.0f, 0.84f * (0.75f + 0.25f * std::sin(gameTime * 3.0f)), 0.32f, 1.0f), upTxt);
        }
        if (w.reloading) {          // reload progress = bottom strip of the ammo panel
            float p = 1.0f - w.reloadTimer / (w.rl.total > 0.0f ? w.rl.total : def.reloadTime);
            hud.rect(A.x, A.b() - 7 * ui, A.w, 7 * ui, Vec4(0, 0, 0, 0.6f));
            hud.rect(A.x, A.b() - 7 * ui, A.w * clampf(p, 0, 1), 7 * ui, C_ACCENT);
        }

        hudDrawEquipment();     // lethal / tactical / field upgrade cells
        p4CaptionsDraw();       // Phase 4 captions
    }
    (void)def;

    if (knifeModeOn() || dshk.on || experience.help) {   // the field guide covers this spot
    } else if (w.reloading && scopeFade < 0.5f) {
        hud.centered(fontSmall, cx, cy + 66.0f * ui, 0.55f * ui, Vec4(0.98f, 0.72f, 0.24f, 0.9f), "RELOADING");
    } else if (!w.reloading && def.kind != 1 && def.magSize > 1 && w.mag < def.magSize * 0.25f && scopeFade < 0.5f && state == ST_PLAY) {
        bool empty = w.mag == 0;
        float blink = empty ? (std::fmod(gameTime, 0.7f) < 0.4f ? 1.0f : 0.3f) : 0.9f;
        if (w.reserve > 0)
            hud.centered(fontSmall, cx, cy + 66.0f * ui, 0.55f * ui, empty ? Vec4(C_RED.x, C_RED.y, C_RED.z, blink) : Vec4(1.0f, 0.72f, 0.18f, blink),
                         std::string(empty ? "RELOAD  [" : "LOW AMMO  -  RELOAD  [") + keyName(g_set.key[ACT_RELOAD]) + "]");
        else if (!empty)
            hud.centered(fontSmall, cx, cy + 66.0f * ui, 0.55f * ui, Vec4(1.0f, 0.72f, 0.18f, blink), "LOW AMMO");
    }

    dshkDrawHud();

    // crosshair
    float spread = lerpf(deg2rad(1.85f), deg2rad(0.16f), adsT);
    float hsp = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    spread *= 1.0f + hsp * 0.025f;
    if (player.bobAmt > 0.01f) spread *= 1.0f + player.bobAmt * 0.25f;
    float gap = 5.0f + rad2deg(spread) * 16.0f + hsp * 0.9f;
    float len = 9.0f;
    float adsE = adsCurve(adsT);
    float chA = 0.92f * (1.0f - adsCurve(adsE / 0.55f)) * (1.0f - scopeFade);   // hip crosshair fades out during the transition
    if (curWeapon == W_M134) chA = std::max(chA, 0.75f);   // M134 braced ADS pose: irons no longer line up, keep the crosshair visible
    {   // style / color / size come from the settings (menu.cpp)
        float chDotA = (scopeFade < 0.01f && adsE < 0.5f) ? (0.25f + chA * 0.7f) * (1.0f - adsE * 2.0f) : 0.0f;
        if (curWeapon == W_M134) chDotA = std::max(chDotA, 0.75f);
        hudFxDrawCrosshair(cx, cy, gap, len, chA > 0.03f ? chA : 0.0f, chDotA);     // B19 per-weapon style (hud_fx.cpp)
    }

    // katana chain: the next swing is a slash, a back-slash or the finisher. Fades with the combo window.
    if (curWeapon == W_KATANA && katanaChainT > 0.0f) {
        float a = clampf(katanaChainT / 0.75f, 0.0f, 1.0f);
        const char* label = katanaChain >= 2 ? "FINISHER READY" : (katanaChain == 1 ? "COMBO x2" : "COMBO x1");
        Vec4 col = katanaChain >= 2 ? Vec4(1.0f, 0.86f, 0.42f, a) : Vec4(0.95f, 0.95f, 0.95f, a * 0.85f);
        hud.centered(fontSmall, cx, cy + 40.0f * ui, 0.52f * ui, col, label);
    }

    p7Hud();                // Phase 7 emote wheel / editor line
    drawHudFx(vp);          // hud_fx.cpp: damage numbers, hitmarker, direction arcs, kill feed, banners, wave summary card
    if (wpnMenuOpen && !lens) drawWeaponMenu();     // X quick menu (menu.cpp panel)
    if (!lens) upgDraw();                           // weapon upgrade menu / intermission prompt (upgrade.cpp)

    // wave banner
    if (gameMode!=MODE_EXTRACTION && !pvpHud && bannerTimer > 0.0f && state == ST_PLAY && !wpnMenuOpen && !upg.open) {
        float a = clampf(bannerTimer / 0.8f, 0.0f, 1.0f);
        std::string title, sub;
        if(pvpm.active){title=PVP_MODE_NAMES[clampInt(pvpm.mode,0,PVP_COUNT-1)];sub=PVP_MODE_DESC[clampInt(pvpm.mode,0,PVP_COUNT-1)];}
        else if (gameMode == MODE_PRACTICE) {
            title = "PRACTICE";
            sub = "FREE ROAM - UNLIMITED RESERVE AMMO - RELOAD TO PRACTICE";
        } else if (gameMode == MODE_DEATHMATCH) {
            title = waveClear ? "MATCH OVER" : "DEATHMATCH";
            sub = waveClear ? "STANDING BY" : ("FIRST TO " + num(killGoal) + " KILLS");
        } else {
            title = waveClear ? (gameMode == MODE_ZOMBIE ? "ROUND CLEARED" : "SECTOR CLEARED") : ((gameMode == MODE_ZOMBIE ? "ROUND " : "WAVE ") + num(wave));
            sub = waveClear ? "REGROUP - NEXT WAVE INBOUND" : "HOSTILES INBOUND";
        }
        const HudRect& BN = HL[HE_BANNER];       // title 58 ui + sub line inside the banner zone (below the compass / status / boss stack)
        float ts = hudFit(0.78f * ui, fontBig.measure(title, 0.78f * ui), BN.w);
        hud.centered(fontBig, BN.cx(), BN.y + 2 * ui, ts, Vec4(0.96f, 0.90f, 0.78f, a), title);
        const float subScale = hudFit(0.55f * ui, fontSmall.measure(sub, 0.55f * ui), BN.w);
        const float drop = (g_hudTextScale - 1.0f) * 34 * ui;   // larger text: keep the subtitle under the title
        hud.centered(fontSmall, BN.cx(), BN.y + 64 * ui + drop, subScale, Vec4(0.95f, 0.62f, 0.24f, a), sub);
        const float rule = clampf((BN.w - fontSmall.measure(sub, subScale)) * 0.5f - 10 * ui, 0.0f, 150 * ui);   // never strike through the subtitle
        hud.rect(BN.x, BN.y + 72 * ui + drop, rule, 1.5f, Vec4(0.95f, 0.62f, 0.24f, a * 0.7f));
        hud.rect(BN.r() - rule, BN.y + 72 * ui + drop, rule, 1.5f, Vec4(0.95f, 0.62f, 0.24f, a * 0.7f));
    }

    // ---- BOTTOM CENTRE: help row. Collapsed to a one-word hint; F1 toggles the key list (H is the foregrip key). Shown for the first 22 s.
    if(huntOn()) {
        if(state==ST_PLAY&&!lens){
            const HudRect& HP=HL[HE_HELP];
            const std::string controls=hunt.hunter(pvpLocalId())?
                "WASD MOVE   RMB AIM   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD   1 / 2 WEAPON   E AREA SCAN (6 PER MATCH)   TAB STATUS":
                huntPlayerDisguised(hunt,pvpLocalId())?"WASD MOVE   X HUMAN   MOUSE LOOK   HOLD RMB + MOUSE ROTATE   TAB STATUS":
                "WASD MOVE   X DISGUISE / HUMAN   RMB AIM   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD   Q CLASS ABILITY   E INTERACT   F REVIVE   TAB STATUS";
            const float scale=hudFit(.40f*ui,fontSmall.measure(controls,.40f*ui),HP.w-16*ui);
            hud.rect(HP.x,HP.y,HP.w,HP.h,Vec4(.02f,.03f,.03f,.75f));
            hud.centered(fontSmall,HP.cx(),HP.y+3*ui,scale,C_DIM,controls);
        }
    } else {
        static bool s_helpOpen = false, s_helpPrev = false, s_helpSeen = false;
        bool f1 = keys[VK_F1];
        if (f1 && !s_helpPrev) { s_helpOpen = !s_helpOpen; s_helpSeen = true; }
        s_helpPrev = f1;
        bool intro = !s_helpSeen && wave <= 1 && gameTime < 22.0f;
        if (state == ST_PLAY && !lens && !wpnMenuOpen && !christmasOn()) {
            const HudRect& HP = HL[HE_HELP];
            if (s_helpOpen || intro) {
                std::string t = "WASD MOVE   " + keyName(g_set.key[ACT_SPRINT]) + " SPRINT   " + keyName(g_set.key[ACT_CROUCH]) + " CROUCH   RMB AIM   " +
                                keyName(g_set.key[ACT_RELOAD]) + " RELOAD   " + keyName(g_set.key[ACT_GRENADE]) + " GRENADE   " + keyName(g_set.key[ACT_GRENADE_TYPE]) +
                                " GRENADE TYPE   " + keyName(g_set.key[ACT_KNIFE]) + " MELEE / SPRINT+JUMP+" + keyName(g_set.key[ACT_KNIFE]) + " DROPKICK (HALF STAMINA, KNOCKS DOWN)   " + keyName(g_set.key[ACT_THROWKNIFE]) + " THROW KNIFE   " + keyName(g_set.key[ACT_WEAPON_MENU]) + " WEAPONS   "+keyName(g_set.key[ACT_THERMAL])+" THERMAL   TAB SCORES   F1 HIDE";
                if(deathRaceOn())t="WASD DRIVE   "+keyName(g_set.key[ACT_SPRINT])+" NITRO   "+keyName(g_set.key[ACT_JUMP])+" DRIFT   "+keyName(g_set.key[ACT_VEHICLE_SWAP])+" SWAP   "+keyName(g_set.key[ACT_GRENADE])+" PULSE   "+keyName(g_set.key[ACT_GRENADE_TYPE])+" GUARD   "+keyName(g_set.key[ACT_GRIP])+" HOOK   "+keyName(g_set.key[ACT_VEHICLE_OIL])+" OIL   "+keyName(g_set.key[ACT_KNIFE])+" CAMERA   HOLD "+keyName(g_set.key[ACT_PING])+" LOOK BACK   RMB AIM   "+keyName(g_set.key[ACT_VEHICLE_RESET])+" RECOVER   TAB SCORES";
                if(knifeModeOn())t="WASD MOVE   "+keyName(g_set.key[ACT_SPRINT])+" SPRINT   "+keyName(g_set.key[ACT_CROUCH])+" CROUCH   HOLD "+keyName(g_set.key[ACT_THROWKNIFE])+" AIM / RELEASE TO THROW   WALK OVER BLADES TO RECOVER THEM   TAB SCORES   F1 HIDE";
                if(rocketArenaOn())t="WASD MOVE   "+keyName(g_set.key[ACT_SPRINT])+" SPRINT   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD   AIM DOWN / FIRE TO BLAST JUMP   "+std::string(knockoutOn()?"GOAL +5 / KILL +1":"MOST KILLS WINS")+"   TAB SCORES   F1 HIDE";
                if(pvpEvolutionOn())t="WASD MOVE   "+keyName(g_set.key[ACT_SPRINT])+" SPRINT   RMB AIM / KATANA DASH   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD   "+keyName(g_set.key[ACT_GRENADE])+" GADGET   "+keyName(g_set.key[ACT_GRENADE_TYPE])+(evoDogsOn()?" DOG / DECOY   ":" DRONE / DECOY   ")+keyName(g_set.key[ACT_KNIFE])+" FINAL KATANA   "+keyName(g_set.key[ACT_THERMAL])+" THERMAL   TAB SCORES   F1 HIDE";
                if(infectionOn())t=infectionInfected(pvpLocalId())?
                    "WASD MOVE   LMB CLAW / HOLD TO LUNGE   ESC SETTINGS / INFECTED FORM   TAB SCORES   F1 HIDE":
                    "WASD MOVE   RMB AIM   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD   F FLASHLIGHT   Y EQUIPMENT   G USE   E INTERACT   TAB SCORES   F1 HIDE";
                if(infectionShapeHuman(pvpLocalId()))t="WASD MOVE   "+keyName(g_set.key[ACT_SPRINT])+" SPRINT   "+keyName(g_set.key[ACT_GRENADE])+" REVEAL MONSTER   DECOY CANNOT ATTACK   TAB SCORES   F1 HIDE";
                float sc = hudFit(0.42f * ui, fontSmall.measure(t, 0.42f * ui), HP.w - 16 * ui);
                hud.rect(HP.cx() - fontSmall.measure(t, sc) * 0.5f - 8 * ui, HP.y, fontSmall.measure(t, sc) + 16 * ui, HP.h, Vec4(0.02f, 0.03f, 0.03f, 0.55f));
                hud.centered(fontSmall, HP.cx(), HP.y + 2 * ui, sc, Vec4(0.86f, 0.90f, 0.88f, intro ? clampf((22.0f - gameTime) / 3.0f, 0.0f, 1.0f) : 1.0f), t);
            } else {
                const std::string hint=infectionOn()?"F1 HELP":"F1 HELP / "+keyName(g_set.key[ACT_THERMAL])+" THERMAL";
                hud.centered(fontSmall, HP.cx(), HP.y + 3 * ui, 0.36f * ui, Vec4(0.70f, 0.76f, 0.74f, 0.75f),hint);
            }
        }
    }

    zombieDirectorHud(vp); // after anchored HUD/banners so shared objectives and support modal remain readable
    coopTacticsHud(vp);

    if (gameMode==MODE_EXTRACTION) extractionDrawHud(vp);
    if (gameMode!=MODE_EXTRACTION && !pvpOn() && state == ST_DEAD && prt.camOn) progOverlayDraw();        // Managed PvP owns its concise respawn/waiting card
    else if (gameMode!=MODE_EXTRACTION && !pvpOn() && state == ST_DEAD) {
        hud.rect(0, 0, W, H, Vec4(0.16f, 0.01f, 0.01f, 0.55f));
        hud.centered(fontBig, cx, H * 0.24f, 1.6f, Vec4(0.95f, 0.22f, 0.16f, 1), "K.I.A.");
        hud.centered(fontSmall, cx, H * 0.43f, 0.64f, C_WHITE, (gameMode == MODE_ZOMBIE ? "ROUND " : "WAVE ") + num(wave) + "   SCORE " + num(score));
        hud.centered(fontSmall, cx, H * 0.50f, 0.54f, C_DIM,
                     "KILLS " + num(kills) + "   HEADSHOTS " + num(headshots));
        if (player.deathTimer > RESPAWN_WAIT) {
            float a = 0.55f + 0.45f * std::sin(gameTime * 4.0f);
            hud.centered(fontSmall, cx, H * 0.62f, 0.72f, Vec4(0.98f, 0.78f, 0.32f, a), deathPrompt());
        }
    }

    classRowDraw();   // death / deploy card class row (class_flow.cpp)
    airDrawHud(vp);
    hudDrawKilledBy();hudDrawKillcam();
    palaceDrawHud();castelDrawHud(vp);trainDrawHud(vp);deathRaceHud();huntHud();juggernautHud();rocketRiotHud();knockoutHud();christmasHud();
    if (pvpOn()&&!christmasOn()) { pvpDrawHud();pvpDrawDroneHud(vp); if (pvpm.over) pvpDrawSummary(); }   // PvP strip + end of match card (hud_fx.cpp)
    thermalHint();
    if (keys[VK_TAB] || (hfx.dbg & 2)) drawScoreboard();       // hold Tab: live scoreboard in every mode
    if(net.status()==NET_LOST||net.status()==NET_FAILED) {
        const auto& region=HL[HE_OBJECTIVE];
        hud.rect(region.x,region.y,region.w,region.h,{.08f,.025f,.015f,.96f});
        const std::string text=net.status()==NET_LOST?"RECONNECTING / BODY STILL IN MATCH / ESC MENU":"CONNECTION ENDED / ESC TO LEAVE";
        const float scale=hudFit(.4f*ui,fontSmall.measure(text,.4f*ui),region.w-14*ui);
        hud.centered(fontSmall,cx,region.y+5*ui,scale,{1,.8f,.4f,1},text);
        if(net.status()==NET_FAILED&&!net.statusText().empty()) {
            const std::string reason=net.statusText();
            const float detailScale=hudFit(.32f*ui,fontSmall.measure(reason,.32f*ui),region.w-14*ui);
            hud.centered(fontSmall,cx,region.y+23*ui,detailScale,{.95f,.9f,.84f,1},reason);
        }
    }
}
