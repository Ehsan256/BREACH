// See mode_catalog.h. The map rule itself is menuMapAllowed (menu.cpp).
#include "mode_catalog.h"
#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include "menu_internal.h"
#include <algorithm>

const char* const MODE_GROUP_NAMES[MG_COUNT] = {"SOLO AND CO-OP", "TEAM", "FREE-FOR-ALL", "OBJECTIVE", "SPECIAL"};

ModeUse modeUse(int game, int pvp) {
    ModeUse u;
    if (game != MODE_DEATHMATCH) return u;
    switch (pvp) {
        case PVP_TDM: case PVP_WW2: u.group = MG_TEAM; break;
        case PVP_DOM: case PVP_SND: case PVP_HP: case PVP_CASTEL: case PVP_TRAIN: case PVP_KNOCKOUT: u.group = MG_OBJECTIVE; break;
        case PVP_CHRISTMAS: case PVP_INFECTION: case PVP_DEATH_RACE: u.group = MG_SPECIAL; break;
        default: u.group = MG_FREE_FOR_ALL; break;
    }
    u.infectedForm = pvp == PVP_INFECTION;
    u.character = pvp != PVP_INFECTION && pvp != PVP_WW2;          // WW2 dresses everyone in a faction uniform
    u.teams = pvp != PVP_INFECTION && !pvpIndividualMode(pvp);
    u.needsPlayers = pvp == PVP_DEATH_RACE;
    u.bots = !u.needsPlayers && pvp != PVP_CHRISTMAS;
    return u;
}
const char* modeName(int game, int pvp) {
    return game == MODE_DEATHMATCH ? PVP_MODE_NAMES[std::max(0, std::min(pvp, PVP_COUNT - 1))] : MODE_NAMES[game];
}
std::vector<int> modeMaps(int game, int pvp) {
    std::vector<int> out;
    for (int m = 0; m < mapDefCount(); ++m) if (menuMapAllowed(m, game, pvp)) out.push_back(m);
    return out;
}
int modeMapFor(int current, int game, int pvp) {
    if (menuMapAllowed(current, game, pvp)) return current;
    const int art = menuArtworkMap(game == MODE_DEATHMATCH ? 500 + pvp : RID_MODE0 + game, 0);   // the map its card shows
    if (menuMapAllowed(art, game, pvp)) return art;
    const auto maps = modeMaps(game, pvp);
    return maps.empty() ? current : maps.front();
}
std::string modeFacts(int game, int pvp) {
    const ModeUse u = modeUse(game, pvp);
    const int maps = (int)modeMaps(game, pvp).size();
    std::string out = game != MODE_DEATHMATCH ? "SOLO OR CO-OP" : u.teams ? "TEAMS" : u.group == MG_FREE_FOR_ALL ? "NO TEAMS" : "";
    auto part = [&](const std::string& s) { out += (out.empty() ? "" : " / ") + s; };
    if (u.needsPlayers) part("NEEDS OTHER PLAYERS");
    else if (u.bots) part("BOTS OR PLAYERS");
    part(maps == 1 ? "OWN MAP" : std::to_string(maps) + " MAPS");
    return out;
}

std::string modeText(int game, int pvp) {
    switch (game) {
        case MODE_SURVIVAL: return "Hold out against escalating enemy waves. Recover supplies and complete optional field contracts between firefights.";
        case MODE_PRACTICE: return "Learn the weapons at your own pace. Unlimited reserve ammo, configurable targets and accuracy feedback help you find your aim.";
        case MODE_ZOMBIE: return "Survive increasingly dangerous rounds, special infected and bosses. Earn supplies, buy upgrades and keep an escape route open.";
        case MODE_EXTRACTION: return "Explore Blackwater Quarantine, complete objectives and reach helicopter extraction. A seven-sector horror campaign for solo or LAN co-op.";
        default: break;
    }
    auto key = [](int act) { return keyName(g_set.key[act]); };
    switch (pvp) {
        case PVP_TDM: return "Two teams. The first to the kill limit wins.";
        case PVP_FFA: return "No teams. The first player to the kill limit wins.";
        case PVP_DOM: return "Hold points A, B and C. Every point you own adds to your team's score over time.";
        case PVP_SND: return "Attackers plant the bomb at A or B, defenders stop them. One life per round.";
        case PVP_HP: return "Hold the zone. It moves around the map, and only a team that is alone inside it scores.";
        case PVP_EVOLUTION: return "Every kill hands you the next gun on a random ladder. Finish it with a katana kill to win. The host sets how long the ladder is.";
        case PVP_WW2: return "Allies against Axis with period weapons. The first team to the kill limit wins.";
        case PVP_CASTEL: return "Steal the flag from the enemy's fourth floor and bring it back to your own. Walls, wooden cover and roofs can be destroyed.";
        case PVP_TRAIN: return "Red arms the dead end, blue pulls the brakes. The train arrives after ten minutes.";
        case PVP_KNIVES: return "Throwing knives only, and one hit kills. Pick your blades up from walls and floors. The first to the kill limit wins.";
        case PVP_ROCKET_RIOT: return "Everyone has an RPG with fast reloads and unlimited rockets. Most kills after five minutes wins, and tied leaders enter sudden death. Low self-damage makes rocket jumps possible, blasts destroy wooden cover, and arena events change the rules.";
        case PVP_KNOCKOUT: return "Red against blue in a stadium. Everyone has an RPG: blast the ball into the enemy goal for five points, and kills add one. Five minutes, two-second respawns, shared chaos events and overtime for ties.";
        case PVP_CHRISTMAS: return "Cross a 900-metre frozen valley while one player hunts from the air as a nightmare Santa. Everyone takes one turn. Run between shelters, throw snowballs to blind Santa and reach the warm house. Escapes score 100, shelters 10 and Santa's kills 10.";
        case PVP_INFECTION: return "One player starts infected and everyone they catch joins them. Survive until time runs out, or infect every survivor.";
        case PVP_DEATH_RACE: return "Two combat cars with a driver and a gunner each, or a car per person when three play, on a snow or desert circuit. The first across the line wins. " + key(ACT_VEHICLE_SWAP) + " swaps seats, " + key(ACT_GRIP) + " hooks a rival, " + key(ACT_VEHICLE_OIL) + " drops oil, " + key(ACT_GRENADE) + " fires a pulse and " + key(ACT_GRENADE_TYPE) + " raises a guard. Take gold turnouts to outrun trains.";
        case PVP_SKYFALL: return "Knock rivals off a platform with no rails, using the Flint-Knock. The ball barely scratches: the shove is the weapon. The first to six ring-outs wins, and falling on your own costs a point.";
        case PVP_JUGGERNAUT: return "One player wears the armour and scores every second. Defeat them to take it. The highest score after five minutes wins.";
        default: return PVP_MODE_DESC[std::max(0, std::min(pvp, PVP_COUNT - 1))];
    }
}
