#include "armory.h"
#include "progression.h"
#include "game.h"
#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <iterator>

void logLine(const char* fmt, ...);

namespace {
int passed, failed;
void check(bool ok, const char* name) {
    if (ok) ++passed; else ++failed;
    logLine("[armorytest] %s %s", ok ? "PASS" : "FAIL", name);
}
bool approx(float a, float b) { return std::fabs(a - b) < .0001f; }
std::string checksum(std::string body) {
    unsigned h = 2166136261u;
    for (unsigned char c : body) { h ^= c; h *= 16777619u; }
    char b[32]; snprintf(b, sizeof b, "crc %08x\n", h); return body + b;
}
std::string bodyOf(const std::string& s) { return s.substr(0, s.rfind("crc ")); }
using Classes = std::array<armory::LegacyClass, armory::LEGACY_CLASS_COUNT>;
void dropLines(std::string& s, const std::string& prefix) {
    for (size_t at = s.find("\n" + prefix); at != std::string::npos; at = s.find("\n" + prefix)) s.erase(at + 1, s.find('\n', at + 1) - at);
}
// The pre-loadout records: five classes plus the selected class number on the cosmetics line.
std::string classRecords(const Classes& classes) {
    std::string out;
    for (int n = 0; n < armory::LEGACY_CLASS_COUNT; n++) {
        const auto& c = classes[n];
        char b[160];
        snprintf(b, sizeof b, "cn %d %s\ncl %d %d %d %d %d %d %d %d %d %d %d %d %d\n", n, c.name.c_str(), n, c.primary, c.secondary, c.melee, c.grenade,
            c.optic[0], c.supp[0], c.grip[0], c.optic[1], c.supp[1], c.grip[1], c.perk, c.used);
        out += b;
    }
    return out;
}
// Records that older files never had: gun list preferences and the third and fourth gun.
void dropFourGuns(std::string& s) {
    for (const char* prefix : {"gv ", "gf ", "gr "}) dropLines(s, prefix);
    for (int n = 0; n < armory::MAX_LOADOUTS; n++) for (int gun = 2; gun < armory::GUN_SLOTS; gun++) dropLines(s, "lc " + std::to_string(n) + " " + std::to_string(gun) + " ");
}
std::string legacy(const prog::Profile& p, const Classes& classes = Classes(), int activeClass = -1) {
    std::string s = prog::serialize(p);
    s = s.substr(0, s.find("armory "));
    // Version 1 predates both Armory and the independent Arsenal gadget kit.
    dropLines(s, "wk "); dropLines(s, "roster ");
    dropFourGuns(s);
    size_t cosm = s.find("\ncosm "); s.insert(s.find('\n', cosm + 1), " " + std::to_string(activeClass));
    s.replace(0, s.find('\n'), "BREACHPROF 1");
    return checksum(s + classRecords(classes));
}
void write(const std::string& p, const std::string& s) { std::ofstream f(p, std::ios::binary); f.write(s.data(), s.size()); }
std::string read(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
void removeFiles(const std::string& p) {
    for (const char* suffix : {"", ".bak", ".v1.bak", ".pre-loadout.bak", ".pre-fourguns.bak", ".corrupt", ".tmp"}) DeleteFileA((p + suffix).c_str());
}
}

int runArmoryTests() {
    using namespace armory;
    using prog::Profile;
    passed = failed = 0;
    logLine("[armorytest] ---- begin ----");
    {
        constexpr auto future=weaponBit(31)|weaponBit(32)|weaponBit(63)|weaponBit(64)|weaponBit(76);
        static_assert(future.test(31)&&future.test(32)&&future.test(63)&&future.test(64)&&future.test(76),"Weapon IDs must cross storage words without aliasing");
        WeaponBits bits=future;bits.set(32,false);bits.set(-1);bits.set(WEAPON_STORAGE_CAP);bits.set(96);
        check(bits.test(31)&&!bits.test(32)&&bits.test(63)&&bits.test(64)&&bits.test(76)&&bits.test(96)&&!bits.test(0)&&!bits.test(95),
              "ownership and attachment masks preserve IDs across 31/32 and 63/64 boundaries without wrapped shifts");
        check(bool(future&weaponBitsBelow(77))&&!bool(future&~weaponBitsBelow(77))&&bool(future&~weaponBitsBelow(76)),
              "registered-roster mask rejects future IDs without losing high ownership words");
        check(WEAPON_CAP>=77&&prog::WPN_MAX>=77&&UPG_SLOTS>=77,"inventory, XP and upgrades reserve every ID in the 50-weapon expansion");
    }
    {
        Profile p;
        check(p.weaponKeys[9]==W_RPG,"fresh profile equips RPG with the zero number key");
        check(assignWeaponKey(p.weaponKeys,0,W_RPG)&&p.weaponKeys[0]==W_RPG&&p.weaponKeys[9]==W_M4,
            "assigning a weapon swaps its old number slot without duplicate bindings");
        check(assignWeaponKey(p.weaponKeys,4,W_DEAGLE)&&p.weaponKeys[4]==W_DEAGLE,
            "previously unbound arsenal gun can replace any numbered slot");
        const auto keys=p.weaponKeys;
        check(!assignWeaponKey(p.weaponKeys,10,W_M4)&&!assignWeaponKey(p.weaponKeys,0,W_GARAND)&&p.weaponKeys==keys,
            "invalid slots and faction weapons cannot corrupt modern bindings");
        Profile restored;
        check(prog::parse(prog::serialize(p),restored)&&restored.weaponKeys==p.weaponKeys,
            "custom weapon order survives profile serialization");
        std::string old=bodyOf(prog::serialize(p));const auto start=old.find("wk ");old.erase(start,old.find('\n',start)-start+1);
        check(prog::parse(checksum(old),restored)&&restored.weaponKeys[9]==W_RPG,
            "existing version three profiles without weapon order retain safe defaults");
        p.weaponKeys={{-1,999,W_M4,W_M4,14,11,W_M24,W_M24,W_RPG,W_RPG}};normalizeWeaponKeys(p.weaponKeys);
        bool unique=true;for(int i=0;i<10;i++)for(int j=0;j<i;j++)unique&=p.weaponKeys[i]!=p.weaponKeys[j];
        check(unique&&p.weaponKeys[2]==W_M4&&p.weaponKeys[6]==W_M24&&p.weaponKeys[8]==W_RPG,
            "malformed bindings repair duplicates while preserving valid assigned slots");
    }
    {
        Profile p;
        check(p.inventory.loadouts.size() == INITIAL_LOADOUTS && p.inventory.active == -1, "three fresh loadouts preserve Arsenal deployment");
        bool access = weaponDefs().size() == WEAPON_COUNT;
        for (int w = 0; w < WEAPON_COUNT; w++) access &= ownsWeapon(p.inventory, w) && std::string(weaponName(w)) == WEAPONS[w].name;
        check(access, "all registered weapon IDs retain access and use existing names");
        check(weaponMeta(W_KATANA)->category == MELEE && weaponMeta(W_M320)->category == LAUNCHER && weaponMeta(W_THOMPSON)->category == SMG && weaponMeta(W_DEAGLE)->category == PISTOL && !weaponMeta(-1) && weaponMeta(W_RPG)->category == LAUNCHER && !weaponMeta(WEAPON_COUNT), "explicit metadata covers melee, launcher and WWII");
        bool evolutionOnly=true;
        for(int w=W_KESTREL;w<W_KESTREL+EVOLUTION_EXTRA_COUNT;++w){
            evolutionOnly &= weaponMeta(w)->collection==EVOLUTION_COLLECTION && !eligible(w,0) && !eligible(w,0,true,0) && !operatorCanUseWeapon(w,0);
            auto keys=p.weaponKeys;evolutionOnly &= !assignWeaponKey(keys,0,w);
        }
        check(evolutionOnly,"six Evolution weapons remain outside ordinary loadouts and bindings");
        check(eligible(W_M4, 3) && eligible(W_SPECTRE, 0) && !eligible(W_SPECTRE, 1) && !eligible(14, 0) && eligible(14, 0, true, 0) && !eligible(14, 0, true, 1), "mode and signature eligibility are separate from ownership");
        bool unsupported = true;
        for (int w : {(int)W_KATANA, (int)W_M320, 14, 15, 16, 17, 18, 19}) for (int slot = 0; slot < SLOT_COUNT; slot++)
            unsupported &= !slotSupported(w, slot) && compatible(w, slot, 0);
        check(unsupported, "melee, launcher and WWII reject unsupported slots but retain stock");
        check(equipmentDefs().size() == GT_COUNT && !equipmentDefs()[GT_DRONE].loadoutAllowed && !equipmentDefs()[GT_AIR].loadoutAllowed && !equipmentDefs()[GT_GUNSHIP].loadoutAllowed && !equipmentDefs()[GT_ANTIAIR].loadoutAllowed, "equipment remains a separate catalog with loadout rules");
    }
    {
        Profile p; auto& inv = p.inventory;
        inv.weapons[W_AK] = false;
        check(grantAttachment(inv, W_AK, LONG_BARREL) && grantSkin(inv, W_AK, 11) && grantCharm(inv, 7) && grantSticker(inv, 7), "explicit item grants accept an unowned base weapon");
        check(!ownsWeapon(inv, W_AK) && ownsAttachment(inv, W_AK, LONG_BARREL) && ownsSkin(inv, W_AK, 11) && ownsCharm(inv, 7), "ownership is independent across item types");
        check(grantAttachment(inv, W_KATANA, SUPPRESSOR) && ownsAttachment(inv, W_KATANA, SUPPRESSOR) && !compatible(W_KATANA, MUZZLE, SUPPRESSOR), "ownership and compatibility are independent");
        check(!grantAttachment(inv, W_M4, 999) && !grantSkin(inv, -1, 1) && !grantCharm(inv, 8) && !grantSticker(inv, 8), "unknown grants rejected");
        check(!ownsAttachment(inv, W_M4, FOREGRIP), "grip initially locked");
        p.wxp[W_M4] = 199; refreshUnlocks(p); check(!ownsAttachment(inv, W_M4, FOREGRIP), "grip remains locked below 200 XP");
        p.wxp[W_M4] = 200; refreshUnlocks(p); check(ownsAttachment(inv, W_M4, FOREGRIP), "legacy grip threshold retained");
        p.wxp[W_AK] = 400; refreshUnlocks(p);
        check(ownsAttachment(inv, W_AK, RED_DOT) && !ownsAttachment(inv, W_AK, ACOG) && !ownsWeapon(inv, W_AK), "optic XP grants do not grant the weapon");
        p.wxp[W_M4] = 600; refreshUnlocks(p);
        check(ownsAttachment(inv, W_M4, SUPPRESSOR) && !ownsAttachment(inv, W_DEAGLE, SUPPRESSOR), "suppressor unlock is per-weapon at 600 XP");
        p.wxp[W_M4] = 0; p.wxp[W_AK] = 0; refreshUnlocks(p);
        check(ownsAttachment(inv, W_M4, SUPPRESSOR) && ownsSkin(inv, W_AK, 11) && ownsCharm(inv, 7), "refresh never revokes earned or explicit grants");
        WeaponConfig c; c.weapon = W_M4; c.attachments[BARREL] = LONG_BARREL;
        auto compatibleOnly = c;
        check(normalize(compatibleOnly) == 0, "gameplay compatibility-only normalization ignores local ownership");
        check(normalize(c, &inv, OWNED) == 1 && c.attachments[BARREL] == 0, "owned normalization removes locked selections");
        c.attachments[OPTIC] = EXTENDED_MAG; c.attachments[MUZZLE] = 999; c.skin = 99; c.charm = -20; c.stickers[1] = 999;
        check(normalize(c) == 5 && normalize(c) == 0, "wrong-slot, unknown and out-of-range selections normalize idempotently");
        c.weapon = -99; c.attachments[BARREL] = LONG_BARREL;
        check(normalize(c) > 0 && c.weapon == W_M4 && c.attachments[BARREL] == 0, "unknown weapon falls back to a clean stock build");
        Inventory empty; empty.weapons.fill(false); empty.weapons[W_DEAGLE] = true;
        c.weapon = -99; normalize(c, &empty, COMPATIBILITY_ONLY);
        check(c.weapon == W_M4, "compatibility-only fallback does not consult account ownership");
        Loadout l; l.build[0].weapon = W_KATANA; l.build[1].weapon = W_KATANA; l.melee = 9; l.lethal = GT_DRONE;
        check(normalize(l, p) > 0 && l.build[0].weapon != l.build[1].weapon && l.build[0].weapon != W_KATANA && l.melee == 0 && l.lethal == GT_FRAG, "loadouts repair melee-in-gun-slot, duplicates and transient equipment");
        prog::sanitize(p);
        Profile q; check(prog::parse(prog::serialize(p), q) && !ownsWeapon(q.inventory, W_AK) && ownsAttachment(q.inventory, W_AK, LONG_BARREL) && ownsSkin(q.inventory, W_AK, 11) && ownsAttachment(q.inventory, W_KATANA, SUPPRESSOR), "independent grants survive profile round trip");
    }
    {
        bool stock = true;
        for (int w = 0; w < WEAPON_COUNT; w++) {
            WeaponConfig c; c.weapon = w;
            const auto r = resolve(c); const auto d = resolveWeapon(c); const auto& base = WEAPONS[w];
            stock &= r.magazine == base.magSize && approx(r.damage, base.damage) && approx(r.rpm, base.rpm) && approx(r.reload, base.reloadTime) &&
                approx(r.range, base.range) && approx(r.spreadHip, base.spreadHip) && approx(r.recoil, base.recoil) && approx(r.ads, weaponAdsSettleTime(w)) &&
                approx(r.sprintDelay, sprintFireDelay(w)) && approx(r.move, 1) && approx(r.noise, 1) && approx(d.headMul, base.headMul) && d.pellets == base.pellets;
        }
        check(stock, "stock builds borrow real base balance and handling for every weapon");
        WeaponConfig c; c.attachments[BARREL] = LONG_BARREL; c.attachments[MAGAZINE] = EXTENDED_MAG;
        auto r = resolve(c);
        check(r.range > WEAPONS[W_M4].range && r.ads > weaponAdsSettleTime(W_M4) && r.magazine == 42 && r.reload > WEAPONS[W_M4].reloadTime && r.move < 1, "long barrel and extended magazine apply benefits and costs");
        auto before = resolveWeapon(c);
        c.skin = 11; c.charm = 7; c.stickers = {1, 2, 3, 4};
        auto cosmetic = resolve(c); auto after = resolveWeapon(c);
        check(approx(cosmetic.damage, r.damage) && approx(cosmetic.ads, r.ads) && approx(cosmetic.range, r.range) && cosmetic.magazine == r.magazine && approx(after.spreadHip, before.spreadHip), "cosmetics never influence effective stats");
        c = WeaponConfig(); c.attachments[BARREL] = COMPACT_BARREL; c.attachments[STOCK] = LIGHTWEIGHT_STOCK; c.attachments[AMMUNITION] = SOFT_POINT_AMMO;
        r = resolve(c);
        check(r.damage > WEAPONS[W_M4].damage && r.range < WEAPONS[W_M4].range && r.ads < weaponAdsSettleTime(W_M4) && r.sprintDelay < sprintFireDelay(W_M4) && r.recoil > WEAPONS[W_M4].recoil && r.move > 1, "compact, lightweight and soft-point build has functional tradeoffs");
        c = WeaponConfig(); c.attachments[STOCK] = STABLE_STOCK; c.attachments[AMMUNITION] = HIGH_VELOCITY_AMMO; c.attachments[MAGAZINE] = QUICK_MAG;
        r = resolve(c);
        check(r.recoil < WEAPONS[W_M4].recoil && r.rpm < WEAPONS[W_M4].rpm && r.range > WEAPONS[W_M4].range && r.magazine == 24 && r.reload < WEAPONS[W_M4].reloadTime, "stable stock, high velocity and quick magazine affect actual values");
        c = fromLegacy(W_M4, OPT_IRON, true, true);
        r = resolve(c);
        check(r.optic == OPT_IRON && r.suppressed && approx(r.damage, WEAPONS[W_M4].damage * SUPPRESSOR_DMG_MUL) && approx(r.recoil, WEAPONS[W_M4].recoil * RECOIL_GRIP_MUL) && approx(r.noise, .5f), "legacy optic, suppressor and grip resolve without balance drift");
    }
    {
        Inventory i;
        i.loadouts[1].build[0].attachments[BARREL] = LONG_BARREL;
        i.loadouts[1].build[0].stickers[3] = 7;
        activateLoadout(i, 1);
        int n = duplicateLoadout(i, 1);
        check(n == 3 && i.loadouts[n].build[0].attachments[BARREL] == LONG_BARREL && i.loadouts[n].build[0].stickers[3] == 7 && i.active == 1, "duplicate copies complete builds without changing activation");
        check(renameLoadout(i, n, "  test!! name ") && i.loadouts[n].name == "TEST NAME" && !renameLoadout(i, -1, "X"), "rename sanitizes and bounds-checks");
        deleteLoadout(i, 0);
        check(i.active == 0 && i.loadouts[0].build[0].attachments[BARREL] == LONG_BARREL, "deleting earlier slot keeps the active build selected");
        check(createLoadout(i, "NEW") == 3 && !activateLoadout(i, 999) && i.active == 0, "create and invalid activate are safe");
        while (createLoadout(i) >= 0) {}
        check(i.loadouts.size() == MAX_LOADOUTS && duplicateLoadout(i, 0) == -1, "loadout cap is enforced");
        while (i.loadouts.size() > 1) deleteLoadout(i, 0);
        check(deleteLoadout(i, 0) && i.loadouts.size() == 1 && i.loadouts[0].build[0].attachments[BARREL] == 0 && activeLoadout(i), "deleting last loadout resets it to a playable default");
        check(activateLoadout(i, -1) && !activeLoadout(i) && !deleteLoadout(i, -1), "Arsenal activation sentinel and invalid delete are safe");
    }
    {
        Profile p;
        p.xp = prog::xpForLevel(35); p.charm = 3; p.wxp[W_M4] = 5000; p.camo[W_M4] = 7;
        Classes cls;
        for (int n = 0; n < LEGACY_CLASS_COUNT; n++) {
            cls[n].used = true; cls[n].name = "LEGACY " + std::to_string(n + 1);
            cls[n].primary = W_M4; cls[n].secondary = 9; // version 1 numbering: 9 was the DEAGLE
            cls[n].optic[0] = OPT_IRON; cls[n].supp[0] = true; cls[n].grip[0] = true;
            cls[n].melee = n % 2; cls[n].grenade = n % 3;
        }
        Profile q;
        bool ok = prog::parse(legacy(p, cls, 4), q);
        bool retained = ok && q.inventory.loadouts.size() == 5 && q.inventory.active == 4;
        for (int n = 0; retained && n < 5; n++) {
            const auto& l = q.inventory.loadouts[n];
            retained &= l.name == cls[n].name && l.build[1].weapon == W_DEAGLE && l.build[0].skin == 7 && l.build[0].charm == 3 &&
                l.build[0].attachments[OPTIC] == IRON_SIGHT && l.build[0].attachments[MUZZLE] == SUPPRESSOR && l.build[0].attachments[UNDERBARREL] == FOREGRIP &&
                l.gadgets[0] == cls[n].grenade && l.melee == cls[n].melee;
        }
        check(retained, "version 1 migrates all five used classes, active slot and legacy cosmetics losslessly");
        Profile three; check(prog::parse(legacy(Profile()), three) && three.inventory.loadouts.size() == 4 && three.inventory.active == 3 && three.inventory.loadouts[3].name == "ARSENAL", "unused legacy slots stay empty and the old start-weapon choice becomes its own class");
        Profile fourth; cls[4].used = false;
        check(prog::parse(legacy(p, cls, 3), fourth) && fourth.inventory.loadouts.size() == 4 && fourth.inventory.active == 3, "used fourth legacy class is retained independently");
        std::string text = prog::serialize(q); Profile r;
        check(prog::parse(text, r) && prog::serialize(r) == text, "migrated current-version round trip is byte-stable");
        Profile gadgetProfile=q;
        gadgetProfile.inventory.loadouts[0].gadgets={{GT_DRONE,GT_AIR,GT_DSHK}};
        gadgetProfile.arsenalGadgets={{GT_SMOKE,GT_GUNSHIP,GT_ANTIAIR}};
        check(prog::parse(prog::serialize(gadgetProfile),r)&&r.inventory.loadouts[0].gadgets==gadgetProfile.inventory.loadouts[0].gadgets&&r.inventory.loadouts[0].streaks==gadgetProfile.inventory.loadouts[0].streaks,
            "loadout gadget type IDs and scorestreak picks survive profile serialization");
        auto damagedKit=gadgetProfile;damagedKit.inventory.loadouts[0].gadgets={{999,GT_AIR,GT_AIR}};
        check(prog::parse(prog::serialize(damagedKit),r)&&r.inventory.loadouts[0].gadgets[1]==GT_AIR&&r.inventory.loadouts[0].gadgets[0]!=r.inventory.loadouts[0].gadgets[2]&&r.inventory.loadouts[0].gadgets[2]!=GT_AIR,
            "invalid and duplicate saved gadgets repair to distinct valid equipment");
        std::string oldBody=bodyOf(text);oldBody.replace(0,oldBody.find('\n'),"BREACHPROF 2");
        for(const char* prefix:{"lg ","lp ","ls ","wk ","roster ","owned_extra "})dropLines(oldBody,prefix);
        dropFourGuns(oldBody);
        size_t cosmAt=oldBody.find("\ncosm ");oldBody.insert(oldBody.find('\n',cosmAt+1)," -1");
        for(size_t n=0;n<q.inventory.loadouts.size();n++){
            size_t at=oldBody.find("\nll "+std::to_string(n)+" ")+1;
            oldBody.replace(at,oldBody.find('\n',at)-at,"ll "+std::to_string(n)+" 0 2 0");
        }
        oldBody.insert(oldBody.find("\narmory ")+1,classRecords(Classes()));
        check(prog::parse(checksum(oldBody),r)&&r.inventory.loadouts[0].gadgets[0]==GT_SMOKE&&r.inventory.loadouts[0].tactical==GT_SMOKE&&r.arsenalGadgets==std::array<int,3>{{GT_FRAG,GT_FLASH,GT_SMOKE}},
            "version 2 profiles migrate grenade choice and receive safe gadget defaults");
        auto missingKit=bodyOf(prog::serialize(gadgetProfile));size_t kitPos=missingKit.find("lg 0 ");missingKit.erase(kitPos,missingKit.find('\n',kitPos)-kitPos+1);
        Profile kitSentinel;kitSentinel.xp=123;
        check(!prog::parse(checksum(missingKit),kitSentinel)&&kitSentinel.xp==123,"incomplete current-version kit records reject without changing the profile");
        auto invalid = [&](const std::string& s) { Profile sentinel; sentinel.xp = 123; return !prog::parse(s, sentinel) && sentinel.xp == 123; };
        std::string body = bodyOf(text);
        std::string missing = body; size_t start = missing.find("lc 0 0 "); missing.erase(start, missing.find('\n', start) - start + 1);
        check(invalid(checksum(missing)), "checksummed incomplete loadout is rejected without touching destination");
        check(invalid(checksum(body + "xp 42\n")) && invalid(checksum(body + "oa 0 999\n")) && invalid(checksum(body + "future_key 1\n")), "duplicate, unknown grant and unrecognized record are rejected");
        std::string malformed = body; start = malformed.find("ll 0 "); malformed.replace(start, malformed.find('\n', start) - start, "ll 0 1");
        check(invalid(checksum(malformed)) && invalid(text + "trailing") && invalid(text.substr(0, text.size() - 1)), "malformed record, trailing data and truncated checksum are rejected");
        std::string future = body; future.replace(0, future.find('\n'), "BREACHPROF 99"); future = checksum(future);
        check(invalid(future), "future profile version is rejected by parser");
        Profile hostile = q; hostile.xp = -10; hostile.inventory.active = 999; hostile.inventory.loadouts[0].build[0].attachments[BARREL] = 999;
        check(prog::parse(prog::serialize(hostile), r) && r.xp == 0 && r.inventory.active == -1 && r.inventory.loadouts[0].build[0].attachments[BARREL] == 0, "known-version out-of-range selections are repaired");

        char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp);
        std::string dir = std::string(tmp) + "opencode"; CreateDirectoryA(dir.c_str(), nullptr);
        std::string path = dir + "\\armory-test-" + std::to_string(GetCurrentProcessId()) + ".dat";
        removeFiles(path);
        const std::string v1 = legacy(p); write(path, v1);
        check(prog::loadFrom(path, r) == prog::PL_OK && prog::saveTo(r, path) && read(path + ".v1.bak") == v1 && read(path + ".bak") == v1, "first migration save preserves exact original in permanent v1 backup");
        r.xp += 1; check(prog::saveTo(r, path) && read(path + ".v1.bak") == v1, "subsequent saves preserve permanent migration backup");
        std::string backup = read(path + ".bak");
        write(path, "truncated");
        check(prog::loadFrom(path, r) == prog::PL_RECOVERED_BAK && prog::saveTo(r, path) && read(path + ".bak") == backup, "corrupt recovery followed by save never clobbers good backup");
        write(path, future); std::string futureBackup = read(path + ".bak");
        check(prog::loadFrom(path, r) == prog::PL_UNSUPPORTED_VERSION && r.storageReadOnly && !prog::saveTo(r, path) && !prog::saveTo(q, path) && read(path) == future && read(path + ".bak") == futureBackup, "future-version load is read-only and direct saves cannot overwrite it");
        DeleteFileA(path.c_str()); write(path + ".bak", future);
        check(prog::loadFrom(path, r) == prog::PL_UNSUPPORTED_VERSION && !prog::saveTo(q, path), "future-version backup is protected when primary is missing");
        removeFiles(path); write(path, text.substr(0, text.size() / 2));
        check(prog::loadFrom(path, r) == prog::PL_CORRUPT_DEFAULTS && r.inventory.loadouts.size() == 3, "truncated primary without backup loads safe Armory defaults");
        removeFiles(path);
    }
    {
        bool ok=true;
        for(int w=W_ARSENAL_SMG_01;w<=W_ARSENAL_SMG_08;w++) {
            const auto* meta=weaponMeta(w);
            ok&=meta&&meta->category==SMG&&compatible(w,OPTIC,RED_DOT)&&compatible(w,MAGAZINE,EXTENDED_MAG);
            ok&=compatible(w,UNDERBARREL,FOREGRIP)==(w==W_ARSENAL_SMG_05||w==W_ARSENAL_SMG_07);
            ok&=weaponCanGrip(w)==(w==W_ARSENAL_SMG_05||w==W_ARSENAL_SMG_07);
        }
        check(ok,"eight SMGs retain their category; Rook and Badger accept foregrips");
        check(weaponStockOptic(W_ARSENAL_SMG_01)==OPT_IRON&&weaponStockOptic(W_ARSENAL_SMG_03)==OPT_IRON&&
            weaponStockOptic(W_ARSENAL_SMG_04)==OPT_REDDOT,"SMG stock optics match their authored sights");
        bool pumps=true;
        for(int w:{W_ARSENAL_SG_01,W_ARSENAL_SG_02,W_ARSENAL_SG_03,W_ARSENAL_SG_05,W_ARSENAL_SG_06}){
            const auto* meta=weaponMeta(w);
            pumps&=meta&&meta->category==SHOTGUN&&compatible(w,OPTIC,RED_DOT)&&!compatible(w,OPTIC,ACOG)&&
                !compatible(w,MAGAZINE,EXTENDED_MAG)&&!compatible(w,MAGAZINE,QUICK_MAG)&&!weaponCanGrip(w);
        }
        check(pumps,"tube shotguns retain their category and reject detachable magazines and pump-blocking foregrips");
        check(weaponMeta(W_ARSENAL_SR_01)->category==SNIPER&&weaponStockOptic(W_ARSENAL_SR_01)==OPT_SCOPE&&
              compatible(W_ARSENAL_SR_01,OPTIC,ACOG)&&compatible(W_ARSENAL_SR_01,OPTIC,SCOPE)&&
              compatible(W_ARSENAL_SG_04,MAGAZINE,EXTENDED_MAG)&&weaponCanGrip(W_ARSENAL_SG_04)&&
              !compatible(W_ARSENAL_SG_03,STOCK,STABLE_STOCK)&&weaponStockOptic(W_ARSENAL_SG_06)==OPT_REDDOT,
              "fifth batch uses authored optic, box-magazine and fixed bullpup stock compatibility");
        bool precision=true;
        for(int w=W_ARSENAL_SR_01;w<=W_ARSENAL_SR_06;w++)precision&=weaponMeta(w)->category==SNIPER&&weaponStockOptic(w)==OPT_SCOPE&&
            compatible(w,OPTIC,SCOPE)&&compatible(w,OPTIC,ACOG)&&weaponCanGrip(w)==(w==W_ARSENAL_SR_05);
        check(precision&&!compatible(W_ARSENAL_SR_03,MAGAZINE,EXTENDED_MAG)&&!compatible(W_ARSENAL_SR_03,STOCK,STABLE_STOCK),
              "all six precision rifles retain scoped category and authored magazine/stock/underbarrel compatibility");
        bool lmgs=true;
        for(int w=W_ARSENAL_LMG_01;w<=W_ARSENAL_LMG_06;w++)lmgs&=weaponMeta(w)->category==LMG&&weaponStockOptic(w)==OPT_REDDOT&&
            compatible(w,OPTIC,ACOG)&&weaponCanGrip(w)==(w==W_ARSENAL_LMG_01||w==W_ARSENAL_LMG_04||w==W_ARSENAL_LMG_05)&&
            compatible(w,MAGAZINE,EXTENDED_MAG)==(w>=W_ARSENAL_LMG_04);
        check(lmgs,"six LMGs retain class optics and their fixed or configurable feed containers");
        bool revolvers=true;
        for(int w=W_ARSENAL_RV_01;w<=W_ARSENAL_RV_04;w++)revolvers&=weaponMeta(w)->category==PISTOL&&weaponStockOptic(w)==OPT_IRON&&
            compatible(w,OPTIC,RED_DOT)&&!compatible(w,OPTIC,ACOG)&&!compatible(w,MUZZLE,SUPPRESSOR)&&!compatible(w,MUZZLE,COMPENSATOR)&&
            !compatible(w,MAGAZINE,EXTENDED_MAG)&&!compatible(w,MAGAZINE,QUICK_MAG)&&!compatible(w,BARREL,LONG_BARREL)&&!weaponCanGrip(w);
        check(revolvers,"revolvers preserve their fixed cylinders, open sights and compact optic adapters");
        bool heavy=true;
        for(int w=W_ARSENAL_SP_01;w<=W_ARSENAL_SP_04;w++)heavy&=weaponStockOptic(w)==OPT_REDDOT&&compatible(w,OPTIC,ACOG)&&
            !compatible(w,MUZZLE,SUPPRESSOR)&&!compatible(w,MAGAZINE,EXTENDED_MAG)&&!compatible(w,MAGAZINE,QUICK_MAG)&&!compatible(w,BARREL,LONG_BARREL)&&!weaponCanGrip(w);
        bool added=weaponMeta(W_VIPER9)->category==PISTOL&&weaponMeta(W_TRIAD)->category==ASSAULT_RIFLE&&weaponMeta(W_HELION)->category==ASSAULT_RIFLE&&weaponMeta(W_SKIPJACK)->category==LAUNCHER;
        for(int w:{(int)W_VIPER9,(int)W_TRIAD,(int)W_HELION,(int)W_SKIPJACK,(int)W_EXP_WHIRLWIND,(int)W_EXP_JACKHAMMER,(int)W_EXP_BLACKFIN,(int)W_EXP_FUSEBOX}){
            added&=weaponMeta(w)->collection==STANDARD&&loadoutGun(w)&&compatible(w,MUZZLE,SUPPRESSOR)==weaponCanSuppress(w)&&compatible(w,UNDERBARREL,FOREGRIP)==weaponCanGrip(w);
            for(int item:{(int)RED_DOT,(int)ACOG})added&=!compatible(w,OPTIC,item)||weaponOpticOf(w,item-IRON_SIGHT)==item-IRON_SIGHT;
        }
        check(added,"the four new and four returning guns are loadout guns whose parts all fit");
        check(heavy&&weaponMeta(W_ARSENAL_SP_01)->category==LAUNCHER&&weaponMeta(W_ARSENAL_SP_03)->category==LAUNCHER&&weaponMeta(W_ARSENAL_SP_02)->category==LMG&&weaponMeta(W_ARSENAL_SP_04)->category==ASSAULT_RIFLE,
              "specialty weapons retain their class, fixed feed modules and authored optic bridges");
    }
    logLine("[armorytest] %d passed, %d failed", passed, failed);
    return failed;
}

#ifdef ARMORY_TEST_STANDALONE
void logLine(const char* fmt, ...) { va_list args; va_start(args, fmt); vprintf(fmt, args); va_end(args); putchar('\n'); }
// The isolated runner links weapon_logic's pure helpers; entering its Game adapter is a test error.
int weaponMagSize(const WeaponState&, int) { std::abort(); }
float weaponReloadScale(const WeaponState&, int) { std::abort(); }
int main() { return runArmoryTests() + runProgTests(); }
#endif
