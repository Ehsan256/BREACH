#pragma once
#include "gl_loader.h"
#include "net.h"
#include "render.h"
#include "audio.h"
#include "math.h"
#include "collision.h"
#include "nav.h"
#include "weapon_logic.h"

#include <windows.h>
#include <string>
#include <vector>
#include <functional>

static const int DEFAULT_W = 1600;
static const int DEFAULT_H = 900;

enum MatId { MAT_GROUND = 0, MAT_ASPHALT, MAT_CONCRETE, MAT_METAL, MAT_WOOD, MAT_SAND, MAT_WHITE, MAT_COUNT };
enum GameState { ST_MENU, ST_PLAY, ST_PAUSE, ST_DEAD };
enum VmMat { VMM_METAL = 0, VMM_TAN, VMM_BLACK, VMM_GLOVE, VMM_SLEEVE, VMM_COUNT };
enum GameMode { MODE_SURVIVAL = 0, MODE_DEATHMATCH, MODE_PRACTICE, MODE_ZOMBIE, MODE_COUNT };
enum Difficulty { DIFF_RECRUIT = 0, DIFF_REGULAR, DIFF_VETERAN, DIFF_ELITE, DIFF_COUNT };
enum MapId { MAP_STREET = 0, MAP_DOCK, MAP_DESERT, MAP_COUNT };

static const char* MODE_NAMES[MODE_COUNT] = { "SURVIVAL", "DEATHMATCH", "PRACTICE", "ZOMBIE" };
static const char* MODE_DESC[MODE_COUNT] = {
    "HOLD THE COMPOUND AGAINST ESCALATING WAVES",
    "FRAG RACE - REACH THE KILL TARGET BEFORE YOU FALL",
    "FREE ROAM - NO WAVES, NO PRESSURE",
    "ZOMBIE ROUNDS - SHAMBLERS, RUNNERS AND BRUTES IN EVER HARDER WAVES"
};
static const char* DIFF_NAMES[DIFF_COUNT] = { "RECRUIT", "REGULAR", "VETERAN", "ELITE" };
static const char* MAP_NAMES[MAP_COUNT] = { "BLACKOUT STREET", "DOCKYARD", "DESERT OUTPOST" };
static const int WEAPON_COUNT = 7;
static const char* WEAPON_SHORT[WEAPON_COUNT] = { "M4A1", "G22", "M134", "M24", "KATANA", "SPAS", "M320" };

static const int FACE_COUNT = 20;
static const char* FACE_NAMES[FACE_COUNT] = {
    "ENEMY 01 - TAUNT", "ENEMY 02 - SHOUT", "ENEMY 03 - COOL GUY", "ENEMY 04 - CONFUSED",
    "ENEMY 05 - SMILE", "ENEMY 06 - AIMING", "ENEMY 07 - SHOT", "ENEMY 08 - DEAD FLOP",
    "ENEMY 09 - DEAD PEACE", "ENEMY 10 - DEAD EYES", "ENEMY 11 - RAGE", "ENEMY 12 - SURPRISED",
    "ENEMY 13 - SNEAKY", "ENEMY 14 - LAUGH", "ENEMY 15 - DRINKING", "ENEMY 16 - SLEEPING",
    "ENEMY 17 - INSULT", "ENEMY 18 - SCARED", "ENEMY 19 - SAD", "ENEMY 20 - FINAL BOSS"
};
static const int FACE_GLASS[FACE_COUNT] = {
    0, 0, 1, 0, 0, 0, 2, 2, 0, 2, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0
};
static const int FACE_MOUTH[FACE_COUNT] = {
    2, 1, 0, 0, 3, 0, 1, 2, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 4, 2
};
static const int FACE_EYES[FACE_COUNT] = {
    0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 2, 0, 0, 0, 1, 0, 2, 0, 0
};
// crop of a single cell inside the reference sheet (used for alpha-edge masking too)
static const float FACE_CROP_U0 = 0.085f / 5.0f;
static const float FACE_CROP_U1 = 0.945f / 5.0f;
static const float FACE_CROP_V0 = 0.040f / 4.0f;
static const float FACE_CROP_V1 = 0.765f / 4.0f;


struct WeaponDef {
    const char* name;
    int magSize, startReserve, maxReserve;
    float damage, rpm;
    bool automatic;
    float spreadHip, spreadAds;
    float reloadTime, recoil, range, adsFov;
    int kind;        // 0 firearm, 1 melee, 2 projectile launcher
    int pellets;     // shots per trigger pull (1 = single bullet)
    int optic;       // 0 irons, 1 red dot, 2 magnified scope
};

static const WeaponDef WEAPONS[WEAPON_COUNT] = {
    { "M4A1 CARBINE", 30, 180, 300, 27.0f, 720.0f, true,  deg2rad(1.85f), deg2rad(0.16f), 2.10f, 1.00f, 240.0f, 58.0f, 0, 1, 1 },
    { "G22 SIDEARM",  15,  60, 120, 34.0f, 480.0f, false, deg2rad(2.20f), deg2rad(0.36f), 1.45f, 0.55f, 140.0f, 62.0f, 0, 1, 0 },
    { "M134 MINIGUN", 200, 600, 900, 15.0f, 1400.0f, true, deg2rad(3.60f), deg2rad(1.10f), 5.50f, 0.50f, 180.0f, 68.0f, 0, 1, 0 },
    { "M24 SNIPER",    5,  30,  60, 115.0f, 55.0f, false, deg2rad(3.20f), deg2rad(0.02f), 2.90f, 2.40f, 400.0f, 22.0f, 0, 1, 2 },
    { "KATANA",        0,   0,   0,   0.0f, 90.0f, false, 0.0f, 0.0f, 0.01f, 0.0f, 2.90f, 70.0f, 1, 1, 0 },
    // 12 gauge: 9 pellets, each 13 dmg, so a point-blank blast is 117 but the pattern falls apart fast
    { "SPAS-12",       7,  42,  56, 13.0f, 70.0f, false, deg2rad(6.80f), deg2rad(4.30f), 3.30f, 2.60f, 55.0f, 60.0f, 0, 9, 0 },
    // 40mm launcher: no direct damage, the projectile itself detonates
    { "M320 LAUNCHER", 1,   9,  15,  0.0f, 40.0f, false, deg2rad(1.20f), deg2rad(0.55f), 2.35f, 2.30f, 320.0f, 52.0f, 2, 1, 0 }
};

struct PlayerState {
    Vec3 pos{0, 0, 25};
    Vec3 vel;
    float yaw = 0, pitch = 0;
    float recoilPitch = 0, recoilYaw = 0;
    float eye = 1.7f, eyeTarget = 1.7f;
    bool onGround = true, crouched = false, sprinting = false;
    float health = 100, lastDamage = 99;
    float stamina = 1, staminaDelay = 0;
    float bobPhase = 0, bobAmt = 0;
    float stepDist = 0;
    float shake = 0;
    float damageFlash = 0;
    float deathTimer = 0;
    float landDip = 0, landDipV = 0;   // landing camera dip: spring position / velocity
    float eyeV = 0;                    // crouch eye-height spring velocity
    float camRoll = 0;                 // strafe roll (rad), applied in render() view up vector
    float camBob = 0;                  // camera bob amplitude (smoothed with speed, 0 airborne, reduced when aiming)
    int bobStepIdx = 0;                // footstep counter locked to bobPhase
    float camStep = 0;       // smoothed camera offset after stair steps (added to eye height)
    bool walking = false;    // slow/quiet walk (Alt, or Shift without forward input)
};

struct WeaponState {
    int mag = 0, reserve = 0;
    float cooldown = 0, reloadTimer = 0;
    bool reloading = false;
    float switchTimer = 0;
    ReloadState rl;                 // reload phase machine (weapon_logic.h); reloading/reloadTimer mirror it
};

struct Enemy {
    Vec3 pos;
    Vec3 lastSeen;
    float yaw = 0;
    float health = 100, maxHealth = 100;
    bool alive = true;
    float deathTime = 0, deathRoll = 0;
    float walkPhase = 0;
    float fireTimer = 1.0f, burstTimer = 0, reaction = 0.6f;
    int burstLeft = 0;
    float hitFlash = 0;
    float speed = 3.0f;
    float seed = 0;
    bool passive = false;
    float muzzleFlash = 0;
    int faceId = 0;
    int targetId = -1;
    int netId = 0;
    bool zombie = false;
    int zKind = 0;                 // 0 shambler, 1 runner, 2 brute
    float attackT = 0, groanT = 0, swingT = 0;
    // --- render-side animation state (maintained by enemyAnimUpdate in models.cpp) ---
    Vec3 animPos;
    float animSpd = 0, animPhase = 0, animDir = 0, animAim = 0, animKick = 0, animHit = 0;
    float animLean = 0, animLeanF = 0, animHitPrev = 0;
    bool animInit = false;
    // --- nav-based AI state (game_ai.cpp / nav.cpp) ---
    int ai = 1;                  // AiState (see game_ai.cpp)
    float aiT = 0;               // time in current state
    int role = 0;                // 0 rusher, 1 flanker, 2 cover-user
    std::vector<Vec3> path;      // smoothed waypoints
    int pathIdx = 0;
    Vec3 pathGoal;
    float repathT = 0;
    Vec3 coverPos, flankPos, aimPos, jitterDir, stuckRef;
    bool hasCover = false;
    float flankSide = 1, strafeDir = 1, strafeT = 0, pauseT = 0;
    float stuckT = 0, jitterT = 0, hideT = 0, peekT = 0, wanderT = 0, intelT = 0, losT = 0, lostT = 99, hearT = 0;
    int stuckCount = 0;
    bool hadLos = false;
    float lastHp = 100, pref = 14, accuracy = 1, lastDist = 0, lastLosDist = 0;
    float sinceFire = 0, lastPathLen = 0, coverCheckT = 0, flankCd = 0, hurtT = 0, curSpd = 0, spreadMul = 1;
    int plans = 0, retreats = 0, stuckRun = 0;
    Vec3 heading;
    // --- locomotion / reactions (game_ai.cpp, models.cpp, game_update.cpp:damageEnemy) ---
    Vec3 vel;                    // smoothed flat velocity (accelerates toward the AI's wish velocity)
    bool stepped = false;        // aiStep ran this tick (otherwise the enemy coasts to a stop)
    bool alerted = false;        // has noticed the player (alert reaction + shout played)
    float alertT = 0, alertCd = 0, painCd = 0;
    float legHitT = 0;           // recent leg hit: slower + limping
    float flinch = 0, flinchDir = 0, headSnap = 0;   // hit reaction: amount, local push direction (rad), headshot snap
    int deathKind = -1;          // 0 knocked back, 1 crumples forward, 2 spins sideways; -1 = pick from seed (net clients)
    float deathSide = 1;         // +-1 which side the sideways death falls to
    float deathLift = 0, deathTilt = 0;              // corpse resting adjustment on ramps / stairs (see damageEnemy)
    // --- anim extras (maintained by enemyAnimUpdate) ---
    float animYaw = 0, animTurn = 0;
    int animSteps = 0;           // foot plants so far (audio triggers on change)
    int animStepsHeard = 0;      // footsteps already turned into sound
};

struct Casing {
    Vec3 pos, vel;
    Vec3 rot, rotVel;
    float life = 9.0f;
};

// dropped magazine / ammo box: world prop that falls with gravity and shrinks away (viewmodel.cpp)
struct DropMag {
    Vec3 pos, vel;
    Mat4 orient;                 // rotation only
    Vec3 spin;                   // angular velocity (axis * rad/s)
    float life = 7.0f;
    int weapon = 0;
    bool still = false;
};

// first-person weapon presentation state (viewmodel.cpp). All springs are critically damped.
struct ViewmodelState {
    float swayX = 0, swayXv = 0, swayY = 0, swayYv = 0;         // weapon position lag behind view rotation
    float swayRY = 0, swayRYv = 0, swayRX = 0, swayRXv = 0;     // weapon rotation lag
    float kickZ = 0, kickZv = 0, kickRX = 0, kickRXv = 0;       // recoil kick (back / muzzle climb)
    float kickRY = 0, kickRYv = 0, kickRZ = 0, kickRZv = 0;     // slight random lateral kick
    float landY = 0, landYv = 0, prevLandDip = 0;               // landing impact dip
    float bobPhase = 0, bobAmp = 0, bobAmpV = 0;                // smoothed walk bob (phase-continuous)
    float sprint = 0, sprintV = 0;                              // sprint pose blend
    float wall = 0, wallV = 0;                                  // near-wall pull back blend
    float lastYaw = 0, lastPitch = 0;
    bool  lastInit = false, prevSprinting = false;
    float tailT = 0;                                            // pending rifle report tail
    bool  poseValid = false;
    // ---- results consumed by drawViewmodel / tryFire / events
    Mat4  model;                    // gun, view space
    Mat4  handM, sleeveM;           // left hand glove / sleeve, view space
    Mat4  magM;                     // magazine (or rounds), view space
    bool  drawHand = false, drawMag = false, drawRounds = false;
    float slideBack = 0, boltBack = 0, boltRot = 0;
    Vec3  muzzleV, ejectV;          // view space
    Vec3  magPosV, magVelV;         // magazine origin + velocity (view space), used when the old mag is dropped
    float dbgReload = -1;           // MW4_RELOADT freeze (0..1), < 0 = off
    int   dbgFlags = 0;             // MW4_VMDBG: 1 = nofire, 2 = sprint
    bool  dbgInit = false;
    bool  dbgView = false;          // MW4_VMVIEW=angleDeg,dist : orbit camera around the viewmodel (screenshots only)
    float dbgViewAng = 0, dbgViewDist = 1.2f;
    bool  extrasBuilt = false;
    // ---- aim down sights / scope (viewmodel.cpp)
    float fovBase = 80.0f, zoomFov = 80.0f;   // smoothed hip FOV (sprint kick) and the weapon's zoom FOV
    bool  scoped = false;                     // full-screen scope view is active (M24 only)
    int   zoomStep = 0;                       // M24 mouse wheel: 0 = 4x, 1 = 8x
    float rechamberT = 0;                     // bolt cycle after a scoped shot: scope view is dropped while > 0
    float breath = 1.0f, breathLock = 0, breathK = 1.0f;   // hold-breath reserve / lockout / smoothed sway factor
    float swayPX = 0, swayPY = 0;             // reticle sway already applied to the aim
    unsigned scopeTex = 0;                    // hard-edged lens mask (sniper)
    unsigned acogTex = 0, ringTex = 0, dotTex = 0, discTex = 0;   // M4 ACOG lens: dim surround, rim, lit dot, glass
    int   scopeStyle = 0;                     // 1 = ACOG (M4), 2 = full-screen sniper scope; kept while it fades out
    float dbgAds = -1;                        // MW4_ADS=0..1 forces the ADS progress (screenshots)
};

// ADS progress -> eased value used by pose, FOV and crosshair so they stay in sync
static inline float adsCurve(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3.0f - 2.0f * t); }

struct Grenade {
    Vec3 pos, vel;
    float fuse = 2.7f;
    bool alive = true;
    bool impact = false;           // detonate on contact (40mm launcher) instead of on a fuse
    float radius = 8.0f, dmg = 165.0f;
};

struct Pickup {
    Vec3 pos;
    int type = 0;
    float life = 30.0f;
    float phase = 0;
};

struct DamageInd { float angle = 0; float t = 0; };
struct FeedEntry { std::string text; Vec4 color; float t = 0; };
struct LightFx { Vec3 pos, color; float radius = 0; float t = 0, maxT = 1; };
struct Lamp { Vec3 pos, color; };
struct PlayerHit { bool hit = false; float t = 0; float mult = 1; };

void logLine(const char* fmt, ...);
float rnd01();
float rndRange(float a, float b);

class Game {
public:
    int run(HINSTANCE hInst, const char* cmdline);
    ~Game();

private:
    static Game* s_self;
    static LRESULT CALLBACK wndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);

    bool initApp(HINSTANCE hInst, const char* cmdline);
    bool createNativeWindow();
    bool createGLContext();
    bool initResources();
    bool compileShaders();
    void applyMapSettings();
    void applyGfxQuality();
    void applyDifficulty();
    void buildLevel();
    void buildLevelStreet();
    void buildLevelDock();
    void buildLevelDesert();
    void buildPropMeshes();
    void buildWeaponMeshes();
    void buildWeaponMesh(int which);
    void buildHandMeshes();
    void buildEnemyFaceAssets();
    void setupFonts();
    void shutdown();
    void saveScreenshot(const char* path);

    void resetGame();
    void deploy();
    void respawnPlayer();
    void startWave();
    void update(float dt);
    void updateMenu(float dt);
    void updatePause(float dt);
    void drawPause();
    void drawScoreboard();
    void syncNetBots();
    void netPushLocal();
    void netHandleEvents();
    void netSendBots();
    void drawNetPlayers();
    void updatePlayer(float dt);
    void updateWeapons(float dt);
    void updateEnemies(float dt);
    void updateGrenades(float dt);
    void updateCasings(float dt);
    void updatePickups(float dt);
    void updateFX(float dt);
    void updateWaves(float dt);
    void updateTimers(float dt);
    void enemyThink(Enemy& e, float dt);
    void enemyShoot(Enemy& e);
    void zombieThink(Enemy& e, float dt);
    void spawnZombie();
    void spawnEnemy();
    void buildNavGrid();
    void alertEnemies(const Vec3& pos, float radius);
    bool aiMoveTo(Enemy& e, const Vec3& goal, float speed, float dt, float arriveDist);
    bool aiFindCover(Enemy& e, const Vec3& threatPos, const Vec3& threatEye, bool retreat);
    void aiSetState(Enemy& e, int st);
    void aiDebugTick(float dt);
    void aiStep(Enemy& e, const Vec3& dir, float speed, float dt);
    void aiAccelerate(Enemy& e, const Vec3& wish, float dt);
    void aiAlert(Enemy& e);
    void enemyFootsteps(Enemy& e);
    void enemyHitReact(Enemy& e, float dmg, bool head, const Vec3& hitPos);   // flinch / limp / pain sound (called by damageEnemy)
    void enemyDeathReact(Enemy& e, bool head, const Vec3& hitPos);            // death variant from hit direction + ground fit
    Vec3 aiPickSpawn(float minDist);
    int aliveEnemies() const;

    void tryFire();
    void startReload();
    void finishReload();
    void switchWeapon(int idx);
    // --- viewmodel.cpp: first-person weapon presentation, reload events, dropped mags
    void cancelReload();
    void handleReloadEvents(int ev);
    void updateViewmodel(float dt);
    void vmFire(float strength);
    void buildViewmodelExtras();
    Vec3 vmToWorld(const Vec3& viewPos) const;
    Vec3 vmDirToWorld(const Vec3& viewDir) const;
    void spawnDroppedMag();
    void updateDroppedMags(float dt);
    void drawDroppedMags();
    void updateAds(float dt);         // ADS progress, scope state, FOV, breathing sway
    void drawAdsOverlay();            // vignette, red dot, scope mask + reticle (HUD pass)
    float sensScale() const;          // mouse sensitivity factor = tan(fov/2) / tan(hipFov/2)
    float adsDuration(int w) const;   // seconds for a full hip -> ADS transition
    void throwGrenade();
    void melee();
    void explode(const Vec3& pos, float radius = 8.0f, float dmg = 165.0f);
    void damageEnemy(Enemy& e, float dmg, bool head, const Vec3& hitPos);
    void damagePlayer(float dmg, const Vec3& source);
    void killPlayer();
    void addImpact(const Vec3& pos, const Vec3& normal, bool flesh);
    void addTracer(const Vec3& a, const Vec3& b, float spread = 0.0f);
    void addMuzzleFlash(const Vec3& pos, const Vec3& dir);
    void addFeed(const std::string& label, const Vec3& color);
    void spawnPickup(const Vec3& pos, int forceType = -1);
    void spawnSupplyDrop();

    bool rayWorld(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const;
    PlayerHit rayPlayer(const Vec3& ro, const Vec3& rd, float maxT) const;
    bool rayEnemy(const Vec3& ro, const Vec3& rd, float maxT, float& tOut, int& idxOut, float& multOut) const;
    bool lineOfSight(const Vec3& a, const Vec3& b) const;
    Vec3 hitNormal(const AABB& b, const Vec3& p) const;
    void moveCircle(Vec3& pos, float radius, const Vec3& delta, float height, float stepH = STEP_HEIGHT) const;
    void clampToWorld(Vec3& p) const;

    // --- collision.cpp (documented in collision.h) ---
    void buildCollisionGrid();
    void addRamp(const Vec3& pos, const Vec3& size, int dir, float rise) { ramps.push_back(Ramp{pos, size, dir, rise}); }
    float groundHeightAt(float x, float z, float radius, float currentY, float stepH = STEP_HEIGHT) const;
    float ceilingHeightAt(float x, float z, float radius, float y) const;
    bool hasHeadroom(float x, float z, float radius, float feetY, float height, float stepH) const;
    void settleOnGround(Vec3& p, float radius, float dt) const;
    bool rayWorldBrute(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const;
    bool rayWorldGrid(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal, bool anyHit) const;
    void runCollisionTests();
    int runReloadTests();             // weapon_test.cpp: headless reload / ammo logic test (--reloadtest), returns #failures
    bool circleBlocked(float x, float z, float y, float radius, float height, float stepH) const;   // moveCircle's overlap test (nav edge validation)
    int surfaceKindAt(const Vec3& p) const;      // SurfKind (collision.h) of the surface at / under p
    int surfaceAt(const Vec3& hitPos) const;     // SND_IMPACT_* SoundId for a bullet hitting the world at hitPos
    int stepSoundAt(const Vec3& feet) const;     // SND_STEP_* SoundId for footsteps with feet at this point

    Vec3 cameraPos() const;
    Vec3 cameraForward(bool includeShake = true) const;
    Vec3 cameraRight() const;
    Vec3 cameraUp() const;
    float currentFov() const;

    void captureMouse(bool on);
    void toggleFullscreen();
    void updatePointLights();

    void render();
    void drawShadowCasters();
    void drawSky(const Vec3& fwd);
    void drawScene(const Mat4& vp, const Mat4& view, const Vec3& camPos);
    void drawEnemies(const Mat4& vp, bool shadowPass);
    void drawEnemyParts(Enemy& e, const std::function<void(const Mat4&, int)>& part);
    void drawViewmodel(const Mat4& proj);
    void drawHUD(const Mat4& vp);
    void drawMenu();
    void drawMinimap();
    void drawCompass();
    void projectToScreen(const Mat4& vp, const Vec3& p, float& x, float& y, bool& visible) const;

    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC glrc = nullptr;
    int width = DEFAULT_W, height = DEFAULT_H;
    bool fullscreen = false;
    bool running = true;
    RECT windowedRect{};
    DWORD windowedStyle = 0;
    bool keys[256]{};
    bool pressed[256]{};
    bool mouseDown[3]{};
    bool mousePressed[3]{};
    bool clicked = false;
    float mouseDX = 0, mouseDY = 0;
    bool mouseCaptured = false;
    bool cursorHidden = false;
    float gameTime = 0;
    LARGE_INTEGER perfFreq{}, perfLast{};
    float frameTime = 0;
    int frameNo = 0;

    bool demo = false, mute = false;
    std::string shotPath;
    int shotFrame = 0;

    GameState state = ST_MENU;
    float menuAngle = 0;

    PlayerState player;
    WeaponState weapons[WEAPON_COUNT];
    int curWeapon = 0;
    int grenades = 3;
    float adsT = 0;
    bool aiming = false;
    float vmKick = 0, vmSwayX = 0, vmSwayY = 0, vmFlash = 0;
    float throwTimer = 0, meleeTimer = 0;
    float scopeFade = 0;     // 0..1 optic overlay fade (lags adsT for a smooth scope-in)

    int wave = 0, toSpawn = 0, score = 0, kills = 0, headshots = 0;
    float spawnTimer = 0, bannerTimer = 0, waveClearTimer = 0;
    bool waveClear = false;

    int gameMode = MODE_SURVIVAL;
    int difficulty = DIFF_REGULAR;
    int mapIndex = MAP_STREET;
    bool hostilesEnabled = true;
    int menuRow = 0;
    int killGoal = 30;
    bool matchWon = false, matchOver = false;
    float supplyTimer = 12.0f;
    float difficultyHealth = 1.0f, difficultyDamage = 1.0f, difficultySpread = 1.0f;
    float difficultyReaction = 1.0f, difficultySpeed = 1.0f;
    Vec3 playerSpawn{0, 0, 25};
    Vec3 enemySpawns[12];
    int enemySpawnCount = 0;
    float hitmarker = 0;
    bool hitmarkerHead = false;
    float fovNow = 80;
    bool demoAds = false, demoReload = false;
    int startWeapon = -1;
    int faceArg = -1;
    bool demoStatic = false;
    bool freecam = false;       // --freecam x,y,z,yaw,pitch (debug screenshots)
    Vec3 freecamPos;
    float freecamYaw = 0, freecamPitch = 0;

    std::vector<Enemy> enemies;
    std::vector<Casing> casings;
    std::vector<DropMag> droppedMags;
    ViewmodelState vm;
    std::vector<Grenade> grenadesList;
    std::vector<Pickup> pickups;
    std::vector<DamageInd> dmgInds;
    std::vector<FeedEntry> feeds;
    std::vector<LightFx> lightFx;
    std::vector<Lamp> lamps;

    Shader sceneShader, shadowShader, vmShader, skyShader;
    ShadowMap shadow;
    GLuint skyVao = 0, skyVbo = 0;

    Texture texGround, texAsphalt, texConcrete, texMetal, texWood, texSand, texWhite;
    Texture texSoft, texMuzzle, texFlash, texHole, texVignette, texCamo, texScopeMask;
    MatMaps matMaps[MAT_COUNT];
    PostPipeline post;
    bool postEnabled = true;
    int gfxQuality = 2;      // 0 LOW, 1 MEDIUM, 2 HIGH
    float renderScale = 1.0f;       // internal resolution factor (dynamic-resolution governor adjusts this)
    float govAcc = 0, govCool = 0, govFail = 1.1f;   // governor state: frame-time accumulator, cooldown, scale that was too slow
    int govN = 0, govGood = 0;
    bool autoScale = true;
    float gfxExposure = 1.18f;
    float gfxBloom = 0.60f;
    float gfxVignette = 0.34f;
    Font fontBig, fontSmall;
    HUD hud;
    ParticleSystem fx, vmFx;
    Audio audio;

    Mesh levelMeshes[MAT_COUNT];
    Mesh cubeMesh, cylMesh, sphereMesh;
    Mesh vmGun[WEAPON_COUNT][VMM_COUNT];
    Mesh vmHandMesh, vmMagMesh;
    Mesh vmMag[WEAPON_COUNT];                  // detachable magazine / ammo box / rounds clip per weapon
    Mesh vmHandG22, vmHandG22Sleeve;           // pistol support hand
    Mesh vmHandSleeve, vmExtra[WEAPON_COUNT];   // left hand sleeve; per-weapon moving part (mag / slide / barrels / bolt)
    Mesh faceMeshes[FACE_COUNT];
    Texture faceSheet;
    bool faceSheetOk = false;

    std::vector<AABB> colliders;
    std::vector<Ramp> ramps;          // sloped wedges, see collision.h
    CollisionGrid colGrid;
    bool colTest = false;             // --coltest
    NavGrid nav;
    bool aiDebug = false, aiDbgInit = false;
    float aiDbgT = 0;
    float difficultyAim = 1.0f, difficultyTactics = 1.0f;

    Mat4 shadowVP;
    Vec3 sunDir = normalize(Vec3(-0.42f, 0.36f, -0.84f));
    Vec3 sunColor{1.05f, 0.72f, 0.42f};
    Vec3 ambient{0.33f, 0.345f, 0.41f};
    Vec3 fogColor{0.34f, 0.28f, 0.25f};
    float fogDensity = 0.0125f;
    float pointPos[12 * 4]{};
    float pointColor[12 * 3]{};
    int pointCount = 0;
    float muzzleLightT = 0;
    Vec3 muzzleLightPos;

    Net net;
    int netChoice = 0;          // 0 OFF, 1 HOST, 2 JOIN
    int netMode = 0;            // 0 LAN CO-OP, 1 LAN TEAM
    std::string playerName = "PLAYER";
    std::string joinIp;         // empty = auto-discover on the LAN, otherwise direct join to this IPv4
    float netBotT = 0;
    int pauseRow = 0;
    bool showScores = false;
    std::string menuNotice;
    float menuNoticeT = 0;
    int netKills = 0, netDeaths = 0;
    bool creditKill = true;
    bool netAutoDeploy = false;
    int nextEnemyNetId = 1;

    Vec3 spawnPoints[9] = {
        {-26, 0, -25}, {26, 0, -25}, {-30, 0, 5}, {30, 0, 3},
        {0, 0, -31}, {-24, 0, 21}, {24, 0, 23}, {-15, 0, -31}, {15, 0, -31}
    };
};
