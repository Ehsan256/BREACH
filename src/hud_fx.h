#pragma once
// Combat feedback state (hit markers, damage numbers, kill feed, streak banners, scoreboard stats, ...).
// Behaviour lives in hud_fx.cpp as Game member functions; this header only holds plain data so game.h stays small.
#include "math.h"
#include "pvp_feedback.h"
#include <string>
#include <vector>

struct HfxDmgNum {                 // floating damage number anchored to a world point
    Vec3 pos;
    float amount = 0;              // accumulated damage (stacks while the same target keeps getting hit)
    float t = 0, maxT = 1.15f;     // time left / lifetime
    float pop = 0;                 // 1 -> 0 scale pop right after (re)hit
    bool head = false, crit = false, kill = false, limb = false;   // head = orange number, limb = pale (weapon part multiplier, plan 1.1)
    int target = 0;                // enemy netId (0 = unknown, never stacks)
    float xo = 0;                  // sideways drift in pixels
    float age = 0;                 // seconds since the last hit that fed this number
};

struct HfxKillEntry {              // one line of the top-right kill feed
    std::string killer, victim, weapon;
    bool head = false, byYou = false, victimYou = false;
    float t = 0;
    int kTeam = -1, vTeam = -1;    // PvP team tags (pvp.h) -> team coloured names, -1 = none
};

struct HfxBanner {                 // DOUBLE KILL / KILLING SPREE ...
    std::string text;
    Vec4 col;
    float t = 0, maxT = 2.4f;
    int points = 0, icon = 30;     // UiIcon of the medal card (default ICON_MEDAL_MULTIKILL)
};

struct HfxPop {                    // small score text rising next to the crosshair
    std::string text;
    Vec4 col;
    float t = 0, maxT = 1.6f;
};

struct HfxBlip {                   // an unsuppressed shot: red on the compass / minimap while it fades
    int key = 0;                   // player id, or enemy netId
    bool player = false;
    Vec3 pos;
    float t = 0;
};

struct HudEquip {                  // one equipment cell (Game::hudEquipment)
    int type = 0, count = 0;       // GrenadeType
    bool selected = false, fieldUpgrade = false, broken = false;
    float charge = 0;              // field upgrade ring, 0..1
    int key = 0;                   // virtual key of this slot (class equipment), 0 = shared use / switch keys
    const char* label = "";
};

struct HudStreak {                 // one scorestreak row (Game::hudStreaks)
    int icon = 0, have = 0, need = 0;
    bool ready = false, next = false;   // next = the one the use key activates
    const char* name = "";
};

// CPU clipped HUD geometry for rotated map content (hud_gameplay.cpp)
struct HUD;
struct HudVertex;
// While radius > 0 the three calls below also clip to this circle (round minimap).
void hudClipCircle(float cx, float cy, float radius);
void hudClipPoly(HUD& hud, const HudVertex* verts, int count, float x0, float y0, float x1, float y1);
void hudClipQuad(HUD& hud, const Vec2 p[4], const Vec4& color, float x0, float y0, float x1, float y1);
void hudClipLine(HUD& hud, const Vec2& a, const Vec2& b, float thickness, const Vec4& color, float x0, float y0, float x1, float y1);

// armor vest: absorbs ARMOR_ABSORB of every incoming hit until the vest points run out (plan 4.2)
static const float ARMOR_ABSORB = 0.60f;
static const float ARMOR_MAX = 250.0f;
static const float ARMOR_VEST = 100.0f;      // points from a vest pickup
static const float ARMOR_SUPPLY = 60.0f;    // points from an armored supply crate

struct HfxStats {                  // per run (reset by resetGame)
    int shotsFired = 0, shotsHit = 0, deaths = 0, bestStreak = 0, bestCombo = 0;
    float damageTaken = 0;
};

struct HfxWaveSnap {               // counters at the start of the current wave
    int kills = 0, headshots = 0, shots = 0, hits = 0, score = 0;
    float t0 = 0, dmgTaken = 0;
};

struct HfxSummary {                // end-of-wave card
    bool zombie = false;
    int wave = 0, kills = 0, headshots = 0, accuracy = -1, score = 0, bonus = 0;
    float time = 0, t = 0, maxT = 0;
};

struct HudFx {
    PvpKillFeedback pvpKill;
    PvpMedalFeedback pvpMedals;
    std::vector<HfxDmgNum> nums;
    std::vector<HfxKillEntry> killFeed; // newest first, max 5
    std::vector<HfxBanner> banners;
    std::vector<HfxPop> pops;
    HfxStats stats;
    HfxWaveSnap snap;
    HfxSummary sum;

    // hit marker (X at the crosshair): driven by hudFxHitmarker
    float hmT = 0, hmDur = 0.22f;
    bool hmHead = false, hmKill = false;
    int hmArmor = 0;                    // 0 flesh, 1 armor hit, 2 armor break
    int armorWatch = 0;                 // PvP victim whose armor we are chipping
    float armorWatchT = 0;
    std::vector<HfxBlip> blips;
    float prevHitmarker = 0;
    bool hmFresh = false;               // hudFxHitmarker ran this frame (stops hudFxUpdate from re-triggering on the legacy hitmarker timer)
    float lastHitSnd = -1.0f;           // gameTime of the last hit tick sound (shotgun pellets must not stack 9 sounds)
    int lastHitShot = -1;               // shotsFired value of the last shot that scored a hit (accuracy counts one hit per trigger pull)

    // combo / streak
    float lastKillTime = -99.0f;
    int combo = 0;                      // kills inside the combo window
    int streak = 0;                     // kills since the last death

    // low health / pickups
    float lowK = 0;                     // smoothed 0..1 low-health strength
    float hbT = 0, hbPulse = 0;         // heartbeat timer / visual pulse (1 -> 0)
    float armorFlash = 0, healFlash = 0;
    float regenCarry = 0;

    // last thing that hurt the player (for the death line in the kill feed)
    std::string lastAttacker, lastAttackerWeapon;
    float runT0 = 0;                    // gameTime at deploy (scoreboard clock)

    // weapon label override for damageEnemy callers that are not the equipped gun (grenade, launcher, knife)
    const char* srcTag = nullptr;
    bool nextLimb = false;              // tryFire: the next damageEnemy hit a limb (damage number colour)

    // LAN: who is credited for the next damageEnemy call (set by netHandleEvents)
    std::string shooter;
    int shooterWeapon = -1;

    // MW4_HUDDBG: bit 1 fake events, 2 scoreboard, 4 wave summary card, 8 low health, 16 low ammo, 32 empty mag, 128 banners + score pops, 64 pickups, 256 auto-kill
    int dbg = -1;
    float dbgT = 0, dbgT2 = 0;
};
