#include "armory.h"
#include "game.h"
#include <algorithm>
#include <cmath>

namespace armory {
void normalizeWeaponKeys(std::array<int,10>& keys) {
    bool used[WEAPON_CAP]={};
    for(int& w:keys) {
        if(w<0||w>=WEAPON_CAP||!weaponMeta(w)||isWorldWarWeapon(w)||isSignatureWeapon(w)||(isEvolutionWeapon(w)||isExpansionWeapon(w))||used[w])w=-1;
        else used[w]=true;
    }
    for(int& w:keys)if(w<0)for(int candidate=0;candidate<WEAPON_COUNT;candidate++)
        if(weaponMeta(candidate)&&!isWorldWarWeapon(candidate)&&!isSignatureWeapon(candidate)&&!isEvolutionWeapon(candidate)&&!isExpansionWeapon(candidate)&&!used[candidate]){w=candidate;used[w]=true;break;}
}
bool assignWeaponKey(std::array<int,10>& keys,int slot,int weapon) {
    if(slot<0||slot>=10||!weaponMeta(weapon)||isWorldWarWeapon(weapon)||isSignatureWeapon(weapon)||isEvolutionWeapon(weapon)||isExpansionWeapon(weapon))return false;
    normalizeWeaponKeys(keys);
    const int old=keys[slot];
    for(int i=0;i<10;i++)if(i!=slot&&keys[i]==weapon){keys[i]=old;break;}
    keys[slot]=weapon;return true;
}
static_assert(WEAPON_COUNT == 97 && WEAPON_COUNT <= WEAPON_CAP, "Update the explicit Armory roster when adding weapons");
namespace {
constexpr WeaponBits bit(int w) { return weaponBit(w); }
constexpr WeaponBits arsenalRifles=weaponBitsBelow(std::min(WEAPON_COUNT,PRE_ARSENAL_WEAPON_COUNT+10))&~weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT);
constexpr WeaponBits arsenalSmgs=weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT+18)&~weaponBitsBelow(PRE_ARSENAL_WEAPON_COUNT+10);
constexpr WeaponBits arsenalShotguns=weaponBitsBelow(W_ARSENAL_SG_06+1)&~weaponBitsBelow(W_ARSENAL_SG_01);
constexpr WeaponBits arsenalPrecision=weaponBitsBelow(W_ARSENAL_SR_06+1)&~weaponBitsBelow(W_ARSENAL_SR_01);
constexpr WeaponBits arsenalLmgs=weaponBitsBelow(W_ARSENAL_LMG_06+1)&~weaponBitsBelow(W_ARSENAL_LMG_01);
constexpr WeaponBits arsenalPistols=weaponBitsBelow(W_ARSENAL_HG_06+1)&~weaponBitsBelow(W_ARSENAL_HG_01);
constexpr WeaponBits arsenalRevolvers=weaponBitsBelow(W_ARSENAL_RV_04+1)&~weaponBitsBelow(W_ARSENAL_RV_01);
constexpr WeaponBits arsenalHeavy=weaponBitsBelow(W_ARSENAL_SP_04+1)&~weaponBitsBelow(W_ARSENAL_SP_01);
constexpr WeaponBits heavyFirearms=bit(W_ARSENAL_SP_02)|bit(W_ARSENAL_SP_04);
constexpr WeaponBits pistolMuzzles=bit(W_ARSENAL_HG_01)|bit(W_ARSENAL_HG_06);
constexpr WeaponBits woodenRifle=bit(PRE_ARSENAL_WEAPON_COUNT+5),fixedMagazine=bit(PRE_ARSENAL_WEAPON_COUNT+6)|(arsenalShotguns&~bit(W_ARSENAL_SG_04))|bit(W_ARSENAL_SR_03)|bit(W_ARSENAL_LMG_01)|bit(W_ARSENAL_LMG_02)|bit(W_ARSENAL_LMG_03)|bit(W_ARSENAL_HG_04)|arsenalRevolvers|arsenalHeavy;
constexpr WeaponBits rifles = bit(0) | bit(8) | bit(10) | arsenalRifles;
constexpr WeaponBits pistols = bit(1) | bit(9) | arsenalPistols | arsenalRevolvers;
constexpr WeaponBits snipers = bit(3) | bit(13) | arsenalPrecision;
constexpr WeaponBits shotguns = bit(5) | bit(12) | arsenalShotguns;
constexpr WeaponBits longGuns = rifles | snipers | shotguns | bit(7) | bit(11) | arsenalSmgs | arsenalLmgs;
constexpr WeaponBits firearms = longGuns | pistols | bit(2) | heavyFirearms;
bool validWeapon(int w) { return weaponMeta(w) != nullptr; }
bool indexOk(const Inventory& i, int n) { return n >= 0 && n < (int)i.loadouts.size(); }
bool loadoutWeapon(int w) {
    const auto* m = weaponMeta(w);
    return m && !isRemovedWeapon(w) && m->category != MELEE && m->collection != WORLD_WAR_II && m->collection != EVOLUTION_COLLECTION;
}
int fallback(const Inventory* inv, int avoid = -1) {
    for (const auto& m : weaponDefs())
        if (loadoutWeapon(m.weapon) && m.weapon != avoid && (!inv || ownsWeapon(*inv, m.weapon))) return m.weapon;
    return avoid == 0 ? 1 : 0;
}
}

const std::vector<WeaponMeta>& weaponDefs() {
    static const std::vector<WeaponMeta> defs = {
        {0, ASSAULT_RIFLE, STANDARD, -1}, {1, PISTOL, STANDARD, -1}, {2, LMG, STANDARD, -1},
        {3, SNIPER, STANDARD, -1}, {4, MELEE, STANDARD, -1}, {5, SHOTGUN, STANDARD, -1},
        {6, LAUNCHER, STANDARD, -1}, {7, SMG, STANDARD, -1}, {8, ASSAULT_RIFLE, STANDARD, -1},
        {9, PISTOL, STANDARD, -1}, {10, ASSAULT_RIFLE, SIGNATURE, 0}, {11, LMG, SIGNATURE, 1},
        {12, SHOTGUN, SIGNATURE, 2}, {13, SNIPER, SIGNATURE, 3},
        {14, ASSAULT_RIFLE, WORLD_WAR_II, -1}, {15, SMG, WORLD_WAR_II, -1},
        {16, PISTOL, WORLD_WAR_II, -1}, {17, SNIPER, WORLD_WAR_II, -1},
        {18, SMG, WORLD_WAR_II, -1}, {19, PISTOL, WORLD_WAR_II, -1},
        {20, LAUNCHER, STANDARD, -1},
        {W_KESTREL, SMG, EVOLUTION_COLLECTION, -1},
        {W_TRIDENT, ASSAULT_RIFLE, EVOLUTION_COLLECTION, -1},
        {W_ATLAS, ASSAULT_RIFLE, EVOLUTION_COLLECTION, -1},
        {W_FRONTIER, SNIPER, EVOLUTION_COLLECTION, -1},
        {W_COACH, SHOTGUN, EVOLUTION_COLLECTION, -1},
        {W_MARSHAL, PISTOL, EVOLUTION_COLLECTION, -1},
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
        {W_ARSENAL_HG_01,PISTOL,STANDARD,-1},{W_ARSENAL_HG_02,PISTOL,STANDARD,-1},
        {W_ARSENAL_HG_03,PISTOL,STANDARD,-1},{W_ARSENAL_HG_04,PISTOL,STANDARD,-1},
        {W_ARSENAL_HG_05,PISTOL,STANDARD,-1},{W_ARSENAL_HG_06,PISTOL,STANDARD,-1},
        {W_ARSENAL_RV_01,PISTOL,STANDARD,-1},{W_ARSENAL_RV_02,PISTOL,STANDARD,-1},{W_ARSENAL_RV_03,PISTOL,STANDARD,-1},{W_ARSENAL_RV_04,PISTOL,STANDARD,-1},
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
        {W_EXP_WHIRLWIND,SMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_DOORBREAKER,SHOTGUN,EVOLUTION_COLLECTION,-1},
        {W_EXP_JACKHAMMER,SHOTGUN,EVOLUTION_COLLECTION,-1},
        {W_EXP_SAWBUCK,SHOTGUN,EVOLUTION_COLLECTION,-1},
        {W_EXP_SENTINEL,SNIPER,EVOLUTION_COLLECTION,-1},
        {W_EXP_WHITEOUT,SNIPER,EVOLUTION_COLLECTION,-1},
        {W_EXP_BLACKFIN,SNIPER,EVOLUTION_COLLECTION,-1},
        {W_EXP_CITADEL,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_CHAINSAW,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_LONGHORN,LMG,EVOLUTION_COLLECTION,-1},
        {W_EXP_MANTICORE,LAUNCHER,EVOLUTION_COLLECTION,-1},
        {W_EXP_FUSEBOX,LAUNCHER,EVOLUTION_COLLECTION,-1}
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
        {GT_SENTRY, "SENTRY TURRET", false}, {GT_DSHK, "DSHK 38", false}, {GT_DECOY, "HOLOGRAPHIC DECOY", false}
    };
    return defs;
}
const std::vector<AttachmentDef>& attachmentDefs() {
    static const std::vector<AttachmentDef> defs = [] {
        std::vector<AttachmentDef> d;
        auto add = [&](int id, Slot slot, const char* name, const char* desc, WeaponBits mask, long xp, Effects e, int optic = -1, bool suppressed = false) {
            d.push_back({id, slot, name, desc, mask, xp, e, optic, suppressed});
        };
        const WeaponBits optics = bit(0) | bit(1) | bit(5) | bit(7) | bit(8) | bit(9) | arsenalRifles | arsenalSmgs | arsenalShotguns | arsenalPrecision | arsenalLmgs | arsenalPistols | arsenalRevolvers | arsenalHeavy;
        Effects e;
        add(IRON_SIGHT, OPTIC, "IRON SIGHTS", "OPEN SIGHT PICTURE", optics, 0, e, OPT_IRON);
        add(RED_DOT, OPTIC, "RED DOT", "UNMAGNIFIED PRECISION SIGHT", optics, 400, e, OPT_REDDOT);
        add(ACOG, OPTIC, "ACOG", "MAGNIFIED COMBAT SIGHT", bit(0) | bit(7) | bit(8) | arsenalRifles | arsenalSmgs | arsenalPrecision | arsenalLmgs | arsenalHeavy, 1000, e, OPT_ACOG);
        add(SCOPE, OPTIC, "SCOPE", "LONG-RANGE MAGNIFICATION", snipers, 1800, e, OPT_SCOPE);
        e.damage = SUPPRESSOR_DMG_MUL; e.noise = .5f;
        add(SUPPRESSOR, MUZZLE, "SUPPRESSOR", "QUIETER SHOTS / LESS DAMAGE", (optics&~arsenalPistols&~arsenalRevolvers&~arsenalHeavy) | pistolMuzzles | bit(3), 600, e, -1, true);
        e = Effects(); e.recoil = RECOIL_GRIP_MUL; e.ads = 1.15f;
        add(FOREGRIP, UNDERBARREL, "FOREGRIP", "REDUCED RECOIL / SLOWER AIM", bit(0) | bit(5) | bit(7) | bit(8) | (arsenalRifles&~woodenRifle) | bit(W_ARSENAL_SMG_05) | bit(W_ARSENAL_SMG_07) | bit(W_ARSENAL_SG_04) | bit(W_ARSENAL_SR_05) | bit(W_ARSENAL_LMG_01) | bit(W_ARSENAL_LMG_04) | bit(W_ARSENAL_LMG_05), 200, e);
        e = Effects(); e.range = 1.18f; e.spread = .92f; e.ads = 1.12f; e.movement = .97f;
        add(LONG_BARREL, BARREL, "LONG BARREL", "MORE RANGE / SLOWER HANDLING", firearms&~arsenalPistols&~arsenalRevolvers&~arsenalHeavy, 800, e);
        e = Effects(); e.range = .85f; e.spread = 1.08f; e.ads = .86f; e.sprintDelay = .88f;
        add(COMPACT_BARREL, BARREL, "COMPACT BARREL", "FASTER HANDLING / LESS RANGE", firearms&~arsenalPistols&~arsenalRevolvers&~arsenalHeavy, 500, e);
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
        add(COMPENSATOR, MUZZLE, "COMPENSATOR", "LESS RECOIL / LOUDER SHOTS", (firearms&~arsenalPistols&~arsenalRevolvers&~arsenalHeavy)|pistolMuzzles, 450, e);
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
    if (isRemovedWeapon(w)) return false;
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
    for (int g = 0; g < 2; g++) {
        auto& c = l.build[g];
        if (!loadoutWeapon(c.weapon) || (g == 1 && c.weapon == l.build[0].weapon)) {
            c = WeaponConfig(); c.weapon = fallback(mode == OWNED ? &p.inventory : nullptr, g ? l.build[0].weapon : -1); fixes++;
        }
        fixes += normalize(c, &p.inventory, mode);
    }
    if (l.build[1].weapon == l.build[0].weapon) { l.build[1] = WeaponConfig(); l.build[1].weapon = fallback(&p.inventory, l.build[0].weapon); fixes++; }
    if (l.melee < 0 || l.melee > 1) set(l.melee, 0);
    if (l.grenade < 0 || l.grenade >= GT_DRONE) set(l.grenade, GT_FRAG);
    if (l.perk != 0) {
        const auto* pk = prog::progPerk(l.perk);
        if (!pk || p.level() < pk->minLevel) set(l.perk, 0);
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
    if (i.active < -1 || i.active >= (int)i.loadouts.size()) i.active = -1;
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
void migrateLegacy(prog::Profile& p) {
    p.inventory = Inventory();
    refreshUnlocks(p);
    int count = INITIAL_LOADOUTS;
    for (int n = INITIAL_LOADOUTS; n < prog::CLASS_SLOTS; n++) if (p.cls[n].used || p.activeClass == n) count = n + 1;
    p.inventory.loadouts.resize(count);
    for (int n = 0; n < count; n++) {
        const auto& c = p.cls[n]; auto& l = p.inventory.loadouts[n];
        l.name = c.used ? c.name : defaultLoadout(n).name;
        l.melee = c.melee; l.grenade = c.grenade; l.perk = c.perk;
        l.gadgets = {{c.grenade, GT_FRAG, GT_FLASH}}; normalizeGadgets(l.gadgets);
        const int guns[] = {c.primary, c.secondary};
        for (int g = 0; g < 2; g++) {
            const int w = guns[g];
            l.build[g] = fromLegacy(w, c.optic[g], c.supp[g], c.grip[g], validWeapon(w) ? p.camo[w] : 0, p.charm);
            for (int a : l.build[g].attachments) if (a) grantAttachment(p.inventory, w, a);
            grantSkin(p.inventory, w, l.build[g].skin); grantCharm(p.inventory, l.build[g].charm);
        }
    }
    p.inventory.active = p.activeClass >= 0 && p.activeClass < count ? p.activeClass : -1;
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
    else if (i.active > n) --i.active;
    return true;
}
bool activateLoadout(Inventory& i, int n) {
    if (n != -1 && !indexOk(i, n)) return false;
    i.active = n; return true;
}
const Loadout* activeLoadout(const Inventory& i) { return indexOk(i, i.active) ? &i.loadouts[i.active] : nullptr; }
} // namespace armory
