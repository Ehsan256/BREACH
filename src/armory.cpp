#include "armory.h"
#include "game.h"
#include "modes.h"
#include <algorithm>
#include <cmath>

namespace armory {
void normalizeWeaponKeys(std::array<int,10>& keys) {
    bool used[WEAPON_CAP]={};
    for(int& w:keys) {
        if(w<0||w>=WEAPON_CAP||!weaponMeta(w)||isWorldWarWeapon(w)||isSignatureWeapon(w)||isEvolutionOnlyWeapon(w)||isHiddenWeapon(w)||used[w])w=-1;
        else used[w]=true;
    }
    for(int& w:keys)if(w<0)for(int candidate=0;candidate<WEAPON_COUNT;candidate++)
        if(weaponMeta(candidate)&&!isWorldWarWeapon(candidate)&&!isSignatureWeapon(candidate)&&!isEvolutionOnlyWeapon(candidate)&&!isHiddenWeapon(candidate)&&!used[candidate]){w=candidate;used[w]=true;break;}
}
bool assignWeaponKey(std::array<int,10>& keys,int slot,int weapon) {
    if(slot<0||slot>=10||!weaponMeta(weapon)||isWorldWarWeapon(weapon)||isSignatureWeapon(weapon)||isEvolutionOnlyWeapon(weapon)||isHiddenWeapon(weapon))return false;
    normalizeWeaponKeys(keys);
    const int old=keys[slot];
    for(int i=0;i<10;i++)if(i!=slot&&keys[i]==weapon){keys[i]=old;break;}
    keys[slot]=weapon;return true;
}
static_assert(WEAPON_COUNT == 92 && WEAPON_COUNT <= WEAPON_CAP, "Update the explicit Armory roster when adding weapons");
namespace {
constexpr WeaponBits bit(int w) { return weaponBit(w); }
constexpr WeaponBits arsenalRifles=weaponBitsBelow(std::min(WEAPON_COUNT,PRE_ARSENAL_WEAPON_COUNT+10))&~weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT)|bit(W_TRIAD);
constexpr WeaponBits arsenalSmgs=weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT+18)&~weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT+10)|bit(W_EXP_WHIRLWIND);
constexpr WeaponBits arsenalShotguns=weaponBitsBelow(W_ARSENAL_SG_06+1)&~weaponBitsBelow(W_ARSENAL_SG_01)|bit(W_EXP_JACKHAMMER);
constexpr WeaponBits arsenalPrecision=weaponBitsBelow(W_ARSENAL_SR_06+1)&~weaponBitsBelow(W_ARSENAL_SR_01)|bit(W_EXP_BLACKFIN);
constexpr WeaponBits arsenalLmgs=weaponBitsBelow(W_ARSENAL_LMG_06+1)&~weaponBitsBelow(W_ARSENAL_LMG_01);
constexpr WeaponBits arsenalRevolvers=weaponBitsBelow(W_ARSENAL_RV_04+1)&~weaponBitsBelow(W_ARSENAL_RV_01)|bit(W_MARSHAL);
constexpr WeaponBits arsenalHeavy=weaponBitsBelow(W_ARSENAL_SP_04+1)&~weaponBitsBelow(W_ARSENAL_SP_01)|bit(W_EXP_FUSEBOX)|bit(W_HELION)|bit(W_SKIPJACK);
constexpr WeaponBits heavyFirearms=bit(W_ARSENAL_SP_02)|bit(W_ARSENAL_SP_04)|bit(W_HELION);
constexpr WeaponBits woodenRifle=bit(PRE_ARSENAL_WEAPON_COUNT+5),fixedMagazine=bit(W_FLINTKNOCK)|bit(PRE_ARSENAL_WEAPON_COUNT+6)|(arsenalShotguns&~bit(W_ARSENAL_SG_04))|bit(W_ARSENAL_SR_03)|bit(W_ARSENAL_LMG_01)|bit(W_ARSENAL_LMG_02)|bit(W_ARSENAL_LMG_03)|arsenalRevolvers|arsenalHeavy;
constexpr WeaponBits rifles = bit(W_M4) | bit(W_AK) | bit(W_SPECTRE) | arsenalRifles;
constexpr WeaponBits pistols = bit(W_DEAGLE) | bit(W_FLINTKNOCK) | bit(W_VIPER9) | arsenalRevolvers;
constexpr WeaponBits snipers = bit(W_M24) | bit(W_SANDSTORM) | arsenalPrecision;
constexpr WeaponBits shotguns = bit(W_SPAS) | bit(W_THUNDER) | arsenalShotguns;
constexpr WeaponBits longGuns = rifles | snipers | shotguns | bit(W_MP7) | bit(W_BASTION) | arsenalSmgs | arsenalLmgs;
constexpr WeaponBits firearms = longGuns | pistols | bit(W_M134) | heavyFirearms;
bool validWeapon(int w) { return weaponMeta(w) != nullptr; }
bool indexOk(const Inventory& i, int n) { return n >= 0 && n < (int)i.loadouts.size(); }
int fallback(const Inventory* inv) {
    for (const auto& m : weaponDefs()) if (loadoutGun(m.weapon) && (!inv || ownsWeapon(*inv, m.weapon))) return m.weapon;
    return W_M4;
}
}

const std::vector<WeaponMeta>& weaponDefs() {
    static const std::vector<WeaponMeta> defs = {
        // Position == weapon ID: keep this list in roster order.
        {W_M4, ASSAULT_RIFLE, STANDARD, -1}, {W_M134, LMG, STANDARD, -1},
        {W_M24, SNIPER, STANDARD, -1}, {W_KATANA, MELEE, STANDARD, -1}, {W_SPAS, SHOTGUN, STANDARD, -1},
        {W_M320, LAUNCHER, STANDARD, -1}, {W_MP7, SMG, STANDARD, -1}, {W_AK, ASSAULT_RIFLE, STANDARD, -1},
        {W_DEAGLE, PISTOL, STANDARD, -1}, {W_SPECTRE, ASSAULT_RIFLE, SIGNATURE, 0}, {W_BASTION, LMG, SIGNATURE, 1},
        {W_THUNDER, SHOTGUN, SIGNATURE, 2}, {W_SANDSTORM, SNIPER, SIGNATURE, 3},
        {W_GARAND, ASSAULT_RIFLE, WORLD_WAR_II, -1}, {W_THOMPSON, SMG, WORLD_WAR_II, -1},
        {W_KAR98, SNIPER, WORLD_WAR_II, -1}, {W_MP40, SMG, WORLD_WAR_II, -1},
        {W_RPG, LAUNCHER, STANDARD, -1},
        {W_KESTREL, SMG, EVOLUTION_COLLECTION, -1},
        {W_TRIDENT, ASSAULT_RIFLE, EVOLUTION_COLLECTION, -1},
        {W_ATLAS, ASSAULT_RIFLE, EVOLUTION_COLLECTION, -1},
        {W_FRONTIER, SNIPER, EVOLUTION_COLLECTION, -1},
        {W_COACH, SHOTGUN, EVOLUTION_COLLECTION, -1},
        {W_MARSHAL, PISTOL, STANDARD, -1},
        {W_ARSENAL_AR_01,ASSAULT_RIFLE,STANDARD,-1},{W_ARSENAL_AR_02,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_AR_03,ASSAULT_RIFLE,STANDARD,-1},{W_ARSENAL_AR_04,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_AR_05,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_AR_06,ASSAULT_RIFLE,STANDARD,-1},{W_ARSENAL_AR_07,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_AR_08,ASSAULT_RIFLE,STANDARD,-1},{W_ARSENAL_AR_09,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_AR_10,ASSAULT_RIFLE,STANDARD,-1},
        {W_ARSENAL_SMG_01,SMG,STANDARD,-1},{W_ARSENAL_SMG_02,SMG,STANDARD,-1},
        {W_ARSENAL_SMG_03,SMG,STANDARD,-1},{W_ARSENAL_SMG_04,SMG,STANDARD,-1},{W_ARSENAL_SMG_05,SMG,STANDARD,-1},
        {W_ARSENAL_SMG_06,SMG,STANDARD,-1},{W_ARSENAL_SMG_07,SMG,STANDARD,-1},{W_ARSENAL_SMG_08,SMG,STANDARD,-1},
        {W_ARSENAL_SG_01,SHOTGUN,STANDARD,-1},{W_ARSENAL_SG_02,SHOTGUN,STANDARD,-1},
        {W_ARSENAL_SG_03,SHOTGUN,STANDARD,-1},{W_ARSENAL_SG_04,SHOTGUN,STANDARD,-1},
        {W_ARSENAL_SG_05,SHOTGUN,STANDARD,-1},{W_ARSENAL_SG_06,SHOTGUN,STANDARD,-1},
        {W_ARSENAL_SR_01,SNIPER,STANDARD,-1},{W_ARSENAL_SR_02,SNIPER,STANDARD,-1},{W_ARSENAL_SR_03,SNIPER,STANDARD,-1},
        {W_ARSENAL_SR_04,SNIPER,STANDARD,-1},{W_ARSENAL_SR_05,SNIPER,STANDARD,-1},{W_ARSENAL_SR_06,SNIPER,STANDARD,-1},
        {W_ARSENAL_LMG_01,LMG,STANDARD,-1},{W_ARSENAL_LMG_02,LMG,STANDARD,-1},{W_ARSENAL_LMG_03,LMG,STANDARD,-1},
        {W_ARSENAL_LMG_04,LMG,STANDARD,-1},{W_ARSENAL_LMG_05,LMG,STANDARD,-1},{W_ARSENAL_LMG_06,LMG,STANDARD,-1},
        {W_ARSENAL_RV_01,PISTOL,STANDARD,-1},{W_ARSENAL_RV_03,PISTOL,STANDARD,-1},{W_ARSENAL_RV_04,PISTOL,STANDARD,-1},
        {W_ARSENAL_SP_01,LAUNCHER,STANDARD,-1},{W_ARSENAL_SP_02,LMG,STANDARD,-1},
        {W_ARSENAL_SP_03,LAUNCHER,STANDARD,-1},{W_ARSENAL_SP_04,ASSAULT_RIFLE,STANDARD,-1},
        {W_EXP_HARRIER,ASSAULT_RIFLE,EVOLUTION_COLLECTION,-1},
        {W_EXP_IRONWOLF,ASSAULT_RIFLE,EVOLUTION_COLLECTION,-1},
        {W_EXP_NIGHTFALL,ASSAULT_RIFLE,EVOLUTION_COLLECTION,-1},
        {W_EXP_SIDEWINDER,ASSAULT_RIFLE,EVOLUTION_COLLECTION,-1},
        {W_EXP_LANCER,ASSAULT_RIFLE,EVOLUTION_COLLECTION,-1},
        {W_EXP_FIREFLY,SMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_RICOCHET,SMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_HORNET,SMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_WHIRLWIND,SMG,STANDARD,-1},
        {W_EXP_DOORBREAKER,SHOTGUN,EVOLUTION_COLLECTION,-1},
        {W_EXP_JACKHAMMER,SHOTGUN,STANDARD,-1},
        {W_EXP_SAWBUCK,SHOTGUN,EVOLUTION_COLLECTION,-1},
        {W_EXP_SENTINEL,SNIPER,EVOLUTION_COLLECTION,-1},
        {W_EXP_WHITEOUT,SNIPER,EVOLUTION_COLLECTION,-1},
        {W_EXP_BLACKFIN,SNIPER,STANDARD,-1},
        {W_EXP_CITADEL,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_CHAINSAW,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_LONGHORN,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_MANTICORE,LAUNCHER,EVOLUTION_COLLECTION,-1},
        {W_EXP_FUSEBOX,LAUNCHER,STANDARD,-1},
        {W_FLINTKNOCK,PISTOL,STANDARD,-1},
        {W_VIPER9,PISTOL,STANDARD,-1},{W_TRIAD,ASSAULT_RIFLE,STANDARD,-1},
        {W_HELION,ASSAULT_RIFLE,STANDARD,-1},{W_SKIPJACK,LAUNCHER,STANDARD,-1}
    };
    return defs;
}
const WeaponMeta* weaponMeta(int w) {
    const auto& defs = weaponDefs();
    return w >= 0 && w < (int)defs.size() ? &defs[w] : nullptr;
}
const char* weaponName(int w) { return validWeapon(w) ? WEAPONS[w].name : "UNKNOWN WEAPON"; }
const char* categoryName(int c) {
    static const char* names[] = {"ASSAULT RIFLES", "SMGS", "LMGS", "SNIPERS", "SHOTGUNS", "PISTOLS", "LAUNCHERS", "MELEE"};
    return c >= 0 && c < CATEGORY_COUNT ? names[c] : "UNKNOWN";
}
const char* slotName(int s) {
    static const char* names[] = {"OPTIC", "MUZZLE", "BARREL", "UNDERBARREL", "MAGAZINE", "STOCK", "AMMUNITION"};
    return s >= 0 && s < SLOT_COUNT ? names[s] : "UNKNOWN";
}
const std::vector<EquipmentDef>& equipmentDefs() {
    static const std::vector<EquipmentDef> defs = {
        {GT_FRAG, "FRAG", true}, {GT_FLASH, "FLASH", true}, {GT_SMOKE, "SMOKE", true},
        {GT_DRONE, "RECON DRONE", false}, {GT_AIR, "AIR SUPPORT", false}, {GT_GUNSHIP, "C130 GUNSHIP", false}, {GT_ANTIAIR, "ANTI-AIR LAUNCHER", false},
        {GT_SENTRY, "SENTRY TURRET", false}, {GT_DSHK, "DSHK 38", false}, {GT_DECOY, "HOLOGRAPHIC DECOY", false},
        {GT_SHOCK, "SHOCK CHARGE", true}, {GT_EMP, "EMP CHARGE", true},
        {GT_STIM, "COMBAT STIM", true}, {GT_AMMO_CRATE, "AMMO CRATE", true}
    };
    return defs;
}
const std::vector<AttachmentDef>& attachmentDefs() {
    static const std::vector<AttachmentDef> defs = [] {
        std::vector<AttachmentDef> d;
        auto add = [&](int id, Slot slot, const char* name, const char* desc, WeaponBits mask, long xp, Effects e, int optic = -1, bool suppressed = false) {
            d.push_back({id, slot, name, desc, mask, xp, e, optic, suppressed});
        };
        // Sights come from the aiming code's own rule, so a sight offered here is always the sight the player gets.
        auto fits = [](int optic) { WeaponBits m = 0; for (int w = 0; w < WEAPON_COUNT; w++) if (weaponOpticMask(w) & (1 << optic)) m |= bit(w); return m; };
        const WeaponBits optics = bit(W_M4) | bit(W_SPAS) | bit(W_MP7) | bit(W_AK) | bit(W_DEAGLE) | arsenalRifles | arsenalSmgs | arsenalShotguns | arsenalPrecision | arsenalLmgs | arsenalRevolvers | arsenalHeavy | bit(W_VIPER9);
        Effects e;
        add(IRON_SIGHT, OPTIC, "IRON SIGHTS", "OPEN SIGHT PICTURE", fits(OPT_IRON), 0, e, OPT_IRON);
        add(RED_DOT, OPTIC, "RED DOT", "UNMAGNIFIED PRECISION SIGHT", fits(OPT_REDDOT), 400, e, OPT_REDDOT);
        add(ACOG, OPTIC, "ACOG", "MAGNIFIED COMBAT SIGHT", fits(OPT_ACOG), 1000, e, OPT_ACOG);
        add(SCOPE, OPTIC, "SCOPE", "LONG-RANGE MAGNIFICATION", snipers, 1800, e, OPT_SCOPE);
        e.damage = SUPPRESSOR_DMG_MUL; e.noise = .5f;
        add(SUPPRESSOR, MUZZLE, "SUPPRESSOR", "QUIETER SHOTS / LESS DAMAGE", (optics&~arsenalRevolvers&~arsenalHeavy) | bit(W_M24), 600, e, -1, true);
        e = Effects(); e.recoil = RECOIL_GRIP_MUL; e.ads = 1.15f;
        add(FOREGRIP, UNDERBARREL, "FOREGRIP", "REDUCED RECOIL / SLOWER AIM", bit(W_M4) | bit(W_SPAS) | bit(W_MP7) | bit(W_AK) | (arsenalRifles&~woodenRifle) | bit(W_ARSENAL_SMG_05) | bit(W_ARSENAL_SMG_07) | bit(W_ARSENAL_SG_04) | bit(W_ARSENAL_SR_05) | bit(W_ARSENAL_LMG_01) | bit(W_ARSENAL_LMG_04) | bit(W_ARSENAL_LMG_05), 200, e);
        e = Effects(); e.range = 1.18f; e.spread = .92f; e.ads = 1.12f; e.movement = .97f;
        add(LONG_BARREL, BARREL, "LONG BARREL", "MORE RANGE / SLOWER HANDLING", firearms&~arsenalRevolvers&~arsenalHeavy, 800, e);
        e = Effects(); e.range = .85f; e.spread = 1.08f; e.ads = .86f; e.sprintDelay = .88f;
        add(COMPACT_BARREL, BARREL, "COMPACT BARREL", "FASTER HANDLING / LESS RANGE", firearms&~arsenalRevolvers&~arsenalHeavy, 500, e);
        e = Effects(); e.magazine = 1.4f; e.reload = 1.15f; e.ads = 1.08f; e.movement = .97f;
        add(EXTENDED_MAG, MAGAZINE, "EXTENDED MAGAZINE", "MORE ROUNDS / SLOWER RELOAD", firearms&~bit(W_ARSENAL_AR_04)&~fixedMagazine, 700, e);
        e = Effects(); e.movement = 1.05f; e.ads = .9f; e.recoil = 1.12f;
        add(LIGHTWEIGHT_STOCK, STOCK, "LIGHTWEIGHT STOCK", "FASTER MOVEMENT / MORE RECOIL", longGuns&~bit(W_ARSENAL_AR_04)&~bit(W_ARSENAL_SG_03)&~bit(W_ARSENAL_SR_03), 900, e);
        e = Effects(); e.recoil = .85f; e.spread = .95f; e.ads = 1.14f; e.movement = .96f;
        add(STABLE_STOCK, STOCK, "STABLE STOCK", "BETTER CONTROL / SLOWER HANDLING", longGuns&~bit(W_ARSENAL_AR_04)&~bit(W_ARSENAL_SG_03)&~bit(W_ARSENAL_SR_03), 1200, e);
        e = Effects(); e.range = 1.15f; e.recoil = 1.08f; e.rpm = .97f;
        add(HIGH_VELOCITY_AMMO, AMMUNITION, "HIGH VELOCITY", "MORE RANGE / MORE RECOIL, LOWER RATE", firearms, 1400, e);
        e = Effects(); e.damage = 1.06f; e.range = .88f; e.recoil = 1.04f;
        add(SOFT_POINT_AMMO, AMMUNITION, "SOFT POINT", "MORE DAMAGE / LESS RANGE", firearms, 1600, e);
        e = Effects(); e.recoil = .88f; e.noise = 1.15f; e.ads = 1.04f;
        add(COMPENSATOR, MUZZLE, "COMPENSATOR", "LESS RECOIL / LOUDER SHOTS", (firearms&~arsenalRevolvers&~arsenalHeavy&~bit(W_FLINTKNOCK)), 450, e); // no muzzle device on a flintlock
        e = Effects(); e.reload = .82f; e.magazine = .8f;
        add(QUICK_MAG, MAGAZINE, "QUICK MAGAZINE", "FASTER RELOAD / FEWER ROUNDS", firearms&~bit(W_ARSENAL_AR_04)&~fixedMagazine, 1100, e);
        return d;
    }();
    return defs;
}
const AttachmentDef* attachmentDef(int id) {
    for (const auto& d : attachmentDefs()) if (d.id == id) return &d;
    return nullptr;
}
bool compatible(int w, int slot, int id) {
    if (!validWeapon(w) || slot < 0 || slot >= SLOT_COUNT) return false;
    if (id == ATT_STOCK) return true;
    const auto* d = attachmentDef(id);
    return d && d->slot == slot && (d->weaponMask & bit(w)) != 0;
}
bool slotSupported(int w, int slot) {
    if (!validWeapon(w) || slot < 0 || slot >= SLOT_COUNT) return false;
    for (const auto& d : attachmentDefs()) if (compatible(w, slot, d.id)) return true;
    return false;
}
bool eligible(int w, int op, bool ww, int team) {
    const auto* m = weaponMeta(w);
    if (!m) return false;
    if (ww) return m->collection == WORLD_WAR_II && (team == 0 || team == 1) && worldWarCanUseWeapon(w, team);
    if (isHiddenWeapon(w)) return false;
    return m->collection == STANDARD || (m->collection == SIGNATURE && op == m->operatorId);
}
Inventory::Inventory() {
    for (const auto& d : weaponDefs()) weapons[d.weapon] = true;
    for (int n = 0; n < INITIAL_LOADOUTS; n++) loadouts.push_back(defaultLoadout(n));
}
bool ownsWeapon(const Inventory& i, int w) { return validWeapon(w) && i.weapons[w]; }
bool ownsAttachment(const Inventory& i, int w, int id) {
    if (!validWeapon(w)) return false;
    if (id == ATT_STOCK) return true;
    const auto* d = attachmentDef(id);
    if (!d) return false;
    if (d->slot == OPTIC && compatible(w, OPTIC, id) && (d->optic == OPT_IRON || d->optic == weaponStockOptic(w))) return true;
    return i.attachments.count({w, id}) != 0;
}
bool ownsSkin(const Inventory& i, int w, int s) { return validWeapon(w) && s >= 0 && s < prog::CAMO_COUNT && (s == 0 || i.skins.count({w, s}) != 0); }
bool ownsCharm(const Inventory& i, int c) { return c == -1 || (c >= 0 && c < prog::CHARM_COUNT && i.charms.count(c) != 0); }
bool ownsSticker(const Inventory& i, int s) { return s == 0 || (s > 0 && s < STICKER_COUNT && i.stickers.count(s) != 0); }
bool grantWeapon(Inventory& i, int w) {
    if (!validWeapon(w) || i.weapons[w]) return false;
    i.weapons[w] = true; return true;
}
bool grantAttachment(Inventory& i, int w, int id) {
    if (!validWeapon(w) || !attachmentDef(id)) return false;
    return i.attachments.insert({w, id}).second;
}
bool grantSkin(Inventory& i, int w, int s) {
    return validWeapon(w) && s > 0 && s < prog::CAMO_COUNT && i.skins.insert({w, s}).second;
}
bool grantCharm(Inventory& i, int c) { return c >= 0 && c < prog::CHARM_COUNT && i.charms.insert(c).second; }
bool grantSticker(Inventory& i, int s) { return s > 0 && s < STICKER_COUNT && i.stickers.insert(s).second; }
void refreshUnlocks(prog::Profile& p) {
    for (const auto& w : weaponDefs()) {
        for (const auto& d : attachmentDefs())
            if (compatible(w.weapon, d.slot, d.id) && p.wxp[w.weapon] >= d.xp) grantAttachment(p.inventory, w.weapon, d.id);
        for (int s = 1; s < prog::CAMO_COUNT; s++)
            if (prog::camoUnlocked(p, w.weapon, s)) grantSkin(p.inventory, w.weapon, s);
    }
    for (int c = 0; c < prog::CHARM_COUNT; c++) if (prog::charmUnlocked(p, c)) grantCharm(p.inventory, c);
    for (int s = 1; s < STICKER_COUNT; s++) if (p.level() >= 1 + s * 3) grantSticker(p.inventory, s);
}
int normalize(WeaponConfig& c, const Inventory* inv, ValidationMode mode) {
    int fixes = 0;
    auto set = [&](int& v, int n) { if (v != n) { v = n; fixes++; } };
    const bool owned = mode == OWNED;
    if (!validWeapon(c.weapon) || (owned && (!inv || !ownsWeapon(*inv, c.weapon)))) {
        set(c.weapon, fallback(owned ? inv : nullptr));
        for (auto& a : c.attachments) set(a, 0);
        set(c.skin, 0); set(c.charm, -1);
        for (auto& s : c.stickers) set(s, 0);
    }
    for (int slot = 0; slot < SLOT_COUNT; slot++) {
        int& a = c.attachments[slot];
        if (!compatible(c.weapon, slot, a) || (owned && (!inv || !ownsAttachment(*inv, c.weapon, a)))) set(a, 0);
    }
    if (c.skin < 0 || c.skin >= prog::CAMO_COUNT || (owned && (!inv || !ownsSkin(*inv, c.weapon, c.skin)))) set(c.skin, 0);
    if (c.charm < -1 || c.charm >= prog::CHARM_COUNT || (owned && (!inv || !ownsCharm(*inv, c.charm)))) set(c.charm, -1);
    for (auto& s : c.stickers) if (s < 0 || s >= STICKER_COUNT || (owned && (!inv || !ownsSticker(*inv, s)))) set(s, 0);
    return fixes;
}
int normalizeGadgets(std::array<int, 3>& kit) {
    int fixes=0; std::set<int> used;
    for(int& type:kit) {
        if(type<0||type>=GT_COUNT||used.count(type)) {
            type=0;while(used.count(type))++type;++fixes;
        }
        used.insert(type);
    }
    return fixes;
}
int normalize(Loadout& l, const prog::Profile& p, ValidationMode mode) {
    int fixes = 0;
    auto set = [&](int& v, int n) { if (v != n) { v = n; fixes++; } };
    std::string name = prog::classSanitizeName(l.name);
    if (name != l.name) { l.name = name; fixes++; }
    auto owned = [&](int w) { return mode != OWNED || ownsWeapon(p.inventory, w); };
    for (int g = 0; g < GUN_SLOTS; g++) {
        auto& c = l.build[g];
        if (!loadoutGun(c.weapon) || !owned(c.weapon) || gunSlot(l, c.weapon) < g) {   // the earlier slot keeps a repeated gun
            const int gun = spareGun(l, g, owned);
            c = WeaponConfig(); c.weapon = gun; fixes++;
        }
        fixes += normalize(c, &p.inventory, mode);
    }
    if (l.melee < 0 || l.melee > 1) set(l.melee, 0);
    if (!isLethal(l.lethal)) set(l.lethal, GT_FRAG);
    if (!isTactical(l.tactical)) set(l.tactical, GT_FLASH);
    if (!isFieldUpgrade(l.fieldUpgrade)) set(l.fieldUpgrade, GT_DRONE);
    for (int tier = 0; tier < PERK_TIERS; tier++)
        if (l.perks[tier] != 0 && perkTier(l.perks[tier]) != tier) set(l.perks[tier], 0);
    const std::array<int, STREAK_SLOTS> defaults = Loadout().streaks;
    std::set<int> streaks;
    for (int& s : l.streaks) {
        if (s <= SS_NONE || s >= SS_COUNT || streaks.count(s)) {
            int next = SS_UAV;
            for (int d : defaults) if (!streaks.count(d)) { next = d; break; }
            while (streaks.count(next)) ++next;
            set(s, next);
        }
        streaks.insert(s);
    }
    fixes += normalizeGadgets(l.gadgets);
    return fixes;
}
void sanitize(prog::Profile& p) {
    auto& i = p.inventory;
    for (int w = 0; w < WEAPON_CAP; w++) if (!validWeapon(w)) i.weapons[w] = false;
    for (auto it = i.attachments.begin(); it != i.attachments.end();)
        if (!validWeapon(it->first) || !attachmentDef(it->second)) it = i.attachments.erase(it); else ++it;
    for (auto it = i.skins.begin(); it != i.skins.end();)
        if (!validWeapon(it->first) || it->second <= 0 || it->second >= prog::CAMO_COUNT) it = i.skins.erase(it); else ++it;
    for (auto it = i.charms.begin(); it != i.charms.end();)
        if (*it < 0 || *it >= prog::CHARM_COUNT) it = i.charms.erase(it); else ++it;
    for (auto it = i.stickers.begin(); it != i.stickers.end();)
        if (*it <= 0 || *it >= STICKER_COUNT) it = i.stickers.erase(it); else ++it;
    refreshUnlocks(p);
    if (i.loadouts.size() > MAX_LOADOUTS) i.loadouts.resize(MAX_LOADOUTS);
    if (i.loadouts.empty()) i.loadouts.push_back(defaultLoadout(0));
    for (auto& l : i.loadouts) normalize(l, p);
    if (i.active >= PRESET_BASE ? i.active >= PRESET_BASE + PRESET_COUNT : i.active < -1 || i.active >= (int)i.loadouts.size()) i.active = -1;
}
EffectiveStats resolve(const WeaponConfig& input) {
    WeaponConfig c = input; normalize(c);
    const WeaponDef& w = WEAPONS[c.weapon];
    EffectiveStats r;
    r.weapon = c.weapon; r.magazine = w.magSize; r.damage = w.damage; r.rpm = w.rpm;
    r.range = w.range; r.spreadHip = w.spreadHip; r.spreadAds = w.spreadAds; r.recoil = w.recoil;
    r.reload = c.weapon == W_RPG ? rpg::config().reloadTime : w.reloadTime; r.ads = weaponAdsSettleTime(c.weapon); r.sprintDelay = sprintFireDelay(c.weapon);
    r.falloffStart = w.falloffStart; r.falloffEnd = w.falloffEnd; r.adsFov = w.adsFov;
    r.optic = weaponStockOptic(c.weapon);
    float mag = (float)w.magSize;
    for (int a : c.attachments) if (const auto* d = attachmentDef(a)) {
        const auto& e = d->effects;
        r.damage *= e.damage; r.range *= e.range; r.rpm *= e.rpm;
        r.spreadHip *= e.spread; r.spreadAds *= e.spread; r.recoil *= e.recoil;
        r.reload *= e.reload; r.ads *= e.ads; r.sprintDelay *= e.sprintDelay;
        r.move *= e.movement; r.noise *= e.noise; mag *= e.magazine;
        r.falloffStart *= e.range; r.falloffEnd *= e.range;
        if (d->optic >= 0) r.optic = d->optic;
        r.suppressed |= d->suppressed;
    }
    r.magazine = w.magSize > 0 ? std::max(1, (int)std::lround(mag)) : 0;
    return r;
}
WeaponDef resolveWeapon(const WeaponConfig& c) {
    const auto r = resolve(c);
    WeaponDef w = WEAPONS[r.weapon];
    w.magSize = r.magazine; w.damage = r.damage; w.rpm = r.rpm; w.range = r.range;
    w.spreadHip = r.spreadHip; w.spreadAds = r.spreadAds; w.recoil = r.recoil;
    w.reloadTime = r.reload; w.falloffStart = r.falloffStart; w.falloffEnd = r.falloffEnd;
    // WeaponDef::optic uses the old three-value display enum, unlike Optic.
    w.optic = r.optic == OPT_SCOPE ? 2 : (r.optic == OPT_IRON ? 0 : 1);
    return w;
}
WeaponConfig fromLegacy(int w, int optic, bool supp, bool grip, int skin, int charm) {
    WeaponConfig c; c.weapon = w; c.skin = skin; c.charm = charm;
    if (optic >= OPT_IRON && optic < OPT_COUNT) c.attachments[OPTIC] = IRON_SIGHT + optic;
    if (supp) c.attachments[MUZZLE] = SUPPRESSOR;
    if (grip) c.attachments[UNDERBARREL] = FOREGRIP;
    normalize(c); return c;
}
void migrateLegacy(prog::Profile& p, const std::array<LegacyClass, LEGACY_CLASS_COUNT>& classes, int activeClass) {
    p.inventory = Inventory();
    refreshUnlocks(p);
    int count = INITIAL_LOADOUTS;
    for (int n = INITIAL_LOADOUTS; n < LEGACY_CLASS_COUNT; n++) if (classes[n].used || activeClass == n) count = n + 1;
    p.inventory.loadouts.resize(count);
    for (int n = 0; n < count; n++) {
        const auto& c = classes[n]; auto& l = p.inventory.loadouts[n];
        l.name = c.used ? c.name : defaultLoadout(n).name;
        l.melee = c.melee;
        l.gadgets = {{c.grenade, GT_FRAG, GT_FLASH}}; normalizeGadgets(l.gadgets);
        equipmentFromKit(l, c.grenade);
        const int guns[] = {c.primary, c.secondary};
        for (int g = 0; g < 2; g++) {
            const int w = guns[g];
            l.build[g] = fromLegacy(w, c.optic[g], c.supp[g], c.grip[g], validWeapon(w) ? p.camo[w] : 0, p.charm);
            for (int a : l.build[g].attachments) if (a) grantAttachment(p.inventory, w, a);
            grantSkin(p.inventory, w, l.build[g].skin); grantCharm(p.inventory, l.build[g].charm);
        }
    }
    p.inventory.active = activeClass >= 0 && activeClass < count ? activeClass : -1;
}
bool isSidearm(int weapon) {
    const WeaponMeta* m = weaponMeta(weapon);
    return m && (m->category == PISTOL || m->category == LAUNCHER || m->category == MELEE);
}
bool loadoutGun(int w) {
    const auto* m = weaponMeta(w);
    return m && !isHiddenWeapon(w) && m->category != MELEE && m->collection != WORLD_WAR_II && m->collection != EVOLUTION_COLLECTION;
}
bool explosive(int w) {
    const auto* m = weaponMeta(w);
    return m && (m->category == LAUNCHER || WEAPONS[w].kind == 2);
}
int gunSlot(const Loadout& l, int w) {
    for (int g = 0; g < GUN_SLOTS; g++) if (l.build[g].weapon == w) return g;
    return -1;
}
int spareGun(const Loadout& l, int slot, const std::function<bool(int)>& allowed) {
    auto free = [&](int w) {
        for (int g = 0; g < GUN_SLOTS; g++) if (g != slot && l.build[g].weapon == w) return false;
        return loadoutGun(w) && (!allowed || allowed(w));
    };
    for (const auto& c : Loadout().build) if (free(c.weapon)) return c.weapon;
    for (const auto& m : weaponDefs()) if (m.collection == STANDARD && free(m.weapon)) return m.weapon;
    for (const auto& c : Loadout().build) if (gunSlot(l, c.weapon) < 0 || gunSlot(l, c.weapon) == slot) return c.weapon;
    return W_AK;
}
void equipGun(Loadout& l, int slot, const WeaponConfig& gun) {
    if (slot < 0 || slot >= GUN_SLOTS || l.build[slot].weapon == gun.weapon) return;
    const int other = gunSlot(l, gun.weapon);
    if (other >= 0) std::swap(l.build[slot], l.build[other]);
    else l.build[slot] = gun;
}
bool isLethal(int t) { return t == GT_FRAG; }
bool isTactical(int t) { return t == GT_FLASH || t == GT_SMOKE || t == GT_SHOCK || t == GT_EMP; }
bool isFieldUpgrade(int t) { return t == GT_DRONE || t == GT_SENTRY || t == GT_DSHK || t == GT_ANTIAIR || t == GT_DECOY || t == GT_STIM || t == GT_AMMO_CRATE; }
void equipmentFromKit(Loadout& l, int held) {
    // The held grenade stays first so the migrated kit deploys with the same item in hand.
    for (int i = 1; i < 3; i++) if (l.gadgets[i] == held) std::swap(l.gadgets[0], l.gadgets[i]);
    l.lethal = GT_FRAG;
    l.tactical = GT_FLASH;
    for (int i = 2; i >= 0; i--) if (isTactical(l.gadgets[i])) l.tactical = l.gadgets[i];
    l.fieldUpgrade = GT_DRONE;
    for (int i = 2; i >= 0; i--) if (isFieldUpgrade(l.gadgets[i])) l.fieldUpgrade = l.gadgets[i];
    l.streaks = Loadout().streaks;
    int slot = STREAK_SLOTS - 1; // Air support and the C130 moved from the gadget kit into the streak pool.
    for (int type : l.gadgets)
        if (type == GT_AIR) l.streaks[slot--] = SS_AIR_SUPPORT;
        else if (type == GT_GUNSHIP) l.streaks[slot--] = SS_GUNSHIP;
}
bool setEquipment(Loadout& l, int type) {
    if (isLethal(type)) l.lethal = type;
    else if (isTactical(type)) l.tactical = type;
    else if (isFieldUpgrade(type)) l.fieldUpgrade = type;
    else return false;
    int at = 0;
    while (at < 2 && l.gadgets[at] != type) ++at;
    if (l.gadgets[at] == type) std::swap(l.gadgets[0], l.gadgets[at]);
    else l.gadgets[0] = type;
    normalizeGadgets(l.gadgets);
    return true;
}
int perkTier(int perk) {
    switch (perk) {
        case PERK_FAST_SPRINT: case PERK_SCAVENGER: case PERK_OVERKILL: return 0;
        case PERK_QUICK_RELOAD: case PERK_REGEN: case PERK_HARDENED: return 1;
        case PERK_SILENT: case PERK_GHOST: case PERK_TRACKER: return 2;
        default: return -1;
    }
}
std::vector<int> perksInTier(int tier) {
    std::vector<int> out;
    for (int p = 1; p < PERK_COUNT; p++) if (perkTier(p) == tier) out.push_back(p);
    return out;
}
const Loadout& presetLoadout(int preset) {
    static const std::vector<Loadout> presets = [] {
        std::vector<Loadout> out;
        auto add = [&](const char* name, std::array<int, GUN_SLOTS> guns, int tactical, int field, int p1, int p2) {
            Loadout l; l.name = name;
            for (int g = 0; g < GUN_SLOTS; g++) l.build[g].weapon = guns[g];
            l.gadgets = {{GT_FRAG, tactical, field}}; equipmentFromKit(l, GT_FRAG);
            l.perks = {{p1, p2, PERK_SILENT}}; out.push_back(l);
        };
        add("ASSAULT", {{W_M4, W_DEAGLE, W_MP7, W_M24}}, GT_FLASH, GT_DRONE, PERK_SCAVENGER, PERK_QUICK_RELOAD);
        add("SMG", {{W_MP7, W_DEAGLE, W_SPAS, W_M4}}, GT_FLASH, GT_DECOY, PERK_FAST_SPRINT, PERK_QUICK_RELOAD);
        add("SNIPER", {{W_M24, W_DEAGLE, W_MP7, W_AK}}, GT_SMOKE, GT_DRONE, PERK_FAST_SPRINT, PERK_REGEN);
        add("SHOTGUN", {{W_SPAS, W_DEAGLE, W_M4, W_M24}}, GT_FLASH, GT_SENTRY, PERK_FAST_SPRINT, PERK_REGEN);
        add("LMG", {{W_ARSENAL_LMG_01, W_DEAGLE, W_SPAS, W_M24}}, GT_SMOKE, GT_DSHK, PERK_SCAVENGER, PERK_QUICK_RELOAD);
        return out;
    }();
    return presets[std::max(0, std::min(preset, PRESET_COUNT - 1))];
}
bool copyPreset(Inventory& i, int preset, int slot) {
    if (preset < 0 || preset >= PRESET_COUNT || !indexOk(i, slot)) return false;
    i.loadouts[slot] = presetLoadout(preset);
    return true;
}
Loadout defaultLoadout(int index) {
    Loadout l; l.name = "LOADOUT " + std::to_string(index + 1); return l;
}
int createLoadout(Inventory& i, const std::string& name) {
    if (i.loadouts.size() >= MAX_LOADOUTS) return -1;
    int n = (int)i.loadouts.size();
    Loadout l = defaultLoadout(n);
    if (!name.empty()) l.name = prog::classSanitizeName(name);
    i.loadouts.push_back(l); return n;
}
bool renameLoadout(Inventory& i, int n, const std::string& name) {
    if (!indexOk(i, n)) return false;
    i.loadouts[n].name = prog::classSanitizeName(name); return true;
}
int duplicateLoadout(Inventory& i, int n) {
    if (!indexOk(i, n) || i.loadouts.size() >= MAX_LOADOUTS) return -1;
    Loadout copy = i.loadouts[n]; i.loadouts.push_back(copy); return (int)i.loadouts.size() - 1;
}
bool deleteLoadout(Inventory& i, int n) {
    if (!indexOk(i, n)) return false;
    if (i.loadouts.size() == 1) { i.loadouts[0] = defaultLoadout(0); return true; }
    i.loadouts.erase(i.loadouts.begin() + n);
    if (i.active == n) i.active = std::min(n, (int)i.loadouts.size() - 1);
    else if (i.active > n && i.active < PRESET_BASE) --i.active;
    return true;
}
bool activateLoadout(Inventory& i, int n) {
    if (n != -1 && !indexOk(i, n) && (n < PRESET_BASE || n >= PRESET_BASE + PRESET_COUNT)) return false;
    i.active = n; return true;
}
const Loadout* activeLoadout(const Inventory& i) {
    if (i.active >= PRESET_BASE && i.active < PRESET_BASE + PRESET_COUNT) return &presetLoadout(i.active - PRESET_BASE);
    return indexOk(i, i.active) ? &i.loadouts[i.active] : nullptr;
}
} // namespace armory
