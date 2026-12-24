// --loadout-test: mode policy, the single apply path, the carry rule, presets and old-profile migration.
#include "game.h"
#include "armory_game.h"
#include "mapdef.h"
#include <algorithm>
#include <memory>
#include <set>

int runLoadoutTests(Game&) {
    using namespace loadout;
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? passed : failed)++;
        logLine("[loadout-test] %s %s", ok ? "PASS" : "FAIL", name);
    };
    const auto settings = g_set;
    const auto profile = prog::g_prof;
    const auto upgrades = g_upgLocal;
    const bool readOnly = prog::g_profReadOnly, dirty = prog::g_profDirty;
    prog::g_profReadOnly = true;
    prog::g_prof = prog::Profile();
    prog::g_prof.xp = prog::xpForLevel(prog::MAX_LEVEL);
    for (auto& xp : prog::g_prof.wxp) xp = 10000;
    armory::refreshUnlocks(prog::g_prof);
    g_upgLocal = UpgLevels();
    g_set.skin = 0; g_set.primary = W_M4; g_set.practiceAllWeapons = true;
    g_set.key[ACT_KNIFE] = 'V';

    // ---------------------------------------------------------------- policy table
    {
        auto policy = [](int game, int pvp, Role role = ROLE_PLAYER) { return loadoutPolicy({game, pvp}, role); };
        auto all = [](const LoadoutPolicy& p, SlotRule rule, Slot first, Slot last) {
            for (int s = first; s <= last; ++s) if (p.slot[s] != rule) return false;
            return true;
        };
        auto full = [&](const LoadoutPolicy& p) { return all(p, loadout::EDITABLE, SLOT_GUNS, SLOT_STREAKS) && p.kit == KIT_PLAYER && p.splitEquipment && !p.stockBuilds; };
        bool open = full(policy(MODE_SURVIVAL, -1)) && full(policy(MODE_ZOMBIE, -1)) && full(policy(MODE_PRACTICE, -1)) && full(policy(MODE_DEATHMATCH, -1));
        for (int mode : {PVP_TDM, PVP_FFA, PVP_DOM, PVP_SND, PVP_HP, PVP_CASTEL, PVP_TRAIN}) open &= full(policy(MODE_PRACTICE, mode));
        check("solo and ordinary PvP modes allow a full create-a-class", open);
        check("only Practice offers the all-weapons option",
            policy(MODE_PRACTICE, -1).allWeaponsOption && !policy(MODE_SURVIVAL, -1).allWeaponsOption && !policy(MODE_PRACTICE, PVP_TDM).allWeaponsOption);
        const auto ex = policy(MODE_EXTRACTION, -1);
        check("Extraction fixes the weapons and keeps perks and scorestreaks", all(ex, loadout::FIXED, SLOT_GUNS, SLOT_MELEE) &&
            all(ex, loadout::EDITABLE, SLOT_LETHAL, SLOT_STREAKS) && ex.kit == KIT_EXTRACTION && ex.net == ARMORY_NET_EXTRACTION && ex.splitEquipment);
        const auto ww2 = policy(MODE_PRACTICE, PVP_WW2);
        check("World War fixes faction weapons and keeps the rest", all(ww2, loadout::FIXED, SLOT_GUNS, SLOT_MELEE) &&
            all(ww2, loadout::EDITABLE, SLOT_LETHAL, SLOT_STREAKS) && ww2.kit == KIT_WORLD_WAR && ww2.stockBuilds && ww2.net == ARMORY_NET_WW2);
        const auto santa = policy(MODE_PRACTICE, PVP_CHRISTMAS);
        check("Christmas assigns its kit and accepts any registered weapon", santa.net == ARMORY_NET_JUGGERNAUT && !santa.anyEditable());
        const auto survivor = policy(MODE_PRACTICE, PVP_INFECTION), infected = policy(MODE_PRACTICE, PVP_INFECTION, ROLE_INFECTED);
        check("Infection survivors choose guns without explosives, perks and streaks; the infected nothing",
            all(survivor, loadout::EDITABLE, SLOT_GUNS, SLOT_GUNS) && all(survivor, loadout::HIDDEN, SLOT_MELEE, SLOT_FIELD_UPGRADE) &&
            survivor.gunBlocked(W_RPG) && survivor.gunBlocked(W_M320) && !survivor.gunBlocked(W_M134) && !policy(MODE_PRACTICE, PVP_TDM).gunBlocked(W_RPG) &&
            all(survivor, loadout::EDITABLE, SLOT_PERKS, SLOT_STREAKS) && !infected.anyEditable() && infected.kit == KIT_INFECTED);
        const int assigned[] = {PVP_EVOLUTION, PVP_ROCKET_RIOT, PVP_KNOCKOUT, PVP_KNIVES, PVP_CHRISTMAS, PVP_HUNT};
        const Kit kits[] = {KIT_EVOLUTION, KIT_ROCKET, KIT_ROCKET, KIT_KNIVES, KIT_CHRISTMAS, KIT_HUNT};
        bool locked = true;
        for (int i = 0; i < 6; ++i) {
            const auto p = policy(MODE_PRACTICE, assigned[i]);
            locked &= !p.anyEditable() && p.kit == kits[i] && !p.splitEquipment && p.reason[0] != 0;
        }
        check("arcade modes assign the whole kit and say why", locked);
    }

    // ---------------------------------------------------------------- slot rules, presets
    {
        armory::Loadout l;
        check("setEquipment files an item into its own slot", armory::setEquipment(l, GT_SMOKE) && l.tactical == GT_SMOKE && l.gadgets[0] == GT_SMOKE &&
            armory::setEquipment(l, GT_SENTRY) && l.fieldUpgrade == GT_SENTRY && l.lethal == GT_FRAG && !armory::setEquipment(l, GT_AIR));
        l.perks = {{PERK_SILENT, PERK_REGEN, PERK_REGEN}};
        l.streaks = {{armory::SS_UAV, armory::SS_UAV, 99}};
        l.lethal = GT_SMOKE; l.tactical = GT_DRONE; l.fieldUpgrade = GT_FRAG;
        armory::normalize(l, prog::g_prof);
        const std::set<int> streaks(l.streaks.begin(), l.streaks.end());
        check("perk tiers, unique scorestreaks and equipment classes are enforced",
            l.perks[0] == 0 && l.perks[1] == PERK_REGEN && l.perks[2] == 0 && streaks.size() == 3 && !streaks.count(armory::SS_NONE) &&
            l.lethal == GT_FRAG && l.tactical == GT_FLASH && l.fieldUpgrade == GT_DRONE);
        bool presets = true;
        for (int n = 0; n < armory::PRESET_COUNT; ++n) {
            armory::Loadout copy = armory::presetLoadout(n);
            presets &= armory::normalize(copy, prog::g_prof) == 0;
        }
        check("all five preset classes are already valid", presets);
        armory::Inventory inv;
        check("a preset can be selected and copied into a custom slot",
            armory::activateLoadout(inv, armory::PRESET_BASE + 2) && armory::activeLoadout(inv) &&
            armory::activeLoadout(inv)->build[0].weapon == armory::presetLoadout(2).build[0].weapon &&
            armory::copyPreset(inv, 2, 1) && inv.loadouts[1].build[0].weapon == armory::presetLoadout(2).build[0].weapon);
        while (armory::createLoadout(inv) >= 0) {}
        check("ten custom slots", inv.loadouts.size() == 10);
    }

    // ---------------------------------------------------------------- live apply path
    auto fixture = std::make_unique<Game>();
    auto& g = *fixture;
    auto& inv = prog::g_prof.inventory;
    inv.active = 0;
    inv.loadouts[0].build[0] = armory::WeaponConfig(); inv.loadouts[0].build[0].weapon = W_MP7;
    inv.loadouts[0].build[1] = armory::WeaponConfig(); inv.loadouts[0].build[1].weapon = W_DEAGLE;
    inv.loadouts[0].melee = 1;
    armory::setEquipment(inv.loadouts[0], GT_SMOKE);
    auto deploy = [&](int mode) {
        g.pvpStop(); g.mapIndex = MAP_STREET; g.gameMode = (GameMode)mode; g.startWeapon = g_set.primary; g.deploy();
        g.clearGameplayInput();
    };
    auto press = [&](char key) {
        g.weapons[g.curWeapon].switchTimer = 0; g.throwTimer = g.meleeTimer = 0;
        g.clearGameplayInput(); g.pressed[(unsigned char)key] = true; g.updateWeapons(.016f); g.clearGameplayInput();
    };

    deploy(MODE_SURVIVAL);
    check("deploy issues the class and its held equipment", g.curWeapon == W_MP7 && g.lastWeapon == W_DEAGLE && g.grenadeType == GT_FRAG &&
        g.armoryMelee == 1 && g.liveLoadout.tactical == GT_SMOKE && g.prt.spawnApplied);
    check("only the class weapons are carried", g.loadoutCarryActive() && g.loadoutWeapons() == std::vector<int>({W_MP7, W_DEAGLE, W_SPAS, W_M24, W_KATANA}) &&
        g.weaponRows() == 5 && !g.loadoutCarries(W_AK) && !g.loadoutCarries(W_M4));
    press('2'); const bool second = g.curWeapon == W_DEAGLE;
    press('3'); const bool third = g.curWeapon == W_SPAS;
    press('4'); const bool fourth = g.curWeapon == W_M24;
    press('5'); const bool fifth = g.curWeapon == W_KATANA;
    press('1'); const bool first = g.curWeapon == W_MP7;
    check("number keys are 1 to 4 for the guns and 5 for melee", first && second && third && fourth && fifth);
    press('6');
    g.weapons[g.curWeapon].switchTimer = 0; g.switchWeapon(W_AK);
    check("weapons outside the class cannot be selected", g.curWeapon == W_MP7);
    check("the wheel cycles only the class", g.nextMatchWeapon(W_MP7, 1) == W_DEAGLE && g.nextMatchWeapon(W_KATANA, 1) == W_MP7);

    g.loadoutGrant(W_AK); press('6');
    check("a bought weapon joins the carried list on the next key", g.curWeapon == W_AK && g.loadoutCarries(W_AK));
    g.weapons[W_MP7].mag = 1; g.weapons[W_MP7].reserve = 0;
    g.player.health = 0; g.state = ST_DEAD;
    check("a grace swap is refused while dead", !applyLoadout(g, inv.loadouts[1], ApplyWhen::GraceSwap));
    g.respawnPlayer();
    check("respawn refills the class and drops pickups", g.curWeapon == W_MP7 && !g.loadoutCarries(W_AK) &&
        g.weapons[W_MP7].mag == weaponMagSize(g.weapons[W_MP7], W_MP7) && g.weapons[W_MP7].reserve == WEAPONS[W_MP7].startReserve);

    armory::Loadout sniper = armory::presetLoadout(2);
    const bool swapped = applyLoadout(g, sniper, ApplyWhen::GraceSwap);
    check("a grace swap replaces the live class", swapped && g.curWeapon == sniper.build[0].weapon && g.lastWeapon == sniper.build[1].weapon &&
        g.loadoutCarries(sniper.build[0].weapon) && !g.loadoutCarries(W_SPAS) && g.armoryMelee == sniper.melee);
    check("with the combat knife, key 5 strikes instead of switching",
        g.loadoutKeyWeapon(4) == (sniper.melee ? W_KATANA : KEY_KNIFE));
    if (!sniper.melee) {
        const int held = g.curWeapon; press('5');
        check("the knife key keeps the gun in hand", g.curWeapon == held);
    }

    deploy(MODE_ZOMBIE);
    check("Zombie deploys the secondary first", g.curWeapon == W_DEAGLE && g.loadoutKeyWeapon(0) == W_MP7);

    deploy(MODE_PRACTICE);
    check("Practice keeps the whole arsenal by default", !g.loadoutCarryActive() && g.loadoutCarries(W_M24) && g.weaponRows() > 3);
    g_set.practiceAllWeapons = false;
    check("Practice can be limited to the class", g.loadoutCarryActive() && !g.loadoutCarries(W_AK));
    g_set.practiceAllWeapons = true;

    inv.active = -1; deploy(MODE_SURVIVAL);
    check("with no class selected the arsenal stays open", !g.loadoutCarryActive() && g.loadoutCarries(W_M24) && g.curWeapon == g_set.primary);
    inv.active = armory::PRESET_BASE; deploy(MODE_SURVIVAL);
    check("a preset class deploys like a custom one", g.loadoutCarryActive() && g.curWeapon == armory::presetLoadout(0).build[0].weapon);
    inv.active = 0;

    // ---------------------------------------------------------------- mode-assigned kits
    const auto* map = mapDefByKey("foundry");
    check("authored arena exists", map != nullptr);
    if (map) {
        auto match = [&](int mode) {
            g.pvpStop(); g.mapIndex = map->id; g.gameMode = MODE_PRACTICE; g.startWeapon = g_set.primary;
            g.resetGame(); g.state = ST_PLAY; g.pvpStart((PvpMode)mode); g.respawnPlayer();
        };
        match(PVP_TDM);
        check("an ordinary match issues the class and nothing else", g.loadoutCarryActive() && g.curWeapon == W_MP7 && !g.loadoutCarries(W_AK));
        match(PVP_KNIVES);
        check("an assigned-kit mode ignores the class and refuses a grace swap",
            !g.loadoutCarryActive() && !g.prt.spawnApplied && !applyLoadout(g, sniper, ApplyWhen::GraceSwap));
        if (const auto* riot = mapDefByKey("rocket_riot")) map = riot;   // the mode only runs in its own arena
        match(PVP_ROCKET_RIOT);
        check("Rocket Riot still issues the RPG", !g.loadoutCarryActive() && g.curWeapon == W_RPG);
        map = mapDefByKey("foundry");
        match(PVP_EVOLUTION);
        check("Evolution still follows its own ladder", !g.loadoutCarryActive() && g.pvpEvolutionAllowedWeapon(g.curWeapon) && !g.prt.spawnApplied);
        match(PVP_WW2);
        check("World War still issues faction weapons", !g.loadoutCarryActive() && !g.prt.spawnApplied && g.weaponRows() >= 2);
        g.pvpStop();
        deploy(MODE_SURVIVAL);
        check("leaving a mode-kit match restores the class", g.loadoutCarryActive() && g.curWeapon == W_MP7);
    }

    // ---------------------------------------------------------------- equipment, field upgrade, perks, scorestreaks
    {
        armory::Loadout l;
        l.build[0].weapon = W_M4; l.build[1].weapon = W_MP7;
        armory::setEquipment(l, GT_SMOKE); armory::setEquipment(l, GT_DSHK);
        l.perks = {{PERK_FAST_SPRINT, PERK_HARDENED, PERK_GHOST}};
        l.streaks = {{armory::SS_AIR_SUPPORT, armory::SS_GUNSHIP, armory::SS_UAV}};
        inv.loadouts[0] = l; inv.active = 0;
        deploy(MODE_SURVIVAL);
        check("two long guns need no perk", g.curWeapon == W_M4 && g.lastWeapon == W_MP7 && g.modesSwitchMul() == 1.f);
        inv.loadouts[0].perks[0] = PERK_OVERKILL; deploy(MODE_SURVIVAL);
        g.weapons[W_M4].switchTimer = 0; g.switchWeapon(W_MP7);
        const float raised = g.weapons[W_MP7].switchTimer; g.updateWeapons(.1f);
        check("Overkill switches weapons 50% faster", std::fabs(raised - g.weapons[W_MP7].switchTimer - .15f) < .001f);
        {   // every gun type in every slot spawns exactly as chosen
            bool exact = true;
            const armory::Loadout saved = inv.loadouts[0];
            for (const auto& gun : armory::weaponDefs()) if (armory::loadoutGun(gun.weapon) && armory::eligible(gun.weapon, g_set.skin))
                for (int slot = 0; slot < armory::GUN_SLOTS; ++slot) {
                    armory::Loadout pick;
                    armory::WeaponConfig build; build.weapon = gun.weapon;
                    armory::equipGun(pick, slot, build);
                    inv.loadouts[0] = pick; deploy(MODE_SURVIVAL);
                    const std::vector<int> held = g.loadoutWeapons();
                    bool same = held.size() == armory::GUN_SLOTS && pick.build[slot].weapon == gun.weapon;
                    for (int n = 0; same && n < armory::GUN_SLOTS; ++n) same &= held[n] == pick.build[n].weapon && g.loadoutKeyWeapon(n) == held[n];
                    exact &= same;
                }
            check("any gun in any slot spawns exactly as chosen", exact);
            inv.loadouts[0] = saved; inv.loadouts[0].perks[0] = PERK_OVERKILL; deploy(MODE_SURVIVAL);
        }
        check("the class carries lethal, tactical and field upgrade", g.gadgetSlots() == 3 && g.gadgetSlot(0) == GT_FRAG &&
            g.gadgetSlot(1) == GT_SMOKE && g.gadgetSlot(2) == GT_DSHK && g.grenadeType == GT_FRAG);
        check("the class perks drive the hooks", g.hasPerk(PERK_GHOST) && g.hasPerk(PERK_HARDENED) && !g.hasPerk(PERK_SILENT) && g.modesSprintMul() == 1.0f);
        g.dshk.charges = 0; g.fieldUpgradeTick(30.f);
        const float half = g.fieldCharge();
        g.fieldUpgradeTick(61.f);
        check("a spent field upgrade recharges over time to one charge", half > .2f && half < .5f && g.dshk.charges == 1 && g.fieldCharge() == 1.f);
        check("co-op support is earned from kills", g.grenadeCount(GT_AIR) == 0 && g.streakReady().empty() && !g.airReserve(1, g.airLife(1)));
        g.kills = 8;
        check("eight kills earn one air strike", g.grenadeCount(GT_AIR) == 1 && g.airReserve(1, g.airLife(1)) && !g.airReserve(1, g.airLife(1)));

        PvpMatch m; m.mode = PVP_TDM; m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        const int picks[3] = {STK_CUAV, STK_AIR, STK_GUNSHIP};
        m.ms.setLoadout(1, 1u << PERK_GHOST, picks);
        for (int i = 0; i < 8; ++i) m.ms.onKill(m, 1, 2);
        check("score awards the chosen streaks only", m.ms.hasStreak(1, STK_CUAV) && m.ms.hasStreak(1, STK_AIR) &&
            !m.ms.hasStreak(1, STK_UAV) && !m.ms.hasStreak(1, STK_GUNSHIP));
        check("aircraft are consumed only on authorization", !m.ms.useStreak(m, 1, STK_AIR, Vec3(), 0) && m.ms.consumeStreak(1, STK_AIR) && !m.ms.hasStreak(1, STK_AIR));
        PvpMatch copy; copy.mode = PVP_TDM;
        check("score and perks replicate", modeDecode(modeEncode(m).c_str(), copy) && copy.ms.find(1) &&
            copy.ms.find(1)->score == m.ms.find(1)->score && perkIn(copy.ms.find(1)->perks, PERK_GHOST));
        const int before = m.ms.find(1)->score;
        m.ms.onKill(m, 1, 2, false); const bool unscored = m.ms.find(1)->score == before;
        m.ms.onKill(m, 2, 1);
        check("streak weapons add no score and death resets it", unscored && m.ms.find(1)->score == 0 && m.ms.hasStreak(1, STK_CUAV));
        inv.active = 0;
    }

    // ---------------------------------------------------------------- profile migration
    {
        auto checksum = [](const std::string& body) {
            unsigned h = 2166136261u;
            for (unsigned char c : body) { h ^= c; h *= 16777619u; }
            char b[32]; snprintf(b, sizeof b, "crc %08x\n", h);
            return body + b;
        };
        // Rewrites the current text into the previous schema (classes, one gadget kit per slot, one grenade).
        auto oldText = [&](int slots, int active, int held, const char* kit, const char* arsenal) {
            prog::Profile p;
            p.inventory.loadouts.resize(armory::MAX_LOADOUTS);
            std::string s = prog::serialize(p);
            s.erase(s.rfind("crc "));
            for (const char* key : {"gv ", "gf ", "gr "}) {   // the gun list preferences came later
                const size_t at = s.find(std::string("\n") + key) + 1;
                s.erase(at, s.find('\n', at) - at + 1);
            }
            const size_t end = s.find("\nln 0 ") + 1;
            std::string head = s.substr(0, end);
            head.replace(0, head.find('\n'), "BREACHPROF 16");
            const size_t roster = head.find("\nroster ") + 1;   // version 16 knew 87 guns; the loader refuses more
            head.replace(roster, head.find('\n', roster) - roster, "roster 87");
            const size_t cosm = head.find("\ncosm ");
            head.insert(head.find('\n', cosm + 1), " -1");
            head.insert(head.find("\nwk") + 1, std::string("gk ") + arsenal + "\n");
            const size_t armoryAt = head.find("\narmory ") + 1;
            head.replace(armoryAt, head.find('\n', armoryAt) - armoryAt, "armory " + std::to_string(slots) + " " + std::to_string(active));
            std::string classes;
            for (int n = 0; n < armory::LEGACY_CLASS_COUNT; ++n)
                classes += "cn " + std::to_string(n) + " CLASS\ncl " + std::to_string(n) + " 0 4 0 0 -1 0 0 -1 0 0 0 0\n";
            head.insert(head.find("\narmory ") + 1, classes);
            for (int n = 0; n < slots; ++n) {
                const std::string i = std::to_string(n);
                head += "ln " + i + " OLD " + i + "\nll " + i + " 0 " + std::to_string(held) + " 0\nlg " + i + " " + kit + "\n";
                for (int gun = 0; gun < 2; ++gun) head += "lc " + i + " " + std::to_string(gun) + " " + std::to_string(gun ? W_DEAGLE : W_M4) +
                    " 0 0 0 0 0 0 0 0 -1 0 0 0 0\n";
            }
            return checksum(head);
        };
        prog::Profile q;
        const std::string kit = std::to_string(GT_FRAG) + " " + std::to_string(GT_AIR) + " " + std::to_string(GT_SENTRY);
        const std::string old = oldText(3, 1, GT_SENTRY, kit.c_str(), "0 1 2");
        const bool parsed = prog::parse(old, q);
        check("a previous-version profile loads", parsed);
        if (parsed) {
            const auto& l = q.inventory.loadouts[1];
            check("old kits become equipment, field upgrade and scorestreak picks", q.inventory.active == 1 && q.inventory.loadouts.size() == 3 &&
                l.gadgets[0] == GT_SENTRY && l.lethal == GT_FRAG && l.tactical == GT_FLASH && l.fieldUpgrade == GT_SENTRY &&
                std::find(l.streaks.begin(), l.streaks.end(), (int)armory::SS_AIR_SUPPORT) != l.streaks.end());
            bool four = l.build[0].weapon == W_M4;
            for (int n = 0; n < armory::GUN_SLOTS; ++n) four &= armory::loadoutGun(l.build[n].weapon) && armory::gunSlot(l, l.build[n].weapon) == n;
            check("an old class becomes four different guns and keeps its first", four);
            const std::string saved = prog::serialize(q);
            prog::Profile r;
            check("the migrated profile round trips byte for byte", prog::parse(saved, r) && prog::serialize(r) == saved);
        }
        prog::Profile start;
        check("the old start-weapon choice becomes a class with its gadget kit",
            prog::parse(oldText(3, -1, GT_FRAG, "0 1 2", "2 1 0"), start) && start.inventory.loadouts.size() == 4 && start.inventory.active == 3 &&
            start.startClass == 3 && start.inventory.loadouts[3].tactical == GT_SMOKE && start.inventory.loadouts[3].gadgets[0] == GT_SMOKE);
        prog::Profile twelve;
        check("a selected slot beyond the tenth is kept",
            prog::parse(oldText(12, 11, GT_FRAG, "0 1 2", "0 1 2"), twelve) && twelve.inventory.loadouts.size() == 10 &&
            twelve.inventory.active == 9 && twelve.inventory.loadouts[9].name == "OLD 11");
        // Disk: the pre-migration file is kept once beside the upgraded one.
        char dir[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, dir);
        const std::string path = std::string(dir) + "breach_loadouttest_" + std::to_string(GetCurrentProcessId()) + ".dat";
        auto remove = [&]() { for (const char* x : {"", ".bak", ".pre-loadout.bak", ".pre-fourguns.bak", ".tmp"}) DeleteFileA((path + x).c_str()); };
        remove();
        FILE* f = fopen(path.c_str(), "wb");
        if (f) { fwrite(old.data(), 1, old.size(), f); fclose(f); }
        prog::Profile disk, again;
        check("saving over an old profile keeps a pre-loadout backup", prog::loadFrom(path, disk) == prog::PL_OK && prog::saveTo(disk, path) &&
            GetFileAttributesA((path + ".pre-loadout.bak").c_str()) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA((path + ".pre-fourguns.bak").c_str()) != INVALID_FILE_ATTRIBUTES && prog::loadFrom(path, again) == prog::PL_OK &&
            prog::serialize(again) == prog::serialize(disk));
        remove();
    }

    // ---------------------------------------------------------------- change class anytime: grace window and respawn safety
    {
        g.pvpStop(); g.net.leave();
        const HWND window = g.hwnd; g.hwnd = nullptr;
        const int width = g.width, height = g.height; const bool mute = g.mute;
        g.width = 1920; g.height = 1080; g.mute = true;
        g_set.key[ACT_CHANGE_CLASS] = VK_OEM_COMMA; g_set.primary = W_M4; g.startWeapon = W_M4;
        prog::g_prof = prog::Profile();
        auto& inv = prog::g_prof.inventory;
        inv.loadouts[0].build[0].weapon = W_M4; inv.loadouts[1].build[0].weapon = W_M24;
        inv.active = 0;
        g.gameMode = MODE_SURVIVAL; g.state = ST_PLAY; g.deadPause = false; g.player.health = 100; g.player.armor = 0;
        auto spawn = [&] { g.clearGameplayInput(); g.player.health = 100; g.progSpawnApply(); g.classGraceTick(.1f); };
        spawn();
        check("a spawn opens the class grace window", g.classGraceOpen());
        g.classPick(1); g.classChanged();
        check("a class chosen inside the window applies at once", g.curWeapon == W_M24);
        g.classGraceTick(5.f); g.classPick(0); g.classChanged();
        check("after five seconds the change waits for the next spawn", !g.classGraceOpen() && g.curWeapon == W_M24);
        spawn(); g.player.health = 80; g.classGraceTick(.1f);
        check("taking damage closes the window", !g.classGraceOpen());
        spawn(); g.mouseDown[0] = true; g.classGraceTick(.1f);
        check("firing closes the window", !g.classGraceOpen());
        spawn(); g.pressed[g_set.key[ACT_GRENADE]] = true; g.classGraceTick(.1f);
        check("using equipment closes the window", !g.classGraceOpen());

        g.clearGameplayInput();
        g.state = ST_DEAD; g.player.health = 0;
        g.armoryOpen();
        g.classStack.top()->state.dialog = uikit::confirmDialog(1, "DELETE CLASS?", "", "DELETE", true);
        check("the death screen opens the editor", g.deathLoadoutOpen && g.armoryVisible());
        g.leaveDeadState(false);
        check("respawning drops the editor, even mid-dialog", g.state == ST_PLAY && !g.deathLoadoutOpen && !g.armoryVisible() && g.classStack.empty());

        g.state = ST_DEAD; inv.active = 0; g.clearGameplayInput();
        const auto row = g.classRowControls();
        check("the death card offers a class row", row.size() > 2);
        if (row.size() > 2) {
            g.mu.mx = row[1].rect.x + 4; g.mu.my = row[1].rect.y + 4; g.pressed[VK_LBUTTON] = true;
            g.classRowInput();
            check("one click chooses a class without opening the editor", inv.active == row[1].value && g.state == ST_DEAD && !g.deathLoadoutOpen);
        }

        g.state = ST_PLAY; g.player.health = 100; g.wpnMenuOpen = false; g.upg.open = false; g.clearGameplayInput();
        g.inputKey(VK_OEM_COMMA, true, false);
        check("the hotkey opens Change Class over the match", g.state == ST_PAUSE && g.armoryVisible());
        g.inputKey(VK_OEM_COMMA, true, false);
        check("the hotkey closes it and resumes", g.state == ST_PLAY && !g.armoryVisible() && g.classStack.empty());
        g.clearGameplayInput(); g.hwnd = window; g.width = width; g.height = height; g.mute = mute;
    }

    // ---------------------------------------------------------------- loadout descriptor (network)
    g.pvpStop(); g.net.leave();
    {
        armory::Loadout legal = armory::presetLoadout(1), back;
        legal.melee = 1;
        const std::string token = netLoadoutEncode(legal);
        check("the descriptor round-trips every slot", token.size() == LOADOUT_NET_TOKEN_SIZE && netLoadoutDecode(token, back) && netLoadoutEncode(back) == token &&
            back.melee == 1 && back.perks == legal.perks && back.streaks == legal.streaks);
        check("malformed descriptors are refused", !netLoadoutDecode(token.substr(1), back) && !netLoadoutDecode(token + "0", back) &&
            !netLoadoutDecode(std::string(LOADOUT_NET_TOKEN_SIZE, 'z'), back));
        const auto open = loadoutPolicy({MODE_PRACTICE, PVP_TDM});
        auto fixes = [&](armory::Loadout l, const LoadoutPolicy& p, int op) { return netLoadoutValidate(l, p, op, 0); };
        check("a legal class passes validation unchanged", fixes(legal, open, 0) == 0);
        armory::Loadout two = legal; two.build[1] = two.build[0];              // the same gun twice
        armory::Loadout heavy = legal;
        { const int guns[] = {W_M134, W_RPG, W_AK, W_M320}; for (int n = 0; n < armory::GUN_SLOTS; ++n) { heavy.build[n] = armory::WeaponConfig(); heavy.build[n].weapon = guns[n]; } }
        armory::Loadout signature = legal; signature.build[0] = armory::WeaponConfig(); signature.build[0].weapon = W_BASTION;
        armory::Loadout tiers = legal; tiers.perks = {{PERK_GHOST, PERK_GHOST, PERK_GHOST}};
        armory::Loadout repeated = legal; repeated.streaks = {{armory::SS_UAV, armory::SS_UAV, armory::SS_UAV}};
        check("illegal choices are rejected", fixes(two, open, 0) > 0 && fixes(heavy, open, 0) == 0 && fixes(signature, open, 0) > 0 &&
            fixes(signature, open, 1) == 0 && fixes(tiers, open, 0) > 0 && fixes(repeated, open, 0) > 0);

        Net client;
        client.m_role = NET_CLIENT; client.m_haveHost = true; client.m_id = 2; client.pvpEpoch = 7;
        NetPlayer other; other.id = 1; client.m_players.push_back(other);
        sockaddr_in host{}, stranger{}; stranger.sin_port = 9;
        const std::string newer = netLoadoutEncode(heavy);
        auto receive = [&](int epoch, unsigned req, const std::string& t, const sockaddr_in& from) {
            client.handle(("LD 1 " + std::to_string(epoch) + " 1 " + std::to_string(req) + " " + t).c_str(), from, 0);
        };
        receive(7, 5, newer, host);
        receive(7, 4, token, host); receive(6, 6, token, host); receive(7, 6, token, stranger); receive(7, 6, token + " x", host);
        check("reordered, old-epoch, foreign and trailing descriptor lines are ignored",
            client.findById(1)->loadout == newer && client.findById(1)->loadoutReq == 5);

        g.gameMode = MODE_SURVIVAL;
        g.net.m_role = NET_HOST; g.net.m_id = 1;
        NetPlayer peer; peer.id = 2; g.net.m_players.push_back(peer);
        const int epoch = g.net.pvpEpoch;
        auto* p = g.net.findById(2);
        const bool accepted = g.loadoutNetAccept(2, epoch, 0, 3, false, 0, token);
        check("the host accepts and keeps a legal class", accepted && p->loadout == token && p->loadoutReq == 3);
        g.loadoutNetAccept(2, epoch, 0, 2, false, 0, newer);
        check("a stale request does not replace it", p->loadout == token && p->loadoutReq == 3);
        const bool refused = !g.loadoutNetAccept(2, epoch, 0, 4, false, 0, netLoadoutEncode(two));
        check("the host answers an illegal class with a legal one", refused && p->loadoutReq == 4 && netLoadoutDecode(p->loadout, back) &&
            armory::gunSlot(back, back.build[1].weapon) == 1);
        armory::Loadout infection = heavy;
        const int removed = netLoadoutValidate(infection, loadoutPolicy({MODE_PRACTICE, PVP_INFECTION}), 0, 0);
        bool clean = infection.build[0].weapon == W_M134 && infection.build[2].weapon == W_AK;
        for (int n = 0; n < armory::GUN_SLOTS; ++n) clean &= !armory::explosive(infection.build[n].weapon) && armory::gunSlot(infection, infection.build[n].weapon) == n;
        check("the host takes launchers out of an Infection class and nothing else", removed == 2 && clean);
        g.loadoutNetAccept(2, epoch, 0, 5, true, 0, token);
        const bool early = p->loadout == token;
        p->loadoutSpawnAt -= 100;
        g.loadoutNetAccept(2, epoch, 0, 6, true, 0, newer);
        check("a grace swap is accepted only inside the spawn window", early && p->loadout == token && p->loadoutReq == 6);
        g.net.leave();
    }

    g.pvpStop(); g.net.leave();
    g_set = settings; g_upgLocal = upgrades; prog::g_prof = profile;
    prog::g_profReadOnly = readOnly; prog::g_profDirty = dirty;
    logLine("[loadout-test] ---- %d pass, %d fail ----", passed, failed);
    return failed;
}
