#pragma once
#include "gl_loader.h"
#include "net.h"
#include "render.h"
#include "material_ids.h"
#include "ballistic_world.h"
#include "audio.h"
#include "math.h"
#include "collision.h"
#include "nav.h"
#include "weapon_logic.h"
#include "settings.h"
#include "rpg.h"
#include "dropkick.h"
#include "flint_knock.h"
#include "revive.h"
#include "ui/hud_widgets.h"
#include "hud_fx.h"
#include "pvp.h"
#include "evolution_decoy.h"
#include "evolution_dogs.h"
#include "evolution_chaos.h"
#include "evolution_replay.h"
#include "evolution_rivalry.h"
#include "match_settings.h"
#include "mutators.h"
#include "throwing_knife.h"
#include "pvp_postmatch.h"
#include "upgrade.h"
#include "pve_balance.h"
#include "run_progress.h"
#include "player_recovery.h"
#include "traversal.h"
#include "night_city.h"
#include "locomotion.h"
#include "body_graph.h"
#include <array>
#include "lobby.h"
#include "progression.h"
#include "armory.h"
#include "armory_game.h"
#include "armory_ui.h"
#include "loadout.h"
#include "armory_preview.h"
#include "extraction.h"
#include "extraction_ammo.h"
#include "extraction_life.h"
#include "extraction_combat.h"
#include "extraction_director.h"
#include "extraction_effects.h"
#include "experience.h"
#include "air_support.h"
#include "air_effects.h"
#include "gunship.h"
#include "anti_air.h"
#include "wooden_palace.h"
#include "palace_hazards.h"
#include "wave_support.h"
#include "coop_tactics.h"
#include "palace_structure.h"
#include "rocket_riot_cover.h"
#include "rocket_riot_game.h"
#include "knockout.h"
#include "christmas_game.h"
#include "christmas_combat.h"
#include "christmas_structure.h"
#include "level_christmas.h"
#include "level_knockout.h"
#include "level_skyfall.h"
#include "level_convoy.h"
#include "rocket_riot_events.h"
#include "rocket_riot_movement.h"
#include "combat_reactions.h"
#include "hunt.h"
#include "hunt_net.h"
#include "hunt_world.h"
#include "weapon_handling.h"
#include "train_layout.h"
#include "train_game.h"
#include "hvt_game.h"
#include "gauntlet_mode.h"
#include "death_race_game.h"
#include "squad_support.h"
#include "sentry_render.h"

#include <windows.h>
#include <string>
#include <memory>
#include <vector>
#include <functional>

static const int DEFAULT_W = 1600;
static const int DEFAULT_H = 900;

enum GameState { ST_MENU, ST_PLAY, ST_PAUSE, ST_DEAD };
enum VmMat { VMM_METAL = 0, VMM_TAN, VMM_BLACK, VMM_GLOVE, VMM_SLEEVE, VMM_COUNT };
enum GameMode { MODE_SURVIVAL = 0, MODE_DEATHMATCH, MODE_PRACTICE, MODE_ZOMBIE, MODE_EXTRACTION, MODE_GAUNTLET, MODE_COUNT };
enum Difficulty { DIFF_RECRUIT = 0, DIFF_REGULAR, DIFF_VETERAN, DIFF_ELITE, DIFF_COUNT };
enum MapId { MAP_STREET = 0, MAP_DOCK, MAP_DESERT, MAP_NIGHT, MAP_TOWER, MAP_COUNT };

static const char* MODE_NAMES[MODE_COUNT] = { "SURVIVAL", "DEATHMATCH", "PRACTICE", "ZOMBIE", "EXTRACTION MODE", "GAUNTLET" };
static const char* MODE_DESC[MODE_COUNT] = {
    "HOLD THE COMPOUND AGAINST ESCALATING WAVES",
    "FRAG RACE - REACH THE KILL TARGET BEFORE YOU FALL",
    "FREE ROAM - NO WAVES, NO PRESSURE",
    "ZOMBIE ROUNDS - SHAMBLERS, RUNNERS AND BRUTES IN EVER HARDER WAVES",
    "BLACKWATER QUARANTINE - A HORROR CAMPAIGN FOR SOLO OR LAN CO-OP",
    "BOSS RUSH - DEFEAT ESCALATING BOSS WAVES BEFORE THE TIMER RUNS OUT"
};
static const char* DIFF_NAMES[DIFF_COUNT] = { "RECRUIT", "REGULAR", "VETERAN", "ELITE" };
static const char* MAP_NAMES[MAP_COUNT] = { "BLACKOUT STREET", "DOCKYARD", "DESERT OUTPOST", "NIGHT DEPOT", "BREACH TOWER" };   // legacy; use mapDisplayName()
// MapDef registry (mapdef.cpp). MAP_COUNT = the 5 shipped maps (menu cycle); the registry also holds hidden maps (MAP_GREYBOX = --map 5).
enum { MAP_GREYBOX = MAP_COUNT };
const char* mapDisplayName(int id);
int mapDefCount();                         // all registered maps incl. hidden
int mapMenuStep(int cur, int dir);         // next menu-visible map in direction dir (+1 / -1)
#include "weapon_roster.h"
#include "world_war.h"
static const char* WEAPON_SHORT[] = { "M4A1", "M134", "M24", "KATANA", "SPAS", "M320", "MP7", "AK47", "DEAGLE", "SPECTRE", "BASTION", "THUNDER", "SANDSTORM", "M1 GARAND", "THOMPSON", "KAR98K", "MP40", "RPG-7", "KESTREL", "TRIDENT", "ATLAS", "FRONTIER", "COACH", "MARSHAL", "AR-01 VANGUARD", "AR-02 MORROW", "AR-03 BASTION", "AR-04 KESTREL", "AR-05 SABLE", "AR-06 REDWOOD", "AR-07 NOMAD", "AR-08 HALCYON", "AR-09 CINDER", "AR-10 AEGIS", "SMG-01 PIPER", "SMG-02 MANTIS", "SMG-03 SWITCHBACK", "SMG-04 VESPER", "SMG-05 ROOK", "SMG-06 LUMEN", "SMG-07 BADGER", "SMG-08 WISP", "SG-01 MASTIFF", "SG-02 BREACH", "SG-03 RIPTIDE", "SG-04 IRONCLAD", "SG-05 UNDERTOW", "SG-06 THUNDERHEAD", "SR-01 LONGVIEW", "SR-02 GLACIER", "SR-03 MONARCH", "SR-04 NIGHTJAR", "SR-05 PEREGRINE", "SR-06 COLOSSUS", "LMG-01 ATLAS", "LMG-02 GOLIATH", "LMG-03 DRUMLINE", "LMG-04 FORGE", "LMG-05 TEMPEST", "LMG-06 BULWARK", "RV-01 OUTLAW", "RV-03 KINGSNAKE", "RV-04 PILGRIM", "SP-01 JAVELIN", "SP-02 CYCLONE", "SP-03 QUAKE", "SP-04 ASTERION", "AR-11 HARRIER", "BR-12 IRONWOLF", "BP-13 NIGHTFALL", "CAR-14 SIDEWINDER", "AR-15 LANCER", "SM-09 FIREFLY", "SM-10 RICOCHET", "PDW-11 HORNET", "SM-12 WHIRLWIND", "SG-07 DOORBREAKER", "SG-08 JACKHAMMER", "SG-09 SAWBUCK", "DMR-07 SENTINEL", "SR-08 WHITEOUT", "SR-09 BLACKFIN", "LM-07 CITADEL", "LM-08 CHAINSAW", "LM-09 LONGHORN", "SP-05 MANTICORE", "SP-06 FUSEBOX", "FLINT-KNOCK" };
static_assert(sizeof(WEAPON_SHORT)/sizeof(WEAPON_SHORT[0])==WEAPON_COUNT,"Every weapon needs a short name");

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
    // damage model (plan 1.1): linear falloff from falloffStart to falloffEnd metres down to minMul, then flat (the ray ends at `range`)
    float falloffStart, falloffEnd, minMul;
    float headMul, limbMul;                 // per-weapon head / limb multipliers (torso 1.0, neck 1.5 stay global)
};

static const WeaponDef WEAPONS[] = {
    { "M4A1 CARBINE", 30, 120, 240, 30.0f, 720.0f, true,  deg2rad(1.85f), deg2rad(0.16f), 2.10f, 1.00f, 240.0f, 58.0f, 0, 1, 1, 0.0f, 120.0f, 0.65f, 2.0f, 0.70f },
    { "M134 MINIGUN", 150, 300, 600, 18.0f, 1200.0f, true, deg2rad(3.60f), deg2rad(1.10f), 5.50f, 0.50f, 180.0f, 52.0f, 0, 1, 0, 0.0f, 1.0f, 1.00f, 1.6f, 0.70f },
    { "M24 SNIPER", 5, 10, 20, 115.0f, 60.0f, false, deg2rad(3.20f), deg2rad(0.02f), 3.48f, 2.40f, 400.0f, 22.0f, 0, 1, 2, 0.0f, 1.0f, 1.00f, 2.4f, 0.90f },
    { "KATANA",        0,   0,   0,   0.0f, 90.0f, false, 0.0f, 0.0f, 0.01f, 0.0f, 2.90f, 70.0f, 1, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // Nine pellets: 405 for a full close-range pattern in PvE; versus players see versusDamageMul().
    { "SPAS-12", 6, 18, 36, 45.0f, 70.0f, false, deg2rad(6.80f), deg2rad(4.30f), 3.30f, 2.60f, 30.0f, 60.0f, 0, 9, 0, 8.0f, 18.0f, 0.10f, 1.4f, 0.80f },
    // 40mm launcher: no direct damage, the projectile itself detonates
    { "M320 LAUNCHER", 4, 16, 32, 0.0f, 40.0f, false, deg2rad(1.20f), deg2rad(0.55f), 1.9975f, 2.30f, 320.0f, 52.0f, 2, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // 4.6mm PDW: light bullets, very fast, tight hip spread, small recoil, red dot
    { "MP7 SMG", 40, 120, 240, 21.0f, 900.0f, true,  deg2rad(1.30f), deg2rad(0.28f), 1.70f, 0.38f, 150.0f, 64.0f, 0, 1, 1, 0.0f, 30.0f, 0.55f, 1.8f, 0.75f },
    // 7.62x39: heavy hitter, heavy climb, irons
    { "AK-47", 30, 90, 210, 37.0f, 600.0f, true,  deg2rad(2.30f), deg2rad(0.26f), 2.35f, 1.45f, 230.0f, 62.0f, 0, 1, 0, 0.0f, 100.0f, 0.70f, 2.0f, 0.72f },
    // .50 AE hand cannon: semi-auto, strong kick, quick to raise
    { "DEAGLE .50", 7, 21, 42, 75.0f, 180.0f, false, deg2rad(2.10f), deg2rad(0.12f), 1.95f, 2.15f, 170.0f, 64.0f, 0, 1, 0, 18.0f, 75.0f, 0.60f, 2.0f, 0.75f },
    // Operator signature weapons: exceptional output, with distinct ammunition and handling costs.
    { "SPECTRE .300", 35, 72, 144, 40.0f, 650.0f, true, deg2rad(1.30f), deg2rad(0.10f), 2.55f, 0.90f, 280.0f, 58.0f, 0, 1, 1, 90.0f, 220.0f, 0.80f, 2.1f, 0.85f },
    { "BASTION 7.62", 90, 192, 288, 32.0f, 750.0f, true, deg2rad(3.00f), deg2rad(0.32f), 5.20f, 1.60f, 320.0f, 58.0f, 0, 1, 1, 140.0f, 280.0f, 0.85f, 1.8f, 0.90f },
    { "THUNDER-12", 12, 24, 48, 15.0f, 180.0f, true, deg2rad(5.20f), deg2rad(3.20f), 3.65f, 2.30f,  45.0f, 60.0f, 0, 10, 1, 12.0f, 32.0f, 0.18f, 1.4f, 0.90f },
    { "SANDSTORM .50", 5, 5, 10, 180.0f, 45.0f, false, deg2rad(4.20f), deg2rad(0.015f), 4.10f, 3.20f, 600.0f, 18.0f, 0, 1, 2, 0.0f, 1.0f, 1.00f, 2.5f, 1.00f },
    // WWII-only faction arsenals. IDs are appended to preserve existing saves / wire IDs.
    { "M1 GARAND", 8, 48, 80, 48, 320, false, deg2rad(2.3f), deg2rad(.13f), 2.6f, 1.6f, 280, 58, 0, 1, 0, 60, 180, .75f, 2.2f, .78f },
    { "M1A1 THOMPSON", 30, 120, 180, 28, 650, true, deg2rad(2.0f), deg2rad(.32f), 2.35f, .75f, 150, 62, 0, 1, 0, 18, 65, .55f, 1.8f, .75f },
    { "KAR98K", 5, 30, 50, 86, 55, false, deg2rad(3.1f), deg2rad(.06f), 3.2f, 2.2f, 320, 54, 0, 1, 0, 100, 260, .85f, 2, .75f },
    { "MP40", 32, 128, 192, 32, 500, true, deg2rad(1.9f), deg2rad(.28f), 2.6f, .65f, 160, 62, 0, 1, 0, 20, 70, .55f, 1.8f, .75f },
    // RPG-7 (rpg.h / rpg.cpp, tuned in rpg.cfg): one rocket in the tube, no direct bullet damage, the rocket itself detonates.
    // reloadTime / max ammo shown here are the shipped defaults; armory::resolve() and upgMaxReserve() read the live rpg.cfg values.
    { "RPG-7", 1, 4, 4, 0.0f, 40.0f, false, deg2rad(0.90f), deg2rad(0.30f), 3.4f, 3.20f, 320.0f, 50.0f, 2, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // Evolution's expanded arsenal: distinct actions and silhouettes, shared
    // definitions for local, bot and host-authoritative multiplayer combat.
    { "KESTREL .45", 30, 90, 180, 22, 1100, true, deg2rad(1.55f), deg2rad(.28f), 2.15f, .42f, 150, 62, 0, 1, 0, 18, 65, .52f, 1.8f, .75f },
    { "TRIDENT 5.56", 30, 90, 180, 36, 900, true, deg2rad(2.0f), deg2rad(.13f), 2.75f, .78f, 260, 58, 0, 1, 0, 45, 150, .72f, 2.0f, .78f },
    { "ATLAS 7.62", 20, 60, 120, 46, 450, true, deg2rad(2.5f), deg2rad(.18f), 2.65f, 1.55f, 300, 56, 0, 1, 0, 65, 220, .78f, 2.0f, .80f },
    { "FRONTIER .45-70", 6, 24, 48, 88, 100, false, deg2rad(2.8f), deg2rad(.10f), 3.60f, 2.10f, 280, 55, 0, 1, 0, 75, 230, .78f, 2.2f, .85f },
    { "COACH 12", 2, 16, 32, 12, 150, false, deg2rad(7.5f), deg2rad(5.4f), 2.55f, 3.00f, 28, 62, 0, 10, 0, 6, 20, .10f, 1.4f, .80f },
    { "MARSHAL .357", 6, 24, 48, 68, 200, false, deg2rad(2.1f), deg2rad(.17f), 2.85f, 1.80f, 190, 62, 0, 1, 0, 30, 110, .75f, 2.0f, .80f },
    { "AR-01 VANGUARD", 30, 120, 240, 30, 720, true, deg2rad(1.85f), deg2rad(.16f), 2.18f, 1.02f, 240, 58, 0, 1, 1, 35, 125, .66f, 2.0f, .72f },
    { "AR-02 MORROW", 28, 112, 224, 28, 790, true, deg2rad(1.65f), deg2rad(.14f), 2.00f, .83f, 235, 60, 0, 1, 0, 30, 115, .64f, 2.0f, .72f },
    { "AR-03 BASTION", 25, 100, 200, 36, 600, true, deg2rad(2.15f), deg2rad(.19f), 2.68f, 1.33f, 270, 57, 0, 1, 1, 45, 155, .72f, 2.0f, .75f },
    { "AR-04 KESTREL", 30, 120, 240, 30, 760, true, deg2rad(1.90f), deg2rad(.17f), 2.58f, 1.08f, 235, 59, 0, 1, 1, 30, 120, .65f, 2.0f, .72f },
    { "AR-05 SABLE", 32, 128, 256, 28, 810, true, deg2rad(1.80f), deg2rad(.15f), 2.22f, .92f, 240, 59, 0, 1, 1, 35, 125, .64f, 2.0f, .72f },
    { "AR-06 REDWOOD", 30, 120, 240, 35, 620, true, deg2rad(2.30f), deg2rad(.13f), 2.60f, 1.19f, 265, 60, 0, 1, 1, 40, 140, .68f, 2.0f, .74f },
    { "AR-07 NOMAD", 30, 120, 240, 32, 730, true, deg2rad(1.90f), deg2rad(.15f), 2.20f, 1.04f, 250, 59, 0, 1, 1, 35, 130, .66f, 2.0f, .72f },
    { "AR-08 HALCYON", 20, 80, 160, 38, 590, false, deg2rad(2.20f), deg2rad(.08f), 2.65f, 1.23f, 300, 56, 0, 1, 1, 50, 175, .73f, 2.0f, .76f },
    { "AR-09 CINDER", 25, 100, 200, 29, 830, true, deg2rad(2.20f), deg2rad(.18f), 2.10f, 1.05f, 205, 62, 0, 1, 1, 25, 100, .61f, 2.0f, .70f },
    { "AR-10 AEGIS", 30, 120, 240, 31, 740, true, deg2rad(1.75f), deg2rad(.12f), 2.32f, .99f, 255, 59, 0, 1, 1, 35, 135, .67f, 2.0f, .72f },
    { "SMG-01 PIPER", 32, 128, 256, 22, 850, true, deg2rad(1.55f), deg2rad(.29f), 1.78f, .45f, 145, 65, 0, 1, 1, 15, 52, .49f, 1.8f, .73f },
    { "SMG-02 MANTIS", 30, 120, 240, 24, 790, true, deg2rad(1.70f), deg2rad(.24f), 1.98f, .55f, 165, 63, 0, 1, 1, 18, 60, .53f, 1.8f, .74f },
    { "SMG-03 SWITCHBACK", 42, 126, 252, 20, 940, true, deg2rad(1.65f), deg2rad(.31f), 2.30f, .41f, 140, 64, 0, 1, 1, 13, 47, .47f, 1.8f, .72f },
    { "SMG-04 VESPER", 28, 112, 224, 23, 820, true, deg2rad(1.40f), deg2rad(.21f), 1.85f, .48f, 155, 64, 0, 1, 1, 17, 57, .52f, 1.8f, .74f },
    { "SMG-05 ROOK", 30, 120, 240, 29, 620, true, deg2rad(1.95f), deg2rad(.25f), 2.28f, .76f, 180, 61, 0, 1, 1, 20, 70, .56f, 1.9f, .76f },
    { "SMG-06 LUMEN", 24, 120, 240, 26, 700, true, deg2rad(1.45f), deg2rad(.23f), 1.70f, .44f, 155, 65, 0, 1, 0, 17, 58, .51f, 1.8f, .73f },
    { "SMG-07 BADGER", 36, 108, 216, 24, 790, true, deg2rad(1.85f), deg2rad(.27f), 2.30f, .66f, 165, 62, 0, 1, 1, 18, 62, .54f, 1.8f, .75f },
    { "SMG-08 WISP", 20, 120, 240, 21, 960, true, deg2rad(1.50f), deg2rad(.30f), 1.55f, .39f, 130, 66, 0, 1, 1, 12, 43, .46f, 1.8f, .72f },
    { "SG-01 MASTIFF", 6, 24, 48, 18, 80, false, deg2rad(6.2f), deg2rad(4.0f), 3.30f, 2.60f, 38, 60, 0, 9, 0, 8, 25, .14f, 1.4f, .80f },
    { "SG-02 BREACH", 5, 25, 50, 16, 100, false, deg2rad(7.0f), deg2rad(4.8f), 2.90f, 2.40f, 32, 62, 0, 9, 0, 6, 21, .12f, 1.4f, .80f },
    { "SG-03 RIPTIDE", 8, 32, 64, 15, 210, false, deg2rad(7.1f), deg2rad(4.6f), 4.20f, 1.95f, 31, 63, 0, 8, 0, 6, 20, .12f, 1.4f, .80f },
    { "SG-04 IRONCLAD", 8, 32, 64, 15, 180, false, deg2rad(6.4f), deg2rad(4.2f), 2.95f, 2.20f, 36, 60, 0, 9, 0, 7, 24, .14f, 1.4f, .80f },
    { "SG-05 UNDERTOW", 7, 28, 56, 16, 95, false, deg2rad(5.8f), deg2rad(3.7f), 3.80f, 2.25f, 42, 60, 0, 9, 0, 9, 28, .15f, 1.4f, .80f },
    { "SG-06 THUNDERHEAD", 5, 25, 50, 19, 70, false, deg2rad(6.3f), deg2rad(4.1f), 2.90f, 3.10f, 40, 59, 0, 10, 0, 8, 27, .14f, 1.4f, .80f },
    { "SR-01 LONGVIEW", 5, 25, 50, 108, 48, false, deg2rad(3.6f), deg2rad(.045f), 3.15f, 3.0f, 620, 27, 0, 1, 1, 100, 450, .78f, 2.6f, .74f },
    { "SR-02 GLACIER", 8, 24, 48, 103, 55, false, deg2rad(3.8f), deg2rad(.040f), 3.35f, 2.9f, 680, 25, 0, 1, 1, 120, 480, .79f, 2.6f, .74f },
    { "SR-03 MONARCH", 5, 25, 50, 112, 45, false, deg2rad(3.5f), deg2rad(.042f), 3.20f, 3.1f, 650, 28, 0, 1, 1, 110, 460, .79f, 2.6f, .74f },
    { "SR-04 NIGHTJAR", 10, 30, 60, 76, 150, false, deg2rad(3.0f), deg2rad(.075f), 2.70f, 2.2f, 420, 34, 0, 1, 1, 80, 300, .71f, 2.3f, .74f },
    { "SR-05 PEREGRINE", 20, 60, 120, 61, 240, false, deg2rad(2.6f), deg2rad(.085f), 2.55f, 1.7f, 480, 36, 0, 1, 1, 70, 330, .70f, 2.3f, .74f },
    { "SR-06 COLOSSUS", 5, 10, 25, 155, 42, false, deg2rad(5.2f), deg2rad(.050f), 4.20f, 4.6f, 850, 22, 0, 1, 1, 160, 600, .84f, 2.5f, .72f },
    { "LMG-01 ATLAS", 90, 180, 360, 33, 680, true, deg2rad(2.55f), deg2rad(.24f), 5.40f, 1.35f, 300, 58, 0, 1, 1, 45, 170, .68f, 2.0f, .72f },
    { "LMG-02 GOLIATH", 120, 240, 480, 36, 560, true, deg2rad(3.20f), deg2rad(.32f), 6.50f, 1.70f, 330, 56, 0, 1, 1, 50, 190, .70f, 2.0f, .72f },
    { "LMG-03 DRUMLINE", 75, 225, 450, 29, 820, true, deg2rad(2.90f), deg2rad(.33f), 4.80f, 1.20f, 240, 61, 0, 1, 1, 35, 135, .65f, 2.0f, .72f },
    { "LMG-04 FORGE", 100, 200, 400, 35, 650, true, deg2rad(2.85f), deg2rad(.28f), 5.80f, 1.55f, 310, 57, 0, 1, 1, 50, 180, .69f, 2.0f, .72f },
    { "LMG-05 TEMPEST", 60, 180, 360, 30, 760, true, deg2rad(2.10f), deg2rad(.22f), 4.00f, 1.10f, 320, 60, 0, 1, 1, 45, 170, .67f, 2.0f, .72f },
    { "LMG-06 BULWARK", 150, 300, 600, 35, 600, true, deg2rad(3.00f), deg2rad(.30f), 6.80f, 1.65f, 300, 56, 0, 1, 1, 50, 180, .69f, 2.0f, .72f },
    { "RV-01 OUTLAW", 6, 36, 72, 68, 180, false, deg2rad(3.30f), deg2rad(.23f), 2.95f, 1.35f, 160, 62, 0, 1, 1, 20, 85, .65f, 2.0f, .72f },
    { "RV-03 KINGSNAKE", 6, 24, 48, 96, 135, false, deg2rad(4.20f), deg2rad(.20f), 3.65f, 2.30f, 230, 58, 0, 1, 1, 25, 110, .70f, 2.0f, .72f },
    { "RV-04 PILGRIM", 6, 36, 72, 64, 195, false, deg2rad(3.20f), deg2rad(.25f), 2.85f, 1.25f, 145, 64, 0, 1, 1, 18, 75, .63f, 2.0f, .72f },
    { "SP-01 JAVELIN", 1, 5, 10, 4800, 30, false, deg2rad(5.0f), deg2rad(.70f), 3.80f, 3.10f, 650, 58, 2, 1, 0, 50, 250, .70f, 1.0f, 1.0f },
    { "SP-02 CYCLONE", 160, 320, 640, 24, 1100, true, deg2rad(3.90f), deg2rad(.65f), 6.40f, .85f, 250, 56, 0, 1, 1, 30, 120, .60f, 2.0f, .72f },
    { "SP-03 QUAKE", 6, 18, 36, 360, 100, false, deg2rad(5.10f), deg2rad(.85f), 4.50f, 2.40f, 250, 58, 2, 1, 0, 35, 140, .70f, 1.0f, 1.0f },
    { "SP-04 ASTERION", 30, 90, 180, 54, 300, true, deg2rad(2.40f), deg2rad(.16f), 3.20f, .85f, 500, 54, 0, 1, 1, 65, 240, .82f, 2.2f, .72f },
    { "AR-11 HARRIER", 30, 120, 240, 30.0f, 780.0f, true, deg2rad(2.0f), deg2rad(0.18f), 2.2f, 0.95f, 260.0f, 58.0f, 0, 1, 1, 25.0f, 115.0f, 0.65f, 2.0f, 0.72f },
    { "BR-12 IRONWOLF", 20, 80, 160, 58.0f, 300.0f, false, deg2rad(2.7f), deg2rad(0.13f), 2.65f, 1.65f, 400.0f, 56.0f, 0, 1, 1, 45.0f, 180.0f, 0.72f, 2.0f, 0.78f },
    { "BP-13 NIGHTFALL", 36, 108, 216, 32.0f, 700.0f, true, deg2rad(2.1f), deg2rad(0.17f), 2.9f, 1.1f, 280.0f, 58.0f, 0, 1, 1, 30.0f, 140.0f, 0.68f, 2.0f, 0.72f },
    { "CAR-14 SIDEWINDER", 25, 100, 200, 35.0f, 650.0f, true, deg2rad(2.4f), deg2rad(0.22f), 2.1f, 1.15f, 220.0f, 60.0f, 0, 1, 1, 20.0f, 100.0f, 0.62f, 2.0f, 0.72f },
    { "AR-15 LANCER", 24, 96, 192, 42.0f, 480.0f, true, deg2rad(2.3f), deg2rad(0.12f), 2.5f, 1.3f, 340.0f, 56.0f, 0, 1, 1, 40.0f, 160.0f, 0.7f, 2.0f, 0.75f },
    { "SM-09 FIREFLY", 40, 160, 320, 20.0f, 1100.0f, true, deg2rad(2.0f), deg2rad(0.38f), 1.8f, 0.55f, 130.0f, 62.0f, 0, 1, 1, 12.0f, 55.0f, 0.5f, 1.8f, 0.7f },
    { "SM-10 RICOCHET", 28, 112, 224, 30.0f, 750.0f, true, deg2rad(1.9f), deg2rad(0.3f), 2.15f, 0.7f, 170.0f, 62.0f, 0, 1, 1, 18.0f, 75.0f, 0.55f, 1.9f, 0.7f },
    { "PDW-11 HORNET", 50, 150, 300, 21.0f, 900.0f, true, deg2rad(1.8f), deg2rad(0.26f), 2.6f, 0.58f, 180.0f, 60.0f, 0, 1, 1, 20.0f, 90.0f, 0.58f, 2.0f, 0.7f },
    { "SM-12 WHIRLWIND", 64, 128, 256, 23.0f, 820.0f, true, deg2rad(2.5f), deg2rad(0.34f), 3.2f, 0.68f, 160.0f, 60.0f, 0, 1, 1, 16.0f, 70.0f, 0.52f, 1.9f, 0.7f },
    { "SG-07 DOORBREAKER", 6, 24, 48, 12.0f, 75.0f, false, deg2rad(6.5f), deg2rad(3.8f), 3.4f, 2.5f, 35.0f, 64.0f, 0, 8, 0, 6.0f, 24.0f, 0.12f, 1.3f, 0.8f },
    { "SG-08 JACKHAMMER", 10, 30, 60, 9.0f, 230.0f, true, deg2rad(7.2f), deg2rad(4.4f), 3.3f, 1.8f, 30.0f, 64.0f, 0, 8, 1, 5.0f, 22.0f, 0.12f, 1.3f, 0.8f },
    { "SG-09 SAWBUCK", 4, 20, 40, 17.0f, 65.0f, false, deg2rad(8.2f), deg2rad(5.0f), 2.8f, 3.0f, 26.0f, 65.0f, 0, 6, 0, 4.0f, 18.0f, 0.1f, 1.3f, 0.8f },
    { "DMR-07 SENTINEL", 16, 64, 128, 65.0f, 240.0f, false, deg2rad(3.2f), deg2rad(0.07f), 2.9f, 1.8f, 480.0f, 36.0f, 0, 1, 2, 60.0f, 230.0f, 0.78f, 2.0f, 0.82f },
    { "SR-08 WHITEOUT", 5, 25, 50, 145.0f, 48.0f, false, deg2rad(4.1f), deg2rad(0.025f), 3.3f, 2.9f, 650.0f, 24.0f, 0, 1, 2, 90.0f, 320.0f, 0.84f, 2.4f, 0.85f },
    { "SR-09 BLACKFIN", 7, 28, 56, 120.0f, 60.0f, false, deg2rad(3.8f), deg2rad(0.04f), 3.1f, 2.5f, 550.0f, 28.0f, 0, 1, 2, 75.0f, 280.0f, 0.82f, 2.4f, 0.85f },
    { "LM-07 CITADEL", 75, 150, 300, 31.0f, 670.0f, true, deg2rad(3.2f), deg2rad(0.36f), 4.4f, 1.1f, 300.0f, 58.0f, 0, 1, 1, 35.0f, 150.0f, 0.65f, 2.0f, 0.72f },
    { "LM-08 CHAINSAW", 100, 200, 400, 25.0f, 900.0f, true, deg2rad(3.8f), deg2rad(0.48f), 5.4f, 0.9f, 260.0f, 60.0f, 0, 1, 1, 28.0f, 130.0f, 0.58f, 2.0f, 0.72f },
    { "LM-09 LONGHORN", 40, 120, 240, 42.0f, 460.0f, true, deg2rad(3.1f), deg2rad(0.25f), 3.6f, 1.5f, 360.0f, 56.0f, 0, 1, 1, 45.0f, 180.0f, 0.7f, 2.0f, 0.75f },
    { "SP-05 MANTICORE", 1, 5, 10, 675.0f, 28.0f, false, deg2rad(4.8f), deg2rad(0.65f), 3.7f, 3.0f, 600.0f, 58.0f, 2, 1, 1, 50.0f, 240.0f, 0.7f, 1.0f, 1.0f },
    { "SP-06 FUSEBOX", 1, 8, 16, 390.0f, 45.0f, false, deg2rad(4.8f), deg2rad(0.85f), 2.5f, 2.3f, 240.0f, 60.0f, 2, 1, 1, 25.0f, 100.0f, 0.7f, 1.0f, 1.0f },
    // Flint-Knock (flint_knock.h / docs/FLINT_KNOCK.md): one black-powder ball, then a full reload.
    // Damage sits with the other hand cannons up close (DEAGLE 75 / MARSHAL 68 / Kingsnake 96) but
    // falls off far harder (68 -> ~26) and the 36 rpm cycle is the reload, so the self-knockback
    // launch, not the DPS, is what the gun is for.
    { "FLINT-KNOCK", 1, 12, 24, 68.0f, 36.0f, false, deg2rad(2.60f), deg2rad(0.35f), 1.65f, 3.00f, 120.0f, 62.0f, 0, 1, 0, 12.0f, 45.0f, 0.38f, 2.0f, 0.75f }
};
static_assert(sizeof(WEAPONS)/sizeof(WEAPONS[0])==WEAPON_COUNT,"Every weapon needs gameplay stats");

// ---- damage model helpers (plan 1.1): pure functions so the headless test can check the numbers ----
static inline float weaponFalloff(const WeaponDef& d, float dist) {
    if (d.minMul >= 0.9999f || d.falloffEnd <= d.falloffStart) return 1.0f;
    float t = (dist - d.falloffStart) / (d.falloffEnd - d.falloffStart);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return 1.0f + (d.minMul - 1.0f) * t;
}
// SPAS-12 splash: neighbours of a hit enemy take a share of the pellet damage. Grows with the crowd around the impact, shrinks with distance, none past 18 m.
static inline void shotgunSplash(int crowd, float dist, float& radius, float& frac) {
    if (dist > 18.0f) { radius = 0.0f; frac = 0.0f; return; }
    float t = (dist - 4.0f) / 14.0f; t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    float distF = 1.0f - t;
    radius = (0.7f + 0.12f * (float)(crowd < 10 ? crowd : 10)) * (0.4f + 0.6f * distF);
    frac = 0.30f * distF;
}
// Compatibility values for damage checks; combat uses the weapon definition.
static const float ZOMBIE_HEAD_SNIPER = 276.0f, ZOMBIE_HEAD_DEAGLE = 150.0f;
// Optics improve sighting, never damage.
static inline float scopedRifleMul(bool head) { (void)head; return 1.0f; }
// rayEnemy reports the global part multiplier (head 2.6, neck 1.5, torso 1.0, limb 0.7); this maps it to the weapon's own head / limb scaling
static inline float weaponPartMul(const WeaponDef& d, float rayMult) {
    if (rayMult > 2.0f) return d.headMul;
    if (rayMult < 0.9f) return d.limbMul;
    return rayMult;
}
inline float slideSoundPitch(int stepSound) { return stepSound==SND_STEP_METAL?1.25f:stepSound==SND_STEP_SAND||stepSound==SND_STEP_GROUND?.85f:1.f; }
static const float MELEE_TIME = 0.5f;   // seconds the V-knife stab / katana slash takes (viewmodel + gameplay share it)

struct PlayerState {
    Vec3 pos{0, 0, 25};
    Vec3 vel;
    float yaw = 0, pitch = 0;
    float recoilPitch = 0, recoilYaw = 0;
    float eye = 1.7f, eyeTarget = 1.7f;
    bool onGround = true, crouched = false, sprinting = false;
    float health = 100, lastDamage = 99;
    float armor = 0;                   // 0..ARMOR_MAX vest points: absorbs ARMOR_ABSORB of every hit until depleted (damagePlayer)
    float stamina = 1, staminaDelay = 0;
    float slideT = 0, slideCooldown = 0, slidePose = 0, slideBuffer = 0;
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
    // --- anchor / trapper root effect (zombie_ext.cpp): seconds left, grace after it ends, source anchor ---
    float rootT = 0, rootImmuneT = 0, rootAnchorHp0 = 0;
    int rootSrc = 0;
    rpg::Launch launch;                // RPG blast launch / tumble / recovery state (rpg_game.cpp)
    float mantleT = 0, mantleDur = 0.5f, mantleCd = 0;   // C2: seconds left in a mantle / vault, its duration, re-trigger cooldown
    Vec3 mantleFrom, mantleTo;
    LocoState loco;                    // replicable movement state (locomotion.h)
    LocoControl motion;                // movement controller memory (tac sprint charge, buffers)
};

struct WeaponState {
    int burstLeft = 0; // Remaining shots in a committed burst, canceled on switch/reload.
    int mag = 0, reserve = 0;
    float cooldown = 0, reloadTimer = 0;
    bool reloading = false;
    float switchTimer = 0;
    float emptyT = 0;               // seconds the magazine has been empty while a reload would be possible (auto reload)
    ReloadState rl;                 // reload phase machine (weapon_logic.h); reloading/reloadTimer mirror it
    // attachments (plan 1.3). Pure data, 3 small fields: optic -1 = the gun's stock sight, otherwise an Optic (weapon_logic.h).
    // Unknown / not allowed values fall back to the stock optic (weaponOpticOf), so an old or corrupt value can never crash.
    int  optic = -1;
    bool suppressor = false, grip = false;
    armory::WeaponConfig configuration;
    bool armoryConfigured = false; // Per-life snapshot; saved loadout edits do not change a live weapon.
};

// AI states of the enemy state machine (game_ai.cpp; the type hooks in enemy_types.cpp read them too)
enum AiState { AI_PATROL = 0, AI_INVESTIGATE, AI_CHASE, AI_ENGAGE, AI_TAKE_COVER, AI_HIDE, AI_FLANK, AI_RETREAT, AI_COUNT };

// ---- enemy types (enemy_types.cpp: stats, behaviour hooks, boss, projectiles; models.cpp: looks + guns) ----
enum EnemyType { ET_RIFLEMAN = 0, ET_HEAVY, ET_SNIPER, ET_RUSHER, ET_MEDIC, ET_BOSS, ET_COUNT };
// zombie kinds (Enemy::zKind). 0-2 are the original shambler / runner / brute, 3-5 the specials (zombie.cpp)
// append only, never reorder: the kind is part of the LAN snapshot
enum ZombieKind { ZK_SHAMBLER = 0, ZK_RUNNER, ZK_BRUTE, ZK_SPITTER, ZK_TANK, ZK_EXPLODER,
                  ZK_CRAWLER, ZK_HOST, ZK_VOLATILE, ZK_ANCHOR, ZK_TELEPORTER, ZK_COUNT };

#include "zombie_balance.h"
// zombie tuning constants (defined in zombie_ext.cpp)
extern const float ZOMBIE_HP_GROWTH;
extern const float ZOMBIE_COUNT_GROWTH;
extern const int MAX_ZOMBIES_ALIVE;
extern const int ZOMBIE_ALIVE_CAP_MAX;
extern const int GUN_TIER_CAP;               // score tiers: see zbal::tierScore / zbal::tierDamageMul (zombie_balance.h)
extern const int BOSS_ESCORTS_BASE;
extern const int BOSS_ESCORTS_PER_5_WAVES;
extern const int HOST_MAX_PERIODIC_SPAWNS;
extern const int HOST_BURST_DMG_N;
extern const int HOST_BURST_DEATH_N;
extern const float ANCHOR_ROOT_TIME;      // seconds the player stays rooted by a tendril
static const float RESPAWN_WAIT = 3.0f;      // seconds of death screen before the respawn click unlocks (every mode)
extern const float ANCHOR_IMMUNE_TIME;    // grace after a root ends (no perma-lock)
extern const float ANCHOR_BREAK_FRAC;     // damage fraction of the anchor's max health that breaks the root early
extern const float ANCHOR_CD_MIN;
extern const float ANCHOR_CD_MAX;
extern const float ANCHOR_TENDRIL_DMG;

struct Enemy {
    bool screamForm=false; // Infection-only long-haired Siren mesh; same animation rig.
    bool knightmareForm=false,knightmareDistant=false; float knightmareGlow=1;
    bool mindForm=false; float mindAge=-10,mindRemaining=0;
    bool shifterForm=false; float shifterAge=-10;
    bool stalkerForm=false; Vec3 stalkerNormal{0,1,0}; int stalkerPhase=0; float stalkerAge=0;
    bool teleportForm=false;
    bool flightForm=false; float flightPose=0,windowPose=0; // Harpy: blend authored airborne reach, never move its hitbox.
    int creature=-1, exPhase=0; // Extraction-only roster; ordinary modes retain -1
    float exArmor=0, exRecover=0, exRecoverMax=0, exWindup=0;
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
    int operatorWeapon = -1;      // replicated held weapon; only operators use this
    int pvpBotId=0,pvpBotLife=0;
    int coopBotId=0; // friendly Zombie companion; never a hostile or PvP participant
    WeaponPresentation presentation;
    float operatorPitch=0;
    int stowedWeapon=-1, stowedMelee=-1; // render only: back / holster gun and the class melee (0 knife, 1 katana)
    armory::WeaponConfig stowedBuild;
    float rescuePose=0, rescueHelp=0; // Blackwater local articulated recovery / helping blend
    int worldWarFaction = -1; // Render-only, derived from authoritative PvP team.
    int operatorId = -1;          // multiplayer operator; -1 uses the enemy model
    int targetId = -1;
    int netId = 0;
    bool zombie = false;
    int zKind = 0;                 // 0 shambler, 1 runner, 2 brute
    float attackT = 0, groanT = 0, swingT = 0;
    int climbLad = -1; float climbT = 0, ladderChkT = 0, spreadT = 0; Vec3 climbPos;   // zombie ladder climb (zombie_ext.cpp) / base-gather spread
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
    BodyAnim body;               // operator locomotion graph (body_graph.h); hit tests read it too
    float poseStamp=-1;          // gameTime `body` was last advanced for a remote player
    // --- anim extras (maintained by enemyAnimUpdate) ---
    float animYaw = 0, animTurn = 0;
    int animSteps = 0;           // foot plants so far (audio triggers on change)
    int animStepsHeard = 0;      // footsteps already turned into sound
    int heardLoco = -1;          // body.loco state already turned into sound
    float heardFall = 0;         // fastest fall seen in the current jump
    // --- spring-damper animation state (models.cpp enemyAnimUpdate; pose parameters are critically damped so states blend without popping) ---
    float animAge = 0;           // seconds since the first anim update (zombie rise-from-ground)
    int replayCut = -1;          // render-only katana choreography
    float animReach = 0, animReachV = 0;       // zombie arm raise 0 (hanging) .. 1 (reaching), spring
    float animHdY = 0, animHdYV = 0;           // head yaw lead / lag on turns (spring)
    float animHdP = 0, animHdPV = 0;           // head pitch follow-through (spring, kicked by hits)
    float animSpY = 0, animSpYV = 0;           // spine counter twist lag (spring)
    float animLeanV = 0, animLeanFV = 0, animAimV = 0, animKickV = 0;   // spring velocities of animLean / animLeanF / animAim / animKick
    float animSwMax = 0, animSwPrev = 0;       // melee swing length latch (progress = 1 - swingT / animSwMax)
    float animHitS = 0, animHitSV = 0;         // animHit smoothed by a fast spring (the flinch eases in instead of snapping)
    float animSnapS = 0, animSnapSV = 0;       // headSnap smoothed (headshot snap eases in)
    float animSlopeT = 0, animSlope = 0, animSlopeV = 0;   // ground slope along the facing (rise / run) sampled by the game, spring smoothed: drives the leg IK plant on slopes / stairs
    float animCrouch = 0, animCrouchV = 0;     // soldier crouch (hiding / taking cover), spring
    bool gunshipOperator = false;              // seated tablet/drone controller pose
    bool huntHunter = false;
    bool juggernautArmor = false;
    float juggernautIntegrity = 1.0f;           // presentation only: health / armor-role maximum
    float gunshipSit = 0, gunshipSitV = 0;      // smooth controller seating / standing transition
    int raceSeat=-1;
    float racePitch=0,raceRoll=0,raceYaw=0;
    float animReloadT = 0;                     // soldier reload gesture time left (set by the AI when a burst ends), 0 = none
    // --- enemy types / specials (enemy_types.cpp) ---
    int type = 0;                // EnemyType (soldiers); zombies stay ET_RIFLEMAN and use zKind
    float scale = 1.0f;          // model + hit volume scale (heavy 1.1, boss 1.6, tank 1.4 ...), set by applyEnemyType / zombie spawn
    float blindT = 0;            // flashbang: seconds the AI cannot see the player (game_ai.cpp reads it, updateGrenades counts it down)
    float stunT = 0;             // shock charge: seconds the AI stands stunned (no movement, no fire)
    float armorMul = 1.0f;       // damage multiplier for non-head hits (heavy / boss armor, tank shrugs bullets)
    float atkT = 0;              // telegraph timer of the charging special attack (sniper laser, boss wind-up, spit, charge, swell)
    Vec3 wdPos; float wdT = 0;   // zombie progress watchdog: net movement over 6 s (jitter / oscillation never trips stuckRun)
    Vec3 chargeDir; float chargeT = 0; bool chargeHit = false;   // boss charge attack
    float bossSummonCd = 0;      // boss only: cooldown of the zombie summon
    int bossTier = 0;            // boss only: how many bosses spawned before this one this run (every power x1.25 per tier)
    int zVariant = 0;            // zombie variant (zombie_boss.cpp): 0 none, 1 screamer. Replicated through NetBot::type of zombies (no protocol change)
    float screamCd = 0, rageT = 0;   // screamer: seconds to the next scream; any zombie: seconds of scream-induced rage left
    // soldier grenades (enemy_grenade.cpp): throwPhase 1 = winding up (tele 0..1 is the replicated progress), animThrowT = pose time left (models.cpp)
    int throwPhase = 0, throwType = 0; float throwT = 0, animThrowT = 0, tgtStillT = 0, openStillT = 0; Vec3 throwTarget, tgtPos;
    int atkKind = 0;             // which special attack is charging (type specific)
    float atkCd = 0;             // cooldown before the next special attack
    float tele = 0;              // 0..1 telegraph progress (replicated to LAN clients: laser line, wind-up glow)
    Vec3 atkAim;                 // aim point locked at the start of the last 0.35 s of a telegraph (sniper shot / boss rocket)
    float healCd = 0, swell = 0, spinT = 0, spinV = 0;   // medic heal tick, exploder swell 0..1, minigun barrel angle / speed
    bool exploded = false;       // exploder / volatile already detonated (no double blast)
    // --- new zombie kinds (zombie_ext.cpp): timers + one-shot burst guards ---
    float blinkT = 0, spawnT = 0, throwCd = 0;
    int spawnedCount = 0;
    bool burst66 = false, burst33 = false, burstDead = false;
    int allyBlock = 0;           // consecutive stuck checks explained by a squad mate in the way (aiMoveTo)
    bool goalLevelMiss = false;  // the current path ends at the nearest reachable spot, not at the goal's own level (aiMoveTo)
    int hitPart = 0;             // last body part hit: 0 none, 1 head, 2 torso, 3 arm, 4 leg (enemyHitReact, D2)
    float staggerT = 0, barkCd = 0;   // torso/arm hit stagger (slows + blends the flinch), per-enemy bark cooldown (D2 / D8)
    dropkick::KnockState knock;       // dropkick knockdown (PvP bots; zombies keep flight + stagger)
    rpg::Launch launch;               // RPG blast: tumble state of this body (AI soldiers, PvP bots, remote players); rpg_game.cpp
    Vec3 flyVel;                      // ballistic velocity while launch.active (the AI does not run meanwhile)
};

struct Casing {
    Vec3 pos, vel;
    Vec3 rot, rotVel;
    float life = 9.0f;
    int kind = 0;            // CAS_* mesh / sound type (fx code in game_update.cpp, drawn by game_render.cpp)
    int bounces = 0;
    bool rest = false;       // came to rest on the ground: lies flat, no more simulation
};
enum CasingKind { CAS_RIFLE = 0, CAS_PISTOL, CAS_SHOTGUN, CAS_40MM, CAS_HEAVY, CAS_COUNT };
inline int casingKindFor(int weapon) {
    if(isArsenalRevolver(weapon))return CAS_HEAVY;
    if(isArsenalLauncher(weapon))return CAS_40MM;
    if(isArsenalSmg(weapon))return CAS_PISTOL;
    if(isPumpWeapon(weapon)||isArsenalShotgun(weapon))return CAS_SHOTGUN;
    if(isArsenalPrecision(weapon))return CAS_HEAVY;
    if (weapon == W_SPECTRE || weapon == W_BASTION) return CAS_RIFLE;
    if (weapon == W_THUNDER) return CAS_SHOTGUN;
    if (weapon == W_SANDSTORM) return CAS_HEAVY;   // weapon -> casing type
    switch (weapon) {
        case W_MP7: return CAS_PISTOL;
        case W_SPAS: return CAS_SHOTGUN;
        case W_M320: return CAS_40MM;
        case W_M24: case W_DEAGLE: return CAS_HEAVY;
        default: return CAS_RIFLE;
    }
}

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
    WeaponHandlingRuntime handling;
    float swayX = 0, swayXv = 0, swayY = 0, swayYv = 0;         // weapon position lag behind view rotation
    float swayRY = 0, swayRYv = 0, swayRX = 0, swayRXv = 0;     // weapon rotation lag
    float kickZ = 0, kickZv = 0, kickRX = 0, kickRXv = 0;       // recoil kick (back / muzzle climb)
    float kickRY = 0, kickRYv = 0, kickRZ = 0, kickRZv = 0;     // slight random lateral kick
    float landY = 0, landYv = 0, prevLandDip = 0;               // landing impact dip
    float bobPhase = 0, bobAmp = 0, bobAmpV = 0;                // smoothed walk bob (phase-continuous)
    float sprint = 0, sprintV = 0;                              // sprint pose blend
    float reloadBlend = 0;                                     // reset with this weapon presentation, not shared across runs
    float moveForward = 0, moveForwardV = 0, moveSide = 0, moveSideV = 0;  // smoothed movement in the player's frame
    float aidBlend=0, aidVelocity=0; // local first-person treatment transition
    float wall = 0, wallV = 0;                                  // near-wall pull back blend
    float lastYaw = 0, lastPitch = 0;
    bool  lastInit = false;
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
    int   scopeStyle = 0;                     // 2 = full-screen M24 sniper scope; kept while it fades out
    float pumpBack = 0;                       // SPAS fore-end travel (0..1), driven by the shot cooldown / reload
    bool  pumpSnd1 = false, pumpSnd2 = false; // pump sounds already played for this shot
    // ---- commando knife melee (V): the equipped gun lowers away, the knife hand slashes, everything recovers
    Mat4  knifeM;                             // knife + baked right fist, view space
    float knifeVis = 0;                       // 0..1 draw blend of the commando knife (1 while the swing is up)
    float knifeUp = 0;                        // 0..1 throwing knife raised in the hand (aim hold / throw / knife duel idle); lowers the gun
    bool  knifeSnd = false;                   // strike whoosh already played for this swing
    bool  knifeSlash = false;                 // alternate straight stab / diagonal slash swings
    float dbgMeleeF = -1;                     // MW4_VMDBG=knife:f frozen swing fraction override (screenshots)
    float dbgAds = -1;                        // MW4_ADS=0..1 forces the ADS progress (screenshots)
    float inspectT = 0;                       // weapon inspect (I): seconds into the idle rotate, 0 = off
    float inspectBlend = 0, inspectBlendV = 0, inspectPoseT = 0;
    Mat4  handMR, sleeveMR;                   // katana guard-side (right) hand + sleeve, view space (separate meshes so the arm follows with IK)
    bool  drawHandR = false;
    float katanaStrike = 0, katanaRoll = 0;   // current swing strike weight (0..1) and wrist roll direction (viewmodel.cpp)
    Mesh  attOptic[3], attSupp, attGrip;      // rail accessory meshes (red dot, ACOG, ..), suppressor can, foregrip (built lazily)
    bool  attBuilt = false;
    Vec3  attMountP[WEAPON_COUNT];          // per weapon: top-of-receiver mount point (x, y, z) in gun space
    Vec3  attMuzzleP[WEAPON_COUNT];         // per weapon: muzzle in gun space (for the suppressor)
    Vec3  attGripP[WEAPON_COUNT];           // per weapon: underside mount for the foregrip
    bool  attOk[WEAPON_COUNT];
};

// ADS progress -> eased value used by pose, FOV and crosshair so they stay in sync
static inline float adsCurve(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3.0f - 2.0f * t); }

struct Grenade {
    int airLife=0;
    int sourceWeapon=-1; // authenticated launcher identity retained through flight, refund and blast credit
    int throwId=0,throwOwner=0,throwTeam=-1,requestId=0,throwSeq=0;
    bool mirror=false;
    float netAge=0;
    Vec3 netPos,netVel;
    Vec3 pos, vel;
    float fuse = 2.7f;
    bool alive = true;
    bool impact = false;           // detonate on contact (40mm launcher) instead of on a fuse
    float radius = 8.0f, dmg = 165.0f;
    float selfDmg = -1.0f;         // player self damage at the centre (negative = old maxDmg * 58/165 formula)
    Vec3 origin;                   // where it left the muzzle (launcher arming distance)
    float armDist = 0.0f;          // > 0: an impact closer than this to `origin` is a dud (M320: 3 m)
    int   type = 0;                // GrenadeType (weapon_logic.h): 0 frag, 1 flash, 2 smoke
    int   owner = 0;               // 0 the player's, 1 a soldier's (enemy_grenade.cpp: hurts players only, replicated as NetProj kind 4 + type)
    int   netId = 0;               // owner 1: projectile snapshot id
    bool  rocket = false;          // RPG rocket (rpg_game.cpp): thrust + trail, detonates on contact; replicated as impact = 2
    float rocketAge = 0;           // seconds since launch (motor model, trail cadence, self-destruct)
    float restT = -1;              // >= 0: resting on its impact point, counting down detonationDelay
    Vec3  restAt;                  // impact point while resting
    float trailT = 0;              // trail particle accumulator
    Vec3  heading;                 // direction of flight at the last step (direct hit push)
};
inline int grenadeWeaponId(const Grenade& g) {
    if(g.rocket)return W_RPG;
    if(!g.impact)return -2;
    return g.sourceWeapon>=0&&g.sourceWeapon<WEAPON_COUNT&&WEAPONS[g.sourceWeapon].kind==2?g.sourceWeapon:W_M320;
}


struct RpgRuntime {
    std::map<int,int> impulseSeen;        // client: rocket id -> RK serial already applied (a duplicate reliable message never pushes twice)
    std::map<int,float> shotRate;         // host: owner -> seconds until the next accepted rocket request
    int serial = 0;                       // host: RK serial
    int blasts = 0, launches = 0;         // diagnostics / tests
    unsigned seed = 1;                    // tumble direction seed
    float flash = 0;                      // 0..1 white-out of a close blast
    float ringing = 0;                    // seconds of reduced hearing feedback
    Vec3 lastBlast;
};

struct Pickup {
    Vec3 pos;
    int type = 0;                  // 0 ammo, 1 medkit, 2 supply crate, 3 armor vest
    float life = 30.0f;
    float phase = 0;
    float armor = 0;               // armor points granted on pickup (vest, or an armored supply crate)
    int netId = 0;                 // LAN: host-assigned id (game_net.cpp); 0 = local only
    bool infectionDrop = false;
    int infectionCacheSite = -1;
    bool granted = false;          // LAN client: the host confirmed our claim
    float claimT = 0;              // LAN client: seconds until the next claim request
};

// damage direction indicator: stores the attacker's world position so the arc keeps pointing at it while the view turns
struct DamageInd { float angle = 0; float t = 0; Vec3 src; float dmg = 0; };
struct FeedEntry { std::string text; Vec4 color; float t = 0; };
struct LightFx { Vec3 pos, color; float radius = 0; float t = 0, maxT = 1; };
struct Lamp { Vec3 pos, color; };
struct MapPickup { Vec3 pos; int type; };      // static pickups a map starts with (type as Pickup::type); filled by the level builder
struct PlayerHit { bool hit = false; float t = 0; float mult = 1; };

// ---- enemy specials: projectiles, acid pools, zombie power-ups (enemy_types.cpp) ----
enum PowerupType { PU_DOUBLE_POINTS = 0, PU_NUKE, PU_MAX_AMMO, PU_INSTA_KILL, PU_DOUBLE_DAMAGE, PU_COUNT };
void enemyResetStatics();                 // enemy_types.cpp: reset file-static power-up drop state (resetGame)
static const int PU_RANDOM_POOL = 4;      // random zombie drops only use the first four (the boss drops PU_DOUBLE_DAMAGE)
struct EnemyProj { Vec3 pos, vel; int kind = 0; float life = 6.0f; float dmg = 0; int src = 0; int id = 0; };   // (id: LAN replication) kind 0 = acid glob, 1 = boss rocket, 3 = anchor tendril (src = anchor netId)
struct AcidPool { Vec3 pos; float life = 4.0f, radius = 1.5f; };
struct PowerupDrop { Vec3 pos; int type = 0; float life = 30.0f, phase = 0; int id = 0; float reqT = 0; };   // id: host-assigned 1..255 (LAN)
struct PendingZombie { int kind = 0; Vec3 pos; float delay = 0; bool fromHost = false; };   // queued spawn, flushed at the top of updateEnemies
struct ActivePowerup { int type = 0; float t = 0, maxT = 1; };   // HUD: draw one icon + bar per entry (drawBossBar draws a minimal set itself)
// per-tick context handed to Game::enemyTypeThink (game_ai.cpp builds it from the perception code)
struct EnemyCtx {
    bool los = false, canAct = false, localTarget = true;
    float dist = 0, chestH = 1.4f;
    Vec3 ppos, peye, to;
    bool allowFire = false, lookAtTarget = false;     // outputs
    float fireMul = 1.0f;
};

void logLine(const char* fmt, ...);
float rnd01();
void rnd01Seed(unsigned int s);      // 0 = default seed
float rndRange(float a, float b);

class Game;
void netxGamePump(Game&);       // netx_game.cpp
void serverInit(Game&);         // server.cpp (dedicated server)
void serverTick(Game&, float);
void serverSetup(const char* cmdline);
void serverConsolePump(Game&);
bool serverEnabled();
bool netxVoiceTalking();
int netxVoiceChannel();
bool netxVoiceSpeaking(Game& g, int id);          // Phase 4 speaking indicator
bool netxVoiceMuted(Game& g, const std::string& name);

namespace uikit { class Stack; }
namespace p7 { struct Layout; }   // phase7.h: arena layout (p7LayoutCommit takes it by ref)
class Game {
    friend struct ArmoryGameAccess;
    friend struct ArmoryUiAccess;
    friend struct ArmoryPreviewAccess;
    friend struct ArmoryNetAccess;
    friend int runArmoryGameTests(Game&);
    friend int runLoadoutTests(Game&);
    friend int runSquadSupportTests(Game&);
    friend int runSentryTests(Game&);
    friend int runArmoryNetTests(Game&);
    friend int runArmoryPreviewTests(Game&);
    friend int runArmoryIntegrationTests(Game&);
    friend int runWorldWarTests(Game&);
    friend int runAirSupportTests(Game&);
    friend int runAirEffectsTests(Game&);
    friend void airstrikeNativeProbe(Game&,float);
    friend int runAirSupportNetTests(Game&);
    friend int runGunshipTests(Game&);
    friend int runGunshipNetTests(Game&);
    friend int runAntiAirTests(Game&);
    friend int runAntiAirNetTests(Game&);
    friend void buildTrainLevel(Game&);
    friend void trainNativeProbe(Game&,float);
    friend int runTrainGameTests(Game&);
    friend int runTrainMapTests(Game&);
    friend int runTrainNetTests(Game&);
    friend void buildWoodenPalaceLevel(Game&);
    friend void shipmentSourceBuild(Game&);   // level_shipment_source.cpp (optional mp_shipment import)
    friend int runWoodenPalaceTests(Game&);
    friend int runCastelTests(Game&);
    friend int runCastelNetTests(Game&);
    friend int runPalaceHazardTests(Game&);
    friend int runPalaceHazardNetTests(Game&);
    friend int runCombatReactionTests(Game&);
    friend int runRpgTests(Game&);
    friend int runRpgNetTests(Game&);
    friend int runHandsTests(Game&);
    friend int runDeagleTests(Game&);
    friend int runDeagleNetTests(Game&);
    friend int runClassicAkTests(Game&);
    friend int runOperatorHandsTests(Game&);
    friend void operatorHandsNativeProbe(Game&,float);
    friend void classicAkNativeProbe(Game&,float);
    friend void deagleNativeProbe(Game&,float);
    friend int runHuntTests(Game&);
    friend int runJuggernautGameTests(Game&);
    friend int runJuggernautNetTests(Game&);
    friend void juggernautNativeProbe(Game&,float);
    friend int runRocketRiotGameTests(Game&);
    friend int runRocketRiotEventTests(Game&);
    friend int runRocketRiotEventNetTests(Game&);
    friend int runRocketRiotMovementTests(Game&);
    friend int runMoveTests(Game&);
    friend int runDropkickTests(Game&);
    friend int runHitPoseTests(Game&);
    friend int runRocketRiotNetTests(Game&);
    friend int runRocketRiotArenaTests(Game&);
    friend int runKnockoutTests(Game&);
    friend int runKnockoutNetTests(Game&);
    friend int runKnockoutCombatTests(Game&);
    friend int runKnockoutIntegrationTests(Game&);
    friend void knockoutNativeProbe(Game&,float);
    friend void buildKnockoutLevel(Game&);
    friend void buildChristmasLevel(Game&);
    friend void buildCookieLandLevel(Game&);
    friend int runChristmasTests(Game&);
    friend int runChristmasGameTests(Game&);
    friend int runChristmasCampaignTests(Game&);
    friend int runChristmasAuditGameTests(Game&);
    friend int runChristmasNetTests(Game&);
    friend int runChristmasWorldTests(Game&);
    friend int runChristmasStructureTests(Game&);
    friend int runChristmasStructureNetTests(Game&);
    friend void christmasNativeProbe(Game&,float);
    friend bool christmasLanSoakProbe(Game&,float);
    friend bool christmasLifecycleProbe(Game&,float);
    friend void rocketRiotNativeProbe(Game&,float);
    friend void buildRocketRiotLevel(Game&);
    friend int runHuntGameTests(Game&);
    friend int runHuntNetTests(Game&);
    friend int runHuntWorldTests(Game&);
    friend void huntNativeProbe(Game&,float);
    friend void palaceNativeProbe(Game&,float);
    friend int runPalaceStructureTests(Game&);
    friend int runPalaceStructureNetTests(Game&);
    friend void palaceStructureNativeProbe(Game&,float);
    friend int runWorldWarNetTests(Game&);
    friend void buildWorldWarLevel(Game&);
    friend int runPvpEvolutionTests(Game&);
    friend int runPvpEvolutionNetTests(Game&);
    friend int runPvpEvolutionGameTests(Game&);
    friend struct EvolutionDecoyAccess;
    friend struct EvolutionDogAccess;
    friend int runEvolutionDogTests(Game&);
    friend int runEvolutionDogNetTests(Game&);
    friend void evolutionDogProbe(Game&,float);
    friend int runEvolutionReplayTests(Game&);
    friend void evoReplayNativeProbe(Game&,float);
    friend int runEvolutionChaosTests(Game&);
    friend int runEvolutionChaosNetTests(Game&);
    friend void evolutionChaosNativeProbe(Game&,float);
    friend int runEvolutionDecoyTests(Game&);
    friend int runEvolutionDecoyNetTests(Game&);
    friend void evolutionDecoyNativeProbe(Game&,float);
    friend int runEvolutionArcadeTests(Game&);
    friend int runEvolutionArcadeNetTests(Game&);
    friend void evolutionArcadeNativeProbe(Game&,float);
    friend int runSiroccoTests(Game&);
    friend int runExtractionSupplyTests(Game&);
    friend int runExtractionSupplyNetTests(Game&);
    friend int runExtractionDirectorTests(Game&);
    friend int runExtractionCombatTests(Game&);
    friend int runExtractionCombatNetTests(Game&);
    friend int runExtractionEffectsTests(Game&);
    friend int runExtractionTests(Game&);
    friend int runExtractionNetTests(Game&);
    friend int runLanOverhaulTests(Game&);
    friend int runPvpNetTests(Game&);
    friend int runPvpTeamworkTests(Game&);
    friend int runPvpPostMatchTests(Game&);
    friend int runPvpSocialNetTests(Game&);
    friend int runPvpVisibilityTests(Game&);
    friend int runPvpDroneTests(Game&);
    friend int runPvpDroneNetTests(Game&);
    friend void pvpNativeProbe(Game&, float);
    friend void buildLevelRelay(Game&);   // level_relay.cpp builds straight into the private level state
    friend void buildSkyfallLevel(Game&); // level_skyfall.cpp: same, SKYFALL arena
    friend void buildConvoyLevel(Game&);  // level_convoy.cpp: same, CONVOY AMBUSH map
    friend int runPhase6Tests(Game&);     // phase6_test.cpp: route-clearance check reads colliders
    friend void netxGamePump(Game&);      // netx_game.cpp: voice chat / map-change rejoin
    friend bool netxVoiceSpeaking(Game&,int); // netx_game.cpp: speaking indicator reads gameTime
    friend void serverInit(Game&);        // server.cpp: dedicated server
    friend void serverTick(Game&, float);
    friend void serverConsolePump(Game&);
    friend struct ServerImpl;
public:
    friend struct MapDefAccess;            // mapdef.cpp / game_level.cpp: registry build functions reach the private level builders
    int run(HINSTANCE hInst, const char* cmdline);
    ~Game();

private:
    int throwEpoch=0,throwNext=1,throwRequest=0,throwJoined=-1,throwDetonations=0;
    float throwSync=0;
    bool throwEffectsOnly=false,netOverlay=false;
    std::map<int,int> throwDead,throwRequests;
    std::map<int,float> throwRate;
    std::map<std::pair<int,int>,float> launcherFireRate; // owner/weapon cadence, independent of hand grenades
    std::map<int,std::pair<Grenade,float>> throwSmoke;
    std::map<int,Enemy> remoteAnimations;
    unsigned remoteGeneration=0;
    void throwReset();
    AirSupport air;
    AirEffectState airEffects;
    GunshipState gunship;
    AntiAirState antiAir;
    PalaceHazards palaceHazards;
    PalaceStructures palaceStructures;
    RocketRiotCover riotCover;
    RocketRiotRuntime riot;
    RiotEventState riotEvents;
    RiotMovementState riotMovement;
    ChristmasState christmas;
    ChristmasRuntime christmasRt;
    ChristmasStructures christmasStructures;
    void christmasStructureBuild();
    void christmasStructureReset();
    void christmasStructureUpdate(float dt);
    int christmasStructureRay(const Vec3& origin,const Vec3& dir,float range,float& distance) const;
    bool christmasStructureShot(int owner,int life,int request,int piece,int weapon,const Vec3& origin,const Vec3& dir);
    bool christmasStructureShoot(int piece,int weapon,const Vec3& origin,const Vec3& dir);
    void christmasStructureBlast(const Vec3& pos,float radius,float damage,int owner,int weapon);
    bool christmasStructureDamage(int piece,float damage,const Vec3& source);
    void christmasStructureApply(int piece,float health,unsigned seq,bool effects);
    void christmasStructureSync(bool reliable,bool full=false);
    bool christmasStructureRead(int sender,const std::string& line);
    void christmasStructureDrawWorld();
    void christmasStructureDrawShadows();
    bool christmasOn() const;
    bool christmasSanta(int id=-1) const;
    bool christmasCanFire(int id=-1) const;
    bool christmasWeaponAllowed(int id,int weapon) const;
    bool christmasCombatRequest(int sender,const std::string& line);
    void christmasCombatUpdate(float dt);
    void christmasCombatControls(float dt);
    bool christmasRemoteHit(int shooter,int target,float damage,bool head,int weapon);
    void christmasSiegeWorldUpdate(float dt);
    bool christmasHouseInteract(int id,int request);
    std::string christmasHousePrompt(int id) const;
    float christmasHouseIntegrity() const;
    void christmasReset();
    void christmasUpdate(float dt);
    void christmasReconcile();
    void christmasControls(float dt);
    bool christmasMoveLocal(float dt);
    void christmasBots(float dt);
    void christmasGroundBots(float dt);
    bool christmasRequest(int sender,const std::string& line);
    bool christmasRead(const std::string& line);
    void christmasDrawWorld();
    void christmasDrawShadows(Shader& shader);
    bool christmasDrawViewmodel();
    void christmasHud();
    void christmasPost();
    void christmasAudioUpdate(float dt);
    KnockoutState knockout;
    bool knockoutOn() const;
    bool knockoutWaiting() const;
    void knockoutReset();
    void knockoutUpdate(float dt);
    void knockoutBlast(const Vec3& pos,float radius,int owner,int projectile);
    bool knockoutRead(int sender,const std::string& line);
    std::string knockoutSnapshot() const;
    void knockoutScoreGoal(int team);
    bool knockoutBallHit(const Vec3& from,const Vec3& to,Vec3& hit) const;
    void knockoutDrawWorld();
    void knockoutHud();
    bool rocketRiotEventActive(int kind) const;
    float rocketRiotBlackoutBlend() const;
    float worldBlackoutBlend() const;
    float rocketRiotBlastRadius() const;
    float rocketRiotReloadTime() const;
    float rocketRiotFireInterval() const;
    void rocketRiotEventsUpdate(float dt);
    bool rocketRiotEventsRead(const std::string& line);
    float rocketRiotMoveScale() const;
    float rocketRiotGravityScale() const;
    float rocketRiotJumpSpeed() const;
    float rocketRiotBounceImpulse(int id,int life,const Vec3& feet,bool grounded);
    Vec3 rocketRiotQuakeVelocity() const;
    float rocketRiotQuakeRoll() const;
    bool rocketRiotOn() const;
    bool rocketArenaOn() const;
    void rocketRiotLoadout();
    void rocketRiotReset();
    void rocketRiotUpdate(float dt);
    void rocketRiotBlast(Grenade& grenade);
    bool rocketRiotRead(int sender,const std::string& line);
    void rocketRiotLaunchLocal(const Vec3& impulse);
    void rocketRiotHud();
    void rocketRiotDrawWorld();
    int riotSeenEpoch=-1,riotSeenEvent=-1,riotSeenScore=0;
    float riotAnnounce=0,riotScorePulse=0;
    void riotCoverBuild();
    void riotCoverReset();
    void riotCoverUpdate(float dt);
    void riotCoverBlast(const Vec3& pos,float radius,float damage,int owner);
    void riotCoverApply(int piece,float health,int seq,bool effects);
    void riotCoverSync(bool reliable,bool full=false);
    bool riotCoverRead(int sender,const std::string& line);
    void riotCoverDrawWorld();
    void riotCoverDrawShadows();
    DeathRaceState race;
    DeathRaceRuntime raceRt;
    bool deathRaceOn() const;
    void deathRaceReset();
    bool gauntletOn() const { return !pvpOn() && gameMode == MODE_GAUNTLET && hostilesEnabled; }
    void deathRaceUpdate(float);
    bool deathRaceMoveLocal(float);
    bool deathRaceCanFire(int id=-1) const;
    bool deathRaceRead(int,const std::string&);
    Vec3 deathRaceBody(int,bool visual=false) const;
    const DeathRaceCar* deathRaceVehicle(int,bool visual=false) const;
    void deathRaceAnchor();
    bool deathRaceRayPlayer(int,const Vec3&,const Vec3&,float,float&,bool&) const;
    int deathRaceRayCar(const Vec3&,const Vec3&,float,float&,int skipTeam=-1,bool visual=false,int* part=nullptr) const;
    int deathRaceRayTrap(const Vec3&,const Vec3&,float,float&) const;
    bool deathRaceShoot(int,int,int,const Vec3&,const Vec3&);
    bool deathRaceShot(int,int,int,int,int,int,const Vec3&,const Vec3&);
    void deathRaceBlast(const Vec3&,float,float,int);
    void deathRaceDamageCar(int,float,int,int part=DR_BODY,int kind=DR_DMG_GENERIC);
    void deathRaceKillCrew(int);
    void deathRaceDraw(bool shadow=false);
    void deathRaceHud();
    void deathRaceRushHud();
    void deathRaceRushDraw();
    void deathRaceHazardDraw();
    void deathRaceRushEffects(float);
    void deathRaceEffects(float);
    void deathRaceNotice(const std::string&);
    void deathRaceGlass();
    friend void buildDeathRaceLevel(Game&);
    friend void deathRaceNativeProbe(Game&,float);
    friend int runDeathRaceGameTests(Game&);
    friend int runDeathRaceNetTests(Game&);
    TrainMatch train;
    TrainRuntime trainRt;
    bool trainOn() const;
    void trainReset();
    void trainUpdate(float dt);
    bool trainCanUseControl(int id) const;
    Vec3 trainBotGoal(int id,const Vec3& from) const;
    bool trainRead(int sender,const std::string& line);
    std::string trainSnapshot() const;
    void trainDrawWorld();
    void trainDrawHud(const Mat4& vp);
    HvtRuntime hvtRt;
    bool hvtOn() const;
    void hvtReset();
    void hvtUpdate(float dt);
    bool hvtRead(int sender,const std::string& line);
    std::string hvtSnapshot() const;
    void hvtApplyLoadout();
    void trainDrawShadows();
    void trainPresentationUpdate(float dt);
    double trainEnvironmentClock() const;
    float trainSpeed() const;
    bool trainEnvironmentRay(const Vec3&,const Vec3&,float,float&,Vec3&) const;
    void structureBuild();
    void structureReset();
    void structureUpdate(float dt);
    int structureRay(const Vec3& origin,const Vec3& dir,float range,float& distance) const;
    bool structureShot(int owner,int life,int request,int piece,int weapon,const Vec3& origin,const Vec3& dir);
    bool structureShoot(int piece,int weapon,const Vec3& origin,const Vec3& dir);
    void structureBlast(const Vec3& pos,float radius,float damage,int owner,int weapon);
    bool structureDamage(int piece,float damage,const Vec3& source);
    void structureApply(int piece,float health,int seq,bool effects);
    void structureSync(bool reliable,bool full=false);
    bool structureRead(int sender,const std::string& line);
    void structureDrawWorld();
    void structureDrawShadows();
    CombatReactionState combat;
    void combatBlast(const Vec3& pos,float radius);
    void combatUpdate(float dt);
    void combatDrawWorld();
    void combatReset();
    void combatActorImpact(Enemy& actor,const Vec3& source,float damage,bool head,bool killed);
    void combatPeerImpact(int id,const Vec3& source,float damage,bool head,bool killed);
    bool palaceOn() const;
    bool palaceAirTarget(const Vec3& pos) const;
    void palaceReset();
    void palaceUpdate(float dt);
    int palaceRay(const Vec3& origin,const Vec3& dir,float range,float& distance) const;
    bool palaceShot(int owner,int life,int request,int hazard,int weapon,const Vec3& origin,const Vec3& dir);
    void palaceShoot(int hazard,int weapon,const Vec3& origin,const Vec3& dir);
    void palaceBlast(const Vec3& pos,float radius);
    void palaceDetonate(int index);
    void palaceSync(bool reliable);
    bool palaceRead(int sender,const std::string& line);
    void palaceDrawWorld();
    void palaceDrawHud();
    bool castelOn() const;
    void castelUpdate(float dt);
    void castelDrawHud(const Mat4& vp);
    void castelDrawWorld();
    bool antiAirAvailable() const;
    bool antiAirActive() const;
    bool antiAirHandsBusy() const;
    bool antiAirOperator(int owner) const;
    int antiAirCount(int owner=0) const;
    bool antiAirActor(int owner,Vec3& eye,Vec3& forward) const;
    int antiAirTarget(int owner) const;
    bool antiAirRequest(int owner,int life,int request,int op,bool aim=false);
    void antiAirToggle();
    void antiAirInput(float dt);
    void antiAirUpdate(float dt);
    void antiAirReset();
    void antiAirSync(bool reliable);
    bool antiAirRead(int sender,const std::string& line);
    void antiAirDrawWorld();
    void antiAirDrawHud(const Mat4& vp);
    void antiAirDrawViewmodel();
    void antiAirDrawHeld(const Mat4& model,int owner);
    bool gunshipBroken(int owner) const;
    bool gunshipDamage(int attacker,int owner,int flight,float damage);
    bool gunshipAvailable() const;
    int gunshipLocalId() const;
    bool gunshipActive() const;
    bool gunshipOperator(int id) const;
    const GunshipFlight* gunshipLocalFlight() const;
    bool gunshipBegin(int owner,int life,int request);
    void gunshipLaunch();
    void gunshipEnd(int owner);
    void gunshipExit();
    void gunshipFire();
    bool gunshipStrike(int owner,int life,int flight,int request,const Vec3& target);
    void gunshipUpdate(float dt);
    void gunshipReset();
    void gunshipSync(bool reliable);
    bool gunshipRead(int sender,const std::string& line);
    Vec3 gunshipCameraPos() const;
    Vec3 gunshipCameraForward() const;
    Vec3 gunshipCameraRight() const;
    float gunshipFov() const;
    bool gunshipTarget(Vec3& target) const;
    void gunshipDrawWorld();
    void gunshipDrawShadows();
    void gunshipDrawHud(const Mat4& vp);
    bool airAvailable() const;
    bool airRay(const Vec3& origin,const Vec3& direction,float limit,float& distance,Vec3& normal) const;
    int airLife(int owner) const;
    bool airReserve(int owner,int life);
    void airBegin(const Grenade& g,float age=0);
    void airUpdate(float dt);
    bool airPrepareStrike(AirStrike& strike,const GunshipFlight& flight);
    void airDamage(AirStrike& strike,const AirBomb* bomb=nullptr);
    bool airExposed(const AirStrike& strike,const Vec3& feet,const AirBomb* bomb=nullptr) const;
    void airBombImpact(const AirStrike&,const AirBomb&,int index,float effectAge=0);
    void airBombCue(const AirStrike&,const AirBomb&,int index,bool incoming);
    void airEffectsUpdate(float dt);
    void airEffectsReset();
    void airSync(bool reliable,bool includePlans=false);
    bool airRead(const std::string& line);
    void airDrawWorld();
    void airDrawShadows();
    void airDrawHud(const Mat4& vp);
    int gadgetSlot(int slot) const;
    int gadgetSlots() const;
    void throwSubmit(Grenade& g);
    void throwPump();
    void throwSyncState(float dt);
    void throwDetonate(Grenade& g,bool dud=false);
    void throwPresent(const Grenade& g,bool dud,float smokeAge=0);
    void updateGrenadesStep(float dt);
    // ---- RPG launcher (rpg_game.cpp)
    RpgRuntime rpgs;
    void rpgFire(const Vec3& muzzle, const Vec3& aimDir, const Vec3& eye);                 // trigger: spawns one rocket (solo / host) or requests it (client)
    bool rpgStepRocket(Grenade& g, float dt, bool authority);                              // one flight step; true = the rocket ended this step
    void rpgTrail(const Grenade& g, float dt);                                              // smoke + fire particles along the flight
    void rpgBlast(Grenade& g, const Vec3& at);                                              // authority: damage + knockback + fx, exactly once
    void rpgBlastFx(const Vec3& at, float radius, const Vec3& heading, bool local);       // visuals, camera shake, audio on any machine
    void rpgLaunchLocal(const Vec3& impulse, const Vec3& blast);                           // push the local body (physics, not a teleport)
    void rpgLaunchEnemy(Enemy& e, const rpg::Impulse& imp, const Vec3& blast);
    void rpgUpdateLocal(float dt, bool grounded);                                          // tumble / recovery bookkeeping of the local body
    bool rpgMoveLaunched(float dt, float hull, float radius);                              // launched player integration (collision, bounce, landing)
    void rpgUpdateEnemyFlight(Enemy& e, float dt);
    bool rpgRead(int sender, const std::string& line);                                      // "RK" impulse from the host
    void rpgDrawRockets();
    void rpgDrawHud();
    float rpgNextSeed();
    void drawNetDiagnostics();
    ExtractionState ex;
    ExAmmoState exAmmo;
    ExLifeState exLife;
    unsigned long long exSessionToken=0; // retained across reconnects in this game process
    int extractionLocalId() const;
    bool extractionActive(int id) const;
    void extractionLifeReset();
    void extractionLifeUpdate(float dt);
    void extractionLifeDamage(int id,float damage,const Vec3& source);
    void extractionLifeApply();
    void extractionLifeLine(const std::string& line);
    void extractionLifeCamera(float dt);
    void extractionAmmoReset();
    void extractionAmmoUpdate(float dt);
    void extractionAmmoGrant(int pid,int weapon,int amount,bool emergency=false);
    void extractionAmmoLine(const std::string& line);
    std::vector<ExtractHazard> exHazards;
    ExDirectorState exDirector;
    ExCombatState exCombat;
    ExCombatEffects exEffects;
    void extractionDirectorUpdate(float dt,const std::vector<ExtractParticipant>& team);
    bool extractionSpawnSafe(int kind,const Vec3& candidate,const std::vector<ExtractParticipant>& team);
    void extractionAttackEvent(int kind,const Vec3& pos,float radius,int source=0,float intensity=1);
    void extractionCombatLine(const std::string& line);
    void extractionCombatUpdate(float dt);
    void extractionLaunchToxic(const Enemy& enemy);
    void extractionPresentAttack(const ExAttackEvent& event);
    void extractionUpdateCombatEffects(float dt);
    void extractionDrawCombatEffects();
    MatMaps exMaterials[2];
    Mesh exHeli, exRotor, exRing;
    int exSeenStage=-1, exBudget=0, exHazardId=1, exHazardSeq=0, exJoined=0;
    unsigned exLootSeen=0;
    float exSpawnT=0, exSyncT=0, exInputT=0, exAmbienceT=0, exRotorT=0, exEndT=0;
    float exUseLease[32]={}, exFlashLease[32]={};
    bool exReceived=false, exRewarded=false;
    float deployFade = 0; // brief presentation-only fade from the loading card
    void buildExtractionLevel();
    void extractionStart();
    void extractionUpdate(float dt);
    void extractionEnemies(float dt);
    void extractionSpawn(int kind,const Vec3& at);
    void extractionDamage(Enemy& e,float dmg,bool head,const Vec3& hit,int weapon=-1);
    void extractionHitTeam(const Vec3& at,float radius,float dmg,bool los=true);
    void extractionHazard(const Vec3& at,float radius,float damage,float delay,float life,int kind);
    void extractionGrant(unsigned mask);
    void extractionLoadMaterials();
    void extractionDrawWorld();
    void extractionDrawHud(const Mat4& vp);
    std::vector<ExtractParticipant> extractionTeam();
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
    void buildLevelNight();              // level_night.cpp: NIGHT DEPOT (outdoor rail depot at night)
    void buildLevelTower();              // level_indoor.cpp: BREACH TOWER (two-floor indoor CQB complex)
    void toggleFlashlight();             // key F (game_update.cpp)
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
    void zombieCompanionSpawn(const matchset::BotSlot& slot);
    void zombieCompanionThink(Enemy& e,float dt);
    bool zombieCompanionHit(int id,float damage);
    void zombieTargetDamage(Enemy& attacker,bool local,float damage);
    void zombieDirectorStart();
    void zombieDirectorUpdate(float dt);
    void zombieDirectorReward();
    void zombieDirectorHud(const Mat4& vp);
    void waveSupportReset();
    bool waveSupportActive() const;
    void coopTacticsReset();
    void coopTacticsUpdate(float dt);
    void coopTacticsInput();
    bool coopTacticsRequest(int player,const std::string& line);
    void coopTacticsSend(int action,const Vec3& point,int target=0,float yaw=0);
    void coopTacticsSync(bool reliable);
    std::string coopTacticsEncode() const;
    bool coopTacticsDecode(const std::string& line,bool trustedRestore=false);
    bool coopBuildBlocked(const Vec3& pos,float radius,float height,float step) const;
    Vec3 coopBuildDelta(const Vec3& pos,const Vec3& delta,float radius,float height,float step) const;
    int coopBuildRay(const Vec3& origin,const Vec3& direction,float limit,float& hit) const;
    void coopBuildNav(std::vector<AABB>& boxes) const;
    void coopBuildShoot(int id,const Vec3& direction);
    void coopTacticsDrawWorld();
    void coopTacticsHud(const Mat4& vp);
    float coopBossDamage(Enemy& enemy,float damage,bool head);
    bool coopBossThink(Enemy& enemy,float dt);
    void coopBossSource(Enemy& enemy);
    void waveSupportStart();
    void waveSupportUpdate(float dt);
    void waveSupportInput();
    void waveSupportNet();
    void waveSupportSync(bool reliable);
    std::string waveSupportEncode() const;
    bool waveSupportRestore(const std::string& line);
    bool waveSupportLine(const std::string& line);
    bool waveSupportBuy(int player,int epoch,int life,int sequence,int action);
    void waveSupportGrant();
    void waveSupportDrawWorld();
    void waveSupportHud(const Mat4& vp);
    float waveEncounterFog() const;
    float waveEncounterLight() const;
    void waveEncounterSpawn(Enemy& enemy);
    void update(float dt);
    bool hostHandoffSafe() const;
    bool hostHandoffReady();
    bool hostHandoffBegin(int candidate=0);
    bool hostHandoffTick();
    std::string hostHandoffEncode() const;
    bool hostHandoffValidate(const std::string& payload);
    void hostHandoffAdopt(const std::string& payload);
    void updateMenu(float dt);
    void updatePause(float dt);
    void drawPause();
    void drawScoreboard();
    // Portable thermal is a local optical toggle, independent of aircraft sensors.
    bool thermalEnabled=false;
    bool thermalCanUse() const;
    bool thermalActive() const;
    bool sceneThermalActive() const;
    void thermalInput();
    // PvP modes (pvp.cpp / pvp.h): inert unless the current map registered PvpRules and pvpStart() succeeded
    PvpMatch pvpm;
    const InfectionClassDef& infectionLocalClass() const;
    bool infectionEndlessStamina() const; // Runner and Harpy sprint never drain
    bool infectionFlying(int id) const;
    bool infectionStalker(int id) const;
    bool infectionStalkerActive(int id) const;
    bool infectionStalkerPlan(const Vec3& feet,const Vec3& aim,InfectionStalker& plan) const;
    bool infectionStalkerClear(const Vec3& from,const Vec3& to,int pane=-1) const;
    bool infectionStalkerSupport(const Vec3& feet,const Vec3& oldNormal,Vec3& normal,Vec3& adjusted) const;
    bool infectionStalkerSurfaceRay(const Vec3& origin,const Vec3& dir,float limit,float& hit,Vec3& normal) const;
    bool infectionStalkerHullRay(const Vec3& feet,const Vec3& dir,float limit,float& hit,Vec3& normal) const;
    int infectionStalkerPane(const InfectionStalker& s) const;
    bool infectionStalkerAction(int id,int epoch,int life,int request,char action,int yaw,int pitch);
    void infectionStalkerInput(char action='G');
    void infectionStalkerUpdate();
    void infectionStalkerContact(PvpPlayer& p,const Vec3& at);
    void infectionStalkerEnd(PvpPlayer& p,bool recovery=false);
    bool infectionStalkerMove(float dt,const Vec3& wish);
    bool infectionStalkerAttackInput();
    void infectionStalkerHud();
    InfectionStalkerControl infectionStalkerControl;
    std::unordered_map<int,InfectionCamper> infectionCampers;
    std::unordered_map<int,int> infectionStalkerHeard;
    bool infectionApplyingPounce=false;
    float infectionDrawDistance() const;
    void infectionClassInput();
    void infectionClassUpdate(float dt);
    bool infectionChooseClass(int id,int epoch,int life,int kind);
    bool infectionLaunchSpit(int id,int epoch,int life,int request);
    void infectionSpitUpdate(float dt);
    void infectionSpitFlowUpdate();
    void infectionSpitRead(const std::string& line);
    void infectionSpitReply(int id,int life,int request,int result);
    bool infectionSpitWorld(const Vec3& origin,const Vec3& direction,float distance,float& hit,Vec3& normal) const;
    bool infectionSpitOrigin(int id,Vec3& origin,Vec3& forward) const;
    bool infectionSpitDamage(int owner,int victim,float damage,const Vec3& source);
    void infectionPoisonUpdate(float from,float to);
    float infectionSpitRemaining() const;
    float infectionSpitPoseAge() const;
    float infectionSpitPoseWeight() const;
    bool infectionSpitHandsBusy() const;
    void infectionSpitVisualUpdate(float dt);
    Vec3 infectionSpitDrawPosition(const InfectionSpit& shot) const;
    void infectionSpitHud();
    InfectionSpitControl infectionSpitControl;
    std::unordered_map<int,InfectionSpitVisual> infectionSpitVisuals;
    std::unordered_map<int,InfectionPoisonExposure> infectionPoisonExposure;
    int infectionPoisonEpoch=-1;
    float infectionPoisonClock=-1;
    void infectionDrawSpit();
    bool infectionNightVisionActive() const;
    bool infectionVisionActive() const;
    const PvpPlayer* infectionMindSource(int human) const;
    bool infectionMindControlled(int human) const;
    bool infectionMindVision() const;
    float infectionMindSight() const;
    int infectionMindTarget(int id,float yaw,float pitch) const;
    bool infectionMindAction(int id,int epoch,int life,int yaw,int pitch,int request);
    void infectionMindInput();
    void infectionMindUpdate();
    bool infectionMindMove();
    Vec3 infectionMindPosition(const InfectionMind& mind) const;
    void infectionMindHud();
    InfectionMindControl infectionMindControl;
    bool infectionShapeHuman(int id) const;
    bool infectionShapeDeceives(int observer, int id) const;
    std::string infectionShapeName(int id) const;
    bool infectionShapePacified(int id) const;
    bool infectionShapeAction(int id,int epoch,int life,int request);
    void infectionShapeInput();
    void infectionShapeUpdate();
    void infectionShapeRestoreWeapon();
    void infectionShapeHud();
    void infectionShapeVeins(Shader& shader,const Mat4& model,int weapon);
    InfectionShapeControl infectionShapeControl;
    Mesh infectionParasiteMesh;
    bool infectionUseGear(int id,int life,char action,int request);
    void infectionGearInput();
    void infectionGearHud();
    void infectionPreparePortraits();
    GLuint infectionPortraits[INFECTION_CLASS_COUNT]{};
    bool infectionGrappleActive(int id) const;
    bool infectionGrappleWindow(const Vec3& eye,const Vec3& dir,float range,InfectionGrapple& route) const;
    bool infectionGrappleWindowClear(const InfectionGrapple&) const;
    int infectionGrappleWindowPane(const InfectionGrapple&) const;
    bool infectionFrameRoute(const Vec3& eye,const Vec3& dir,InfectionGrapple& route) const;
    bool infectionFrameRay(const Vec3& from,const Vec3& to,int pane=-1) const;
    bool infectionFrameClear(const InfectionGrapple&,const Vec3& eye,const Vec3& lock) const;
    bool infectionFrameSelect(bool force=false);
    void infectionFrameTap();
    void infectionFrameUpdate();
    void infectionFrameHud();
    InfectionFrameControl infectionFrameControl;
    bool infectionGrappleTucked(int id) const;
    int infectionGrappleWindowPhase=0;
    bool infectionGrappleAnchor(const InfectionGrapple& grapple,Vec3& anchor,bool rendered=false) const;
    bool infectionGrappleAction(int id,int epoch,int life,int yaw,int pitch,bool release=false,bool frame=false);
    void infectionGrappleInput(bool release=false);
    float infectionGrappleRemaining() const;
    void infectionGrappleRequest(bool frame=false);
    void infectionGrappleArrive(const Vec3& wish);
    bool infectionGrappleArmor(int id) const;
    void infectionGrappleEnd(PvpPlayer& p,bool reward=true);
    bool infectionGrappleClingPoint(const InfectionGrapple&,const Vec3& feet,Vec3& contact) const;
    bool infectionGrappleHold(int id,int epoch,int life,int held,int request,int serial);
    bool infectionGrappleRetarget(int id,int epoch,int life,int yaw,int pitch,int serial);
    void infectionGrappleControls();
    void infectionGrappleUpdate();
    bool infectionGrappleMove(float dt,const Vec3& wish);
    bool infectionNoFallDamage() const;
    void infectionGrappleDraw();
    void infectionGrappleHud();
    int infectionGrappleEpoch=-1,infectionGrappleApplied=0,infectionGrappleReleased=0;
    float infectionGrappleStall=0,infectionGrapplePredict=0;
    int infectionGrappleHoldSerial=0,infectionGrappleHoldRequest=0,infectionGrappleClingPreview=0;
    bool infectionGrappleHeld=false; float infectionGrappleHoldSend=0;
    std::unordered_map<int,int> infectionGrappleHeard;
    bool infectionTeleport(int id,int epoch,int life,int* result=nullptr);
    InfectionTeleportPlan infectionTeleportPlan(int id,bool landing=true) const;
    bool infectionTeleportRequest(int id,int epoch,int life,int request);
    void infectionTeleportInput();
    void infectionTeleportRead(const std::string& line);
    void infectionTeleportFlowUpdate();
    bool infectionTeleportAttackInput();
    int infectionTeleportVisibleTarget() const;
    float infectionTeleportBlink() const;
    void infectionTeleportFlowHud();
    InfectionTeleportControl infectionTeleportControl;
    bool infectionTeleportAck(int id,int epoch,int life,int serial,uint32_t sequence);
    bool infectionTeleportPoseAllowed(int id) const;
    void infectionTeleportUpdate(bool inputs=true);
    void infectionTeleportEffects();
    void infectionTeleportHud();
    int infectionTeleportEpoch=-1;
    std::unordered_map<int,int> infectionTeleportApplied,infectionTeleportSeen,infectionTeleportPending;
    bool infectionScream(int id,int epoch,int life);
    bool infectionScreamerWasLocked=false;
    NightCityState nightCity;
    bool nightCityOn() const;
    bool nightCityVaultMove(float dt,const Vec3& wish);
    void nightCityLights(int budget,bool roomsOnly);
    void nightCityGeometry();
    void nightCityUpdate(float dt);
    void nightCityInput();
    bool nightCityRequest(int id,int epoch,int life,int serial,int lift,int floor);
    std::string nightCitySnapshot() const;
    bool nightCityRead(const std::string& line);
    void nightCityDraw();
    void nightCityHud();
    friend void buildLevelNightCity(Game&);
    float infectionScreamRemaining() const;
    bool infectionScreamReveals(int id) const;
    bool infectionTakeScreamCue(const PvpPlayer& p);
    void infectionScreamHud();
    void infectionBroadcastState();
    std::unordered_map<int,int> infectionHeardScreams;
    int infectionScreamEpoch=-1;
    int infectionGear = 0, infectionGearRequest = 0, infectionGearEpoch = -1;
    float infectionGearPredict = 0, infectionVisionHeard = 0;
    int infectionPreference=0,infectionClassEpoch=0;
    float infectionClassRetry=0;
    bool infectionApplyingPoison=false;
    friend int runInfectionLoadoutTests(Game&);
    friend int runInfectionScreamerTests(Game&);
    friend int runInfectionExpansionTests(Game&);
    friend int runInfectionExpansionNetTests(Game&);
    friend void infectionNativeProbe(Game&,float);
    bool infectionOn() const { return pvpOn() && pvpm.mode == PVP_INFECTION; }
    PvpRules infectionRules;
    bool infectionInfected(int id) const;
    bool infectionCanFight() const;
    bool infectionWeaponAllowed(int weapon) const;
    void infectionSpawnLoadout();
    void infectionGiveAmmo(int primaryMags, int secondaryMags);
    void infectionPresentation();
    void infectionVoiceUpdate();   // zombie vocals (infection_voice.cpp)
    struct InfectionVoice { int life=-1, shapeSerial=0; float seenAt=-100, signatureAt=-100, idleAt=-1, chaseAt=-1, attackAt=-100, spitSeen=-10, shapeBreathAt=-1; bool hunting=false, pending=false; };
    InfectionVoice infectionVoices[32];
    float infectionVoiceUntil=0, infectionVoiceScan=0, infectionBreathAt=0;
    int infectionVoiceEpoch=-1, infectionVoiceLast=-1, infectionVoiceSpeaker=-1;
    void infectionVoiceHowl(int id);
    bool infectionVoiceSpeak(int id, const Vec3& source, int clip, float range, float volume, int priority);
    void infectionVoiceAttack(int id, const Vec3& pos, bool lunge);   // a claw swing or lunge just started
    void infectionVoiceSpit(int id, const Vec3& pos);
    bool infectionVoiceReady();
    int infectionVoicePriority=0;
    float infectionVoiceStarted=0, infectionMoanAt=0;
    Vec3 infectionVoicePoint;   // where an ownerless (ambient) sound comes from
    void infectionHud();
    InfectionLighting infectionLightingForLocal() const;
    InfectionFlashlight infectionFlashlight;
    float infectionFlashlightTarget(float dt);
    float infectionSight() const;
    void infectionSupplyUpdate();
    bool infectionSupplyPosition(int index, Vec3& pos) const;
    void infectionDropCollected(int id);
    void infectionBuildMaterials();
    void infectionDrawLighting();
    void infectionPlaceSupplies();
    float infectionFlashlightIntensity() const;
    // Comeback powers (infection_powers.cpp)
    void infectionPowersUpdate(float dt);
    bool infectionPowerAction(int id, char action, int a);
    bool infectionPowerFireCure(int id, const Vec3& from, const Vec3& direction);
    bool infectionPowerCure(int shooter, int victim);
    bool infectionPowerAlpha(int id);
    bool infectionPowerBlackout(int id);
    bool infectionPowerNest(int id);
    bool infectionPowerUv(int id);
    void infectionPowersBots();
    void infectionPowersInput();
    void infectionPowersPresent();
    void infectionPowersDraw();
    void infectionPowersHud();
    bool infectionCureAvailable() const;
    bool infectionGearAvailable(int slot) const;
    bool infectionCureEquipped() const;
    void infectionFireCureInput();
    float infectionCurePredict=0, infectionWorkAt=0, infectionBotPowersAt=0;
    int infectionStandSynced=0; bool infectionCureDrawn=false, infectionCureHinted=false;
    struct { int epoch=-1, cure=0, shot=0, stand=0, siren=0, alpha=0, blackout=0, nest=0, burns=0; float standAt=-10; Vec3 standPos; } infectionPowersSeen;
    void infectionFieldInput();
    void infectionFieldUpdate();
    void infectionFieldAudio();
    bool infectionFieldAction(int id, int epoch, int life, char action, int a=0, int b=0, int c=0);
    int infectionNearbyBreaker(const Vec3& pos) const;
    Vec3 infectionBreakerPos(int site) const;
    void infectionCacheCollected(int site, int collector=0);
    void infectionWorldStop();
    void infectionWorldUpdate();
    void infectionWorldRead(const std::string& line);
    void infectionWorldDraw();
    void infectionWorldAudio();
    void infectionWorldInput();
    void infectionWorldSend(char action, int a=0, int b=0, int c=0);
    bool infectionWorldAction(int id, int life, char action, int a, int b, int c);
    void infectionWorldNoise(int kind, const Vec3& pos);
    void infectionWorldConverted(int id, const Vec3& pos);
    void infectionSyncDoors();
    int infectionDoorNear(const Vec3& feet) const;
    Vec3 infectionDoorPos(int door) const;
    bool infectionBraced() const;
    bool infectionListening() const;
    float infectionLungeCooldown() const;
    void infectionReinforcementInput();
    int infectionStepSound(const Vec3& feet, float& gain) const;
    float infectionArenaMask(const Vec3& feet) const;
    float infectionMusicPressure();
    InfectionField infectionField;
    InfectionGearTransfer infectionTransfer;
    std::unordered_map<int,std::array<float,2>> infectionActionReady;
    std::unordered_map<int,float> infectionDoorHitReady;
    std::unordered_map<int,int> infectionTransferRequests, infectionRadioRequests;
    std::unordered_map<int,std::pair<int,int>> infectionTransferReceipts;
    std::unordered_map<int,Vec3> infectionAlarmPositions;
    int infectionRadioSite=-1, infectionDropSerial=0, infectionDropSeen=0;
    float infectionRadioUntil=0, infectionShareHold=0;
    bool infectionShareSent=false;
    int infectionLocalTransferSequence=0, infectionRadioSequence=0;
    int infectionDoorMap=-1, infectionOpenDoor=0;
    std::array<int,2> infectionDoorColliders{{-1,-1}};
    bool infectionLunge=false;
    float infectionBraceInputAt=0, infectionEHold=0, infectionAttackCharge=0;
    float infectionLastVisibleThreat=-100.f;
    bool infectionWasThreatened=false;
    std::array<std::array<int,2>,9> infectionWinCounts{};
    std::array<float,8> infectionCacheReady{};
    float infectionEmergencyAmmoAt = 0;
    int infectionAmmoSeen = 0, infectionRespawnsSeen = -1;
    int infectionRestockEvent = 0;
    std::unordered_map<int,float> infectionHeardDevices;
    std::vector<int> infectionHeardBottles;
    int infectionClockCue = -1, infectionClockPhase = -1;
    float infectionHeardBreakerUntil = 0;
    float infectionNextHeartbeat = 0;
    friend int runInfectionTests(Game&);
    Texture infectionSkinTex, infectionClothTex;
    int infectionSeenEpoch = -1, infectionSeenPhase = -1, infectionSeenConversion = 0;
    int infectionSeenEvent = 0, infectionSeenLast = -1, infectionSeenSurvivors = -1, infectionSupplyEvent = 0;
    float infectionAttackAt = 0, infectionOutbreakAudioAt = 0;
    int infectionPrimary = W_M4, infectionSecondary = W_DEAGLE;
    int infectionNextMode = -1, infectionNextMap = -1;
    void infectionCycleResultMode();
    bool juggernautOn() const;
    void juggernautUpdate(float dt);
    void juggernautHud();
    void juggernautDrawWorld();
    float pvpMaxHealth(int id) const;
    float pvpMaxArmor(int id) const;
    float juggernautAnnounce=0;
    int juggernautSeenEvent=-1, juggernautAppliedEvent=-1, juggernautAppliedEpoch=-1;
    HuntState hunt;
    HuntRotation huntRotation;
    HuntNetRuntime huntNet;
    HuntWorld huntWorld;
    void huntWorldReset();
    void huntWorldStop();
    void huntWorldUpdate(float);
    void huntWorldDraw();
    void huntHud();
    void huntAudioUpdate(float);
    void huntWorldSync(bool,int recipient=0);
    void huntWorldRefreshCollision();
    bool huntWorldRead(int,const std::string&);
    bool huntWorldUse(int id,int index,int request);
    bool huntWorldHit(int owner,int index,float damage);
    bool huntWorldUseNearby();
    int huntWorldRay(const Vec3&,const Vec3&,float,float&) const;
    bool huntThermalActive() const;
    float huntHeat(int id,const Vec3&) const;
    void huntTeleport(int id,const HuntSpawn&,bool newLife);
    void huntAward(int id,int amount);
    void huntAuthorityTeleport(int id,const Vec3&);
    bool huntAddSupply(int id,int kind);
    bool huntConsumeGrenade(int id,int type);
    bool huntOn() const;
    bool huntStart();
    void huntUpdate(float dt);
    void huntReset();
    bool huntOnFatal(int id);
    bool huntCanAct(int id) const;
    float huntMoveScale(int id) const;
    float huntMaxHealth(int id) const;
    float huntMaxArmor(int id) const;
    void huntApplyLocal();
    void huntApplyLoadout(int id);
    bool huntReceive(const char*);
    std::string huntSnapshot(int viewer) const;
    std::vector<HuntContact> huntContacts(int viewer) const;
    void huntInput(int id,const std::string&);
    void huntSendInput(int action,int target=-1);
    void huntEvidence(int id,int kind,const Vec3&);
    void huntNetReset();
    void huntBindNet();
    void huntNetUpdate(float dt);
    void huntWeaponReset(int id);
    bool huntWeaponAllowed(int id,int weapon) const;
    void huntWeaponIntent(int action,int weapon);
    void huntShotIntent();
    void huntCombatInput(int id,const std::string&);
    void huntSendAmmo(int id);
    bool huntMoveAccept(int id,Vec3&,float&,float&,int&);
    bool huntCanObserve(int viewer,int subject) const;
    bool huntVoiceAllowed(int speaker,int viewer) const;
    std::string huntFilterMessage(int viewer,const std::string&) const;
    void huntLocalControls(float dt);
    void huntRotateLocal(float deltaYaw,float dt);
    void huntSpectate(float dt);
    PvpPostMatch pvpPost;
    // Phase 4 (phase4.h / phase4_game.cpp)
    std::map<int,std::array<float,3>> p4NextHandicaps;   // carried into next match
    void p4ApplyHandicaps();                             // stamp p4NextHandicaps onto pvpm.pl
    void p4Caption(const std::string& text, float bearing=0, bool directional=false);
    void p4CaptionsDraw();
    void p4WallRunUpdate(float dt);
    void p4TrophyTick(float dt);
    bool p4DeployBreach();
    bool p4DeployTrophy();
    int breachCharges=1, trophyCharges=1;
    float p4WallRoll=0;
    // Phase 5 (phase5.h / phase5_game.cpp)
    bool p5Authority() const;
    void p5Update(float dt);          // skyfall shrink, grapple, evolve ability, decoy input, POTM
    void p5DrawWorld();               // shrink ring, grapple ropes, big heads, decoys
    void p5Hud();                     // shrink warning / grapple / ability line
    float p5HeadScale() const;        // Big-Head mutator scale for hitboxes+render
    bool p5GrappleRequest(int id,int epoch,int life,int yaw,int pitch);  // host-validated
    bool p5EvolveAbility(int id,int epoch,int life,int yaw,int pitch);   // host-validated
    bool p5PropDecoy(int id);         // host: drop a decoy of current disguise
    void p5NoteKill(int killer,int victim,bool head,int weapon);  // POTM moment scoring (host)
    void p5PotmReceive(int killer,const std::vector<prog::KcSample>& samples);  // client CAM sentinel
    struct P5Local {
        bool grappling=false; Vec3 anchor; float grappleUntil=0, grappleReadyAt=0;
        float evolveReadyAt=0; int skyStageSeen=0; float skyOutsideSince=-1;
        std::map<int,float> grappleReady;    // host: per-player cooldown (match time)
        std::map<int,float> evolveReady;     // host: per-player cooldown
        std::map<int,float> skyOutside;      // host: per-player outside-since
        std::map<int,std::pair<int,int>> wrongShots;  // prop hunters: shots/hits seen
        int potmScore=0, potmKiller=-1, potmVictim=-1, potmEpoch=-1;
        std::vector<prog::KcSample> potmSamples; bool potmSent=false, potmPlaying=false;
        prog::KcPlayer potmPlayer; std::string potmName;
    } p5;
    // Phase 7 (phase7.h / phase7_game.cpp): photo mode, emotes, editor lite.
    void p7Update(float dt);          // photo/emote/editor input + MI EM host drain
    void p7DrawWorld();               // emote poses, editor pieces + ghost
    void p7Hud();                     // photo hint / emote wheel / editor line
    bool p7EmoteRequest(int id,int epoch,int life,int emote);  // host-validated
    bool p7LayoutReceive(const std::string& line);             // client LAY share
    void p7LayoutApply();             // rebuild colliders from pvpm.p7.layout
    bool p7PhotoFrozen() const;       // offline photo freeze owns update()
    int p7Arena() const;              // p7::ARENA_* for the live mode, -1 = no editor arena
    void p7LayoutShare();             // host: reliable LAY share of pvpm.p7.layout
    void p7LayoutCommit(const p7::Layout& layout); // adopt + apply + share a layout
    struct P7Local {
        bool photo=false, frozen=false;
        bool wheelOpen=false; float wheelDx=0, wheelDy=0; int wheelSel=-1;
        float emoteReadyAt=0; int lastEmote=-1; float lastEmoteAt=-99;
        std::map<int,float> emoteReady;              // host anti-spam
        std::map<int,std::pair<int,float>> emoteLast; // host repeat guard
        std::map<int,float> emoteSeenUntil;          // sound-once tracking
        bool editor=false; int edKind=0, edYaw=0, edLevel=0;
        int edGx=0, edGz=0; bool edGhostOk=false;
        int baseColliders=-1, baseRamps=-1, appliedRev=-1, appliedArena=-1;
        float layoutResendAt=0; int layoutPeers=-1;
    } p7;
    struct MatchChange {
        int map = -1, mode = -1, sequence = 0;
        float remaining = 0, sync = 0;
        bool active() const { return map >= 0; }
    } matchChange;
    bool canScheduleMatchChange(int map, int mode) const;
    bool scheduleMatchChange(int map, int mode, int seconds);
    bool updateMatchChange(float dt);
    void drawMatchChange();
    int pvpMedalSeq=0,pvpSeenMedal=0,pvpTeamworkSeq=0;
    float pvpTeamworkSync=0;
    void pvpTeamworkUpdate(float dt);
    void pvpTeamworkRead(const char* line);
    void pvpTeamworkMedals(const std::vector<PvpMedal>& medals);
    void pvpPostUpdate(float dt);
    void pvpPostInput();
    bool pvpPostRequest(int player,int epoch,int request,int action,int value);
    void pvpPostAction(int action,int value);
    bool pvpPostReceiveLaunch();
    bool pvpLaunchRematch(int map,int mode,const std::vector<NetLobbyPlayer>& roster);
    PvpSpawn pvpSpawn;                     // spawn the match granted the local player
    bool pvpGrant = false, pvpLastEnd = false;
    int pvpAppliedLife=0, pvpGrantLife=0, pvpKillSeq=0, pvpSnapshotSeq=0, pvpSeenSnapshot=-1;
    // A spawn assignment is a persistent grant, not one reliable packet. The
    // host repeats it until the owner's movement reports the applied life.
    std::map<int,std::pair<int,std::string>> pvpSpawnResend;   // owner -> (life, PS line)
    float pvpSpawnResendT=0;
    void pvpQueueSpawnResend(int id,int life,const std::string& line);
    bool pvpApplyingVitals=false;
    std::vector<int> pvpSeenKills;
    float pvpSyncT = 0;
    int pvpSel = 0;                        // menu: PvpMode to start on maps that have PvpRules
    bool pvpOn() const { return pvpm.active; }
    int  pvpLocalId() const;
    bool pvpStart(int mode);               // false when the map has no PvpRules / does not support the mode
    void pvpStop();
    void pvpUpdate(float dt);              // per frame while playing (host / solo ticks the match, clients mirror it)
    void pvpHandleKill(int killer, int victim, bool head, int weapon=-1);
    void pvpFeedKill(const std::string& killer, const std::string& victim, int kTeam, int vTeam, bool head, bool byYou, bool victimYou);
    void pvpSpawnLocal();
    void pvpApplyLocalSpawn();             // from respawnPlayer
    bool pvpLocalMayRespawn() const;
    int pvpDamageRequest=0;
    bool pvpDamage(int attacker,int victim,float dmg,bool head,const Vec3& source,int weapon=-1);
    bool worldWarOn() const;
    int worldWarTeam() const;
    int weaponSlot(int row) const;
    int weaponRows() const;
    int nextMatchWeapon(int weapon,int dir) const;
    void worldWarLoadout(bool force=false);
    int worldWarLife=0,worldWarEpoch=0,worldWarAppliedTeam=-1;
    bool pvpEvolutionOn() const;
    // Phase 3 new modes (new_modes.h / new_modes_game.cpp)
    bool skyfallOn() const { return pvpOn() && pvpm.mode == PVP_SKYFALL; }
    // Host dropkick setting, forced to NORMAL in the modes built around the kick.
    int dropkickEffective() const { return (skyfallOn() || evolveOn()) ? dropkick::SETTING_NORMAL : matchApplied.dropkick; }
    bool propPanicOn() const { return pvpOn() && pvpm.mode == PVP_PROP; }
    bool derbyOn() const { return pvpOn() && pvpm.mode == PVP_DERBY; }
    bool lootRunOn() const { return pvpOn() && pvpm.mode == PVP_LOOT; }
    bool blackBoxOn() const { return pvpOn() && pvpm.mode == PVP_BLACKBOX; }
    bool convoyOn() const { return pvpOn() && pvpm.mode == PVP_CONVOY; }
    bool convoyAmbusher(int id) const { const auto* p=pvpm.find(id); return convoyOn() && p && p->team==1; }
    // Phase 6 (phase6.h / phase6_game.cpp)
    void p6Update(float dt);           // draft, events feed, MI MD host consume
    void p6DrawWorld();                // case / truck / escort cars / airdrop
    void p6Hud();                      // objective + event + draft cards
    void p6DraftOpen(int wave);        // Zombie/Gauntlet wave start
    bool p6DraftPick(int playerId,int wave,int mut,bool fromNet);
    const p6::MutationStacks& p6Stacks(int playerId) const;
    float p6DraftDamageScale(bool melee) const;
    struct P6Local {
        std::map<int,p6::MutationStacks> stacks;
        int draftWave=0; float draftUntil=0; bool draftPicked=true;
        unsigned draftSeed=0; int evSerialSeen=0;
    } p6local;
    bool evolveOn() const { return pvpOn() && pvpm.mode == PVP_EVOLVE; }
    bool newModeOn() const { return pvpOn() && newmodes::isNewMode(pvpm.mode); }
    bool infectedFormOn(int id) const;   // Infection infected OR Evolve! form (body/claw only)
    void nmUpdate(float dt);             // host ring-outs, events, wrong-shot, derby bots
    void nmApplyKit();                   // forced kit per mode (loadoutIssue tail)
    void nmDrawWorld();                  // loot / extraction markers
    void nmHud();                        // objective line
    int nmWrongShotShots = 0, nmWrongShotHits = 0;   // Prop Panic hunter tracking
    float nmDerbyStuck[8] = {}, nmDerbyGunnerT = 0;
    bool pvpEvolutionAllowedWeapon(int weapon) const;
    void pvpEvolutionSyncLoadout(bool force=false);
    void pvpEvolutionHud();
    EvoDogState evoDogs;
    bool evoDogsOn() const;
    int evoDogsCharges() const;
    void evoDogsReset();
    void evoDogsUpdate(float dt);
    void evoDogsRelease();
    bool evoDogsActivate(int owner,int life,int request);
    bool evoDogsRead(const char*);
    bool evoDogsReveal(int owner,int target) const;
    bool evoDogsShot(Vec3 origin,Vec3 dir,float range,int weapon,int request,int pellet,float& hit);
    bool evoDogsHit(int shooter,int life,int weapon,int request,int pellet,Vec3 origin,Vec3 dir,float range);
    void evoDogsBlast(Vec3 origin,float radius,float damage,int weapon,int owner);
    void evoDogsDraw(Shader&,bool shadow=false);
    void evoDogsHud();
    EvoDecoyState evoDecoy;
    void evoDecoyReset();
    void evoDecoyUpdate(float dt);
    bool evoDecoyRead(const char*);
    void evoDecoyRelease();
    int evoDecoyCharges() const;
    bool evoDecoyActivate(int owner,int life,int request);
    void evoDecoyShot(const Vec3& origin,const Vec3& dir,float maxDistance,int weapon,int request,int pellet=0);
    void evoDecoyDrawWorld();
    void evoDecoyDrawHud();
    bool evoDecoyBot(Enemy&,WeaponState&,float dt);
    EvoChaosState evoChaos;
    void evolutionChaosReset();
    void evolutionChaosUpdate(float dt);
    bool evolutionChaosRead(const std::string&);
    float evolutionChaosGravityScale() const;
    float evolutionChaosReloadMul() const;
    float evolutionChaosPadImpulse(int id,int life,const Vec3& feet,bool grounded);
    void evolutionChaosDrawWorld();
    void evolutionChaosDrawHud();
    EvoReplayState evoReplay;
    void evoReplayReset();
    EvoReplayFrame evoReplayCapture();
    void evoReplayUpdate(float dt);
    void evoReplayOnKill(int killer,int victim,int weapon,int event);
    bool evoReplayRead(const char* line);
    bool evoReplayActive() const;
    bool evoReplaySkip();
    void evoReplayDrawActors(bool shadow=false);
    void evoReplayDrawHud();
    void evoReplayDrawCuts(float bars);
    EvoRivalryState evoRivalry;
    void evoRivalryReset();
    void evoRivalryUpdate(float dt);
    void evoRivalryOnKill(int killer,int victim,int event);
    bool evoRivalryRead(const char*);
    void evoRivalryPresent(const EvoRivalryEvent&);
    void evoRivalryDrawHud();
    void evoRivalryDrawAwards();
    int evolutionStageApplied=-1, evolutionEpochApplied=0;
    uint32_t evolutionSeedApplied=0;
    float evolutionPromoteT=0;
    int evolutionPresentationEpoch=0, evolutionRewardSeen=0, evolutionPulseCycle=-1;
    int evolutionKatanaAlarmCycle=-1;
    bool evolutionVictorySeen=false;
    std::map<int,int> evolutionStagesSeen;
    float evolutionFinalistT=0, evolutionVictoryT=0;
    std::string evolutionFinalistName;
    void pvpSyncVitals(int id,bool feedback=false,const Vec3& source=Vec3(),float impact=0,bool head=false,bool reliable=true);
    bool pvpReadVitals(const char* line);
    void pvpTickVitals(float dt);
    void pvpApplyVitals(float health,float armor,bool feedback,const Vec3& source);
    // DShK 38 emplacement gadget (dshk.cpp): the player is pinned behind a dropped gun for a fixed time.
    struct DshkState {
        bool on=false,deployed=false,overheated=false,pending=false;
        float t=0,yaw=0,aimYaw=0,pitch=0,flash=0,kick=0,health=360,heat=0,fireCd=0;
        Vec3 pos,anchor;
        int charges=0,ammo=150,life=0,request=0,sequence=0;
    } dshk;
    std::map<int,DshkState> dshkRemotes;
    int dshkEpoch=0,dshkSequence=0,dshkRequest=0,dshkMatchEpoch=-1,dshkRayIgnore=0;
    float dshkSync=0;
    bool dshkAvailable() const;               // solo / co-op only: PvP validates hits against the shooter's own weapon
    void dshkReset();                         // new run / respawn: dismount and refill charges
    bool dshkDeploy();                        // G with the DSHK gadget selected
    void dshkDismount(bool announce);
    bool dshkTick(float dt);                  // owns the weapon slot while mounted; true = skip normal weapon handling
    void dshkClampLook();                     // traverse / elevation limits (updatePlayer)
    void dshkDraw();                          // world pass: tripod, receiver, barrel, ammo box
    void dshkNetPump();
    void dshkShot();
    void dshkRemoteFire(int owner,DshkState& gun);
    bool dshkPlace(DshkState& gun,const Vec3& anchor,float yaw);
    void dshkDrawHud();
    float dshkRay(const Vec3& origin,const Vec3& direction,float maxT,int& owner) const;
    bool dshkDamage(int owner,float damage,int attacker);
    void dshkBlast(const Vec3& at,float radius,float damage,int attacker);
    void dshkAdoptHost();
    void dshkHostChanged();
    std::string dshkCheckpointEncode() const;
    bool dshkCheckpointRestore(const std::string& data);
    float dshkDamageMul() const;
    bool pvpPickupVitals(int id,int type,float armor);
    void pvpWorldRequests();
    int sentryCharges=0;                      // GT_SENTRY gadget: refilled to SENTRY_GADGET_CHARGES on every PvP spawn
    int pvpDroneCharges=0,pvpDroneRequest=0,pvpDronePending=0,pvpDroneEventSeq=0,pvpDroneScanEvent=0;
    float pvpDroneLaunchT=0,pvpDroneScanUntil=0,pvpDroneExposedUntil=0;
    std::string pvpDroneExposedBy;
    std::vector<std::string> pvpDroneDeferred;
    void pvpDroneReset();
    void pvpDroneRelease();
    bool pvpDroneActivate(int owner,int life,int request);
    void pvpDroneResupplied(int id);          // host/offline: a kill with an empty stock earned a drone; tells the killer ("PR" line)
    bool pvpDroneRead(const char* line);
    void pvpDroneUpdate(float dt);
    bool pvpDroneScanning() const;
    bool pvpDroneCanReveal(int targetId) const;
    void pvpDrawDroneHud(const Mat4& vp);
    void pvpDrawDroneWorld();
    void pvpDrawHud();                     // hud_fx.cpp: score / timer / points strip
    void pvpDrawSummary();                 // hud_fx.cpp: end of match card
    void pvpDrawProgress(const struct PvpPostLayout&);   // pvp_postmatch_progress.cpp: weapon XP, unlocks, medals
    // extra PvP modes / streaks / perks (modes.h, modes_glue.cpp)
    // ---- class systems (support_systems.cpp): perks, scorestreaks, lethal / tactical / field upgrade
    bool openKit() const;                            // no class selected (tests, captures): old gadget pool, nothing to earn
    int equipmentType(int slot) const;               // 0 lethal, 1 tactical, 2 field upgrade, as usable in this mode
    unsigned perkMask() const;
    bool hasPerk(int perk) const;
    float versusDamageMul(int weapon) const;                       // per-weapon scale for hits on players / PvP bots only
    std::vector<int> streakChoices() const;          // the streaks this mode can award from the class, in slot order
    std::vector<int> streakReady() const;            // what the streak key calls in next, first first
    int streakAvailable(int owner, int streak) const;
    bool streakConsume(int owner, int streak);       // host / offline only
    bool streakProgress(int streak, int& have, int& need) const;
    void streakActivate();
    void streakInput(float dt);
    void equipmentInput();
    void fieldUpgradeTick(float dt);
    float fieldCharge() const;                       // 0..1, 1 = ready
    int equipAction = ACT_GRENADE;                   // the key that owns the item in hand
    float streakLockT = 0; int streakHandType = -1;
    std::map<std::pair<int,int>,float> fieldTimers;  // (owner, GrenadeType) -> seconds recharged
    std::vector<std::pair<Vec3,float>> trackerPrints; float trackerT = 0;
    float modeSyncT = 0; bool modeUseSent = false; size_t modePlayers = 0;
    void modesUpdate(float dt, bool authority);
    void modesOnEvent(const ModeEvent& e);
    void modesHostHit(const ModeHit& h);
    void modesDrawHud();
    void modesDrawWorld();
    void modesMinimap(float mx, float my, float msz, float span, float padX, float padZ, const struct PvpMapTransform* view = nullptr);
    void modesScavenge();
    float modesReloadMul() const; float modesSprintMul() const; float modesRegenMul() const; float modesStepMul() const;
    void syncNetBots();
    void netMatchHost();     // game_net.cpp: host-authoritative wave / score / clock state
    void netMatchClient();
    void netPushLocal();
    void netHandleEvents();
    void netReconnectApply();
    friend int runReconnectTests(Game&);
    void netSendBots();
    void netPickupHost();                 // game_net.cpp: host side of the synced armor / health / ammo pickups
    void netPickupClient();
    bool pickupNetGate(Pickup& p);        // true when this pickup may be taken now (LAN clients must be granted by the host)
    void drawNetPlayers();
    ExperienceState experience;
    int pvpBotCount=5;
    std::map<int,WeaponState> pvpBotWeapons;
    void startPvpBots();
    void spawnPvpBot(const matchset::BotSlot& slot);   // pvp_bots.cpp: creates one bot (pvpm player must already exist)
    int  pvpBotSkill(int id) const;
    // ---- in-match settings modal (match_settings_game.cpp: rules and actions, match_settings_ui.cpp: the modal)
    struct MatchUi {
        bool open=false, direct=false;      // direct: opened with F8 from play
        int tab=0, hover=-1, pendingConfirm=0, scroll=0, wheelAcc=0, mapSel=0, modeSel=0, confirmFocus=1;
        int botTeamPick=matchset::PICK_RANDOM, botSkill=matchset::SKILL_NORMAL, botBatch=1;
        int changeDelay=10;
        float openT=0, noticeT=0, flash=0;
        std::string notice; bool noticeGood=true;
        float mx=0, my=0;
    };
    matchset::Config matchApplied, matchDraft;
    bool chaosMatch=false;   // this match came from the Chaos Playlist: rematch re-rolls (docs/MUTATORS.md)
    int mutatorMode() const { return pvpOn() ? pvpm.mode : pvpSel; }
    bool mutatorOn(int bit) const { return mutators::on(matchApplied, mutatorMode(), bit); }
    bool mutatorWeaponAllowed(int weapon) const;   // weapon-mutator predicate (mutators_game.cpp)
    std::vector<int> mutatorLegalPool(bool pistolsOnly) const; // legal kit pool for mutatorApplyKit
    void mutatorApplyKit();                        // forced pistol/flint kit or random kit, per life
    void mutatorBanner();                          // feed line naming the active mutators
    PvpRules matchRules;                    // per-match copy of the map rules with the round / freeze overrides applied
    std::vector<matchset::BotSlot> botRoster; bool botRosterCustom=false; unsigned botRng=2463534242u;
    MatchUi msUi;
    friend struct MatchModalAccess;
    bool msPendingLocalRespawn=false;
    bool deadPause=false;
    bool pauseMenuOpen() const { return state==ST_PAUSE || (state==ST_DEAD && deadPause); }
    bool matchModalVisible() const { return pauseMenuOpen() && msUi.open; }
    void enterDeadState();
    void leaveDeadState(bool grabMouse);
    void resumeFromPause();
    void matchModalOpen(bool direct);
    void matchModalClose();
    void matchModalFrame(float dt);         // input + notices (called from menuFrame while the modal is open)
    void matchModalDraw();
    bool msBotsAvailable(std::string* why=nullptr) const;
    bool msSettingsEditable(std::string* why=nullptr) const;
    int  msHumanCount() const;
    int  msBotCount() const;
    int  msAddBot(int teamPick,int skill,std::string* why=nullptr);   // new bot id, -1 on refusal
    bool msRemoveBot(int id);
    int  msRemoveAllBots();
    int  msBalanceBots();                   // moves bots until the teams differ by <= 1; returns how many moved
    int  msReserveHumanSlots();             // host removes newest bots when incoming humans need their slots
    bool msSetBotTeam(int id,int team);
    bool msSwitchLocalTeam();
    bool msSwitchPlayerTeam(int id,int team); // authority validates live LAN team changes and owns spawn grants
    void msApplyDraft();
    void msResetDraft();
    void msScopeReset();                    // new match from the main menu: forget the previous match's settings and bot roster
    const PvpRules* msRulesFor(const PvpRules& base,int mode);
    bool msRestartMatch();
    bool msRestartRound();
    bool msEndMatch();
    bool msChangeMap(int map);
    bool msChangeMode(int pvpMode,int pveMode);
    void msNotice(const std::string& text,bool good=true);
    bool msRoundBased() const;
    bool msHasTimeLimit() const;
    void updatePvpBots(float dt);
    void experienceUpdate(float dt);
    void experienceDraw(const Mat4& vp);
    void practiceReset(bool resetStats);
    bool drawHeldWeaponPart(const Mat4& model,int id,const WeaponPresentation& pose,int attach=0);
    void updatePlayer(float dt);
    void updatePlayerMotion(float dt);   // controller body; updatePlayer then refreshes player.loco
    void updateLocoState(float dt);      // locomotion.cpp
    bool modernMotion() const;           // false: Riot / Knockout / infected / MW4_LEGACY_MOTION physics
    float sprintOutDelay(const WeaponState& state, int weapon, bool fromTac) const;
    void updateLocomotion(float dt);  // shared footfall phase, camera motion and footstep timing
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
    float zombieHpBase(int wave) const;   // base health of a wave-1 shambler, grown by ZOMBIE_HP_GROWTH per wave
    Enemy makeZombie(int kind, const Vec3& pos);   // kind-specific stats
    void spawnZombie();
    void queueZombie(int kind, const Vec3& pos, float delay = 0.0f);   // safe at any time, even inside an enemies loop
    void flushPendingSpawns(float dt);                                  // top of updateEnemies only (host / offline)
    Vec3 ringPoint(const Vec3& center, float rMin, float rMax) const;   // random free point on a ring around center
    void volatileBlast(Enemy& e);                                       // bomb-vest detonation (Phase 5b)
    void updatePlayerRoot(float dt);                                    // anchor root countdown / early break / grace (Phase 5c)
    // weapon level upgrades (upgrade.cpp): menu between waves, purchases, host/client sync
    UpgUi upg;
    bool upgActive() const;
    void upgReset();
    void upgUpdate(float dt);
    void upgDraw();
    void upgNetPump();
    bool upgBuy(int w, int kind);
    void upgApplyLevels(const UpgLevels& nl);
    void upgGrant(int kind);
    void upgMessage(const std::string& m, bool ok);
    bool reviveEnabled = false;                                         // no bleed-out / downed state: a death just waits RESPAWN_WAIT and respawns (tests switch the revive system back on)
    bool upgShopEnabled = false;                                        // the paid weapon-upgrade menu / pack-a-punch are gone: guns upgrade automatically (score milestones + waves)
    int gunScoreCarry = 0;                                              // score banked from earlier lives of this run (milestones count the run total)
    bool keepGunTier = false;                                           // set by the death -> redeploy path so resetGame keeps the earned gun tier
    bool waveScaling = true;                                            // zombie damage +5 % per wave and gun damage tracking the enemy HP curve (zbal::gunWaveScale; tests switch it off to check the base numbers)
    float zombieDmgMul() const;                                         // bounded late-wave damage and frozen squad pressure
    float gunDamageMul() const;                                         // Phase 7: wave scale x score tiers (+5 % each, zbal::tierScore) x difficulty x shop level
    float powerupDamageMul() const;                                     // Phase 7: 2x damage power-up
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
    void enemyBark(Enemy& e, int kind);                                       // D8: voice callout (BARK_*), rate limited, existing audio ids
    bool aiUnstick(Enemy& e, const Vec3& dir);                                // D14: escalating stuck recovery (stuckRun), true if it moved / re-targeted the enemy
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
    void ejectCasing();               // spent case / shell out of the current weapon's ejection port
    void updateDroppedMags(float dt);
    void drawDroppedMags();
    void updateAds(float dt);         // ADS progress, scope state, FOV, breathing sway
    void drawAdsOverlay();            // vignette, red dot, scope mask + reticle (HUD pass)
    float sensScale() const;          // mouse sensitivity factor = tan(fov/2) / tan(hipFov/2)
    float adsDuration(int w) const;   // seconds for a full hip -> ADS transition
    float adsDurationBase(int w) const;
    void throwGrenade();
    // ---- plan 3 (B6 B10 B11 B12 B19 B21), implemented in game_update.cpp / hud_fx.cpp
    void cycleGrenadeType();                         // Y: frag -> flash -> smoke
    int  grenadeCount(int type) const;               // carried grenades of a type
    void updateGrenadeInput(float dt);               // G held = cook, released = throw; also the T key and the arc preview
    void grenadeThrowInit(Vec3& pos, Vec3& vel) const;   // hand position + velocity of a throw right now
    int  grenadeArc(Vec3* out, int maxPts) const;    // predicted flight of a throw right now (arc preview), returns points written
    void detonateGrenade(Grenade& g);                // type dispatch at the end of the fuse (frag / flash / smoke / shock / EMP)
    void flashBang(const Vec3& pos);                 // white-out + tinnitus for the player, blind AI
    void shockBlast(const Vec3& pos);                // shock charge: electric damage + a short AI stun
    void empBlast(const Vec3& pos);                  // EMP charge: blinds optics, drops deployed enemy hardware
    void useCombatStim();                            // field upgrade: instant heal + short speed/regen surge
    void deployAmmoCrate();                          // field upgrade: supply crate that refills reserves nearby
    void updateGadgets(float dt);                    // stim timer, supply crate refill and expiry
    void refillGadgetCharges();                      // spawn / reset: stock the four appended gadgets
    bool smokeBlocks(const Vec3& a, const Vec3& b) const;   // some smoke volume hides the segment (lineOfSight hook)
    void updateSmoke(float dt);
    void updateMeleeLunge(float dt);                 // B21 forward step + aim assist
    void runActionQueue(float dt);                   // B6 buffered switch / grenade / melee / reload
    void hudFxDrawCrosshair(float cx, float cy, float gap, float len, float lineA, float dotA);   // B19 (hud_fx.cpp)
    void hudFxDrawFlash();                           // B11 white-out overlay
    void hudFxDrawGrenadeHud(const Mat4& vp);        // B10 cook bar + arc preview + type tag
    void hudFxHitConfirm(bool head, bool kill, bool armored);   // B20 layered sounds
    void hudFxPvpKill(int eventId,const std::string& victim,bool head,bool credited);
    void melee();
    bool gunBashWeapon() const;
    // Dropkick (dropkick.cpp / dropkick.h): sprint-jump + melee binding.
    bool dropkickReady() const;        // airborne, forward momentum, stamina, anti-spam gates
    bool dropkickActive() const { return meleeTimer > 0 && meleeStage == 4; }
    void dropkickStart();              // pays stamina, starts the kick animation
    void dropkickStrike();             // contact frame: frontal cone, damage + launch
    void dropkickTick(float dt);       // cooldown / recovery / exhaustion / landing bookkeeping
    bool dropkickHostGate(int shooter); // LAN host: presentation + loco + per-player cooldown
    void dropkickLaunchVictim(int kicker, int victim, const Vec3& impulse, const Vec3& from); // host/offline: RK + DK knockdown arm, or local launch
    bool dropkickKnocked() const { return knockLocal.down(); }        // local victim is on the ground
    float dropkickPose() const { return knockLocal.pose(); }          // fallen weight for camera / viewmodel
    bool dropkickHostKnocked(int id) const;                           // host: this player/bot is down (damage reports refused)
    bool dropkickRead(int sender, const std::string& line);           // client: host "DK" knockdown arm (net_throwable.cpp)
    void dropkickArmBot(Enemy& e);                                    // host/offline: arm a PvP bot's knockdown
    float dropkickCdT = 0, dropkickRecoveryT = 0;
    bool dropkickUsedAir = false, dropkickExhausted = false, dropkickWasAir = false;
    dropkick::KnockState knockLocal;                       // local player's knockdown (host-armed via DK)
    std::map<int, dropkick::KnockState> knockHost;         // host only: knockdown per player/bot id (immunity + refusal)
    std::map<int, int> knockSeen;                          // client: DK ids already applied (reliable resend dedupe)
    std::map<int, float> dropkickHostCd; // host only: last accepted kick per player (gameTime)
    std::map<int, int> dropkickCredit;   // host/offline: victim -> kicker, for fall-kill credit
    std::map<int, float> dropkickCreditAt; // when the kick landed (credit expires after 6 s)
    // Flint-Knock (flint_knock.cpp / flint_knock.h): single-shot flintlock, self-knockback launch.
    void flintSelfKnock(const Vec3& aimDir);              // local shot: impulse opposite aim + fall protection
    void flintLaunchVictim(int victim, const Vec3& impulse, const Vec3& from); // host/offline: RK impulse or local launch (no knockdown)
    void flintKnockEnemy(Enemy& e, const Vec3& shotDir, float distance);      // AI / bot body shove on hit
    float flintFallProtectT = 0;                          // seconds of self-launch fall protection left
    void operatorMoveSounds(Enemy& e,float gain,bool slides=true);   // game_ai.cpp: slide / mantle / jump / land of another soldier
    void meleeStrike();
    void explode(const Vec3& pos, float radius = 8.0f, float dmg = 165.0f, float playerMaxDmg = -1.0f);
    void damageEnemy(Enemy& e, float dmg, bool head, const Vec3& hitPos, bool melee = false, int weapon=-1);
    void damagePlayer(float dmg, const Vec3& source);
    void killPlayer();
    void addImpact(const Vec3& pos, const Vec3& normal, bool flesh, float dmg = 0.0f, bool head = false);   // dmg/head scale the blood burst (flesh only)
    void addTracer(const Vec3& a, const Vec3& b, float spread = 0.0f,int weapon=-1);
    void addMuzzleFlash(const Vec3& pos, const Vec3& dir);
    // --- fx (game_update.cpp): weapon-specific flash + smoke, casings with floor collision, per-surface impacts, explosion visuals
    void addWeaponFlash(const Vec3& pos, const Vec3& dir, int weapon);
    void spawnCasing(const Vec3& pos, const Vec3& vel, int weapon);
    void addBlood(const Vec3& pos, const Vec3& normal, float dmg, bool head);
    void explodeFx(const Vec3& pos, float radius);
    int fxCount(int n) const;          // particle count scaled by the graphics preset (LOW 40%, MEDIUM 70%)
    bool fxRoom(int margin = 0) const; // false when the particle budget is spent (optional puffs are skipped)
    float casingSoundT = 0;
    void addFeed(const std::string& label, const Vec3& color);
    void spawnPickup(const Vec3& pos, int forceType = -1);
    void spawnSupplyDrop();
    bool findSupplyPoint(const Vec3& from, Vec3& point, float radius = 14.0f);
    // --- enemy_types.cpp: soldier types, boss, zombie specials, power-ups
    void applyEnemyType(Enemy& e, int type);               // stats + scale for a freshly spawned soldier (RIFLEMAN = unchanged)
    int pickEnemyType();                                    // wave based type mix (survival only)
    void spawnBoss();
    void spawnZombieBoss();                                             // zombie boss round: soldier boss with zombie-scale health + escort ring (Phase 6)
    bool enemyTypeThink(Enemy& e, float dt, EnemyCtx& c);  // type specific movement / attacks; true = movement handled
    void enemyTypeShoot(Enemy& e);                          // telegraphed / special shots (sniper, boss) fired from the shooting code
    float enemyIncomingDamage(Enemy& e, float dmg, bool head, bool melee = false);   // armor, tank shrug, insta-kill (called first in damageEnemy)
    void enemyKilledHook(Enemy& e, bool head);              // exploder blast, boss drops, power-up drops, double points
    void updateSpecials(float dt);                          // projectiles, acid pools, power-ups, boss tracking
    void drawSpecialsWorld();                               // 3D: sniper lasers, projectiles, acid pools, power-up pickups
    void drawBossBar();                                     // HUD: boss health bar (top) + active power-up icons / timers
    void spawnPowerup(const Vec3& pos, int type);
    void fireEnemyProj(const Vec3& from, const Vec3& to, int kind, float dmg, float speed);
    void enemyDebugPowerups();                              // MW4_PUDROP / MW4_PUACT staging
    void enemyDebugLineup();                                // MW4_LINEUP="0,1,z3,..." staging for screenshots (game_setup demo)
    bool powerupActive(int type) const;
    void activatePowerupImpl(int type, int picker = -1, bool remote = false);   // picker: net player id (-1 solo); remote: LAN client mirror of a host pickup (no timers / nuke kills)
    bool puHostPickup(int dropId, const Vec3& pickerPos, int pickerId);         // host: validate (<= 2.2 m) + consume a drop + activate for the whole team
    void puNetUpdate(float dt);                                                 // LAN power-up + projectile replication (host sends, client applies)
    std::vector<NetPU> puBuildList() const;                                     // host: active timers as a "Q" list
    void puApplyList(const std::vector<NetPU>& v);                              // client: adopt the host list
    void projNetApply();                                                        // client: mirror the host's acid / rocket snapshot
    void projImpactFx(const EnemyProj& p);                                      // client: visual-only impact
    void zombieSpecialThink(Enemy& e, float dt, Vec3 tpos, bool localTarget, float dist);   // zombie.cpp: spitter / tank / exploder
    void enemyExplosion(const Vec3& pos, float radius, float playerDmg, bool hurtEnemies);

    // --- hud_fx.cpp: combat feedback (damage numbers, hitmarker, kill feed, streaks, low health, scoreboard)
    void hudFxReset();
    void hudFxUpdate(float dt);                                   // from updateTimers
    void hudFxEnemyHit(const Enemy& e, float dmg, bool head, const Vec3& hitPos, bool killed, bool mine);   // from damageEnemy
    int hudFxKillScore(bool head);                                // combo multiplier, streak banners, score pops; returns the score to award
    void hudFxBulletHit();                                      // a bullet of the current shot hit something (accuracy, one per trigger pull)
    void hudFxHitmarker(bool head, bool kill);
    void hudFxArmorHit(int pvpVictim = 0);                        // marker of the current hit: armor soaked it
    void hudFxArmorBreak();
    void hudFxXp(int xp, const std::string& what);                // +XP popup
    void hudFxPlayerHurt(float dmg, const Vec3& src);             // from damagePlayer
    void hudFxPlayerDied(const std::string& by);                  // from killPlayer
    void hudFxWaveStart();
    void hudFxWaveClear();
    void hudFxPickup(int type);
    void addKillFeed(const std::string& killer, const std::string& victim, const std::string& weapon, bool head, bool byYou, bool victimYou);
    void updateHealthRegen(float dt);                             // per-mode regen rule (tunables at the top of hud_fx.cpp)
    void drawHudFx(const Mat4& vp);                               // damage numbers, hitmarker, indicators, kill feed, banners, summary card
    void drawLowHealthFx();                                       // red vignette (desaturation is applied in the post pass)
    float lowHealthDesat() const;                                 // 0..1, used for the post-process saturation
    int accuracyPct() const;                                      // -1 when no shots were fired

    bool rayWorld(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const;
    BallisticWorld ballisticWorld;
    void buildBallisticWorld(const MeshBuilder* meshes,int count);
    bool rayBallistic(const Vec3& ro,const Vec3& rd,float maxT,float& tHit,Vec3& normal) const;
    float katanaDashT=0,katanaDashCooldown=0;
    Vec3 katanaDashDir;
    std::vector<int> katanaDashHits;
    bool katanaPowerAttack();
    void updateKatanaDash(float dt);
    bool katanaCover(int shooter,int target);
    bool meleePlayerContact(int shooter,int target,float yaw,float pitch,bool checkArc=true,float reachOverride=0,float coneDegOverride=0);
    PlayerHit rayPlayer(const Vec3& ro, const Vec3& rd, float maxT) const;
    bool rayEnemy(const Vec3& ro, const Vec3& rd, float maxT, float& tOut, int& idxOut, float& multOut) const;
    // Operator hit volumes follow the third-person pose (body_graph.h). `shown`: the interpolated
    // position on this screen rather than the newest report.
    struct PosedActor { Vec3 feet; float yaw = 0; BodyHit body; Vec3 world(const Vec3& local) const; };
    enum ActorPoint { AP_HEAD, AP_CHEST, AP_CENTRE, AP_LEGS };
    bool posedActor(int id, PosedActor& out, bool shown = false) const;     // false: not an operator body
    bool rayActor(const PosedActor& a, const Vec3& ro, const Vec3& rd, float maxT, float& t, bool& head) const;
    // Another human: posed operator, else the classic / infected boxes.
    bool rayPeer(const NetPlayer& p, const Vec3& base, float yaw, const Vec3& ro, const Vec3& rd, float maxT, float& t, bool& head) const;
    Vec3 actorPoint(int id, const Vec3& feet, ActorPoint point) const;     // world aim / sight point
    float actorTop(int id) const;                                          // height of the crown above the feet
    mutable std::array<float, 12> localPoseKey{{-1.f}};   // key[0] is gameTime, so this never matches: localPose starts empty
    mutable BodyHit localPose;
    bool lineOfSight(const Vec3& a, const Vec3& b) const;
    bool canMelee(const Vec3& from, float fromScale, const Vec3& target, float reach) const;   // melee gate: reach + height band + LOS
    Vec3 hitNormal(const AABB& b, const Vec3& p) const;
    void moveCircle(Vec3& pos, float radius, const Vec3& delta, float height, float stepH = STEP_HEIGHT, int ignoreCollider=-1) const;
    void clampToWorld(Vec3& p) const;

    // --- collision.cpp (documented in collision.h) ---
    void buildCollisionGrid();
    void addRamp(const Vec3& pos, const Vec3& size, int dir, float rise) { ramps.push_back(Ramp{pos, size, dir, rise}); }
    float groundHeightAt(float x, float z, float radius, float currentY, float stepH = STEP_HEIGHT, int ignoreCollider=-1) const;
    float ceilingHeightAt(float x, float z, float radius, float y, int ignoreCollider=-1) const;
    bool hasHeadroom(float x, float z, float radius, float feetY, float height, float stepH, int ignoreCollider=-1) const;
    void settleOnGround(Vec3& p, float radius, float dt) const;
    bool rayWorldBrute(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const;
    bool rayWorldGrid(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal, bool anyHit, unsigned char skip = CF_NO_BULLET) const;   // skip: ColFlag bits a collider must NOT have to count
    bool updateTraversal(float dt, float iz, bool crouch, bool jumpPressed);   // traversal.cpp: ladders, kill volumes, water (true = on a ladder this frame)
    int runTraversalTests();          // traversal.cpp: --traversaltest
    void runCollisionTests();
    int runAllTests();                // alltests.cpp: --alltests runs every headless suite, returns #failed suites
    int runSettingsTests();           // settings_test.cpp: --settingstest (config file, key binding / sensitivity / auto reload routing)
    int runReloadTests();             // weapon_test.cpp: headless reload / ammo logic test (--reloadtest), returns #failures
    int runZombieTests();             // zombie_test.cpp: headless zombie mode test (--zombietest), returns #failures
    bool circleBlocked(float x, float z, float y, float radius, float height, float stepH, int ignoreCollider=-1) const;   // moveCircle's overlap test (nav edge validation)
    int surfaceKindAt(const Vec3& p) const;      // SurfKind (collision.h) of the surface at / under p
    int surfaceAt(const Vec3& hitPos) const;     // SND_IMPACT_* SoundId for a bullet hitting the world at hitPos
    int stepSoundAt(const Vec3& feet) const;     // SND_STEP_* SoundId for footsteps with feet at this point

    bool huntResultActive() const;
    void huntResultDraw();
    Vec3 cameraPos() const;
    Vec3 cameraForward(bool includeShake = true) const;
    Vec3 cameraRight() const;
    Vec3 cameraUp() const;
    float currentFov() const;

    void captureMouse(bool on);
    void clearGameplayInput();
    void toggleFullscreen();
    void reloadBaseMaterials();
    void graphicsSettingsReview(int frame);
    void updatePointLights();

    void render();
    void drawShadowCasters();
    void drawSky(const Vec3& fwd);
    void drawScene(const Mat4& vp, const Mat4& view, const Vec3& camPos);
    void drawEnemies(const Mat4& vp, bool shadowPass);
    void drawEnemyParts(Enemy& e, const std::function<void(const Mat4&, int)>& part);
    void drawViewmodel(const Mat4& proj);
    int viewHandSkin() const;
    void drawHUD(const Mat4& vp);
    // shared HUD widgets (hud_widgets.cpp)
    void hudScoreStrip(const hudw::ScoreStrip& s);
    void hudObjective(const hudw::Objective& o);
    void hudBanner(const hudw::Banner& b);
    void hudCard(const hudw::Card& c);
    void hudPrompt(const hudw::Prompt& p);
    void hudWaypoint(const Mat4& vp, const hudw::Waypoint& w);
    void drawModeHud(const ModeHud& m, const Mat4& vp);
    void hudNameplates(const Mat4& vp);
    void drawMenu();
    // --- menu.cpp: settings, menus, loading screen (menu / pause / settings share one row model)
    void menuBuildRows(std::vector<MenuRow>& rows);
    void menuDrawPage(bool pauseCtx);                 // pause list only; every other menu page is a uikit screen
    // menu_screens.cpp: front end and settings as uikit screens; mu.page names the page on top of the stack
    friend struct MenuScreen;
    std::shared_ptr<uikit::Stack> screens;
    void menuSync(bool pauseCtx);
    void menuScreensFrame(float dt, bool pauseCtx);
    void menuScreensDraw(bool pauseCtx);
    void menuOpenPicker(int page);                    // push a picker even when that page is already below
    void menuPicked(int returnPage);
    void menuBack();
    void menuSection(int section);                    // top navigation
    bool menuFocus(int rowId);                        // focus a control on the current screen
    bool menuQuickPick(unsigned roll, int& mode, int& map) const;
    bool menuNavigationInput();
    void menuNavigationDraw();
    std::string menuHelp(int id) const;
    int runMenuTests();
    void menuAdjust(int rowId, int dir);
    void menuActivate(int rowId);
    void menuSetRole(int role);
    void menuFrame(float dt, bool pauseCtx);
    void menuDraw(bool pauseCtx);
    void menuGo(int page);
    void applyAudioSettings();
    void applyVideoSettings();
    void showLoading(const char* what, float progress = 0, int pvpMode = -1);
    void drawCrosshair(float cx, float cy, float gap, float len, float lineA, float dotA);
    void drawFps();
    void drawPerfGraph();                 // gfx_perf.cpp: F3 frametime graph + per-pass GPU ms
    void benchInit(const std::string& cmd);   // gfx_perf.cpp: --bench [maps]
    bool benchTick(float dt);             // false = bench finished, quit
    void inputKey(int vk, bool down, bool repeat);
    bool actDown(int a) const {
        int k = g_set.key[a];
        if (keys[k]) return true;
        int alt = settingsAltKey(a);
        return alt && k == settingsDefaultKey(a) && keys[alt];
    }
    bool actPressed(int a) const {
        int k = g_set.key[a];
        if (pressed[k]) return true;
        int alt = settingsAltKey(a);
        return alt && k == settingsDefaultKey(a) && pressed[alt];
    }
    void drawMinimap();
    SentryRuntime sentryRuntime;
    void sentryDraw(const ModeSentry&,float clock);
    void sentryUpdate(float dt);
    int sentryRay(const Vec3& origin,const Vec3& direction,float maximum,float& hit) const;
    bool sentrySubmit(int target,int weapon,int kind,int pellet,int request,const Vec3& origin,const Vec3& direction);
    bool sentryShot(int owner,int epoch,int life,int request,int target,int weapon,int kind,int pellet,const Vec3& origin,const Vec3& direction);
    void sentryNetPump();
    bool sentryApply(int target,float damage,int attacker);
    bool sentryDeploy(int owner,int epoch,int life,int request,const Vec3& pos,float yaw);
    void sentryBlast(const Vec3& pos,float radius,float damage,int owner);
    squad::State squadState;
    void squadReset();
    void squadUpdate(float dt);
    void squadNetPump();
    bool squadInput(int sender,const std::string&);
    bool squadEnabled() const;
    bool squadFriendly(int id) const;
    int squadPingKind(const squad::Ping& ping) const;
    void squadDraw(const Mat4& vp);
    void squadMinimap(const struct PvpMapTransform& view);
    void drawCompass();
    // ---- gameplay HUD widgets and their data (hud_gameplay.cpp)
    void hudNoteShot(int key, bool player, const Vec3& pos);   // unsuppressed shot heard
    void hudUpdateBlips(float dt);
    bool hudBlipHostile(const HfxBlip& b) const;
    bool hudRadarHides(int playerId) const;                    // Ghost, or our radar is jammed by a counter-UAV
    std::vector<Vec3> hudSpottedEnemies();                     // enemies a UAV / drone shows right now
    bool hudUavRevealsEnemies() const;
    std::vector<HudEquip> hudEquipment() const;
    std::vector<HudStreak> hudStreaks() const;
    void hudDrawScoreBar();
    void hudDrawVitals();
    void hudDrawEquipment();
    void hudDrawStreaks();
    void hudDrawMedals();
    void hudDrawKilledBy();
    void hudDrawKillcam();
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
    WINDOWPLACEMENT windowedPlacement{};
    bool windowedPlacementValid = false;
    bool gfxVeryLowApplied = false;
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
    int lastWeapon = 0;               // Q: quick swap back to the gun used before the current one
    float sprintAge = 0;
    bool adsLatch = false, crouchLatch = false, sprintLatch = false;   // C12: toggle-mode latches (settings: adsToggle / crouchToggle / sprintToggle)
    ReviveState revive[REVIVE_SLOTS];   // C15: per net-player-id downed state (revive.h); filled by the net layer, TODO(net agent)
    Vec3 revivePos[REVIVE_SLOTS];
    ReviveNet reviveNet;                // revive.cpp: network side (host-authoritative downed state, replicated via RV lines)
    void reviveNetHost(float dt);       // host: detect downed players, tick remote holds, broadcast
    void reviveNetClient();             // client: apply RV lines
    void reviveLocalRevived(const Vec3& at);
    int reviveNearIdx() const;          // downed teammate in reach of the local player, or -1
    ReviveWire reviveWireOf(int i, bool revived) const;
    bool reviveBlocksRespawn() const;   // downed and still bleeding: no respawn click
    void reviveDrawPrompt(float W, float promptY, float ui);   // HUD prompt zone text (hook in enemy_types.cpp)
    bool zombieClimbThink(Enemy& e, float dt, const Vec3& tpos);     // zombie_ext.cpp: ladder route to an elevated target
    void zombieSpread(Enemy& e, float dt);                           // zombie_ext.cpp: gathered at a base point: do not stack
    void updateRevive(float dt);        // revive.cpp: hold F near a downed teammate
    bool findMantle(const Vec3& pos, float yaw, Vec3& to, float& top) const;   // collision.cpp (C2): mantle / vault target in front of the player
    int grenades = 3;                 // frag grenades (the original counter)
    // ---- plan 3 grenades / flash / smoke / bloom / queue / lunge state (see weapon_logic.h for the pure rules)
    int   flashGren = GRENADE_START_COUNT, smokeGren = GRENADE_START_COUNT;
    int   shockCharges = 0, empCharges = 0;       // new tactical charges (refilled per spawn)
    int   stimCharges = 0, ammoCrateCharges = 0;  // field upgrades: instant heal / deployed supply
    float stimT = 0;                              // combat stim surge seconds left
    float ammoCrateT = 0, ammoCrateAcc = 0;       // deployed crate lifetime and refill cadence
    Vec3  ammoCratePos;
    int   grenadeType = 0;            // selected GrenadeType (Y cycles)
    // Runs with no class (tests, captures) carry 3 gadgets as indices into the mode's pool; a class uses equipmentType().
    int   gadgetKit[3] = {0, 1, 2};
    bool  gadgetPickOpen = false;     // never set since the death-screen picker was retired; free for the change-class modal
    int   gadgetPoolSize() const;
    int   gadgetPoolSlot(int i) const;
    bool  cooking = false;            // G held: the pin is out
    float cookT = 0;                  // seconds cooked so far
    // ---- throwing knives (throwing_knife.cpp): ACT_THROWKNIFE holds to aim, releases to throw; a direct hit kills outright
    int   knives = KNIFE_START_COUNT;                // carried blades
    bool  knifeAiming = false;                       // key held, blade raised, arc preview shown
    float knifeThrowT = 0;                           // > 0 while the throw animation plays (throwTimer mirrors it so the hands count as busy)
    bool  knifeReleased = false;                     // the blade of the current throw has already left the hand
    float knifeRegenT = 0, knifeHitFlash = 0, knifeAimT = 0;
    bool  knifeHitKill = false, knifeKeyPrev = false;
    std::vector<ThrowKnife> knifeList;               // blades in flight / lying in the world
    bool  knivesAvailable() const;                   // false in Hunt / Evolution and while a gadget owns the hands
    bool  knifeModeOn() const { return pvpm.active && pvpm.mode == PVP_KNIVES; }   // the throwing-knife duel: no firearms at all
    bool  knifeBusy() const { return knifeAiming || knifeThrowT > 0; }
    void  knifeRefill();                             // new life / run: full inventory, nothing in flight
    void  updateKnifeInput(float dt);                // aim / throw state machine (called from updateWeapons)
    void  knifeSpawn();                              // the blade leaves the hand
    void  updateKnives(float dt);                    // flight, hit detection, landing, pickup, duel regen
    bool  knifeHitTargets(ThrowKnife& k, const Vec3& a, const Vec3& b);   // true when the blade was spent on a target
    void  knifeBotThrow(int botId, const Vec3& from, int targetId, float aimError);   // offline knife-duel bots (pvp_bots.cpp)
    void  knifeLand(ThrowKnife& k, const Vec3& at, const Vec3& normal, bool floor);
    void  knifeImpactFx(const Vec3& at, const Vec3& normal, bool flesh, bool head);
    float knifeAimDistance();                  // distance from the eye to whatever is under the crosshair (world / enemy / player)
    int   knifeArc(Vec3* out, int maxPts, bool* onTarget = nullptr);     // predicted flight right now (arc preview)
    void  knifeThrowInit(Vec3& pos, Vec3& vel);
    void  drawKnives();                              // world pass (in flight, stuck, dropped, remote)
    void  hudKnifeDraw(const Mat4& vp);              // arc preview + reticle + counter
    void  knifeNetSend(const ThrowKnife& k);         // LAN PvP: tell the other players about a thrown blade (visual only)
    void  knifeNetReceive(const char* line, int sender = 0);   // "PX owner ..." from the host (sender 0) or a client's "MI K ..." at the host (sender = its id)
    Mesh  knifeMesh;
    std::vector<SmokeVol> smokes;
    float flashBlind = 0, flashBlindTotal = 0;     // player white-out seconds left / at start
    float bloom = 0;                  // B7 hip spread bloom (radians), added to the hip spread, scaled away by ADS
    int   hitVariant = 0;             // B20 anti-repeat slot
    ActionQueue actQueue;             // B6
    float lungeT = 0, lungeLeft = 0;  // B21 lunge: time left, metres still to travel
    Vec3  lungeDir;
    float adsT = 0;
    bool aiming = false;
    float vmKick = 0, vmSwayX = 0, vmSwayY = 0, vmFlash = 0;
    float throwTimer = 0, meleeTimer = 0;
    float meleeDur = 0.5f;   // current swing length (katana chain swings are faster than a cold swing)
    int   meleeStage = 0;    // 0 diagonal slash, 1 back-slash, 2 overhead finisher, 3 quick knife, 4 dropkick
    int   katanaChain = 0;   // landed hits in the current chain (0 -> slash, 1 -> back-slash, 2 -> finisher)
    float katanaChainT = 0;  // combo window; the chain resets when it reaches 0
    int   wheelQueue = 0;    // mouse-wheel notches waiting to be applied (WndProc -> updateWeapons)
    bool meleeStruck = false;
    float scopeFade = 0;     // 0..1 optic overlay fade (lags adsT for a smooth scope-in)
    // ---- weapon overhaul (plan 1.2 / 1.5 / 1.6): recoil pattern, sprint-out delay, quick menu, arsenal thumbnails
    int presentationShots=0; // actual shots, including launchers; separate from hitscan accuracy
    int   recoilShot = 0;                 // shot index inside the current burst (recoil pattern step)
    float recoilIdleT = 0;                // seconds since the last shot; the pattern restarts after RECOIL_RESET_T
    float sprintOutT = 0, fireBufT = 0;   // sprint-to-fire delay left / buffered semi-auto click
    float lowAmmoPulse = 0;               // HUD low-ammo pulse phase
    bool  wpnMenuOpen = false, wpnMenuSticky = false;   // X quick menu: open / stays open after a tap
    int   wpnMenuSel = 0, wpnMenuCategory = -1;
    std::vector<int> quickWeaponList() const;
    float wpnMenuHold = 0, wpnSlotFlash = 0;
    Texture signatureArt[SIGNATURE_COUNT];
    bool signatureArtTried[SIGNATURE_COUNT] = {};
    GLuint texWeaponIcon = 0;             // baked thumbnail atlas (menu.cpp bakeWeaponIcons)
    float weaponIconUV[WEAPON_COUNT][4] = {};
    bool  weaponIconsTried = false;
    void  bakeWeaponIcons();              // menu.cpp: CPU-rendered 10-icon atlas (no FBO needed)
    void  drawWeaponPanel(float x, float y, float w, float h, int sel, int equipped, float alpha, bool compact);
    void  drawWeaponMenu();               // in-match quick menu (game_render.cpp -> drawHUD)
    void  updateWeaponMenu(float dt);     // updateWeapons helper
    void  arsenalFrame(float dt);         // main-menu ARSENAL page
    void  arsenalDraw();
public:
    armory::UiState armoryUi;
    ArmoryPreview armoryPreview;
    int armoryMelee = 0;
    bool deathLoadoutOpen = false;
    // loadout.cpp: per-mode policy, the carry rule and the one path that issues a class (applyLoadout)
    loadout::Carry carry;
    armory::Loadout liveLoadout;                 // class issued at the last spawn / grace swap
    loadout::LoadoutPolicy loadoutPolicyNow() const;
    loadout::LoadoutPolicy loadoutPolicyFor(int player) const;
    // game_net.cpp: the descriptor request / accept path (spawn and grace swaps)
    bool loadoutNetHave = false, loadoutNetDirty = false, loadoutNetGrace = false, loadoutNetSentGrace = false;
    unsigned loadoutNetReq = 0, loadoutNetAnswered = 0;
    int loadoutNetLife = 0, loadoutNetEpoch = 0;
    float loadoutNetRetry = 0;
    std::string loadoutNetSent;
    void loadoutNetPump();
    bool loadoutNetAccept(int sender, int epoch, int life, unsigned req, bool grace, int operatorId, const std::string& token);
    bool loadoutCarryActive() const;
    bool loadoutCarries(int weapon) const;
    std::vector<int> loadoutWeapons() const;
    int  loadoutKeyWeapon(int key) const;
    void loadoutGrant(int weapon);
    void loadoutIssue(const armory::Loadout* selected, bool graceSwap);
    bool loadoutApply(const armory::Loadout& selected, bool graceSwap);
    bool armoryVisible() const;
    void armoryOpen(int returnPage = 0);
    void armoryBack();
    void armoryFocusLost();
    void armoryClose();
    bool postLoadoutsAvailable() const;   // the results screen offers LOADOUTS (armory_ui.cpp)
    void postLoadoutsDrop();              // forget the editor when the results screen goes away
    loadout::LoadoutPolicy classEditorPolicy(int returnPage) const;
    friend struct ClassUiAccess;           // armory_ui.cpp: weapon icons and preview
    uikit::Stack classStack;               // Loadouts / picker / Gunsmith pages
    armory::ClassContext classCtx;
    // Change Class anytime (class_flow.cpp)
    float classGraceT = 0, classGraceHealth = 0;
    void classGraceStart();
    void classGraceTick(float dt);
    bool classGraceOpen() const { return classGraceT > 0; }
    void classChanged();
    bool classHotkey();
    void classEditorDrop();
    std::vector<uikit::Control> classRowControls() const;
    void classPick(int id);
    std::string classPrompt() const, deathPrompt() const;   // death-screen hints with the current binding
    void classRowInput();
    void classRowDraw();
    // in-game first-run / crash notice
    uikit::Stack welcome;
    void welcomeOpen(const struct FirstRunNotice& notice);
    bool welcomeFrame(float dt);
    bool welcomeDraw();
    friend struct ProgGameAccess;          // prog_game.cpp
    // profile / progression / cosmetics / spectate / killcam (prog_game.cpp, camo_gen.cpp)
    prog::Runtime prt;
    void  progInit(bool readOnly = false);     // load profile.dat (readOnly: tests / screenshots never write it), announce level / title to the lobby
    void  progSpawnApply();                    // deploy / respawn: issue the selected class (zombie mode: secondary first)
    void  progKill(bool head, bool pvp, int weapon = -1); // Optional firing identity for delayed damage.
    void  progWaveClear();
    void  progObjective();
    void  progDeath();
    void  progMatchBegin();                  // pvpStart: baseline for the post-match report
    void  progTick(float dt);                  // periodic save, level-up toast, wave-clear detection, ident sync
    void  progDeadUpdate(float dt);            // dead in a LAN game: killcam, then spectate / free cam (sets prt.camOn)
    void  progHostKillcam(float dt);           // host: record every player's recent view
    void  progKillcamOnKill(int killer, int victim);   // host: send the killcam to the victim
    void  progOverlayDraw();                   // toasts, spectate + killcam banners (HUD zones)
    GLuint progCamoTexture(int weapon);        // 0 = no camo selected for this weapon
private:
    // LAN lobby browser (lobby.cpp): the JOIN page, and the host-side info advertised to it
    LobbyBrowser lobby;
    std::string lobbyName, lobbySel, lobbyAddr;     // host: player-chosen lobby name (empty = "<NAME>'S GAME"); join page: selected host key, typed IP
    bool lobbyPwOpen = false;                       // password prompt for a locked host
    std::string lobbyPwText, lobbyPwIp;
    int lobbyPwPort = 25900, lobbyModeFilter = -1;
    bool lobbyHideFull = false;
    void  lobbyOpen();
    void  lobbyJoin(const std::string& ip, int port);
    double lobbyNextAdvertise=0;
    void  lobbyHostSync(bool force=false);
    void  cycleOptic();                   // B
    void  toggleSuppressor();             // N
    void  toggleGrip();                   // H
    void  buildAttachmentMeshes();        // viewmodel.cpp
    void  drawAttachments(const Mat4& model);
    int   opticNow() const;               // effective optic of the current gun

    int wave = 0, toSpawn = 0, score = 0, kills = 0, headshots = 0;
    pve::State pveBalance;
    RunProgress runProgress;
    bool runCheckpointSafe() const;
    bool runCheckpointSave(const std::string& path="");
    bool runCheckpointLoad(const std::string& path="");
    bool runCheckpointAvailable();
    void runProgressTick(float dt);
    void runRecapClear();
    void runRecapStart();
    PlayerRecovery playerRecovery;
    friend struct RecoveryRules;
    void playerRecoveryUpdate(float dt);
    void playerRecoveryNetPump();
    bool playerRecoveryTry(int id,Vec3& pos,float height);
    bool pveAdaptiveOn() const;
    void pveWaveStart();
    void pveUpdate(float dt);
    void pveNetPump();
    float pveHealthMul(bool boss=false) const;
    float pveDamageMul() const;
    float spawnTimer = 0, bannerTimer = 0, waveClearTimer = 0;
    bool waveClear = false;
    int zombieEvent=0, zombieEventWave=0, zombieRewardWave=0;
    float zombieEventProgress=0, zombieEventTime=0;
    Vec3 zombieEventPos;
    WaveSupportState waveSupport;
    tactics::State coopTactics;
    GauntletState gauntlet;
    void gauntletInitialize();
    void gauntletUpdate(float dt);

    int gameMode = MODE_SURVIVAL;
    int difficulty = DIFF_REGULAR;
    int mapIndex = MAP_STREET;
    bool hostilesEnabled = true;
    int menuRow = 0;
    MenuUi mu;                  // menu / settings UI state (menu.cpp)
    int killGoal = 30;
    bool matchWon = false, matchOver = false;
    float supplyTimer = 12.0f;
    float difficultyHealth = 1.0f, difficultyDamage = 1.0f, difficultySpread = 1.0f;
    float difficultyGun = 1.0f, difficultyTierPace = 1.0f;   // gun damage multiplier and score-tier threshold multiplier per difficulty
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
    std::vector<PendingZombie> pendingSpawns;   // zombie spawns requested from inside enemies loops (never push_back while iterating)
    std::vector<Casing> casings;
    std::vector<DropMag> droppedMags;
    ViewmodelState vm;
    std::vector<Grenade> grenadesList;
    std::vector<Pickup> pickups;
    std::vector<DamageInd> dmgInds;
    std::vector<FeedEntry> feeds;
    HudFx hfx;                         // combat feedback state (hud_fx.h)
    std::vector<LightFx> lightFx;
    std::vector<Lamp> lamps;

    Shader sceneShader, shadowShader, vmShader, skyShader;
    Shader sceneVar[4];                       // scene shader variants (render.cpp sceneSelect): [0] level full, [1] level lite, [2] actor full, [3] actor lite
    int sceneVarCur = 2;                      // index currently checked out into sceneShader
    void sceneSelect(int v);
    void sceneUploadFrame();                  // per-frame uniforms of the scene shader, re-sent when the variant changes
    struct SceneFrame { Mat4 vp; Vec3 camPos; int pc = 0; } sceneFrame;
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
    Mesh vmHandKR, vmHandKRSleeve;             // katana right hand (guard side)
    Mesh vmHandSleeve, vmExtra[WEAPON_COUNT];   // left hand sleeve; per-weapon moving part (mag / slide / barrels / bolt)
    Mesh vmSignatureGlass[SIGNATURE_COUNT], vmBastionCover;
    Mesh vmM4Glass;                          // transparent ocular on the gun-mounted 3x optic
    Mesh vmKnife[VMM_COUNT];                   // commando knife + baked right fist (V melee animation)
    Mesh faceMeshes[FACE_COUNT];
    Texture faceSheet;
    bool faceSheetOk = false;

    std::vector<AABB> colliders;
    std::vector<Ramp> ramps;          // sloped wedges, see collision.h
    Traversal trav;                   // ladders / kill volumes / water planes (traversal.h)
    CollisionGrid colGrid;
    bool colTest = false;             // --coltest
    NavGrid nav;
    WorldBounds bounds;                 // playfield extents (default +-36 m); level builders call setMapBounds() to enlarge
    int shadowBaseSize = 0;           // quality-chosen shadow map size; updateShadowVP scales it up for big maps
    float shadowSpanM = 116.0f;
    float shadowTexelCm = 0;          // shadow texel size in cm at the current fit (diagnostics)
    void setMapBounds(float minX, float maxX, float minZ, float maxZ);   // nav/clamp/minimap/shadow follow (game_level.cpp)
    void setPlayableBounds(float minX, float minZ, float maxX, float maxZ) { setMapBounds(minX - 1.0f, maxX + 1.0f, minZ - 1.0f, maxZ + 1.0f); }   // MapDef.bounds (walkable area; walls sit 1 m outside)
    void updateShadowVP();
    void fitShadowToCamera(const Vec3& cam, const Vec3& fwd);   // per-frame camera-fit sun shadow box (texel snapped); game_render.cpp
    float shadowFitSpan = 116.0f;      // world metres across the shadow map as the shader sees it
    bool shadowFitOn = false;          // true while shadowVP is the camera-fit box (shader softens its edge)
    float shadowFitRadius = 48.0f;     // half extent of the camera-fit box (per quality tier)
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
    // ---- per-map lighting set by applyMapSettings (game_level.cpp); the day maps keep the defaults
    Mesh glowMesh;                      // additive unlit geometry: light pools, beams, cones (LevelKit::glow*), drawn after the level
    float skyNight = 0;                 // 1 = night sky shader variant (stars + moon at sunDir)
    bool noSun = false;                 // indoor map: no directional light, shadow pass and shadow lookups are skipped
    int pointLimit = 0;                 // how many of the 12 point lights are uploaded to the scene shader (0 = none: day maps)
    float vmLightScale = 1.0f;          // viewmodel lighting multiplier (dark maps dim the gun)
    bool flashOn = false;               // flashlight toggled on (key F)
    float flashLevel = 0;               // smoothed 0..1 flashlight intensity
    float lampRadius = 9.0f;            // reach of a lamp point light (metres)
    float lampGain = 1.0f;              // brightness multiplier of lamp point lights
    std::vector<MapPickup> mapPickups;  // initial pickups of the night / indoor maps (deploy() spawns them after resetGame)
    float muzzleLightT = 0;
    Vec3 muzzleLightPos,muzzleLightColor={1.f,.62f,.22f};
    float muzzleLightGain = 1.0f, muzzleLightRadius = 7.0f;   // per-weapon flash light (suppressed = dim, shotgun = big)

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
    // enemy specials (enemy_types.cpp)
    float bossHp = 0, bossMaxHp = 0;          // current boss health (0 = no boss alive); HUD may read these
    std::string bossName;
    bool bossPending = false;                 // a boss wave is waiting for its boss to spawn
    int bossDeadWave = 0;
    int bossSpawns = 0;                       // bosses spawned this run: each new boss is 25% stronger in every power than the last
    std::vector<EnemyProj> eProjs;
    std::vector<AcidPool> acidPools;
    std::vector<PowerupDrop> powerupDrops;
    std::vector<ActivePowerup> activePowerups;
    int nextDropId = 1, nextProjId = 1;       // LAN ids (drops 1..255, projectiles wrap at 60000)
    float puSendT = 0, puDropT = 0, projSendT = 0;
    bool explodeHurtEnemies = true;           // explode() skips enemies when false (boss rockets)
    float acidTickT = 0.0f;                   // shared acid pool damage tick (reset when the player is in no pool)
    bool explodeHurtPlayer = true;            // explode() skips the player's self damage when false (volatile blast)
    int explodeWeapon=-1;
    bool explodeIsLauncher = false;           // kill feed label: true only for the M320 detonation (radius test replaced)
    int dbgEnemyType = -1;                    // MW4_ETYPE=n forces the soldier type of every spawn (testing)
    int scoreAtHit = 0;                       // score before the current damageEnemy call (double points awards the difference again)
    bool gunsUpgraded = false;                // wave modes: true once the first 5000-score gun upgrade is reached (gold guns)
    float spawnShield = 0.0f;                 // seconds of spawn immunity left (5 s after every spawn / respawn): damagePlayer ignores hits
    int gunUpgradeTier = 0;                   // wave modes: how many score tiers this run has passed (zbal::tierScore, each +5 % damage)
    int dbgMixWave = 0;                       // MW4_ETYPE=mix: use the wave-12 type mix in --aidebug

    Vec3 spawnPoints[9] = {
        {-26, 0, -25}, {26, 0, -25}, {-30, 0, 5}, {30, 0, 3},
        {0, 0, -31}, {-24, 0, 21}, {24, 0, 23}, {-15, 0, -31}, {15, 0, -31}
    };
};
