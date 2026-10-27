#pragma once
// Enemy soldier types (plan 3.2 / 3.3 / 3.6). All balance numbers of the types live in the table in enemy_types.cpp.
#include "audio.h"

struct EnemyTypeDef {
    const char* name;
    // ---- stats, as multipliers on the plain soldier values of spawnEnemy() (RIFLEMAN = 1 everywhere = balance unchanged)
    float hp;               // x health
    float speed;            // x move speed
    float dmg;              // x damage of one enemy bullet
    float armor;            // x damage taken from non-head hits (1 = none)
    // ---- weapon: a burst is burstMin + rnd*burstVar rounds, burstGap seconds apart; fireMin..fireMax seconds between bursts
    int burstMin, burstVar;
    float burstGap;
    float fireMin, fireMax;
    float spread;           // x aim spread
    float prefMin, prefMax; // preferred distance to the player (0 = keep the role based value of spawnEnemy)
    float range;            // maximum distance at which it starts shooting
    SoundId shotSnd;        // shot sound, volume, pitch
    float shotVol, shotPitch;
    // ---- survival spawn mix
    int unlockWave;         // first wave the type can appear in
    float chance;           // chance per spawn once unlocked
    int maxAlive;           // cap of simultaneously living enemies of this type
};

const EnemyTypeDef& enemyTypeDef(int type);

// ---- D8 enemy callouts (Game::enemyBark; all use existing audio ids, only pitch / volume / rate differ)
enum AiBark { BARK_ALERT = 0, BARK_RELOAD, BARK_GRENADE, BARK_MAN_DOWN, BARK_FLANK, BARK_COUNT };
// ---- D6 hearing model: how far (m) a noise carries to enemies. Gunfire radii are the pre-existing player values.
enum AiNoise { NOISE_RIFLE = 0, NOISE_SMG, NOISE_PISTOL, NOISE_SHOTGUN, NOISE_SNIPER, NOISE_HEAVY, NOISE_KNIFE, NOISE_EXPLOSION,
               NOISE_FOOT_WALK, NOISE_FOOT_SPRINT, NOISE_FOOT_CROUCH, NOISE_COUNT };
float aiNoiseRadius(int noiseKind, bool suppressed);                       // suppressors halve gunfire radius; footsteps ignore it
float aiFootstepNoise(bool sprinting, bool crouched, float hspeed);        // radius of the player's footsteps (0 = silent)
void aiStuckStats(int& events, int& recoveries);                           // D14: process-wide stuck events / recoveries (--aidebug, tests)

