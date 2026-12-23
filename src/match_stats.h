#pragma once
#include <string>
#include <vector>
struct PvpRow;

// The numbers each mode shows. The results screen and the Tab scoreboard both read this list, so they cannot disagree.
enum MatchStat { STAT_SCORE, STAT_OBJECTIVE, STAT_KILLS, STAT_DEATHS, STAT_ASSISTS, STAT_RECON, STAT_DAMAGE, STAT_ACCURACY, STAT_HEADSHOTS,
                 STAT_SUPPORT, STAT_INFECTED, STAT_SURVIVED, STAT_HUNTED, STAT_DROPS };
struct MatchColumn { int stat; const char* label; };
std::vector<MatchColumn> matchColumns(int mode);
std::string matchStat(const PvpRow& row, int stat);   // "-" when it was never measured
std::string placeText(int place);                     // 1 -> "1ST"
bool matchShowsTeamScore(int mode);                   // false where the team score is only a won / lost flag
