#pragma once

// The original number keys stay stable. Each operator owns one additional slot.
static const int STANDARD_WEAPON_COUNT = 10;
static const int SIGNATURE_COUNT = 4;
static const int MODERN_WEAPON_COUNT = STANDARD_WEAPON_COUNT + SIGNATURE_COUNT;
static const int WW2_WEAPON_COUNT = 6;
static const int RPG_WEAPON_COUNT = 1;   // the RPG-7 launcher is appended after the WWII arsenals so every saved / wired weapon id stays valid
static const int EVOLUTION_EXTRA_COUNT = 6;
static const int PRE_ARSENAL_WEAPON_COUNT = MODERN_WEAPON_COUNT + WW2_WEAPON_COUNT + RPG_WEAPON_COUNT + EVOLUTION_EXTRA_COUNT;
static const int ARSENAL_WEAPON_COUNT = 70; // Only fully authored batches receive gameplay IDs.
static const int WEAPON_COUNT = PRE_ARSENAL_WEAPON_COUNT + ARSENAL_WEAPON_COUNT;
enum ArsenalWeapon { W_ARSENAL_AR_01=PRE_ARSENAL_WEAPON_COUNT,W_ARSENAL_AR_02,W_ARSENAL_AR_03,W_ARSENAL_AR_04,W_ARSENAL_AR_05,
    W_ARSENAL_AR_06,W_ARSENAL_AR_07,W_ARSENAL_AR_08,W_ARSENAL_AR_09,W_ARSENAL_AR_10,
    W_ARSENAL_SMG_01,W_ARSENAL_SMG_02,W_ARSENAL_SMG_03,W_ARSENAL_SMG_04,W_ARSENAL_SMG_05,
    W_ARSENAL_SMG_06,W_ARSENAL_SMG_07,W_ARSENAL_SMG_08,W_ARSENAL_SG_01,W_ARSENAL_SG_02,
    W_ARSENAL_SG_03,W_ARSENAL_SG_04,W_ARSENAL_SG_05,W_ARSENAL_SG_06,W_ARSENAL_SR_01,
    W_ARSENAL_SR_02,W_ARSENAL_SR_03,W_ARSENAL_SR_04,W_ARSENAL_SR_05,W_ARSENAL_SR_06,
    W_ARSENAL_LMG_01,W_ARSENAL_LMG_02,W_ARSENAL_LMG_03,W_ARSENAL_LMG_04,W_ARSENAL_LMG_05,
    W_ARSENAL_LMG_06,W_ARSENAL_HG_01,W_ARSENAL_HG_02,W_ARSENAL_HG_03,W_ARSENAL_HG_04,W_ARSENAL_HG_05,W_ARSENAL_HG_06,W_ARSENAL_RV_01,W_ARSENAL_RV_02,W_ARSENAL_RV_03,W_ARSENAL_RV_04,W_ARSENAL_SP_01,W_ARSENAL_SP_02,W_ARSENAL_SP_03,W_ARSENAL_SP_04 };
enum ExpansionWeapon { W_EXP_HARRIER = W_ARSENAL_SP_04 + 1, W_EXP_IRONWOLF, W_EXP_NIGHTFALL, W_EXP_SIDEWINDER, W_EXP_LANCER, W_EXP_FIREFLY, W_EXP_RICOCHET, W_EXP_HORNET, W_EXP_WHIRLWIND, W_EXP_DOORBREAKER, W_EXP_JACKHAMMER, W_EXP_SAWBUCK, W_EXP_SENTINEL, W_EXP_WHITEOUT, W_EXP_BLACKFIN, W_EXP_CITADEL, W_EXP_CHAINSAW, W_EXP_LONGHORN, W_EXP_MANTICORE, W_EXP_FUSEBOX };
inline bool isExpansionWeapon(int w){return w>=W_EXP_HARRIER&&w<=W_EXP_FUSEBOX;}
inline bool isTopFedWeapon(int w){return w==W_ARSENAL_LMG_02||w==W_EXP_HORNET||w==W_EXP_LONGHORN;}
inline bool isSingleLoadLauncher(int w){return w==W_ARSENAL_SP_01||w==W_EXP_MANTICORE||w==W_EXP_FUSEBOX;}
inline bool isArsenalWeapon(int w){return w>=PRE_ARSENAL_WEAPON_COUNT&&w<WEAPON_COUNT;}
inline bool isArsenalSmg(int w){return (w>=W_EXP_FIREFLY&&w<=W_EXP_WHIRLWIND)||w>=W_ARSENAL_SMG_01&&w<=W_ARSENAL_SMG_08;}
inline bool isArsenalShotgun(int w){return (w>=W_EXP_DOORBREAKER&&w<=W_EXP_SAWBUCK)||w>=W_ARSENAL_SG_01&&w<=W_ARSENAL_SG_06;}
inline bool isArsenalPrecision(int w){return (w>=W_EXP_SENTINEL&&w<=W_EXP_BLACKFIN)||w>=W_ARSENAL_SR_01&&w<=W_ARSENAL_SR_06;}
inline bool isArsenalLmg(int w){return (w>=W_EXP_CITADEL&&w<=W_EXP_LONGHORN)||w>=W_ARSENAL_LMG_01&&w<=W_ARSENAL_LMG_06;}
inline bool isArsenalPistol(int w){return w>=W_ARSENAL_HG_01&&w<=W_ARSENAL_HG_06;}
inline bool isArsenalRevolver(int w){return w>=W_ARSENAL_RV_01&&w<=W_ARSENAL_RV_04;}
inline bool isArsenalHeavy(int w){return isSingleLoadLauncher(w)||(w>=W_ARSENAL_SP_01&&w<=W_ARSENAL_SP_04);}
inline bool isArsenalLauncher(int w){return isSingleLoadLauncher(w)||w==W_ARSENAL_SP_03;}
inline bool isArsenalHandgun(int w){return isArsenalPistol(w)||isArsenalRevolver(w);}
inline bool isPumpWeapon(int w){return w==W_EXP_DOORBREAKER||w==W_EXP_SAWBUCK||w==5||w==W_ARSENAL_SG_01||w==W_ARSENAL_SG_02||w==W_ARSENAL_SG_05||w==W_ARSENAL_SG_06;}
inline bool isTubeFedShotgun(int w){return isPumpWeapon(w)||w==W_ARSENAL_SG_03;}
enum WorldWarWeapon { W_GARAND = MODERN_WEAPON_COUNT, W_THOMPSON, W_M1911, W_KAR98, W_MP40, W_P38 };
inline bool isArsenalBoltAction(int w){return w==W_EXP_WHITEOUT||w==W_EXP_BLACKFIN||(w>=W_ARSENAL_SR_01&&w<=W_ARSENAL_SR_03);}
inline bool isBoltActionWeapon(int w){return w==3||w==W_KAR98||isArsenalBoltAction(w);}
enum { W_RPG = MODERN_WEAPON_COUNT + WW2_WEAPON_COUNT };
// Appended IDs preserve every existing save, attachment and network weapon ID.
enum EvolutionWeapon { W_KESTREL = W_RPG + 1, W_TRIDENT, W_ATLAS, W_FRONTIER, W_COACH, W_MARSHAL };
inline bool isEvolutionWeapon(int w) { return w >= W_KESTREL && w < W_KESTREL + EVOLUTION_EXTRA_COUNT; }
inline bool isWorldWarWeapon(int w) { return w >= W_GARAND && w < W_GARAND + WW2_WEAPON_COUNT; }
inline int worldWarWeapon(int team, int slot) { return W_GARAND + (team == 1 ? 3 : 0) + (slot >= 0 && slot < 3 ? slot : 0); }
inline bool worldWarCanUseWeapon(int w, int team) { return w >= worldWarWeapon(team,0) && w <= worldWarWeapon(team,2); }
enum SignatureWeapon { W_SPECTRE = 10, W_BASTION, W_THUNDER, W_SANDSTORM };
inline int signatureWeapon(int skin) { return STANDARD_WEAPON_COUNT + (skin >= 0 && skin < SIGNATURE_COUNT ? skin : 0); }
inline bool isSignatureWeapon(int w) { return w >= STANDARD_WEAPON_COUNT && w < MODERN_WEAPON_COUNT; }
// Retired weapons: M1911A1, P38, HG-01..06, RV-01, RV-04 and SP-03 Quake. IDs stay reserved so saves and net ids remain valid.
inline bool isRemovedWeapon(int w) { return w == W_M1911 || w == W_P38 || isArsenalPistol(w) || w == W_ARSENAL_RV_01 || w == W_ARSENAL_RV_04 || w == W_ARSENAL_SP_03; }
inline bool operatorCanUseWeapon(int w, int skin) {
    if (isRemovedWeapon(w)||isExpansionWeapon(w)) return false;
    return isArsenalWeapon(w) || w == W_RPG || (w >= 0 && w < MODERN_WEAPON_COUNT && (w < STANDARD_WEAPON_COUNT || w == signatureWeapon(skin)));
}
inline int nextOperatorWeapon(int w, int dir, int skin) {
    for (int n = 0; n < WEAPON_COUNT; ++n) {
        w = (w + (dir < 0 ? -1 : 1) + WEAPON_COUNT) % WEAPON_COUNT;
        if (w != W_RPG && operatorCanUseWeapon(w, skin)) return w;   // the RPG has its own key / X menu row, the wheel keeps its old loop
    }
    return 0;
}
// rows 0..9 are the standard guns, row 10 the operator's signature, row 11 the RPG
inline int operatorWeaponRow(int row, int skin) { return row < STANDARD_WEAPON_COUNT ? row : (row == STANDARD_WEAPON_COUNT ? signatureWeapon(skin) : W_RPG); }
