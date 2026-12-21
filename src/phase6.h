#pragma once
// Phase 6 (docs/PHASE6.md): BLACK BOX + CONVOY AMBUSH modes, Mutation
// Draft (Zombie/Gauntlet) and dynamic map events. Pure rules, no GL /
// Game dependency; PvpMatch integration lives in phase6.cpp, Game glue
// in phase6_game.cpp. Mode ids appended to PvpMode (pvp.h), never reorder.
#include "math.h"
#include "match_settings.h"
#include "death_race.h"
#include <string>
#include <vector>

struct PvpMatch;
namespace p6 {

constexpr int BLACKBOX = 24, CONVOY = 25;
inline bool isPhase6Mode(int mode) { return mode == BLACKBOX || mode == CONVOY; }
bool enabled(const matchset::Config& cfg, int mode);   // host toggle per mode

// ---- #9 BLACK BOX: FFA. One case at mid-map; the carrier scores
// 1 pt/s, first to 50 (6:00 backstop; audit retune - 120 at 0.82x with
// 100 HP vs rifle hunters was unreachable and always timed out). The
// carrier is permanently marked (beacon + edge marker), slowed to
// 0.90x, granted +50 armor on pickup and pistol-only: the case rides in
// the off hand, auto-equipped locally and sealed host-side (rifles,
// launchers, grenades, streaks) -- without that, a rifle carrier
// out-trades every challenger and the mode snowballs. Killing the
// carrier pays a +5 bounty and a 0.5 s exclusive pickup window. Death
// drops the case where the carrier fell; an untouched case returns to
// mid after 20 s so it cannot be lost in a corner.
constexpr int BB_TARGET = 50;
constexpr float BB_TIME = 360.f, BB_PICKUP_R = 1.9f, BB_SLOW = .90f;
constexpr float BB_ARMOR = 50.f;        // armor floor granted on pickup
constexpr int BB_KILL_BOUNTY = 5;       // points for killing the carrier
constexpr float BB_RETURN_AFTER = 20.f;
constexpr float BB_KILLER_WINDOW = .5f; // killer-exclusive pickup window after a drop
constexpr float BB_PULSE_EVERY = 5.f;   // bot hunters get a last-known pulse, not wallhack
constexpr int BB_HUNTERS = 3;           // max bots pulse-hunting at once
inline float bbSpeedScale(bool carrier) { return carrier ? BB_SLOW : 1.f; }
// During the killer window only the killer may pick the case up; with no
// killer (suicide/world) the window blocks everyone briefly.
inline bool bbPickupAllowed(float now, float windowUntil, int killerId, int id) {
    return now >= windowUntil || id == killerId;
}

// ---- #10 CONVOY AMBUSH: team 0 escorts a moving truck (guns + two
// Death Race escort cars as mobile cover) along the map route; team 1
// are INFECTION INFECTED ambushers -- real infected classes (Runner /
// Spitter / Brute / Screamer / Harpy / Teleporter / Knightmare /
// Stalker / Mind Controller / Shape Shifter) with claws and class
// stats, never generic zombies. The truck rolls only while an escort
// is near and no ambusher contests it. Escort wins by delivering the
// truck; ambushers win by destroying it or running out the clock.
// Respawn waves: escort every 8 s, infected every 12 s.
// Long-route retune: the dedicated AMBUSH PASS route is ~1,112 m
// (about half a Death Race lap). At the 3.0 m/s cap that is 6.2 min
// of pure rolling, ~7-8 min contested, inside a 10:00 clock.
// CV_MIN_DELIVERY (360 s) keeps the speed formula honest on any
// shorter authored route. Truck HP/repair scale with the exposure.
constexpr float CV_TIME = 600.f, CV_TRUCK_HP = 2600.f, CV_TRUCK_SPEED = 3.0f;
constexpr float CV_MIN_DELIVERY = 360.f, CV_CHECKPOINT_REPAIR = 450.f;
constexpr float CV_ESCORT_R = 10.f, CV_CONTEST_R = 7.f, CV_CLAW_R = 3.4f;
constexpr float CV_ESCORT_WAVE = 8.f, CV_INFECTED_WAVE = 12.f;
constexpr float CV_CAR_HP = 1400.f;   // DeathRaceCar health, reused as-is
constexpr int CV_CHECKPOINTS = 3;     // route fractions 1/3, 2/3, finish
// Infected class for an ambusher: their Infection selection when set,
// else a rotating roster so bots cover the whole class list.
int convoyClass(int selected, int slot);
// Claw damage an infected class deals the truck/cars per strike
// (class claw damage, capped so a Brute cannot solo the truck).
float convoyTruckClawDamage(int kind);
// Truck motion: needs an escort near; one LOS contester slows it to
// 40% (never a permanent freeze), two or more stop it.
float convoySpeedScale(int escortsNear, int ambushersNear, float hp);
bool convoyTruckRolls(int escortsNear, int ambushersNear, float hp);
// Effective rolling speed for a route of this length (min-delivery cap).
float convoyTruckSpeed(float routeLength);
// Legacy route-geometry check, kept for the pure-rule tests. Real
// maps no longer borrow a route: CONVOY only runs on the dedicated
// authored-route map (level_convoy.cpp, PvpRules::convoyAuthored).
bool convoyRouteViable(const std::vector<Vec3>& team0, const std::vector<Vec3>& team1,
                       const std::vector<Vec3>& points);
// Next respawn-wave time at/after `now` for a side (0 escort, 1 infected).
float convoyWaveAt(float now, int team);

// ---- #11 Mutation Draft: at each Zombie/Gauntlet wave start every
// player drafts 1 of 3 upgrades (deterministic offer per seed/wave/
// player, LAN clients request MI MD, host validates, bots auto-pick).
enum Mutation { MUT_DAMAGE = 0, MUT_SPEED, MUT_STAMINA, MUT_HEALTH,
                MUT_DROPKICK, MUT_GRAPPLE, MUT_AMMO, MUT_REGEN,
                MUT_ARMOR, MUT_MELEE, MUT_COUNT };
const char* mutationName(int mut);
const char* mutationDesc(int mut);
constexpr int DRAFT_CHOICES = 3;
constexpr float DRAFT_SECONDS = 14.f;
// The 3 offered mutations (distinct, deterministic).
void draftOffer(unsigned seed, int wave, int playerId, int out[DRAFT_CHOICES]);
bool draftOfferContains(unsigned seed, int wave, int playerId, int mut);
int draftBotPick(unsigned seed, int wave, int playerId);   // auto-pick index 0..2
struct MutationStacks { int n[MUT_COUNT] = {}; int total() const; };
float mutDamageScale(const MutationStacks& s);    // +12% / stack
float mutSpeedScale(const MutationStacks& s);     // +5% / stack
float mutStaminaScale(const MutationStacks& s);  // drain x0.85 / stack
float mutMaxHealth(const MutationStacks& s);      // 100 + 25 / stack
float mutDropkickScale(const MutationStacks& s);  // +25% / stack
float mutGrappleCooldown(const MutationStacks& s);// 4 s x0.75 / stack
float mutRegenPerSec(const MutationStacks& s);    // +1.5 hp/s / stack
float mutArmorGrant(const MutationStacks& s);     // +25 armor / stack (on pick)
float mutMeleeScale(const MutationStacks& s);     // +30% / stack

// ---- #12 Dynamic map events: timed, announced 10 s ahead, host-owned
// and replicated on the PV P6 extension. Sealed in modes with their
// own scripted clocks/bodies (see eventModeAllowed).
enum MapEvent { EV_NONE = 0, EV_AIRDROP, EV_STORM, EV_BLACKOUT,
                EV_OVERCLOCK, EV_COUNT };
const char* mapEventName(int ev);
constexpr float EV_FIRST_AT = 60.f, EV_EVERY = 85.f, EV_WARN = 10.f, EV_DURATION = 32.f;
bool eventModeAllowed(int pvpMode);
// Deterministic event kind for the n-th event of a match (never repeats
// the previous kind back-to-back).
int eventKindFor(unsigned seed, int index);
float eventStartAt(int index);   // match time the index-th event begins
// Effect scales while an event is live (1 / neutral otherwise).
float eventSpeedScale(int ev);       // storm .88, overclock 1.15
float eventBotSightScale(int ev);    // blackout .45 (bots react)
float eventWindPush(int ev);         // storm lateral push m/s

// Swing-driven truck/car claw (host): ambusher only, class cadence,
// truck-box reach. Returns damage dealt (0 = whiff / on cooldown).
// Standing near the truck no longer auto-damages it.
float convoyTruckClaw(PvpMatch& m, int playerId);
} // namespace p6

struct P6Event {   // drained by the glue (feed / audio / progression)
    enum Type { BB_PICKUP, BB_DROP, BB_RETURN, CV_CHECKPOINT, CV_TRUCK_DOWN,
                CV_CAR_DOWN, EV_WARN, EV_START, EV_END, EV_AIRDROP_TAKEN,
                CV_TRUCK_CLAW } type = BB_PICKUP;   // a=player b=damage (swing feedback)
    int a = 0, b = 0;
};

// Replicated Phase 6 state (PV snapshot "P6" extension, pvp.cpp).
struct P6State {
    // BLACK BOX
    int carrier = -1;
    Vec3 casePos; bool caseHome = true;
    float caseIdle = 0, scoreAcc = 0, pickupGraceUntil = 0;
    int dropKiller = -1;             // killer-exclusive pickup window owner
    Vec3 lastKnownPos; float lastKnownAt = -99.f;   // bot pulse-hunting (host-only)
    // CONVOY AMBUSH
    Vec3 truckPos; float truckYaw = 0, truckHp = p6::CV_TRUCK_HP;
    float truckProg = 0;             // 0..1 along the route
    int checkpoint = 0;              // checkpoints passed (0..3)
    bool truckMoving = false, truckContested = false;
    float truckSpeedScale = 0;       // 0 / .4 / 1 contest scale (HUD)
    // Host-only world knowledge written by the glue each frame (never
    // replicated): LOS-verified contesters and a blocked route ahead.
    // contestKnown=false (pure tests) falls back to distance+height.
    bool contestKnown = false, routeBlocked = false;
    std::vector<int> contestIds;
    DeathRaceCar cars[2];            // escort cars (Death Race reuse)
    float clawReady[16] = {};        // host-only per-slot truck claw cadence
    // Dynamic events
    int evKind = p6::EV_NONE, evIndex = 0, evSerial = 0;
    float evUntil = 0; Vec3 evPos; bool evTaken = false, evWarned = false;
    std::vector<P6Event> events;     // host-drained, not replicated
    void reset(int mode);
};
