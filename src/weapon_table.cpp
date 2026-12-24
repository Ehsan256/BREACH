// Names and stats of every gun, in ID order. Kept out of game.h so that balancing recompiles one file.
// constexpr: the table is ready before any other global is initialised.
#include "game.h"

extern constexpr const char* WEAPON_SHORT[] = { "M4A1", "M134", "M24", "KATANA", "SPAS", "M320", "MP7", "AK47", "DEAGLE", "SPECTRE", "BASTION", "THUNDER", "SANDSTORM", "M1 GARAND", "THOMPSON", "KAR98K", "MP40", "RPG-7", "KESTREL", "TRIDENT", "ATLAS", "FRONTIER", "COACH", "MARSHAL", "AR-01 VANGUARD", "AR-02 MORROW", "AR-03 BASTION", "AR-04 KESTREL", "AR-05 SABLE", "AR-06 REDWOOD", "AR-07 NOMAD", "AR-08 HALCYON", "AR-09 CINDER", "AR-10 AEGIS", "SMG-01 PIPER", "SMG-02 MANTIS", "SMG-03 SWITCHBACK", "SMG-04 VESPER", "SMG-05 ROOK", "SMG-06 LUMEN", "SMG-07 BADGER", "SMG-08 WISP", "SG-01 MASTIFF", "SG-02 BREACH", "SG-03 RIPTIDE", "SG-04 IRONCLAD", "SG-05 UNDERTOW", "SG-06 THUNDERHEAD", "SR-01 LONGVIEW", "SR-02 GLACIER", "SR-03 MONARCH", "SR-04 NIGHTJAR", "SR-05 PEREGRINE", "SR-06 COLOSSUS", "LMG-01 ATLAS", "LMG-02 GOLIATH", "LMG-03 DRUMLINE", "LMG-04 FORGE", "LMG-05 TEMPEST", "LMG-06 BULWARK", "RV-01 OUTLAW", "RV-03 KINGSNAKE", "RV-04 PILGRIM", "SP-01 JAVELIN", "SP-02 CYCLONE", "SP-03 QUAKE", "SP-04 ASTERION", "AR-11 HARRIER", "BR-12 IRONWOLF", "BP-13 NIGHTFALL", "CAR-14 SIDEWINDER", "AR-15 LANCER", "SM-09 FIREFLY", "SM-10 RICOCHET", "PDW-11 HORNET", "SM-12 WHIRLWIND", "SG-07 DOORBREAKER", "SG-08 JACKHAMMER", "SG-09 SAWBUCK", "DMR-07 SENTINEL", "SR-08 WHITEOUT", "SR-09 BLACKFIN", "LM-07 CITADEL", "LM-08 CHAINSAW", "LM-09 LONGHORN", "SP-05 MANTICORE", "SP-06 FUSEBOX", "FLINT-KNOCK", "VIPER 9", "TRIAD", "HELION", "SKIPJACK" };

extern constexpr WeaponDef WEAPONS[] = {
    { "M4A1 CARBINE", 30, 120, 240, 30.0f, 720.0f, true, deg2rad(1.85f), deg2rad(0.16f), 1.90f, 1.00f, 240.0f, 58.0f, 0, 1, 1, 0.0f, 120.0f, 0.65f, 2.0f, 0.70f },
    { "M134 MINIGUN", 150, 300, 600, 18.0f, 1200.0f, true, deg2rad(3.60f), deg2rad(1.10f), 3.90f, 0.50f, 180.0f, 52.0f, 0, 1, 0, 40.0f, 140.0f, 0.65f, 1.6f, 0.70f },
    { "M24 SNIPER", 5, 10, 20, 115.0f, 60.0f, false, deg2rad(3.20f), deg2rad(0.02f), 2.70f, 2.40f, 400.0f, 22.0f, 0, 1, 2, 120.0f, 450.0f, 0.80f, 2.4f, 0.90f },
    { "KATANA",        0,   0,   0,   0.0f, 90.0f, false, 0.0f, 0.0f, 0.01f, 0.0f, 2.90f, 70.0f, 1, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // Nine pellets: 324 for a full close-range pattern in PvE; versus players see versusDamageMul().
    { "SPAS-12", 6, 18, 36, 36.0f, 70.0f, false, deg2rad(6.80f), deg2rad(4.30f), 2.46f, 2.60f, 30.0f, 60.0f, 0, 9, 0, 8.0f, 18.0f, 0.10f, 1.4f, 0.80f },
    // 40mm launcher: no direct damage, the projectile itself detonates
    { "M320 LAUNCHER", 4, 16, 32, 0.0f, 40.0f, false, deg2rad(1.20f), deg2rad(0.55f), 1.9975f, 2.30f, 320.0f, 52.0f, 2, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // 4.6mm PDW: light bullets, very fast, tight hip spread, small recoil, red dot
    { "MP7 SMG", 40, 120, 240, 21.0f, 900.0f, true, deg2rad(1.30f), deg2rad(0.28f), 1.65f, 0.38f, 150.0f, 64.0f, 0, 1, 1, 15.0f, 50.0f, 0.55f, 1.8f, 0.75f },
    // 7.62x39: heavy hitter, heavy climb, irons
    { "AK-47", 30, 90, 210, 37.0f, 600.0f, true, deg2rad(2.30f), deg2rad(0.26f), 1.95f, 1.45f, 230.0f, 62.0f, 0, 1, 0, 0.0f, 100.0f, 0.70f, 2.0f, 0.72f },
    // .50 AE hand cannon: semi-auto, strong kick, quick to raise
    { "DEAGLE .50", 7, 21, 42, 98.0f, 180.0f, false, deg2rad(2.10f), deg2rad(0.12f), 1.60f, 2.15f, 170.0f, 64.0f, 0, 1, 0, 18.0f, 75.0f, 0.60f, 2.0f, 0.75f },
    // Operator signature weapons: exceptional output, with distinct ammunition and handling costs.
    { "SPECTRE .300", 35, 72, 144, 40.0f, 650.0f, true, deg2rad(1.30f), deg2rad(0.10f), 2.05f, 0.90f, 280.0f, 58.0f, 0, 1, 1, 90.0f, 220.0f, 0.80f, 2.1f, 0.85f },
    { "BASTION 7.62", 90, 192, 288, 32.0f, 750.0f, true, deg2rad(3.00f), deg2rad(0.32f), 3.40f, 1.60f, 320.0f, 58.0f, 0, 1, 1, 140.0f, 280.0f, 0.85f, 1.8f, 0.90f },
    { "THUNDER-12", 12, 24, 48, 13.0f, 180.0f, true, deg2rad(5.20f), deg2rad(3.20f), 2.05f, 2.30f, 45.0f, 60.0f, 0, 10, 1, 12.0f, 32.0f, 0.18f, 1.4f, 0.90f },
    { "SANDSTORM .50", 5, 5, 10, 180.0f, 45.0f, false, deg2rad(4.20f), deg2rad(0.015f), 2.80f, 3.20f, 600.0f, 18.0f, 0, 1, 2, 200.0f, 600.0f, 0.85f, 2.5f, 1.00f },
    // WWII-only faction arsenals. IDs are appended to preserve existing saves / wire IDs.
    { "M1 GARAND", 8, 48, 80, 48, 380, false, deg2rad(2.3f), deg2rad(.13f), 2.20f, 1.6f, 280, 58, 0, 1, 0, 60, 180, .75f, 2.2f, .78f },
    { "M1A1 THOMPSON", 30, 120, 180, 28, 650, true, deg2rad(2.0f), deg2rad(.32f), 1.60f, .75f, 150, 62, 0, 1, 0, 18, 65, .55f, 1.8f, .75f },
    { "KAR98K", 5, 30, 50, 104, 55, false, deg2rad(3.1f), deg2rad(.06f), 2.70f, 2.2f, 320, 54, 0, 1, 0, 100, 260, .85f, 2, .75f },
    { "MP40", 32, 128, 192, 34, 500, true, deg2rad(1.9f), deg2rad(.28f), 1.55f, .65f, 160, 62, 0, 1, 0, 20, 70, .55f, 1.8f, .75f },
    // RPG-7 (rpg.h / rpg.cpp, tuned in rpg.cfg): one rocket in the tube, no direct bullet damage, the rocket itself detonates.
    // reloadTime / max ammo shown here are the shipped defaults; armory::resolve() and upgMaxReserve() read the live rpg.cfg values.
    { "RPG-7", 1, 4, 4, 0.0f, 40.0f, false, deg2rad(0.90f), deg2rad(0.30f), 2.60f, 3.20f, 320.0f, 50.0f, 2, 1, 0, 0.0f, 1.0f, 1.00f, 1.0f, 1.0f },
    // Evolution's expanded arsenal: distinct actions and silhouettes, shared
    // definitions for local, bot and host-authoritative multiplayer combat.
    { "KESTREL .45", 30, 90, 180, 22, 1100, true, deg2rad(1.55f), deg2rad(.28f), 1.70f, .42f, 150, 62, 0, 1, 0, 18, 65, .52f, 1.8f, .75f },
    { "TRIDENT 5.56", 30, 90, 180, 33, 900, true, deg2rad(2.0f), deg2rad(.13f), 2.05f, .78f, 260, 58, 0, 1, 0, 45, 150, .72f, 2.0f, .78f },
    { "ATLAS 7.62", 20, 60, 120, 46, 450, true, deg2rad(2.5f), deg2rad(.18f), 2.00f, 1.55f, 300, 56, 0, 1, 0, 65, 220, .78f, 2.0f, .80f },
    { "FRONTIER .45-70", 6, 24, 48, 88, 130, false, deg2rad(2.8f), deg2rad(.10f), 2.46f, 2.10f, 280, 55, 0, 1, 0, 75, 230, .78f, 2.2f, .85f },
    { "COACH 12", 2, 16, 32, 12, 150, false, deg2rad(7.5f), deg2rad(5.4f), 2.20f, 3.00f, 28, 62, 0, 10, 0, 6, 20, .10f, 1.4f, .80f },
    { "MARSHAL .357", 6, 24, 48, 88, 200, false, deg2rad(2.1f), deg2rad(.17f), 2.25f, 1.80f, 190, 62, 0, 1, 0, 30, 110, .75f, 2.0f, .80f },
    { "AR-01 VANGUARD", 30, 120, 240, 30, 720, true, deg2rad(1.85f), deg2rad(.16f), 1.92f, 1.02f, 240, 58, 0, 1, 1, 35, 125, .66f, 2.0f, .72f },
    { "AR-02 MORROW", 28, 112, 224, 28, 790, true, deg2rad(1.65f), deg2rad(.14f), 1.80f, .83f, 235, 60, 0, 1, 0, 30, 115, .64f, 2.0f, .72f },
    { "AR-03 BASTION", 25, 100, 200, 36, 600, true, deg2rad(2.15f), deg2rad(.19f), 2.00f, 1.33f, 270, 57, 0, 1, 1, 45, 155, .72f, 2.0f, .75f },
    { "AR-04 KESTREL", 30, 120, 240, 30, 760, true, deg2rad(1.90f), deg2rad(.17f), 1.95f, 1.08f, 235, 59, 0, 1, 1, 30, 120, .65f, 2.0f, .72f },
    { "AR-05 SABLE", 32, 128, 256, 28, 810, true, deg2rad(1.80f), deg2rad(.15f), 1.95f, .92f, 240, 59, 0, 1, 1, 35, 125, .64f, 2.0f, .72f },
    { "AR-06 REDWOOD", 30, 120, 240, 35, 620, true, deg2rad(2.30f), deg2rad(.13f), 2.00f, 1.19f, 265, 60, 0, 1, 1, 40, 140, .68f, 2.0f, .74f },
    { "AR-07 NOMAD", 30, 120, 240, 32, 730, true, deg2rad(1.90f), deg2rad(.15f), 1.95f, 1.04f, 250, 59, 0, 1, 1, 35, 130, .66f, 2.0f, .72f },
    { "AR-08 HALCYON", 20, 80, 160, 38, 590, false, deg2rad(2.20f), deg2rad(.08f), 1.98f, 1.23f, 300, 56, 0, 1, 1, 50, 175, .73f, 2.0f, .76f },
    { "AR-09 CINDER", 25, 100, 200, 29, 830, true, deg2rad(2.20f), deg2rad(.18f), 1.80f, 1.05f, 205, 62, 0, 1, 1, 25, 100, .61f, 2.0f, .70f },
    { "AR-10 AEGIS", 30, 120, 240, 31, 740, true, deg2rad(1.75f), deg2rad(.12f), 1.95f, .99f, 255, 59, 0, 1, 1, 35, 135, .67f, 2.0f, .72f },
    { "SMG-01 PIPER", 32, 128, 256, 22, 850, true, deg2rad(1.55f), deg2rad(.29f), 1.62f, .45f, 145, 65, 0, 1, 1, 15, 52, .49f, 1.8f, .73f },
    { "SMG-02 MANTIS", 30, 120, 240, 24, 790, true, deg2rad(1.70f), deg2rad(.24f), 1.68f, .55f, 165, 63, 0, 1, 1, 18, 60, .53f, 1.8f, .74f },
    { "SMG-03 SWITCHBACK", 42, 126, 252, 20, 940, true, deg2rad(1.65f), deg2rad(.31f), 1.74f, .41f, 140, 64, 0, 1, 1, 13, 47, .47f, 1.8f, .72f },
    { "SMG-04 VESPER", 28, 112, 224, 23, 820, true, deg2rad(1.40f), deg2rad(.21f), 1.62f, .48f, 155, 64, 0, 1, 1, 17, 57, .52f, 1.8f, .74f },
    { "SMG-05 ROOK", 30, 120, 240, 29, 620, true, deg2rad(1.95f), deg2rad(.25f), 1.72f, .76f, 180, 61, 0, 1, 1, 20, 70, .56f, 1.9f, .76f },
    { "SMG-06 LUMEN", 24, 120, 240, 26, 700, true, deg2rad(1.45f), deg2rad(.23f), 1.55f, .44f, 155, 65, 0, 1, 0, 17, 58, .51f, 1.8f, .73f },
    { "SMG-07 BADGER", 36, 108, 216, 24, 790, true, deg2rad(1.85f), deg2rad(.27f), 1.72f, .66f, 165, 62, 0, 1, 1, 18, 62, .54f, 1.8f, .75f },
    { "SMG-08 WISP", 20, 120, 240, 21, 960, true, deg2rad(1.50f), deg2rad(.30f), 1.45f, .39f, 130, 66, 0, 1, 1, 12, 43, .46f, 1.8f, .72f },
    { "SG-01 MASTIFF", 6, 24, 48, 18, 80, false, deg2rad(6.2f), deg2rad(4.0f), 2.46f, 2.60f, 38, 60, 0, 9, 0, 8, 25, .14f, 1.4f, .80f },
    { "SG-02 BREACH", 5, 25, 50, 16, 100, false, deg2rad(7.0f), deg2rad(4.8f), 2.10f, 2.40f, 32, 62, 0, 9, 0, 6, 21, .12f, 1.4f, .80f },
    { "SG-03 RIPTIDE", 8, 32, 64, 15, 210, false, deg2rad(7.1f), deg2rad(4.6f), 3.18f, 1.95f, 31, 63, 0, 8, 0, 6, 20, .12f, 1.4f, .80f },
    { "SG-04 IRONCLAD", 8, 32, 64, 15, 180, false, deg2rad(6.4f), deg2rad(4.2f), 2.05f, 2.20f, 36, 60, 0, 9, 0, 7, 24, .14f, 1.4f, .80f },
    { "SG-05 UNDERTOW", 7, 28, 56, 16, 95, false, deg2rad(5.8f), deg2rad(3.7f), 2.82f, 2.25f, 42, 60, 0, 9, 0, 9, 28, .15f, 1.4f, .80f },
    { "SG-06 THUNDERHEAD", 5, 25, 50, 19, 70, false, deg2rad(6.3f), deg2rad(4.1f), 2.10f, 3.10f, 40, 59, 0, 10, 0, 8, 27, .14f, 1.4f, .80f },
    { "SR-01 LONGVIEW", 5, 25, 50, 108, 48, false, deg2rad(3.6f), deg2rad(.045f), 2.60f, 3.0f, 620, 27, 0, 1, 1, 100, 450, .78f, 2.6f, .74f },
    { "SR-02 GLACIER", 8, 24, 48, 103, 55, false, deg2rad(3.8f), deg2rad(.040f), 2.80f, 2.9f, 680, 25, 0, 1, 1, 120, 480, .79f, 2.6f, .74f },
    { "SR-03 MONARCH", 5, 25, 50, 112, 45, false, deg2rad(3.5f), deg2rad(.042f), 2.65f, 3.1f, 650, 28, 0, 1, 1, 110, 460, .79f, 2.6f, .74f },
    { "SR-04 NIGHTJAR", 10, 30, 60, 76, 180, false, deg2rad(3.0f), deg2rad(.075f), 2.20f, 2.2f, 420, 34, 0, 1, 1, 80, 300, .71f, 2.3f, .74f },
    { "SR-05 PEREGRINE", 20, 60, 120, 61, 240, false, deg2rad(2.6f), deg2rad(.085f), 2.30f, 1.7f, 480, 36, 0, 1, 1, 70, 330, .70f, 2.3f, .74f },
    { "SR-06 COLOSSUS", 5, 10, 25, 155, 42, false, deg2rad(5.2f), deg2rad(.050f), 2.85f, 4.6f, 850, 22, 0, 1, 1, 160, 600, .84f, 2.5f, .72f },
    { "LMG-01 ATLAS", 90, 180, 360, 33, 680, true, deg2rad(2.55f), deg2rad(.24f), 2.90f, 1.35f, 300, 58, 0, 1, 1, 45, 170, .68f, 2.0f, .72f },
    { "LMG-02 GOLIATH", 120, 240, 480, 36, 560, true, deg2rad(3.20f), deg2rad(.32f), 3.30f, 1.70f, 330, 56, 0, 1, 1, 50, 190, .70f, 2.0f, .72f },
    { "LMG-03 DRUMLINE", 75, 225, 450, 29, 820, true, deg2rad(2.90f), deg2rad(.33f), 2.75f, 1.20f, 240, 61, 0, 1, 1, 35, 135, .65f, 2.0f, .72f },
    { "LMG-04 FORGE", 100, 200, 400, 35, 650, true, deg2rad(2.85f), deg2rad(.28f), 2.95f, 1.55f, 310, 57, 0, 1, 1, 50, 180, .69f, 2.0f, .72f },
    { "LMG-05 TEMPEST", 60, 180, 360, 30, 760, true, deg2rad(2.10f), deg2rad(.22f), 2.55f, 1.10f, 320, 60, 0, 1, 1, 45, 170, .67f, 2.0f, .72f },
    { "LMG-06 BULWARK", 150, 300, 600, 35, 600, true, deg2rad(3.00f), deg2rad(.30f), 3.45f, 1.65f, 300, 56, 0, 1, 1, 50, 180, .69f, 2.0f, .72f },
    { "RV-01 OUTLAW", 6, 36, 72, 68, 180, false, deg2rad(3.30f), deg2rad(.23f), 2.95f, 1.35f, 160, 62, 0, 1, 1, 20, 85, .65f, 2.0f, .72f },
    { "RV-03 KINGSNAKE", 6, 24, 48, 98, 135, false, deg2rad(4.20f), deg2rad(.20f), 2.45f, 2.30f, 230, 58, 0, 1, 1, 25, 110, .70f, 2.0f, .72f },
    { "RV-04 PILGRIM", 6, 36, 72, 64, 195, false, deg2rad(3.20f), deg2rad(.25f), 2.85f, 1.25f, 145, 64, 0, 1, 1, 18, 75, .63f, 2.0f, .72f },
    { "SP-01 JAVELIN", 1, 5, 10, 4800, 30, false, deg2rad(5.0f), deg2rad(.70f), 3.80f, 3.10f, 650, 58, 2, 1, 0, 50, 250, .70f, 1.0f, 1.0f },
    { "SP-02 CYCLONE", 160, 320, 640, 24, 1100, true, deg2rad(3.90f), deg2rad(.65f), 3.40f, .85f, 250, 56, 0, 1, 1, 30, 120, .60f, 2.0f, .72f },
    { "SP-03 QUAKE", 6, 18, 36, 360, 100, false, deg2rad(5.10f), deg2rad(.85f), 4.50f, 2.40f, 250, 58, 2, 1, 0, 35, 140, .70f, 1.0f, 1.0f },
    { "SP-04 ASTERION", 30, 90, 180, 54, 300, true, deg2rad(2.40f), deg2rad(.16f), 2.20f, .85f, 500, 54, 0, 1, 1, 65, 240, .82f, 2.2f, .72f },
    { "AR-11 HARRIER", 30, 120, 240, 30.0f, 780.0f, true, deg2rad(2.0f), deg2rad(0.18f), 2.2f, 0.95f, 260.0f, 58.0f, 0, 1, 1, 25.0f, 115.0f, 0.65f, 2.0f, 0.72f },
    { "BR-12 IRONWOLF", 20, 80, 160, 58.0f, 300.0f, false, deg2rad(2.7f), deg2rad(0.13f), 2.65f, 1.65f, 400.0f, 56.0f, 0, 1, 1, 45.0f, 180.0f, 0.72f, 2.0f, 0.78f },
    { "BP-13 NIGHTFALL", 36, 108, 216, 32.0f, 700.0f, true, deg2rad(2.1f), deg2rad(0.17f), 2.9f, 1.1f, 280.0f, 58.0f, 0, 1, 1, 30.0f, 140.0f, 0.68f, 2.0f, 0.72f },
    { "CAR-14 SIDEWINDER", 25, 100, 200, 35.0f, 650.0f, true, deg2rad(2.4f), deg2rad(0.22f), 2.1f, 1.15f, 220.0f, 60.0f, 0, 1, 1, 20.0f, 100.0f, 0.62f, 2.0f, 0.72f },
    { "AR-15 LANCER", 24, 96, 192, 42.0f, 480.0f, true, deg2rad(2.3f), deg2rad(0.12f), 2.5f, 1.3f, 340.0f, 56.0f, 0, 1, 1, 40.0f, 160.0f, 0.7f, 2.0f, 0.75f },
    { "SM-09 FIREFLY", 40, 160, 320, 20.0f, 1100.0f, true, deg2rad(2.0f), deg2rad(0.38f), 1.8f, 0.55f, 130.0f, 62.0f, 0, 1, 1, 12.0f, 55.0f, 0.5f, 1.8f, 0.7f },
    { "SM-10 RICOCHET", 28, 112, 224, 30.0f, 750.0f, true, deg2rad(1.9f), deg2rad(0.3f), 2.15f, 0.7f, 170.0f, 62.0f, 0, 1, 1, 18.0f, 75.0f, 0.55f, 1.9f, 0.7f },
    { "PDW-11 HORNET", 50, 150, 300, 21.0f, 900.0f, true, deg2rad(1.8f), deg2rad(0.26f), 2.6f, 0.58f, 180.0f, 60.0f, 0, 1, 1, 20.0f, 90.0f, 0.58f, 2.0f, 0.7f },
    { "SM-12 WHIRLWIND", 64, 128, 256, 23.0f, 820.0f, true, deg2rad(2.5f), deg2rad(0.34f), 1.72f, 0.68f, 160.0f, 60.0f, 0, 1, 1, 16.0f, 70.0f, 0.52f, 1.9f, 0.7f },
    { "SG-07 DOORBREAKER", 6, 24, 48, 12.0f, 75.0f, false, deg2rad(6.5f), deg2rad(3.8f), 3.4f, 2.5f, 35.0f, 64.0f, 0, 8, 0, 6.0f, 24.0f, 0.12f, 1.3f, 0.8f },
    { "SG-08 JACKHAMMER", 10, 30, 60, 10.0f, 230.0f, true, deg2rad(7.2f), deg2rad(4.4f), 1.90f, 1.8f, 30.0f, 64.0f, 0, 8, 1, 5.0f, 22.0f, 0.12f, 1.3f, 0.8f },
    { "SG-09 SAWBUCK", 4, 20, 40, 17.0f, 65.0f, false, deg2rad(8.2f), deg2rad(5.0f), 2.8f, 3.0f, 26.0f, 65.0f, 0, 6, 0, 4.0f, 18.0f, 0.1f, 1.3f, 0.8f },
    { "DMR-07 SENTINEL", 16, 64, 128, 65.0f, 240.0f, false, deg2rad(3.2f), deg2rad(0.07f), 2.9f, 1.8f, 480.0f, 36.0f, 0, 1, 2, 60.0f, 230.0f, 0.78f, 2.0f, 0.82f },
    { "SR-08 WHITEOUT", 5, 25, 50, 145.0f, 48.0f, false, deg2rad(4.1f), deg2rad(0.025f), 3.3f, 2.9f, 650.0f, 24.0f, 0, 1, 2, 90.0f, 320.0f, 0.84f, 2.4f, 0.85f },
    { "SR-09 BLACKFIN", 7, 28, 56, 120.0f, 60.0f, false, deg2rad(3.8f), deg2rad(0.04f), 2.50f, 2.5f, 550.0f, 28.0f, 0, 1, 2, 75.0f, 280.0f, 0.82f, 2.4f, 0.85f },
    { "LM-07 CITADEL", 75, 150, 300, 31.0f, 670.0f, true, deg2rad(3.2f), deg2rad(0.36f), 4.4f, 1.1f, 300.0f, 58.0f, 0, 1, 1, 35.0f, 150.0f, 0.65f, 2.0f, 0.72f },
    { "LM-08 CHAINSAW", 100, 200, 400, 25.0f, 900.0f, true, deg2rad(3.8f), deg2rad(0.48f), 5.4f, 0.9f, 260.0f, 60.0f, 0, 1, 1, 28.0f, 130.0f, 0.58f, 2.0f, 0.72f },
    { "LM-09 LONGHORN", 40, 120, 240, 42.0f, 460.0f, true, deg2rad(3.1f), deg2rad(0.25f), 3.6f, 1.5f, 360.0f, 56.0f, 0, 1, 1, 45.0f, 180.0f, 0.7f, 2.0f, 0.75f },
    { "SP-05 MANTICORE", 1, 5, 10, 675.0f, 28.0f, false, deg2rad(4.8f), deg2rad(0.65f), 3.7f, 3.0f, 600.0f, 58.0f, 2, 1, 1, 50.0f, 240.0f, 0.7f, 1.0f, 1.0f },
    { "SP-06 FUSEBOX", 1, 8, 16, 390.0f, 45.0f, false, deg2rad(4.8f), deg2rad(0.85f), 2.20f, 2.3f, 240.0f, 60.0f, 2, 1, 1, 25.0f, 100.0f, 0.7f, 1.0f, 1.0f },
    // Flint-Knock (flint_knock.h): one black-powder ball, then a full reload.
    // Damage sits with the other hand cannons up close (DEAGLE 75 / MARSHAL 68 / Kingsnake 96) but
    // falls off far harder (68 -> ~26) and the 36 rpm cycle is the reload, so the self-knockback
    // launch, not the DPS, is what the gun is for.
    { "FLINT-KNOCK", 1, 12, 24, 88.0f, 36.0f, false, deg2rad(2.60f), deg2rad(0.35f), 1.65f, 3.00f, 120.0f, 62.0f, 0, 1, 0, 12.0f, 45.0f, 0.38f, 2.0f, 0.75f },
    // Machine pistol: five body hits in 240 ms up close, half damage past 28 m.
    { "VIPER 9", 20, 100, 200, 21.0f, 1000.0f, true, deg2rad(2.4f), deg2rad(0.45f), 1.42f, 0.62f, 110.0f, 66.0f, 0, 1, 0, 9.0f, 28.0f, 0.46f, 1.6f, 0.72f },
    // Three-round burst rifle: the first round of the second burst kills (~290 ms), two bursts always do.
    { "TRIAD 5.56", 30, 120, 240, 28.0f, 950.0f, true, deg2rad(2.0f), deg2rad(0.14f), 1.98f, 0.92f, 280.0f, 58.0f, 0, 1, 1, 38.0f, 140.0f, 0.68f, 2.0f, 0.72f },
    // Charge rifle: this is the damage of a full 0.75 s charge, a tap does a third (charge_weapon.h).
    { "HELION", 18, 72, 144, 78.0f, 333.0f, false, deg2rad(2.6f), deg2rad(0.10f), 1.98f, 1.55f, 420.0f, 54.0f, 0, 1, 1, 45.0f, 180.0f, 0.70f, 2.0f, 0.80f },
    // Bouncing 40 mm rounds on a short fuse (weaponLauncherProfile).
    { "SKIPJACK 40", 3, 15, 30, 330.0f, 85.0f, false, deg2rad(3.4f), deg2rad(0.70f), 2.12f, 2.10f, 180.0f, 60.0f, 2, 1, 1, 25.0f, 100.0f, 0.70f, 1.0f, 1.0f }
};

// The open bounds above must match the WEAPON_COUNT bounds declared in game.h, so a missing row does not compile.
