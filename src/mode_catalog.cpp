// See mode_catalog.h. The map rule itself is menuMapAllowed (menu.cpp).
#include "mode_catalog.h"
#include "guide.h"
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
    u.bots = !u.needsPlayers;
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
    const ModeGuide m = modeGuide(game, pvp);
    return m.play.empty() ? m.goal : m.goal + " " + m.play;
}
