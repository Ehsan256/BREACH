#pragma once
#include <string>
#include <vector>

// What every mode is and which choices it really uses. The mode and map browsers, the setup pages, Quick Play,
// Match Settings and the rematch vote ask here, so they cannot disagree. `pvp` only matters for MODE_DEATHMATCH.
enum ModeGroup { MG_COOP, MG_TEAM, MG_FREE_FOR_ALL, MG_OBJECTIVE, MG_SPECIAL, MG_COUNT };
extern const char* const MODE_GROUP_NAMES[MG_COUNT];

struct ModeUse {
    ModeGroup group = MG_COOP;
    bool teams = false;          // the player picks a side
    bool character = true;       // the chosen operator is what others see
    bool infectedForm = false;   // the infected form matters instead
    bool bots = false;           // can be filled with bots offline
    bool needsPlayers = false;   // starts only from a lobby with other people
};
ModeUse modeUse(int game, int pvp);
const char* modeName(int game, int pvp);
std::string modeFacts(int game, int pvp);               // "TEAMS / BOTS / 9 MAPS"
std::vector<int> modeMaps(int game, int pvp);           // every battlefield the mode may use
int modeMapFor(int current, int game, int pvp);         // the current map when the mode supports it, else a good one that does
std::string modeText(int game, int pvp);              // what the mode is, in plain sentences
