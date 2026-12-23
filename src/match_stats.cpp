#include "match_stats.h"
#include "pvp.h"

namespace {
const char* objectiveLabel(int mode) {
    switch (mode) {
        case PVP_DOM: return "CAPTURES";
        case PVP_HP: return "ZONE SEC";
        case PVP_SND: return "BOMB PLAYS";
        case PVP_CASTEL: return "FLAGS";
        case PVP_TRAIN: return "BRAKES";
        case PVP_KNOCKOUT: return "GOALS";
        case PVP_KC: return "TAGS";
        case PVP_CHRISTMAS: return "ESCAPES";
        case PVP_JUGGERNAUT: return "HOLD SEC";
        default: return nullptr;
    }
}
}
std::vector<MatchColumn> matchColumns(int mode) {
    if (mode == PVP_INFECTION)
        return {{STAT_SCORE, "SCORE"}, {STAT_INFECTED, "INFECTED"}, {STAT_KILLS, "KILLS"}, {STAT_DEATHS, "DEATHS"}, {STAT_SURVIVED, "SURVIVED"}, {STAT_HUNTED, "HUNTED"}, {STAT_DROPS, "DROPS"}};
    if (mode == PVP_DEATH_RACE) return {{STAT_KILLS, "KILLS"}, {STAT_DEATHS, "DEATHS"}, {STAT_DAMAGE, "DAMAGE"}};
    if (mode == PVP_ROCKET_RIOT) return {{STAT_KILLS, "KILLS"}, {STAT_DEATHS, "DEATHS"}, {STAT_DAMAGE, "DAMAGE"}, {STAT_ACCURACY, "ACCURACY"}};
    std::vector<MatchColumn> out = {{STAT_SCORE, mode == PVP_EVOLUTION ? "GUN LEVEL" : mode == PVP_SKYFALL ? "RING-OUTS" : "SCORE"}};
    if (const char* objective = objectiveLabel(mode)) out.push_back({STAT_OBJECTIVE, objective});
    out.insert(out.end(), {{STAT_KILLS, "KILLS"}, {STAT_DEATHS, "DEATHS"}});
    if (!pvpIndividualMode(mode)) { out.push_back({STAT_ASSISTS, "ASSISTS"}); out.push_back({STAT_RECON, "RECON"}); }
    if (mode == PVP_SKYFALL) return out;                       // the ball barely scratches: damage says nothing
    out.push_back({STAT_DAMAGE, "DAMAGE"});
    out.push_back({STAT_ACCURACY, "ACCURACY"});
    if (pvpIndividualMode(mode)) out.push_back({STAT_HEADSHOTS, "HEADSHOTS"});
    else out.push_back({STAT_SUPPORT, "SUPPORT"});
    return out;
}
std::string matchStat(const PvpRow& r, int stat) {
    switch (stat) {
        case STAT_SCORE: return std::to_string(r.score);
        case STAT_OBJECTIVE: return std::to_string(r.objective);
        case STAT_KILLS: return std::to_string(r.kills);
        case STAT_DEATHS: return std::to_string(r.deaths);
        case STAT_ASSISTS: return std::to_string(r.teamwork.assists);
        case STAT_RECON: return std::to_string(r.teamwork.recon);
        case STAT_DAMAGE: return std::to_string(r.damage);
        case STAT_ACCURACY: return r.accuracy < 0 ? "-" : std::to_string(r.accuracy) + "%";
        case STAT_HEADSHOTS: return r.headshotPct < 0 ? "-" : std::to_string(r.headshotPct) + "%";
        case STAT_SUPPORT: return std::to_string(r.teamwork.bonus);
        case STAT_INFECTED: return std::to_string(r.infection.infections);
        case STAT_SURVIVED: return std::to_string((int)r.infection.survived) + " S";
        case STAT_HUNTED: return std::to_string((int)r.infection.infectedTime) + " S";
        case STAT_DROPS: return std::to_string(r.infection.supplies);
    }
    return "-";
}
std::string placeText(int n) {
    const int tens = n % 100, ones = n % 10;
    return std::to_string(n) + (tens >= 11 && tens <= 13 ? "TH" : ones == 1 ? "ST" : ones == 2 ? "ND" : ones == 3 ? "RD" : "TH");
}
bool matchShowsTeamScore(int mode) {
    return !pvpIndividualMode(mode) && mode != PVP_INFECTION && mode != PVP_DEATH_RACE && mode != PVP_TRAIN;
}
