#include "game.h"
#include "models.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <algorithm>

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

void Game::render() {
    sceneShader.use();
    sceneShader.set1i("uOperatorSurface", 0);
    bool usePost = postEnabled && post.enabled;

    // ---- shadow pass (renders into its own target)
    static int dbg = -1;   // MW4_DBG bits for profiling: 4 = skip shadow pass, 8 = skip level, 16 = skip enemies
    if (dbg < 0) { const char* d = getenv("MW4_DBG"); dbg = d ? atoi(d) : 0; }
    shadow.begin();
    if (!(dbg & 4) && !noSun) drawShadowCasters();       // indoor maps have no sun: nothing to shadow
    shadow.end(width, height);

    if (usePost) {
        int rw = std::max(320, (int)(width * renderScale + 0.5f));
        int rh = std::max(180, (int)(height * renderScale + 0.5f));
        post.outW = width;
        post.outH = height;
        post.quality = gfxQuality;
        if (post.w != rw || post.h != rh) post.resize(rw, rh);
        post.begin();
    } else {
        glViewport(0, 0, width, height);
    }
    glClearColor(fogColor.x, fogColor.y, fogColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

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
        camPos = cameraPos();
        fwd = cameraForward();
        proj = Mat4::perspective(deg2rad(fovNow), (float)width / height, 0.045f, 400.0f);
    }
    Vec3 camUp(0, 1, 0);
    if (state != ST_MENU && !freecam && std::fabs(player.camRoll) > 1e-5f) {      // subtle strafe roll
        Vec3 rr = normalize(cross(fwd, Vec3(0, 1, 0)));
        camUp = normalize(Vec3(0, 1, 0) * std::cos(player.camRoll) + rr * std::sin(player.camRoll));
    }
    view = Mat4::lookAt(camPos, camPos + fwd, camUp);
    Mat4 vp = proj * view;

    // ---- world (sky is drawn last, only where nothing covers it: saves a full-screen cloud shader)
    updatePointLights();
    if (!(dbg & 8)) drawScene(vp, view, camPos);
    if (!(dbg & 16)) drawEnemies(vp, false);
    drawSky(fwd);

    Vec3 right = cameraRight();
    Vec3 up = normalize(cross(right, fwd));
    if (state == ST_MENU) {
        right = normalize(cross(fwd, Vec3(0, 1, 0)));
        up = normalize(cross(right, fwd));
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!(dbg & 128)) {
        fx.camPos = camPos;
        static int fxTime = -1;      // MW4_FXTIME=1: log the cost of the decal + particle pass (glFinish-bracketed, so it is GPU+CPU wall time)
        if (fxTime < 0) fxTime = getenv("MW4_FXTIME") ? 1 : 0;
        LARGE_INTEGER t0, t1;
        if (fxTime) { glFinish(); QueryPerformanceCounter(&t0); }
        fx.drawDecals(vp, texHole.id);
        fx.draw(vp, right, up, texSoft.id, texMuzzle.id, texFlash.id, texWhite.id);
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

    // ---- viewmodel
    if ((state == ST_PLAY || state == ST_PAUSE) && !(dbg & 32)) drawViewmodel(proj);

    if (usePost) {
        post.quality = gfxQuality;
        post.bloomAmt = gfxBloom;
        post.end(Vec4(1.0f, 1.0f, 1.0f, 1.0f - lowHealthDesat()), Vec3(0.02f, 0.02f, 0.03f), gfxVignette, gameTime, gfxExposure);   // grade.w = saturation weight (low-health desaturation)
        glViewport(0, 0, width, height);
        glEnable(GL_DEPTH_TEST);
    }

    // ---- hud
    if (!(dbg & 64)) {
        hud.begin(width, height);
        hud.userScale = g_set.hudScale; hud.userAlpha = g_set.hudOpacity;   // I6
        drawHUD(vp);
        drawBossBar();           // enemy_types.cpp: boss health bar + active power-up timers
        hud.flush(); hud.userScale = 1.0f; hud.userAlpha = 1.0f;
        drawFps();               // menu.cpp: optional FPS counter (settings)
        hud.end();
    }
}

void Game::drawSky(const Vec3& fwd) {
    Vec3 right = normalize(cross(fwd, Vec3(0, 1, 0)));
    Vec3 up = normalize(cross(right, fwd));
    float tanHalf = std::tan(deg2rad(fovNow) * 0.5f);
    if (state == ST_MENU) tanHalf = std::tan(deg2rad(62.0f) * 0.5f);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    skyShader.use();
    skyShader.set3f("uCamRight", right);
    skyShader.set3f("uCamUp", up);
    skyShader.set3f("uCamForward", fwd);
    skyShader.set1f("uTanHalfFov", tanHalf);
    skyShader.set1f("uAspect", (float)width / height);
    skyShader.set1f("uTime", gameTime);
    skyShader.set3f("uSunDir", sunDir);
    skyShader.set1i("uTonemap", postEnabled ? 0 : 1);
    skyShader.set1f("uNight", skyNight);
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
    Mat4 id;
    for (int i = 0; i < MAT_COUNT; i++) {
        if (!levelMeshes[i].indexCount) continue;
        shadowShader.setMat4("uModel", id);
        levelMeshes[i].draw();
    }
    for (auto& e : enemies) {
        drawEnemyParts(e, [&](const Mat4& m, int mat) {
            shadowShader.setMat4("uModel", m);
            if (mat == ENEMY_FLASH_ID || enemyMeshSlot(mat) == SL_GEAR || enemyMeshSlot(mat) == SL_GLOVE || enemyMeshSlot(mat) == SL_METAL) return;   // cheap shadows
            enemyDrawMesh(mat);
        });
    }
}

void Game::drawScene(const Mat4& vp, const Mat4& view, const Vec3& camPos) {
    (void)view;
    sceneShader.use();
    sceneShader.setMat4("uVP", vp);
    sceneShader.setMat4("uModel", Mat4());
    sceneShader.set1i("uTex", 0);
    sceneShader.set3f("uLightDir", sunDir);
    sceneShader.set3f("uLightColor", sunColor);
    sceneShader.set3f("uAmbient", ambient);
    sceneShader.set3f("uViewPos", camPos);
    sceneShader.set3f("uFogColor", fogColor);
    sceneShader.set1f("uFogDensity", fogDensity);
    sceneShader.setMat4("uShadowVP", shadowVP);
    sceneShader.set1i("uShadowOn", (shadow.tex && !noSun) ? 1 : 0);
    sceneShader.set1f("uEmissive", 0.0f);
    {   // dark maps: nearest lamps / muzzle flashes as real point lights (pointLimit = 0 on the day maps: unchanged), plus the flashlight cone
        int pc = std::min(pointCount, pointLimit);
        sceneShader.set1i("uPointCount", pc);
        if (pc > 0) {
            glUniform4fv(sceneShader.u("uPointPos"), pc, pointPos);
            glUniform3fv(sceneShader.u("uPointColor"), pc, pointColor);
        }
        if (flashLevel > 0.01f && state != ST_MENU) {
            Vec3 f = cameraForward(), r = cameraRight(), u = cross(r, f);
            sceneShader.set3f("uSpotPos", camPos + r * 0.16f - u * 0.14f + f * 0.25f);
            sceneShader.set3f("uSpotDir", f);
            sceneShader.set1f("uSpotI", flashLevel);
        } else {
            sceneShader.set1f("uSpotI", 0.0f);
        }
    }
    sceneShader.set1i("uShadowTaps", gfxQuality >= 2 ? 8 : (gfxQuality == 1 ? 4 : 1));
    sceneShader.set1i("uTonemap", postEnabled ? 0 : 1);
    sceneShader.set1i("uFaceMask", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadow.tex);
    sceneShader.set1i("uShadowMap", 1);
    glActiveTexture(GL_TEXTURE2);
    sceneShader.set1i("uNormalMap", 2);
    glActiveTexture(GL_TEXTURE3);
    sceneShader.set1i("uRoughMap", 3);
    glActiveTexture(GL_TEXTURE0);

    // depth pre-pass: the expensive fragment shader then runs once per visible pixel instead of once per overlapping surface
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    shadowShader.use();
    shadowShader.setMat4("uVP", vp);
    shadowShader.setMat4("uModel", Mat4());
    for (int i = 0; i < MAT_COUNT; i++) {
        if (levelMeshes[i].indexCount) levelMeshes[i].draw();
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    sceneShader.use();
    glDepthFunc(GL_LEQUAL);

    static const float specs[MAT_COUNT] = {0.02f, 0.10f, 0.03f, 0.46f, 0.02f, 0.01f, 0.34f};
    static const float roughness[MAT_COUNT] = {0.94f, 0.90f, 0.92f, 0.44f, 0.88f, 0.96f, 0.72f};
    for (int i = 0; i < MAT_COUNT; i++) {
        if (!levelMeshes[i].indexCount) continue;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, matMaps[i].albedo.id);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, matMaps[i].normal.id);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, matMaps[i].rough.id);
        glActiveTexture(GL_TEXTURE0);
        sceneShader.set1i("uUseTex", 1);
        int hasMaps = (i != MAT_WHITE) && matMaps[i].normal.id && matMaps[i].rough.id;
        sceneShader.set1i("uUseNormal", hasMaps ? 1 : 0);
        sceneShader.set1i("uUseRough", hasMaps ? 1 : 0);
        sceneShader.set1f("uDetail", hasMaps ? 0.6f : 0.0f);
        sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
        sceneShader.set1f("uSpecular", specs[i]);
        sceneShader.set1f("uRoughness", roughness[i]);
        sceneShader.setMat4("uModel", Mat4());
        levelMeshes[i].draw();
    }

    glDepthFunc(GL_LESS);
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uDetail", 0.0f);
    sceneShader.set1f("uSpecular", 0.02f);
    sceneShader.set1f("uRoughness", 0.88f);

    auto drawCube = [&](const Vec3& c, const Vec3& s, const Vec3& col, float ry = 0.0f) {
        Mat4 m = Mat4::translation(c) * Mat4::rotationY(ry) * Mat4::scaling(s);
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };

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

    for (auto& g : grenadesList) {
        Mat4 m = Mat4::translation(g.pos) * (g.impact ? Mat4::scaling(Vec3(0.055f, 0.055f, 0.10f)) : Mat4::scaling(Vec3(0.11f, 0.13f, 0.11f)));
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", Vec3(0.20f, 0.24f, 0.16f));
        sphereMesh.draw();
    }

    if (!casings.empty()) {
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
    for (auto& l : lamps) {
        Mat4 m = Mat4::translation(l.pos) * Mat4::scaling(Vec3(0.22f, 0.13f, 0.22f));
        sceneShader.setMat4("uModel", m);
        sceneShader.set3f("uBaseColor", Vec3(2.7f, 2.05f, 1.15f));
        cubeMesh.draw();
    }

    // fake lights: additive pools / cones / halos / beams built by the level (night and indoor maps), unlit, no depth writes
    if (glowMesh.indexCount) {
        sceneShader.set1f("uEmissive", 1.0f);
        sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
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
    if (shadowPass) return;
    sceneShader.use();
    sceneShader.setMat4("uVP", vp);
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uDetail", 0.0f);

    // (enemy animation state is advanced in updateEnemies - logic tick, so stride follows real distance travelled)
    for (auto& e : enemies) {
        EnemyLook look = enemyLookForEnemy(e);       // soldier type colours / special zombie skins (models.cpp)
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
        }
        if (!e.alive) look.col[SL_ACCENT] = look.col[SL_ACCENT] * 0.12f;                 // lights go out
        else if (e.tele > 0.0f || e.swell > 0.0f) {                                       // telegraphs: markings flare (boss wind-up, sniper laser, exploder swell)
            float pulse = 0.5f + 0.5f * std::sin(gameTime * (e.swell > 0.0f ? 26.0f : 34.0f));
            look.col[SL_ACCENT] = look.col[SL_ACCENT] * (1.0f + 1.6f * std::max(e.tele, e.swell) * (0.5f + pulse));
        }
        float flash = e.hitFlash > 0.0f ? clampf(e.hitFlash / 0.12f, 0.0f, 1.0f) * 0.75f : 0.0f;
        bool dead = !e.alive;
        drawEnemyParts(e, [&](const Mat4& m, int id) {
            sceneShader.setMat4("uModel", m);
            if (id == ENEMY_FLASH_ID) {
                sceneShader.set3f("uBaseColor", Vec3(4.0f, 2.8f, 1.2f));
                sphereMesh.draw();
                return;
            }
            int slot = enemyMeshSlot(id);
            // procedural skin grain / cloth weave: operators keep their existing slots, NPCs get the same subtle
            // material break-up on skin and on the uniform / vest cloth (gear and metal stay flat-shaded)
            int surf = 0;
            if (slot == SL_SKIN) surf = 1;
            else if (slot == SL_UNI || slot == SL_UNI2 || slot == SL_VEST) surf = 2;
            if (e.operatorId >= 0 && slot != SL_ACCENT && slot != SL_SKIN) surf = 2;
            sceneShader.set1i("uOperatorSurface", surf);
            if (e.zombie && (slot == SL_GUN || slot == SL_METAL || slot == SL_HELM)) return;   // no weapons or helmets on the dead

            EnemySurface surface = enemySurfaceForSlot(slot);
            sceneShader.set1f("uRoughness", surface.roughness);
            sceneShader.set1f("uSpecular", surface.specular);

            Vec3 col = look.col[slot];
            if (dead) col = col * 0.72f;
            if (flash > 0.0f && slot != SL_METAL && slot != SL_GUN) col = lerp(col, Vec3(0.95f, 0.22f, 0.16f), flash);
            sceneShader.set3f("uBaseColor", col);
            enemyDrawMesh(id);
        });
    }

    sceneShader.set1i("uOperatorSurface", 0);
    drawNetPlayers();
    sceneShader.set1f("uRoughness", 0.88f);
    sceneShader.set1f("uSpecular", 0.02f);
    drawSpecialsWorld();       // enemy_types.cpp: sniper lasers, acid globs / pools, rockets, power-up pickups

    if (faceSheetOk) {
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
            if (e.operatorId >= 0) continue;
            int fid = clampInt(e.faceId, 0, FACE_COUNT - 1);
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
    if (state == ST_PAUSE) {
        drawPause();
        if (keys[VK_TAB]) drawScoreboard();
        return;
    }

    // damage flash and low health edges
    if (player.damageFlash > 0.001f) {
        hud.rect(0, 0, W, H, Vec4(0.55f, 0.04f, 0.02f, player.damageFlash * 0.30f));
    }
    drawLowHealthFx();      // hud_fx.cpp: pulsing red vignette (heartbeat), pickup flashes

    drawAdsOverlay();       // viewmodel.cpp: ADS vignette, red dot, scope mask + reticle
    // through a scope lens the peripheral HUD (compass, minimap, vitals, ammo, slot bar, score) is hidden: it would sit on the black surround
    const bool lens = scopeFade > 0.5f;
    if (!lens) {
        drawCompass();
        drawMinimap();
    }

    if (net.active()) {
        for (auto& p : net.players()) {
            if (p.local) continue;
            float sx = 0, sy = 0;
            bool vis = false;
            projectToScreen(vp, Vec3(p.rx, 2.02f, p.rz), sx, sy, vis);
            if (!vis) continue;
            bool mate = p.team == net.myTeam();
            Vec4 tag = mate ? Vec4(0.55f, 0.85f, 1.0f, 0.95f) : Vec4(1.0f, 0.55f, 0.42f, 0.95f);
            hud.centered(fontSmall, sx, sy, 0.40f, tag, p.name);
            float hf = clampf(p.health / 100.0f, 0.0f, 1.0f);
            hud.rect(sx - 26, sy + 19, 52, 4, Vec4(0, 0, 0, 0.6f));
            hud.rect(sx - 26, sy + 19, 52 * hf, 4, hf > 0.5f ? Vec4(0.4f, 0.9f, 0.5f, 1) : Vec4(0.95f, 0.4f, 0.25f, 1));
        }
    }

    // score block
    float sx = 28, sy = 226;
    if (!lens) {
    hud.rect(sx, sy, 190, 86, C_PANEL);
    hud.text(fontSmall, sx + 10, sy + 4, 0.55f, C_DIM, "SCORE");
    hud.text(fontBig, sx + 10, sy + 18, 0.48f, C_WHITE, num(score));
    hud.text(fontSmall, sx + 10, sy + 56, 0.46f, C_DIM, "KILLS " + num(kills) + "   HS " + num(headshots));

    // match settings readout
    {
        std::string info = std::string(MODE_NAMES[(int)gameMode]) + "   " + mapDisplayName((int)mapIndex) +
                           "   " + DIFF_NAMES[(int)difficulty];
        if (!hostilesEnabled) info += "   NO HOSTILES";
        hud.text(fontSmall, sx, sy + 94, 0.44f, Vec4(0.62f, 0.66f, 0.62f, 0.9f), info);
        if (gameMode == MODE_DEATHMATCH) {
            hud.text(fontSmall, sx, sy + 112, 0.44f, C_ACCENT,
                     "TARGET " + num(kills) + "/" + num(killGoal));
        }
    }

    // wave
    hud.text(fontSmall, sx + 120, sy + 4, 0.55f, C_DIM, gameMode == MODE_ZOMBIE ? "ROUND" : "WAVE");
    hud.text(fontBig, sx + 120, sy + 18, 0.48f, C_ACCENT, num(wave));

    // health
    float hbw = 230.0f;
    float hx = 38.0f, hy = H - 74.0f;
    hud.text(fontSmall, hx, hy - 20, 0.52f, C_DIM, "VITALS");
    hud.rect(hx - 2, hy - 2, hbw + 4, 16, Vec4(0, 0, 0, 0.55f));
    float hr = clampf(player.health / 100.0f, 0.0f, 1.0f);
    Vec4 hc = hr > 0.6f ? Vec4(0.42f, 0.86f, 0.52f, 1) : (hr > 0.3f ? Vec4(0.95f, 0.72f, 0.20f, 1) : Vec4(0.95f, 0.22f, 0.16f, 1));
    hud.rect(hx, hy, hbw * hr, 12, hc);
    for (int i = 0; i < 8; i++) hud.rect(hx + hbw * (i / 8.0f), hy, 1.5f, 12, Vec4(0, 0, 0, 0.45f));
    hud.text(fontBig, hx + hbw + 16, hy - 16, 0.52f, hr > 0.3f ? C_WHITE : C_RED, num((int)std::ceil(player.health)));

    // stamina
    hud.rect(hx, hy + 16, hbw, 4, Vec4(0, 0, 0, 0.45f));
    hud.rect(hx, hy + 16, hbw * player.stamina, 4, Vec4(0.55f, 0.72f, 0.88f, 0.75f));

    // armor (vest): bar under the health bar, only while a vest is worn
    if (player.armor > 0.5f) {
        float ar = clampf(player.armor / ARMOR_MAX, 0.0f, 1.0f);
        float ay0 = hy + 24.0f;
        hud.rect(hx - 2, ay0 - 2, hbw + 4, 12, Vec4(0, 0, 0, 0.55f));
        hud.rect(hx, ay0, hbw * ar, 8, Vec4(0.38f, 0.66f, 1.0f, 0.95f));
        for (int i = 0; i < 8; i++) hud.rect(hx + hbw * (i / 8.0f), ay0, 1.5f, 8, Vec4(0, 0, 0, 0.45f));
        hud.text(fontSmall, hx + hbw + 16, ay0 - 8, 0.46f, Vec4(0.55f, 0.76f, 1.0f, 1), "ARMOR " + num((int)std::ceil(player.armor)));
    }

    }   // !lens (score / vitals)

    // weapon / ammo
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];
    float ax = W - 44.0f, ay = H - 112.0f;
    if (lens) {}
    else if (def.kind == 1) {
        hud.text(fontBig, ax - fontBig.measure("MELEE", 0.78f), ay, 0.78f, C_WHITE, "MELEE");
        hud.text(fontSmall, ax - fontSmall.measure("UNLIMITED", 0.62f), ay + 30, 0.62f, C_DIM, "UNLIMITED");
    } else {
        std::string mags = num(w.mag);
        std::string rest = " / " + num(w.reserve);
        float mw = fontBig.measure(mags, 0.78f);
        float rw = fontSmall.measure(rest, 0.72f);
        float total = mw + rw;
        float axx = ax - total;
        Vec4 magCol = gunsUpgraded ? Vec4(1.0f, 0.84f, 0.32f, 1.0f) : C_WHITE;                                         // upgraded guns: gold ammo count
        if (w.mag == 0) magCol = Vec4(C_RED.x, C_RED.y, C_RED.z, std::fmod(gameTime, 0.7f) < 0.4f ? 1.0f : 0.35f);       // empty: red, blinking
        else if (def.magSize > 1 && w.mag < def.magSize * 0.25f) {                                                     // under 25%: amber -> red pulse
            float pulse = 0.5f + 0.5f * std::sin(lowAmmoPulse * 7.5f);
            magCol = Vec4(lerpf(1.0f, C_RED.x, pulse), lerpf(0.72f, C_RED.y, pulse), lerpf(0.18f, C_RED.z, pulse), 1.0f);
            hud.rect(axx - 12.0f, ay - 6.0f, total + 22.0f, 56.0f, Vec4(1.0f, 0.45f, 0.10f, 0.05f + 0.13f * pulse));
        }
        hud.text(fontBig, axx, ay, 0.78f, magCol, mags);
        hud.text(fontSmall, axx + mw + 6, ay + 30, 0.72f, C_DIM, rest);
        if (w.mag == 0 && w.reserve == 0)
            hud.text(fontSmall, ax - fontSmall.measure("OUT OF AMMO - FIND SUPPLIES", 0.46f), ay - 44, 0.46f, C_RED, "OUT OF AMMO - FIND SUPPLIES");
    }
    if (!lens) {
        hud.text(fontSmall, ax - fontSmall.measure(def.name, 0.55f), ay - 24, 0.55f, gunsUpgraded ? Vec4(1.0f, 0.84f, 0.32f, 1.0f) : C_DIM, def.name);
        if (gunsUpgraded && def.kind != 1) {        // persistent reminder that the 7500-score upgrade is active
            const char* badge = "UPGRADED  +40% DAMAGE";
            float pulse = 0.75f + 0.25f * std::sin(gameTime * 3.0f);
            hud.text(fontSmall, ax - fontSmall.measure(badge, 0.42f), ay - 44, 0.42f, Vec4(1.0f, 0.84f * pulse, 0.32f * pulse, 1.0f), badge);
        }
        {   // attachment tags under the gun name: optic / suppressor / grip (only what is mounted)
            std::string at;
            static const char* ON[OPT_COUNT] = {"IRON", "RED DOT", "ACOG", "SCOPE"};
            if (def.kind == 0 && weaponOpticMask(curWeapon)) at += std::string(ON[opticNow()]);
            if (w.suppressor && weaponCanSuppress(curWeapon)) at += at.empty() ? "SUPP" : "  SUPP";
            if (w.grip && weaponCanGrip(curWeapon)) at += at.empty() ? "GRIP" : "  GRIP";
            if (!at.empty()) hud.text(fontSmall, ax - fontSmall.measure(def.name, 0.55f) - fontSmall.measure(at, 0.40f) - 18.0f, ay - 22, 0.40f, Vec4(0.55f, 0.80f, 0.95f, 0.85f), at);
        }
        hud.centered(fontSmall, ax - 44, ay + 62, 0.50f, C_DIM, std::string(grenadeName(grenadeType)) + " [" + keyName(g_set.key[ACT_GRENADE_TYPE]) + "]");   // B10: selected type
        for (int i = 0; i < 3; i++) {
            Vec4 gc = i < grenadeCount(grenadeType) ? Vec4(0.62f, 0.75f, 0.55f, 1) : Vec4(0.2f, 0.22f, 0.2f, 0.7f);
            hud.rect(ax - 78 + i * 22, ay + 80, 10, 18, gc);
            hud.rect(ax - 80 + i * 22, ay + 78, 14, 5, gc);
        }
    }

    if (!lens) {
        // slot bar: the equipped slot is bright, with a 0.6 s flash after any switch
        std::string parts[WEAPON_COUNT + 1];
        float totalW = 0.0f;
        for (int i = 0; i < WEAPON_COUNT; i++) {
            parts[i] = std::string("[") + (i < 9 ? char('1' + i) : '0') + "] " + WEAPON_SHORT[i] + "  ";
            totalW += fontSmall.measure(parts[i], 0.48f);
        }
        parts[WEAPON_COUNT] = std::string("[G] ") + grenadeName(grenadeType) + "   [" + keyName(g_set.key[ACT_WEAPON_MENU]) + "] MENU";
        totalW += fontSmall.measure(parts[WEAPON_COUNT], 0.48f);
        float sxp = W - 44 - totalW;
        float fl = clampf(wpnSlotFlash / 0.6f, 0.0f, 1.0f);
        for (int i = 0; i <= WEAPON_COUNT; i++) {
            Vec4 c = C_DIM;
            if (i == curWeapon) {
                c = Vec4(lerpf(0.98f, 1.0f, fl), lerpf(0.74f, 0.95f, fl), lerpf(0.30f, 0.70f, fl), 1.0f);
                float mw = fontSmall.measure(parts[i], 0.48f);
                hud.rect(sxp - 4.0f, H - 171.0f, mw, 22.0f, Vec4(0.95f, 0.62f, 0.24f, 0.12f + 0.30f * fl));
            }
            hud.text(fontSmall, sxp, H - 168, 0.48f, c, parts[i]);
            sxp += fontSmall.measure(parts[i], 0.48f);
        }
    }
    (void)def;

    if (w.reloading && scopeFade < 0.5f) {
        hud.centered(fontSmall, cx, cy + 74.0f, 0.55f, Vec4(0.98f, 0.72f, 0.24f, 0.9f), "RELOADING");
    } else if (!w.reloading && def.kind != 1 && def.magSize > 1 && w.mag < def.magSize * 0.25f && scopeFade < 0.5f && state == ST_PLAY) {
        bool empty = w.mag == 0;
        float blink = empty ? (std::fmod(gameTime, 0.7f) < 0.4f ? 1.0f : 0.3f) : 0.9f;
        if (w.reserve > 0)
            hud.centered(fontSmall, cx, cy + 74.0f, 0.55f, empty ? Vec4(C_RED.x, C_RED.y, C_RED.z, blink) : Vec4(1.0f, 0.72f, 0.18f, blink),
                         std::string(empty ? "RELOAD  [" : "LOW AMMO  -  RELOAD  [") + keyName(g_set.key[ACT_RELOAD]) + "]");
        else if (!empty)
            hud.centered(fontSmall, cx, cy + 74.0f, 0.55f, Vec4(1.0f, 0.72f, 0.18f, blink), "LOW AMMO");
    }
    if (w.reloading && !lens) {
        float p = 1.0f - w.reloadTimer / (w.rl.total > 0.0f ? w.rl.total : def.reloadTime);
        hud.rect(W - 244, H - 52, 200, 7, Vec4(0, 0, 0, 0.6f));
        hud.rect(W - 244, H - 52, 200 * clampf(p, 0, 1), 7, C_ACCENT);
        hud.text(fontSmall, W - 244, H - 82, 0.50f, C_ACCENT, "RELOADING");
    }

    // crosshair
    float spread = lerpf(deg2rad(1.85f), deg2rad(0.16f), adsT);
    float hsp = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    spread *= 1.0f + hsp * 0.025f;
    if (player.bobAmt > 0.01f) spread *= 1.0f + player.bobAmt * 0.25f;
    float gap = 5.0f + rad2deg(spread) * 16.0f + hsp * 0.9f;
    float len = 9.0f;
    float adsE = adsCurve(adsT);
    float chA = 0.92f * (1.0f - adsCurve(adsE / 0.55f)) * (1.0f - scopeFade);   // hip crosshair fades out during the transition
    if (curWeapon == 2) chA = std::max(chA, 0.75f);   // M134 braced ADS pose: irons no longer line up, keep the crosshair visible
    {   // style / color / size come from the settings (menu.cpp)
        float chDotA = (scopeFade < 0.01f && adsE < 0.5f) ? (0.25f + chA * 0.7f) * (1.0f - adsE * 2.0f) : 0.0f;
        if (curWeapon == 2) chDotA = std::max(chDotA, 0.75f);
        hudFxDrawCrosshair(cx, cy, gap, len, chA > 0.03f ? chA : 0.0f, chDotA);     // B19 per-weapon style (hud_fx.cpp)
    }

    // katana chain: the next swing is a slash, a back-slash or the finisher. Fades with the combo window.
    if (curWeapon == 4 && katanaChainT > 0.0f) {
        float a = clampf(katanaChainT / 0.75f, 0.0f, 1.0f);
        const char* label = katanaChain >= 2 ? "FINISHER READY" : (katanaChain == 1 ? "COMBO x2" : "COMBO x1");
        Vec4 col = katanaChain >= 2 ? Vec4(1.0f, 0.86f, 0.42f, a) : Vec4(0.95f, 0.95f, 0.95f, a * 0.85f);
        hud.centered(fontSmall, cx, cy + 44, 0.52f, col, label);
    }

    drawHudFx(vp);          // hud_fx.cpp: damage numbers, hitmarker, direction arcs, kill feed, banners, wave summary card
    if (wpnMenuOpen && !lens) drawWeaponMenu();     // X quick menu (menu.cpp panel)

    // wave banner
    if (bannerTimer > 0.0f && state == ST_PLAY) {
        float a = clampf(bannerTimer / 0.8f, 0.0f, 1.0f);
        std::string title, sub;
        if (gameMode == MODE_PRACTICE) {
            title = "PRACTICE";
            sub = hostilesEnabled ? "FREE ROAM - HOSTILES ENABLED" : "FREE ROAM - NO HOSTILES";
        } else if (gameMode == MODE_DEATHMATCH) {
            title = waveClear ? "MATCH OVER" : "DEATHMATCH";
            sub = waveClear ? "STANDING BY" : ("FIRST TO " + num(killGoal) + " KILLS");
        } else {
            title = waveClear ? (gameMode == MODE_ZOMBIE ? "ROUND CLEARED" : "SECTOR CLEARED") : ((gameMode == MODE_ZOMBIE ? "ROUND " : "WAVE ") + num(wave));
            sub = waveClear ? "REGROUP - NEXT WAVE INBOUND" : "HOSTILES INBOUND";
        }
        hud.centered(fontBig, cx, 156, 1.05f, Vec4(0.96f, 0.90f, 0.78f, a), title);
        hud.centered(fontSmall, cx, 240, 0.62f, Vec4(0.95f, 0.62f, 0.24f, a), sub);
        hud.rect(cx - 180, 238, 150, 1.5f, Vec4(0.95f, 0.62f, 0.24f, a * 0.7f));
        hud.rect(cx + 30, 238, 150, 1.5f, Vec4(0.95f, 0.62f, 0.24f, a * 0.7f));
    }

    // hint line
    if (wave <= 1 && gameTime < 22.0f && state == ST_PLAY) {
        float a = clampf((22.0f - gameTime) / 3.0f, 0.0f, 0.7f);
        hud.centered(fontSmall, cx, H - 30, 0.44f, Vec4(0.75f, 0.80f, 0.78f, a),
                     "WASD MOVE   SHIFT SPRINT   CTRL CROUCH   RMB AIM   R RELOAD   G FRAG   V KNIFE   ESC PAUSE");
    }

    if (state == ST_PAUSE) {
        hud.rect(0, 0, W, H, Vec4(0.01f, 0.02f, 0.02f, 0.72f));
        hud.centered(fontBig, cx, H * 0.30f, 1.35f, C_WHITE, "PAUSED");
        hud.centered(fontSmall, cx, H * 0.47f, 0.70f, C_ACCENT, "CLICK TO RESUME");
        hud.centered(fontSmall, cx, H * 0.55f, 0.50f, C_DIM, "ESC RESUME    F11 FULLSCREEN");
        hud.centered(fontSmall, cx, H * 0.63f, 0.44f, C_DIM, "WASD MOVE   SHIFT SPRINT   RMB AIM   R RELOAD   G FRAG   V KNIFE");
    }

    if (state == ST_DEAD) {
        hud.rect(0, 0, W, H, Vec4(0.16f, 0.01f, 0.01f, 0.55f));
        hud.centered(fontBig, cx, H * 0.24f, 1.6f, Vec4(0.95f, 0.22f, 0.16f, 1), "K.I.A.");
        hud.centered(fontSmall, cx, H * 0.43f, 0.64f, C_WHITE, (gameMode == MODE_ZOMBIE ? "ROUND " : "WAVE ") + num(wave) + "   SCORE " + num(score));
        hud.centered(fontSmall, cx, H * 0.50f, 0.54f, C_DIM,
                     "KILLS " + num(kills) + "   HEADSHOTS " + num(headshots));
        if (player.deathTimer > 1.3f) {
            float a = 0.55f + 0.45f * std::sin(gameTime * 4.0f);
            hud.centered(fontSmall, cx, H * 0.62f, 0.72f, Vec4(0.98f, 0.78f, 0.32f, a), "CLICK TO REDEPLOY");
        }
    }

    if (pvpOn()) { pvpDrawHud(); if (pvpm.over) pvpDrawSummary(); }   // PvP strip + end of match card (hud_fx.cpp)
    if (keys[VK_TAB] || (hfx.dbg & 2)) drawScoreboard();       // hold Tab: live scoreboard in every mode
}

void Game::drawCompass() {
    float W = (float)width;
    float cx = W * 0.5f;
    float y = 22.0f;
    float w = 430.0f, h = 30.0f;
    hud.rect(cx - w * 0.5f, y, w, h, Vec4(0.02f, 0.03f, 0.03f, 0.48f));
    hud.rect(cx - w * 0.5f, y + h - 1, w, 1, Vec4(0.95f, 0.62f, 0.24f, 0.55f));
    hud.rect(cx - 1, y + 2, 2, h - 4, Vec4(0.98f, 0.78f, 0.34f, 0.9f));

    float heading = std::fmod(rad2deg(-player.yaw) + 720.0f, 360.0f);
    const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    for (int d = -70; d <= 70; d += 5) {
        float deg = std::fmod(heading + d + 720.0f, 360.0f);
        float px = cx + d * 2.7f;
        bool major = ((int)std::round(deg) % 45) == 0;
        float tickH = major ? 8.0f : 4.0f;
        hud.rect(px - 0.75f, y + h - 3 - tickH, 1.5f, tickH, major ? Vec4(0.95f, 0.92f, 0.82f, 0.85f) : Vec4(0.6f, 0.64f, 0.6f, 0.65f));
        int idx = (int)std::round(deg / 45.0f) % 8;
        if (major && std::fabs(d) < 65) {
            Vec4 tc = (idx == 0) ? C_ACCENT : C_WHITE;
            hud.centered(fontSmall, px, y + 3, 0.48f, tc, names[idx]);
        }
    }

    Vec3 fwd = cameraForward(false);
    Vec3 right = cameraRight();
    Vec3 cp = cameraPos();
    for (auto& e : enemies) {
        if (!e.alive) continue;
        Vec3 to = e.pos + Vec3(0, 1.2f, 0) - cp;
        if (length2(to) > 70.0f * 70.0f) continue;
        float ang = rad2deg(std::atan2(dot(to, right), dot(to, fwd)));
        if (std::fabs(ang) > 70.0f) continue;
        float px = cx + ang * 2.7f;
        hud.rect(px - 2.0f, y + h - 12.0f, 4.0f, 4.0f, Vec4(0.95f, 0.2f, 0.12f, 0.95f));
    }

    char buf[32];
    sprintf(buf, "%03d", (int)std::round(heading) % 360);
    hud.text(fontSmall, cx - w * 0.5f - 48, y + 2, 0.46f, C_DIM, buf);
}

void Game::drawMinimap() {
    float mx = 26.0f, my = 26.0f, ms = 190.0f;
    hud.rect(mx - 3, my - 3, ms + 6, ms + 6, Vec4(0.01f, 0.02f, 0.02f, 0.62f));
    hud.rect(mx, my, ms, ms, Vec4(0.12f, 0.16f, 0.13f, 0.42f));

    const float mapSpan = std::max(bounds.width(), bounds.depth());      // square minimap, shorter axis centred (default 72 m)
    const float padX = (mapSpan - bounds.width()) / mapSpan * ms * 0.5f, padZ = (mapSpan - bounds.depth()) / mapSpan * ms * 0.5f;
    auto M = [&](float wx, float wz) {
        return Vec2(mx + (wx - bounds.minX) / mapSpan * ms + padX, my + (wz - bounds.minZ) / mapSpan * ms + padZ);
    };

    for (auto& b : colliders) {
        Vec3 s = b.size();
        if (s.x * s.z < 1.2f) continue;
        if (s.y < 1.2f) continue;
        Vec2 a = M(b.mn.x, b.mn.z);
        Vec2 d = M(b.mx.x, b.mx.z);
        hud.rect(a.x, a.y, std::max(1.5f, d.x - a.x), std::max(1.5f, d.y - a.y), Vec4(0.55f, 0.62f, 0.52f, 0.28f));
    }

    Vec2 pc = M(player.pos.x, player.pos.z);
    float fx = -std::sin(player.yaw), fz = -std::cos(player.yaw);
    float rx = std::cos(player.yaw), rz = -std::sin(player.yaw);
    hud.line(pc.x + fx * 8, pc.y + fz * 8, pc.x - fx * 5 + rx * 4.5f, pc.y - fz * 5 + rz * 4.5f, 2.0f, Vec4(1, 1, 1, 0.95f));
    hud.line(pc.x + fx * 8, pc.y + fz * 8, pc.x - fx * 5 - rx * 4.5f, pc.y - fz * 5 - rz * 4.5f, 2.0f, Vec4(1, 1, 1, 0.95f));
    hud.line(pc.x - fx * 5 + rx * 4.5f, pc.y - fz * 5 + rz * 4.5f, pc.x - fx * 5 - rx * 4.5f, pc.y - fz * 5 - rz * 4.5f, 2.0f, Vec4(1, 1, 1, 0.95f));

    for (auto& e : enemies) {
        if (!e.alive) continue;
        if (length2(e.pos - player.pos) > 60.0f * 60.0f) continue;
        Vec2 p = M(e.pos.x, e.pos.z);
        hud.rect(p.x - 2.5f, p.y - 2.5f, 5, 5, Vec4(0.95f, 0.18f, 0.12f, 0.95f));
    }

    hud.rect(mx, my, 2, ms, Vec4(0.95f, 0.62f, 0.24f, 0.55f));
    hud.rect(mx, my + ms - 2, ms, 2, Vec4(0.95f, 0.62f, 0.24f, 0.55f));

}
