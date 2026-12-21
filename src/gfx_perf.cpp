#include "game.h"
#include "mapdef.h"
#include "gfx_perf.h"
#include <cstring>
#include <cctype>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <stdexcept>

int g_gfxDraws = 0;
long g_gfxTris = 0;

#ifndef GL_TIME_ELAPSED
#define GL_TIME_ELAPSED 0x88BF
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867
#endif
typedef void (APIENTRY *PFNGENQ)(GLsizei, GLuint*);
typedef void (APIENTRY *PFNBEGQ)(GLenum, GLuint);
typedef void (APIENTRY *PFNENDQ)(GLenum);
typedef void (APIENTRY *PFNGETQ)(GLuint, GLenum, unsigned long long*);
typedef void (APIENTRY *PFNGETQI)(GLuint, GLenum, GLint*);
static PFNGENQ pGenQ; static PFNBEGQ pBegQ; static PFNENDQ pEndQ; static PFNGETQ pGetQ64; static PFNGETQI pGetQi;

namespace gfxperf {
bool gpuOn = false;
double gpuMs[GP_COUNT] = {0};
double gpuTotalMs = 0;
double cpuUpdateMs = 0, cpuSubmitMs = 0;
int lastDraws = 0; long lastTris = 0;
int enemyDrawsBefore = 0, enemyDrawsAfter = 0;
bool graphOn = false;

static const int RING = 12;
static GLuint q[RING][GP_COUNT];
static bool used[RING][GP_COUNT];
static bool busy[RING];
static int cur = 0; static bool curOk = false;
static bool inited = false, usable = false;
static float frames[240]; static int fHead = 0, fCount = 0;

const char* passName(int p) {
    static const char* n[GP_COUNT] = {"shadow", "world", "enemy", "sky", "fx", "viewmodel", "post", "depth", "ao"};
    return n[p];
}

bool gpuInit() {
    if (inited) return usable;
    inited = true;
    pGenQ = (PFNGENQ)wglGetProc("glGenQueries"); pBegQ = (PFNBEGQ)wglGetProc("glBeginQuery"); pEndQ = (PFNENDQ)wglGetProc("glEndQuery");
    pGetQ64 = (PFNGETQ)wglGetProc("glGetQueryObjectui64v"); pGetQi = (PFNGETQI)wglGetProc("glGetQueryObjectiv");
    if (!pGenQ || !pBegQ || !pEndQ || !pGetQ64 || !pGetQi) { logLine("gpu timer queries unavailable"); return false; }
    for (int i = 0; i < RING; i++) { pGenQ(GP_COUNT, q[i]); busy[i] = false; for (int p = 0; p < GP_COUNT; p++) used[i][p] = false; }
    usable = true;
    return true;
}

void frameBegin() {
    g_gfxDraws = 0; g_gfxTris = 0;
    if (!gpuOn || !gpuInit()) return;
    cur = (cur + 1) % RING;
    curOk = !busy[cur];       // slot still waiting for its results: skip timing this frame
    if (curOk) { for (int p = 0; p < GP_COUNT; p++) used[cur][p] = false; }
}

void frameEnd() {
    lastDraws = g_gfxDraws; lastTris = g_gfxTris;
    if (!gpuOn || !usable) return;
    if (curOk) busy[cur] = true;
    // resolve finished slots oldest first; never stall on a slot whose results are not ready yet
    double tot = 0;
    for (int k = 1; k <= RING; k++) {
        int s = (cur + k) % RING;
        if (!busy[s]) continue;
        bool ready = true;
        for (int p = 0; p < GP_COUNT && ready; p++) {
            if (!used[s][p]) continue;
            GLint av = 0; pGetQi(q[s][p], GL_QUERY_RESULT_AVAILABLE, &av);
            if (!av) ready = false;
        }
        if (!ready) break;
        for (int p = 0; p < GP_COUNT; p++) {
            if (!used[s][p]) continue;
            unsigned long long ns = 0; pGetQ64(q[s][p], GL_QUERY_RESULT, &ns);
            gpuMs[p] = (double)ns * 1e-6;
            used[s][p] = false;
        }
        busy[s] = false;
    }
    for (int p = 0; p < GP_COUNT; p++) tot += gpuMs[p];
    gpuTotalMs = tot;
}

void passBegin(int pass) { if (gpuOn && usable && curOk) { pBegQ(GL_TIME_ELAPSED, q[cur][pass]); used[cur][pass] = true; } }
void passEnd(int) { if (gpuOn && usable && curOk) pEndQ(GL_TIME_ELAPSED); }

void pushFrame(float ms) { frames[fHead] = ms; fHead = (fHead + 1) % 240; if (fCount < 240) fCount++; }
const float* ring(int& count, int& head) { count = fCount; head = fHead; return frames; }
}

// ---------------------------------------------------------------- in-game frametime graph (F3)
void Game::drawPerfGraph() {
    if (!gfxperf::graphOn) return;
    int n, head; const float* f = gfxperf::ring(n, head);
    const float s = std::max(1.0f, height / 900.0f);
    float gx = 14.0f * s, gw = 480.0f * s, gh = 110.0f * s, gy = height * 0.44f;   // left-middle: clear of the minimap (top-left) and the health block (bottom-left)
    const float maxMs = 33.3f;
    hud.rect(gx - 4 * s, gy - 4 * s, gw + 8 * s, gh + 8 * s, Vec4(0, 0, 0, 0.55f));
    float bw = gw / 240.0f;
    for (int i = 0; i < n; i++) {
        float ms = f[(head - n + i + 240 * 2) % 240];
        float h = std::min(ms, maxMs) / maxMs * gh;
        Vec4 c = ms <= 16.9f ? Vec4(0.35f, 0.9f, 0.4f, 0.95f) : (ms <= 25.0f ? Vec4(0.95f, 0.8f, 0.25f, 0.95f) : Vec4(0.95f, 0.3f, 0.25f, 0.95f));
        hud.rect(gx + (240 - n + i) * bw, gy + gh - h, std::max(bw, 1.0f), h, c);
    }
    float y60 = gy + gh - 16.67f / maxMs * gh;
    hud.rect(gx, y60, gw, std::max(1.0f, s), Vec4(1, 1, 1, 0.6f));
    char b[200];
    double avg = 0, mx = 0;
    for (int i = 0; i < n; i++) { avg += f[i]; mx = std::max<double>(mx, f[i]); }
    if (n) avg /= n;
    snprintf(b, sizeof b, "%.1f MS AVG  %.1f MAX  DRAWS %d  TRIS %ldK  ENEMY %d->%d  SCALE %.2f  GPU %.1f", avg, mx, gfxperf::lastDraws, gfxperf::lastTris / 1000, gfxperf::enemyDrawsBefore, gfxperf::enemyDrawsAfter, renderScale, gfxperf::gpuTotalMs);
    hud.text(fontSmall, gx, gy - 26.0f * s, 0.34f * s, Vec4(0.9f, 1.0f, 0.9f, 0.95f), b);
    std::string pl;
    for (int p = 0; p < GP_COUNT; p++) { snprintf(b, sizeof b, "%s %.2f  ", gfxperf::passName(p), gfxperf::gpuMs[p]); pl += b; }
    hud.text(fontSmall, gx, gy - 48.0f * s, 0.30f * s, Vec4(0.8f, 0.95f, 1.0f, 0.9f), pl);
}

// ---------------------------------------------------------------- --bench
namespace {
struct Bench {
    bool on = false;
    int renderPlayers = -1; // -1: original NPC scene; 0..7: isolated remote-operator rendering fixtures.
    int mode = MODE_SURVIVAL;
    std::vector<int> maps;
    int mi = -1, f = 0, weapon = W_M4, worldWeapon = -1;
    std::vector<float> ms;
    double gpu[GP_COUNT] = {0}; double gpuTot = 0, cpuUpdate = 0, cpuSubmit = 0; long draws = 0, tris = 0; int nSamp = 0;
    static const int WARM = 90, N = 360;
} B;
}

bool benchActive() { return B.on; }

void Game::benchInit(const std::string& cmd) {
    B.on = true; demo = true; demoStatic = true; autoScale = false;
    B.mode = gameMode;
    B.weapon=clampInt(startWeapon,0,WEAPON_COUNT-1);
    if(const char* world=getenv("MW4_BENCH_WORLD_WEAPON")) {
        char* end=nullptr;long value=strtol(world,&end,10);
        if(!*world||*end||value<0||value>=WEAPON_COUNT)throw std::runtime_error("Invalid benchmark world weapon ID");
        B.worldWeapon=int(value);
    }else B.worldWeapon=-1;
    const char* players = getenv("MW4_BENCH_PLAYERS");
    B.renderPlayers = players ? clampInt(atoi(players), 0, 7) : -1;
    if (B.renderPlayers >= 0) demoStatic = true;
    size_t p = cmd.find("--bench");
    std::string rest = cmd.substr(p + 7);
    B.maps.clear();
    const char* s = rest.c_str(); while (*s == ' ') s++;   // optional map list: --bench 0,1,2
    if (*s >= '0' && *s <= '9') { while (*s) { B.maps.push_back(atoi(s)); while (*s && *s != ',' && *s != ' ') s++; if (*s == ',') s++; else break; } }
    if (B.maps.empty()) B.maps = {0, 1, 2, 3, 4};
    gfxperf::gpuOn = true;
    _putenv("MW4_NOVSYNC=1");
    logLine("bench: timing=wall-unclamped actors=%s count=%d",
            B.renderPlayers >= 0 ? "remote-operators" : "passive-npc", B.renderPlayers >= 0 ? B.renderPlayers : 14);
    if (B.renderPlayers >= 0) logLine("bench: transport=none (render fixtures do not test LAN synchronization)");
}

// Fixed camera path with passive NPCs or opt-in native remote-player rendering fixtures.
bool Game::benchTick(float dt) {
    if (!B.on) return true;
    if (B.mi < 0 || B.f >= B.WARM + B.N) {
        if (B.mi >= 0) {   // finish previous map
            std::vector<float> s = B.ms; std::sort(s.begin(), s.end());
            double avg = 0; for (float x : s) avg += x; avg /= std::max<size_t>(1, s.size());
            float p95 = s.empty() ? 0 : s[(size_t)(s.size() * 0.95)], p99 = s.empty() ? 0 : s[(size_t)(s.size() * 0.99)];
            int n = std::max(1, B.nSamp);
            logLine("bench: map=%d %-16s q=%d scale=%.2f %dx%d avg %.2f ms (%.0f fps) p95 %.2f p99 %.2f worst %.2f | draws %ld tris %ldK | gpu %.2f ms [shadow %.2f world %.2f enemy %.2f sky %.2f fx %.2f vm %.2f post %.2f depth %.2f ao %.2f] | cpu update %.3f submit %.3f ms",
                    B.maps[B.mi], mapDef(B.maps[B.mi]).name, gfxQuality, renderScale, width, height, avg, 1000.0 / avg, p95, p99, s.empty() ? 0.f : s.back(),
                    B.draws / n, B.tris / n / 1000, B.gpuTot / n,
                    B.gpu[0] / n, B.gpu[1] / n, B.gpu[2] / n, B.gpu[3] / n, B.gpu[4] / n, B.gpu[5] / n, B.gpu[6] / n, B.gpu[7] / n, B.gpu[8] / n,
                    B.cpuUpdate / n, B.cpuSubmit / n);
        }
        B.mi++;
        if (B.mi >= (int)B.maps.size()) { logLine("bench: done"); return false; }
        B.f = 0; B.ms.clear(); B.nSamp = 0; B.draws = 0; B.tris = 0; B.gpuTot = 0; B.cpuUpdate = B.cpuSubmit = 0; for (double& g : B.gpu) g = 0;
        mapIndex = (MapId)clampInt(B.maps[B.mi], 0, mapDefCount() - 1);
        if (B.renderPlayers >= 0) {
            // These peers exist only to measure rendering. Never open a socket or simulate fake network ownership.
            if (net.active()) net.leave();
            netChoice = 0;
            net.players().clear();
            remoteAnimations.clear();
            gameMode = B.mode;
        }
        deploy();
        if(gameMode!=MODE_EXTRACTION) {
            curWeapon=B.weapon;
            weapons[curWeapon].switchTimer=0;
            weapons[curWeapon].mag=WEAPONS[curWeapon].magSize;
            weapons[curWeapon].reserve=WEAPONS[curWeapon].maxReserve;
        }
        enemies.clear();
        mouseDown[0] = false;
        if(gameMode==MODE_EXTRACTION) {
            int sector=getenv("MW4_EX_SCENE")?clampInt(atoi(getenv("MW4_EX_SCENE")),0,6):3;
            ex.stage=sector;playerSpawn=EX_CHAPTERS[sector].terminal+Vec3(0,0,15);player.pos=playerSpawn;
        }
        Vec3 c = playerSpawn;
        for (int i = 0; B.renderPlayers < 0 && i < 14; i++) {
            Enemy e;
            float a = i * 0.449f, r = 5.0f + (i % 5) * 2.6f;
            if(gameMode==MODE_EXTRACTION) {
                size_t count=enemies.size();extractionSpawn(i%XC_COUNT,{c.x+std::cos(a)*r,c.y,c.z+std::sin(a)*r});
                if(enemies.size()>count)enemies.back().passive=true;
                continue;
            }
            e.pos = Vec3(c.x + std::cos(a) * r, c.y, c.z + std::sin(a) * r);
            e.maxHealth = e.health = 100; e.passive = true; e.yaw = a + 3.14159f; e.walkPhase = i * 1.7f; e.lastSeen = c;
            enemies.push_back(e);
        }
        for (int i = 0; i < B.renderPlayers; i++) {
            NetPlayer p;
            p.id = i + 2; p.team = i % 2; p.skin = i % 4;
            static const int held[] = {0, 7, 8};
            p.weapon = B.worldWeapon>=0?B.worldWeapon:held[i % 3]; p.pvpLife = p.ownerLife = 1;
            p.alive = true; p.health = 100; p.name = "BENCH " + std::to_string(i + 1);
            p.attach = packAttach(weaponStockOptic(p.weapon), false, false);
            net.players().push_back(p);
            if (pvpOn()) {
                auto& q = pvpm.addPlayer(p.id, p.team, p.name);
                q.life = 1; q.alive = q.present = true; q.health = 100; q.respawnAt = -1;
            }
        }
        freecam = true;
        logLine("bench: map %d (%s) start actors=%s count=%d pvp=%d held=%d world_weapon=%d", B.maps[B.mi], mapDef(B.maps[B.mi]).name,
                B.renderPlayers >= 0 ? "remote-operators" : "passive-npc", B.renderPlayers >= 0 ? B.renderPlayers : 14, pvpOn() ? 1 : 0,curWeapon,B.worldWeapon);
    }
    // path: slow 360 degree sweep while orbiting 3 m around the spawn point, small pitch wobble
    float t = B.f < B.WARM ? 0.0f : (float)(B.f - B.WARM) / (float)B.N;
    float a = t * 6.2831853f;
    Vec3 c = playerSpawn;
    freecamPos = Vec3(c.x + std::cos(a) * 3.0f, c.y + 1.7f, c.z + std::sin(a) * 3.0f);
    freecamYaw = a; freecamPitch = -0.05f + 0.06f * std::sin(a * 2.0f);
    if (B.renderPlayers >= 0) {
        // Frame-based poses are repeatable across A/B runs. The usual renderer advances body/weapon animation.
        const float poseTime = B.f / 60.0f;
        for (int i = 0; i < (int)net.players().size(); i++) {
            auto& p = net.players()[i];
            const float angle = i * 6.2831853f / std::max(1, B.renderPlayers), radius = 7.0f + (i % 3) * 4.0f;
            const float pace = std::sin(poseTime * .9f + i) * .8f;
            p.x = p.rx = c.x + std::cos(angle) * radius - std::sin(angle) * pace;
            p.y = p.ry = c.y;
            p.z = p.rz = c.z + std::sin(angle) * radius + std::cos(angle) * pace;
            p.yaw = p.rYaw = std::atan2(c.x - p.x, c.z - p.z) + 3.14159265f;
            p.motion.pos = Vec3(p.x, p.y, p.z); p.motion.yaw = p.yaw;
            if (pvpOn()) if (auto* q = pvpm.find(p.id)) q->pos = p.motion.pos;
        }
    }
    if (B.f >= B.WARM) {
        B.ms.push_back(dt * 1000.0f);
        B.draws += gfxperf::lastDraws; B.tris += gfxperf::lastTris; B.nSamp++;
        for (int p = 0; p < GP_COUNT; p++) B.gpu[p] += gfxperf::gpuMs[p];
        B.gpuTot += gfxperf::gpuTotalMs;
        B.cpuUpdate += gfxperf::cpuUpdateMs; B.cpuSubmit += gfxperf::cpuSubmitMs;
    }
    B.f++;
    return true;
}

// ---------------------------------------------------------------- first-run GPU detection
static bool hasWord(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }

int gfxClassifyGpu(const char* renderer) {
    std::string r = renderer ? renderer : "";
    for (char& c : r) c = (char)tolower((unsigned char)c);
    if (r.empty()) return 0;
    if (hasWord(r, "gdi generic") || hasWord(r, "basic render") || hasWord(r, "llvmpipe") || hasWord(r, "softpipe") || hasWord(r, "swiftshader")) return 2;
    if (hasWord(r, "nvidia") || hasWord(r, "geforce") || hasWord(r, "quadro") || hasWord(r, "rtx") || hasWord(r, "titan")) return 0;
    if (hasWord(r, "intel")) {
        // Arc A-series cards (a380, a750, ...) are discrete; "Arc(TM) Graphics" (Meteor Lake) and every UHD / Iris / HD / Xe part is integrated
        size_t a = r.find(" arc");
        if (a != std::string::npos) {
            size_t k = r.find(" a", a + 1);
            if (k != std::string::npos && k + 2 < r.size() && isdigit((unsigned char)r[k + 2])) return 0;
            if (hasWord(r, " b5") || hasWord(r, " b7")) return 0;       // Battlemage cards
        }
        return 1;
    }
    if (hasWord(r, "radeon") || hasWord(r, "amd ati") || hasWord(r, "amd")) {
        if (hasWord(r, "vega") && !hasWord(r, "vega 56") && !hasWord(r, "vega 64") && !hasWord(r, "frontier")) return 1;
        if (hasWord(r, "graphics") && !hasWord(r, " rx ") && !hasWord(r, "pro ")) return 1;     // "AMD Radeon(TM) Graphics" / "Radeon(TM) 780M Graphics"
        // mobile iGPU model numbers: 610M 660M 680M 740M 760M 780M 880M 890M
        for (size_t i = 0; i + 3 < r.size(); i++)
            if (isdigit((unsigned char)r[i]) && isdigit((unsigned char)r[i + 1]) && isdigit((unsigned char)r[i + 2]) && r[i + 3] == 'm' && (i == 0 || !isalpha((unsigned char)r[i - 1]))) return 1;
        return 0;
    }
    return 0;
}

void gfxPresetForGpu(int gpuClass, int& quality, float& scale, bool& governor) {
    if (gpuClass == 1) { quality = 1; scale = 0.85f; governor = true; }          // MEDIUM look at 0.85 scale, governor on
    else if (gpuClass == 2) { quality = 0; scale = 0.70f; governor = true; }     // LOW
    else { quality = 2; scale = 1.0f; governor = true; }                         // stock HIGH
}

float gfxLowerRenderScale(float current, float ceiling, float frameSeconds) {
    // Never increase work while overloaded, including presets below the normal floor.
    float floor = std::min(0.60f, ceiling);
    float step = frameSeconds > 0.024f ? 0.10f : 0.05f;
    return std::min(current, std::min(ceiling, std::max(floor, current - step)));
}

bool gfxPerfSelfTest(char* detail, int n) {
    struct C { const char* r; int cls; } cases[] = {
        {"Intel(R) UHD Graphics 730", 1}, {"Intel(R) Iris(R) Xe Graphics", 1}, {"Intel(R) HD Graphics 620", 1}, {"Intel(R) Arc(TM) Graphics", 1},
        {"Intel(R) Arc(TM) A750 Graphics", 0}, {"AMD Radeon(TM) Graphics", 1}, {"AMD Radeon(TM) Vega 8 Graphics", 1}, {"AMD Radeon 780M Graphics", 1},
        {"AMD Radeon RX 6600", 0}, {"AMD Radeon RX Vega 64", 0}, {"NVIDIA GeForce RTX 3060/PCIe/SSE2", 0}, {"GDI Generic", 2},
        {"Microsoft Basic Render Driver", 2}, {"", 0}, {"Mesa llvmpipe (LLVM 15.0.7, 256 bits)", 2},
    };
    bool ok = true; int bad = -1;
    for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
        if (gfxClassifyGpu(cases[i].r) != cases[i].cls) { ok = false; if (bad < 0) bad = i; }
    int q; float s; bool g;
    gfxPresetForGpu(1, q, s, g);
    bool preset = q == 1 && s > 0.8f && s < 0.9f && g;
    gfxPresetForGpu(0, q, s, g);
    preset = preset && q == 2 && s == 1.0f;
    gfxperf::pushFrame(10.0f); gfxperf::pushFrame(20.0f);
    int cnt, head; const float* f = gfxperf::ring(cnt, head);
    bool ring = cnt >= 2 && f[(head + 239) % 240] == 20.0f && f[(head + 238) % 240] == 10.0f;
    bool governor = true;
    for (float cap : {0.4f, 0.5f, 0.7f, 0.85f, 1.0f}) {
        float scale = cap;
        for (int i = 0; i < 20; i++) {
            float next = gfxLowerRenderScale(scale, cap, i % 2 ? 0.020f : 0.030f);
            governor = governor && next <= scale && next <= cap && next >= std::min(0.60f, cap);
            scale = next;
        }
        governor = governor && std::fabs(scale - std::min(0.60f, cap)) < 0.001f;
    }
    governor = governor && gfxLowerRenderScale(0.85f, 0.85f, 0.03f) < 0.80f;
    snprintf(detail, n, "classify %s (first bad case %d), preset %s, ring %s, governor %s", ok ? "ok" : "BAD", bad, preset ? "ok" : "BAD", ring ? "ok" : "BAD", governor ? "ok" : "BAD");
    return ok && preset && ring && governor;
}
