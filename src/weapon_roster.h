#pragma once

// The original number keys stay stable. Each operator owns one additional slot.
static const int STANDARD_WEAPON_COUNT = 9;
// Standard weapon IDs. Always use these names, never bare numbers: IDs are renumbered when weapons are deleted.
enum StandardWeapon { W_M4 = 0, W_M134, W_M24, W_KATANA, W_SPAS, W_M320, W_MP7, W_AK, W_DEAGLE };   // the G22 sidearm was deleted
static const int SIGNATURE_COUNT = 4;
static const int MODERN_WEAPON_COUNT = STANDARD_WEAPON_COUNT + SIGNATURE_COUNT;
static const int WW2_WEAPON_COUNT = 4;
static const int WW2_SLOTS = 2;          // per faction: rifle, SMG (the M1911A1 / P38 sidearms were deleted)
static const int RPG_WEAPON_COUNT = 1;   // the RPG-7 launcher is appended after the WWII arsenals so every saved / wired weapon id stays valid
static const int EVOLUTION_EXTRA_COUNT = 6;
static const int PRE_ARSENAL_WEAPON_COUNT = MODERN_WEAPON_COUNT + WW2_WEAPON_COUNT + RPG_WEAPON_COUNT + EVOLUTION_EXTRA_COUNT;
static const int ARSENAL_WEAPON_COUNT = 63; // Only fully authored batches receive gameplay IDs (HG-01..06 and RV-02 were deleted).
static const int ARSENAL_SPEC_COUNT = 74;   // Catalog / model numbers 1..74 stay as authored; deleted guns leave gaps (see arsenalWeaponSpec).
static const int ARSENAL_END = PRE_ARSENAL_WEAPON_COUNT + ARSENAL_WEAPON_COUNT; // first ID past the arsenal batches
static const int FLINT_KNOCK_COUNT = 1;     // the Flint-Knock flintlock pistol, appended after the arsenal so every saved / wired ID stays valid
static const int NEW_WEAPON_COUNT = 4;      // VIPER 9, TRIAD 5.56, HELION and SKIPJACK 40, appended last for the same reason
static const int WEAPON_COUNT = ARSENAL_END + FLINT_KNOCK_COUNT + NEW_WEAPON_COUNT;
enum ArsenalWeapon { W_ARSENAL_AR_01=PRE_ARSENAL_WEAPON_COUNT,W_ARSENAL_AR_02,W_ARSENAL_AR_03,W_ARSENAL_AR_04,W_ARSENAL_AR_05,
    W_ARSENAL_AR_06,W_ARSENAL_AR_07,W_ARSENAL_AR_08,W_ARSENAL_AR_09,W_ARSENAL_AR_10,
    W_ARSENAL_SMG_01,W_ARSENAL_SMG_02,W_ARSENAL_SMG_03,W_ARSENAL_SMG_04,W_ARSENAL_SMG_05,
    W_ARSENAL_SMG_06,W_ARSENAL_SMG_07,W_ARSENAL_SMG_08,W_ARSENAL_SG_01,W_ARSENAL_SG_02,
    W_ARSENAL_SG_03,W_ARSENAL_SG_04,W_ARSENAL_SG_05,W_ARSENAL_SG_06,W_ARSENAL_SR_01,
    W_ARSENAL_SR_02,W_ARSENAL_SR_03,W_ARSENAL_SR_04,W_ARSENAL_SR_05,W_ARSENAL_SR_06,
    W_ARSENAL_LMG_01,W_ARSENAL_LMG_02,W_ARSENAL_LMG_03,W_ARSENAL_LMG_04,W_ARSENAL_LMG_05,
    W_ARSENAL_LMG_06,W_ARSENAL_RV_01,W_ARSENAL_RV_03,W_ARSENAL_RV_04,W_ARSENAL_SP_01,W_ARSENAL_SP_02,W_ARSENAL_SP_03,W_ARSENAL_SP_04 };
enum ExpansionWeapon { W_EXP_HARRIER = W_ARSENAL_SP_04 + 1, W_EXP_IRONWOLF, W_EXP_NIGHTFALL, W_EXP_SIDEWINDER, W_EXP_LANCER, W_EXP_FIREFLY, W_EXP_RICOCHET, W_EXP_HORNET, W_EXP_WHIRLWIND, W_EXP_DOORBREAKER, W_EXP_JACKHAMMER, W_EXP_SAWBUCK, W_EXP_SENTINEL, W_EXP_WHITEOUT, W_EXP_BLACKFIN, W_EXP_CITADEL, W_EXP_CHAINSAW, W_EXP_LONGHORN, W_EXP_MANTICORE, W_EXP_FUSEBOX };
inline bool isExpansionWeapon(int w){return w>=W_EXP_HARRIER&&w<=W_EXP_FUSEBOX;}
inline bool isTopFedWeapon(int w){return w==W_ARSENAL_LMG_02||w==W_EXP_HORNET||w==W_EXP_LONGHORN;}
inline bool isSingleLoadLauncher(int w){return w==W_ARSENAL_SP_01||w==W_EXP_MANTICORE||w==W_EXP_FUSEBOX;}
enum { W_FLINTKNOCK = ARSENAL_END };
enum NewWeapon { W_VIPER9 = W_FLINTKNOCK + 1, W_TRIAD, W_HELION, W_SKIPJACK };
inline bool isNewWeapon(int w){return w>=W_VIPER9&&w<=W_SKIPJACK;}
// Guns built from the arsenal model parts. The IDs are not one block: loop to WEAPON_COUNT and ask this.
inline bool isArsenalWeapon(int w){return (w>=PRE_ARSENAL_WEAPON_COUNT&&w<ARSENAL_END)||isNewWeapon(w);}
inline bool isFlintKnock(int w){return w==W_FLINTKNOCK;}
inline bool isArsenalSmg(int w){return (w>=W_EXP_FIREFLY&&w<=W_EXP_WHIRLWIND)||w>=W_ARSENAL_SMG_01&&w<=W_ARSENAL_SMG_08;}
inline bool isArsenalShotgun(int w){return (w>=W_EXP_DOORBREAKER&&w<=W_EXP_SAWBUCK)||w>=W_ARSENAL_SG_01&&w<=W_ARSENAL_SG_06;}
inline bool isArsenalPrecision(int w){return (w>=W_EXP_SENTINEL&&w<=W_EXP_BLACKFIN)||w>=W_ARSENAL_SR_01&&w<=W_ARSENAL_SR_06;}
inline bool isArsenalLmg(int w){return (w>=W_EXP_CITADEL&&w<=W_EXP_LONGHORN)||w>=W_ARSENAL_LMG_01&&w<=W_ARSENAL_LMG_06;}
inline bool isArsenalRevolver(int w){return w>=W_ARSENAL_RV_01&&w<=W_ARSENAL_RV_04;}
inline bool isArsenalHeavy(int w){return isSingleLoadLauncher(w)||(w>=W_ARSENAL_SP_01&&w<=W_ARSENAL_SP_04);}
inline bool isArsenalLauncher(int w){return isSingleLoadLauncher(w)||w==W_ARSENAL_SP_03||w==W_SKIPJACK;}
inline bool isArsenalHandgun(int w){return isArsenalRevolver(w)||w==W_VIPER9;}
inline bool isEnergyWeapon(int w){return w==W_ARSENAL_SP_04||w==W_HELION;}   // cyan flash and tracer, glowing indicators, no cases
inline bool isChargeWeapon(int w){return w==W_HELION;}                       // hold to charge, release to fire (charge_weapon.h)
inline bool isBouncingLauncher(int w){return w==W_SKIPJACK;}                 // the round bounces and explodes on its fuse
inline bool isPumpWeapon(int w){return w==W_EXP_DOORBREAKER||w==W_EXP_SAWBUCK||w==W_SPAS||w==W_ARSENAL_SG_01||w==W_ARSENAL_SG_02||w==W_ARSENAL_SG_05||w==W_ARSENAL_SG_06;}
inline bool isTubeFedShotgun(int w){return isPumpWeapon(w)||w==W_ARSENAL_SG_03;}
enum WorldWarWeapon { W_GARAND = MODERN_WEAPON_COUNT, W_THOMPSON, W_KAR98, W_MP40 };
inline bool isArsenalBoltAction(int w){return w==W_EXP_WHITEOUT||w==W_EXP_BLACKFIN||(w>=W_ARSENAL_SR_01&&w<=W_ARSENAL_SR_03);}
inline bool isBoltActionWeapon(int w){return w==W_M24||w==W_KAR98||isArsenalBoltAction(w);}
enum { W_RPG = MODERN_WEAPON_COUNT + WW2_WEAPON_COUNT };
// Appended IDs preserve every existing save, attachment and network weapon ID.
enum EvolutionWeapon { W_KESTREL = W_RPG + 1, W_TRIDENT, W_ATLAS, W_FRONTIER, W_COACH, W_MARSHAL };
inline bool isBurstWeapon(int w) { return w == W_TRIDENT || w == W_TRIAD; }   // three shots per trigger pull
inline bool isEvolutionWeapon(int w) { return w >= W_KESTREL && w < W_KESTREL + EVOLUTION_EXTRA_COUNT; }
inline bool isEvolutionOnlyWeapon(int w) { return isEvolutionWeapon(w) && w != W_MARSHAL; }   // the MARSHAL is a normal loadout gun too
inline bool isWorldWarWeapon(int w) { return w >= W_GARAND && w < W_GARAND + WW2_WEAPON_COUNT; }
inline int worldWarWeapon(int team, int slot) { return W_GARAND + (team == 1 ? WW2_SLOTS : 0) + (slot >= 0 && slot < WW2_SLOTS ? slot : 0); }
inline bool worldWarCanUseWeapon(int w, int team) { return w >= worldWarWeapon(team,0) && w <= worldWarWeapon(team,WW2_SLOTS-1); }
enum SignatureWeapon { W_SPECTRE = STANDARD_WEAPON_COUNT, W_BASTION, W_THUNDER, W_SANDSTORM };
inline int signatureWeapon(int skin) { return STANDARD_WEAPON_COUNT + (skin >= 0 && skin < SIGNATURE_COUNT ? skin : 0); }
inline bool isSignatureWeapon(int w) { return w >= STANDARD_WEAPON_COUNT && w < MODERN_WEAPON_COUNT; }
// Roster rules live in weapon_roster.cpp: this header is pulled in by game.h (~310 sources),
// so retiring or unlocking a weapon there recompiles one file instead of the whole engine.
bool isHiddenWeapon(int w);      // out of play everywhere; the ID stays reserved for saves and the network
int playableWeaponCount();       // every gun that is not hidden, in ID order (Death Race and Christmas offer all of them)
int playableWeapon(int row);     // -1 past the end
bool operatorCanUseWeapon(int w, int skin);
int nextOperatorWeapon(int w, int dir, int skin);
// rows 0..9 are the standard guns, row 10 the operator's signature, row 11 the RPG
inline int operatorWeaponRow(int row, int skin) { return row < STANDARD_WEAPON_COUNT ? row : (row == STANDARD_WEAPON_COUNT ? signatureWeapon(skin) : W_RPG); }
