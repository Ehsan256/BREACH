#pragma once
// Reload state machine (pure logic, no rendering / audio): shared by Game and the headless test (weapon_test.cpp).
//
//   MAG_OUT  -> hand goes to the magwell, mag is pulled out            (event MAG_CLEAR when the mag is free)
//   MAG_SWAP -> old mag is dropped (event DROP_MAG), new one is brought from the belt
//   MAG_IN   -> new mag is inserted; ammo is committed ONCE when this phase completes (event COMMIT)
//   CHARGE   -> bolt / slide rack (only on an EMPTY reload for mag guns, always for bolt/pump guns)
//   RETURN   -> hand returns to the grip, then the reload is finished (event DONE)
//
// Cancelling (weapon switch, grenade, melee) before COMMIT leaves ammo untouched. Sprinting does not cancel a reload.

#include "math.h"

enum ReloadPhase { RP_NONE = 0, RP_MAG_OUT, RP_MAG_SWAP, RP_MAG_IN, RP_CHARGE, RP_RETURN, RP_COUNT };

enum ReloadEvent {
    RE_STARTED   = 1,
    RE_BOLT_OPEN = 2,     // bolt guns: open the action (plays at t=0)
    RE_MAG_CLEAR = 4,     // magazine is out of the well
    RE_DROP_MAG  = 8,     // old magazine leaves the hand and falls
    RE_COMMIT    = 16,    // ammo committed + magazine seated / rounds loaded
    RE_CHARGE    = 32,    // bolt / slide rack sound moment
    RE_DONE      = 64,
    RE_SHELL     = 128    // shell-by-shell guns: one shell was loaded (ammo +1)
};

struct ReloadState {
    int   phase = RP_NONE;
    float t = 0;                   // seconds since the reload started
    float total = 0;
    float dur[RP_COUNT] = {0, 0, 0, 0, 0, 0};
    bool  empty = false;           // mag was empty when the reload started
    bool  committed = false;       // one-shot: ammo already applied
    bool  dbgFrozen = false;       // viewmodel debug freeze (never touches ammo)
    int   fired = 0;               // ReloadEvent bits that already fired (each fires once)
    int   shellN = 0, shellDone = 0;   // shell mode: shells to load / already loaded
    int   capacity = 0;             // capacity when this reload began (never re-read a mutable build)
    float shellTime = 0.5f;         // duration and commit cadence use the same snapshot
    int   commitCount = 0;         // how many times ammo was committed during this reload (must stay <= 1)
};

struct ReloadProfile {
    float out, swap, in, ret;      // fractions of the weapon's reloadTime
    float charge;                  // seconds added on an empty reload (mag guns) ...
    bool  chargeAlways;            // ... or, for bolt/pump guns, a fraction of reloadTime that is always spent
    float dropAt, grabAt;          // fractions of the SWAP phase: old mag leaves the hand / new one is taken from the belt
    float chargeSndAt;             // fraction of CHARGE at which the rack sound plays
    bool  boltOpenSnd;             // bolt guns: sound at t=0 instead of a mag-out sound
    int   magKind;                 // 0 = detachable box mag / ammo box, 1 = rounds in hand
    bool  shell = false;           // tube-fed: one shell per 0.5 s, each committed on its own (ammo + 1)
};

struct WeaponState;
const ReloadProfile& reloadProfile(int weaponIdx);
// Trident commits a three-shot burst; holding the trigger starts another after
// a recovery interval. A canceled action must never retain pending shots.
void weaponBurstCancel(WeaponState& w);
float weaponShotCooldown(WeaponState& w,int weaponIdx,float rpm);

// Returns a non-zero event mask (RE_STARTED | events due at t=0) when the reload began, 0 when refused.
int  reloadStart(WeaponState& w, int weaponIdx);
// Advances time; returns the mask of events that fired during this step (in chronological order they were applied).
int  reloadAdvance(WeaponState& w, int weaponIdx, float dt);
// Cancels an active reload. Ammo is never touched. Returns true if a reload was active.
bool reloadCancel(WeaponState& w);
// Debug: puts the weapon into a frozen reload at fraction f (0..1) of the total time. Never changes ammo.
void reloadDebugFreeze(WeaponState& w, int weaponIdx, bool empty, float f);
// Phase start time inside the reload (seconds)
float reloadPhaseStart(const ReloadState& r, int phase);

// ====================================================================================================
//  Weapon overhaul helpers (plan 1.2 / 1.3 / 1.5): pure functions shared by Game and the headless test
// ====================================================================================================

// ---- learnable recoil pattern ----
// Shot n of a burst (n = 0 for the first bullet after RECOIL_RESET_T of silence). Returns the multiplier of the weapon's base kick
// (pitch, always up) and the sideways drift in units of the base kick (+ = right). Fully deterministic: no random numbers.
//   shots 0..3  : straight up, 1.00 / 1.15 / 1.30 / 1.20 x kick, no drift
//   shot  4 on  : climb settles to ~1.0 x, drift alternates left / right in blocks of two, growing slightly; each gun starts on its own side
static const float RECOIL_RESET_T = 0.38f;
static const float RECOIL_ADS_MUL = 0.65f;       // ADS keeps 65 % of the pattern
static const float RECOIL_GRIP_MUL = 0.80f;      // foregrip: -20 %
void recoilPatternStep(int weaponIdx, int shot, float& pitchMul, float& yawMul);

// ---- sprint-to-fire delay (seconds between leaving the sprint pose and the first shot) ----
float sprintFireDelay(int weaponIdx);

// ---- optics ----
enum Optic { OPT_IRON = 0, OPT_REDDOT = 1, OPT_ACOG = 2, OPT_SCOPE = 3, OPT_COUNT };
int  weaponStockOptic(int weaponIdx);            // what the gun ships with (M4 ACOG, MP7 red dot, M24 scope, the rest irons)
int  weaponOpticMask(int weaponIdx);             // bit i set = Optic i can be mounted (0 = none; the sniper keeps its scope and only changes zoom)
int  weaponOpticOf(int weaponIdx, int stored);   // effective optic; -1 / out-of-range / not allowed values fall back to the stock sight
float weaponSightFov(int weaponIdx, int optic, float hipFov);   // degrees while fully aimed
int  weaponNextOptic(int weaponIdx, int current);// B: iron -> red dot -> ACOG (only the allowed ones), wrapping
bool weaponCanSuppress(int weaponIdx);
bool weaponCanGrip(int weaponIdx);
static const float SUPPRESSOR_DMG_MUL = 0.92f;   // -8 %
static const float SUPPRESSOR_CAN_LEN = 0.17f;   // metres the muzzle moves forward

// ---- attachments on the wire: 3 small fields in one byte so old peers can simply mask them off ----
//   bits 0-1 optic+1 (0 = stock, 1..3 = iron / red dot / ACOG), bit 2 suppressor, bit 3 grip. Anything else is ignored.
int  packAttach(int optic, bool suppressor, bool grip);
void unpackAttach(int packed, int weaponIdx, int& optic, bool& suppressor, bool& grip);

// ---- M320 arming (plan 1.4): a 40mm round that touches anything closer than this to the muzzle is a dud ----
static const float LAUNCHER_ARM_DIST = 3.0f;

// ====================================================================================================
//  Plan 3 (B6 B7 B10 B11 B12 B19 B20 B21 B23): pure helpers, shared by Game and the headless test
// ====================================================================================================

// ---- B6: one buffered action. A press that arrives while the hands are busy (raise, melee, throw) is remembered for a short time
//          and runs the moment the hands are free; a newer press replaces it. Reload cancels never touch ammo (reloadCancel).
enum QueuedAction { QA_NONE = 0, QA_SWITCH, QA_GRENADE, QA_MELEE, QA_RELOAD };
static const float ACTION_QUEUE_TTL = 0.25f;       // GUESS: 0.25 s feels like a buffered input, long enough for the last quarter of a raise
struct ActionQueue {
    int   kind = QA_NONE;
    int   arg = 0;                                 // QA_SWITCH: weapon index
    float ttl = 0;
};
void queuePush(ActionQueue& q, int kind, int arg = 0);
// Advances the timer. Returns true once (and clears the queue) when an action is pending and `ready` is true.
bool queueTick(ActionQueue& q, float dt, bool ready, int& kind, int& arg);

// ---- B7: hip-fire bloom. Each hip shot adds `bloomPerShot` (radians, on top of spreadHip), capped at `bloomMax`,
//          and it relaxes at `bloomDecay` rad/s. Aiming scales the bloom away. All values are GUESSES (plan gives none).
float weaponBloomPerShot(int weaponIdx);           // rad
float weaponBloomMax(int weaponIdx);               // rad
float weaponBloomDecay(int weaponIdx);             // rad / s
float bloomAfterShot(int weaponIdx, float bloom);
float bloomRelax(int weaponIdx, float bloom, float dt);
float bloomAdsScale(float adsE);                   // 1 at the hip -> 0 fully aimed
float weaponAdsSettleTime(int weaponIdx);            // seconds to settle into the sights (same table as Game::adsDurationBase, shown in the arsenal)

// G releases the selected gadget; the drone is available only in PvP.
// Appended entries keep the historical ids stable (replays, loadouts, network lines).
enum GrenadeType { GT_FRAG = 0, GT_FLASH, GT_SMOKE, GT_DRONE, GT_AIR, GT_GUNSHIP, GT_ANTIAIR, GT_SENTRY, GT_DSHK, GT_DECOY, GT_SHOCK, GT_EMP, GT_STIM, GT_AMMO_CRATE, GT_COUNT };
static const int   GRENADE_START_COUNT = 3;
// Charges handed out on spawn / reset for the appended gadgets.
static const int   SHOCK_START_COUNT = 2, EMP_START_COUNT = 1, STIM_START_COUNT = 2, AMMO_CRATE_START_COUNT = 1;
static const float GRENADE_COOK_MAX = 2.4f;        // a frag held longer than its fuse goes off in the hand
const char* grenadeName(int type);
float grenadeFuse(int type);                       // seconds from the pin to the bang
float grenadeFuseAfterCook(int type, float cook);  // what is left after cooking `cook` seconds (>= 0)
bool  grenadeCookable(int type);                   // only the frag has a meaningful cook; flash / smoke start their fuse on release too

// ---- B11: flashbang
static const float FLASH_RADIUS = 18.0f;
static const float FLASH_BLIND_AI = 3.0f;          // plan: AI blind for 3 s
float flashPlayerBlind(float dist, float facingDot, bool los);   // seconds of white-out (0 = unaffected)
float flashEnemyBlind(float dist, bool los);                      // seconds the AI cannot see (0 = unaffected)
float flashWhiteAlpha(float blindLeft, float blindTotal);         // screen alpha: solid for the first third, then fades

// ---- B12: smoke volume
static const float SMOKE_RADIUS = 4.5f;            // GUESS
static const float SMOKE_LIFE = 14.0f;             // GUESS
static const float SMOKE_GROW = 1.4f;              // seconds to reach the full radius
static const float SMOKE_FADE = 3.0f;              // seconds at the end during which it thins out and stops blocking
struct SmokeVol { Vec3 pos; float age = 0; float radius = SMOKE_RADIUS; };
float smokeRadiusAt(const SmokeVol& s);            // 0 when expired; grows in, holds, then collapses
bool  smokeBlocksSegment(const SmokeVol& s, const Vec3& a, const Vec3& b);

// ---- B19: crosshair per weapon. Returns a style (settings.h chStyle values) used while the user's style is the default CROSS.
//          0 CROSS, 1 DOT, 2 CIRCLE, 3 T-SHAPE, 4 CROSS + DOT
int   weaponCrosshairStyle(int weaponIdx);
bool  weaponCrosshairFixed(int weaponIdx);         // true: the marker does not widen with spread (sniper dot)

// ---- B20: layered hit confirm (headshot tink, armour thud, kill ding). The caller plays every returned layer.
struct HitLayer { int snd; float vol, pitch; };
// variant: caller keeps it (starts at 0) so two hits in a row never use the same pitch slot
int hitConfirmLayers(bool head, bool kill, bool armored, int streak, int& variant, unsigned rnd, HitLayer out[4]);

// ---- B21: melee assist
static const float MELEE_ASSIST_CONE_DEG = 10.0f;  // plan: auto-target assist radius 10 degrees
float meleeLungeMax(int weaponIdx, int stage);     // metres of forward step (katana 1.1 / finisher 1.5, knife 0.7)
// Picks the target whose centre is inside the cone and within maxDist; returns its index or -1 (nearest wins)
int   meleeAssistPick(const Vec3& eye, const Vec3& fwd, const Vec3* centres, int n, float maxDist, float coneDeg);
// Distance to travel toward a target at `dist` (stop `gap` short of it), capped by the weapon's lunge
float meleeLungeDist(float dist, float gap, float maxLunge);

// ---- B23: shell ejection profile per weapon
enum EjectWhen { EJ_ON_FIRE = 0, EJ_ON_CYCLE, EJ_ON_PUMP, EJ_ON_OPEN, EJ_NONE };
struct EjectProfile { int when; float right, up, fwd, spin; };      // speeds in m/s along the gun's axes
EjectProfile weaponEjectProfile(int weaponIdx);

// ---- B2: shotgun reload shell in hand. c = fraction (0..1) of one 0.5 s shell cycle (pouch -> port). 1 = the shell is in the hand, 0 = hand empty.
int  shellInHandPhase(float c);

struct LauncherProfile {float speed,gravity,radius,damage,selfDamage,armDistance,fuse=4.f;};
LauncherProfile weaponLauncherProfile(int weapon);
