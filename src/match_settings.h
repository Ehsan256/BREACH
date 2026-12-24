#pragma once
// In-game match settings (pure logic, no GL / Game dependency, unit tested by --matchsettingstest).
//
// The "MATCH SETTINGS" modal (match_settings_ui.cpp) edits a draft copy of `Settings`; APPLY copies it to the live copy that the game
// systems read (match_settings_game.cpp). Bot roster helpers live here so the same rules are used by the UI, the game glue and the tests.
#include <string>
#include <vector>

namespace matchset {

constexpr int PLAYERS_MIN = 2, PLAYERS_MAX = 16, PLAYERS_DEFAULT = 8;   // humans + bots in an offline match
constexpr int BOT_ID_BASE = 20;                                          // PvP player ids 20.. belong to offline bots (pvp_bots.cpp)

constexpr int STAMINA_NONE = 0, STAMINA_DEFAULT = 100, STAMINA_INFINITE = 101;

enum TeamPick { PICK_A = 0, PICK_B = 1, PICK_RANDOM = 2 };
enum Skill { SKILL_EASY = 0, SKILL_NORMAL, SKILL_HARD, SKILL_EXPERT, SKILL_COUNT };
extern const char* const SKILL_NAMES[SKILL_COUNT];

struct Config {
    int  maxPlayers = PLAYERS_DEFAULT;
    int  roundSeconds = 0;        // 0 = the map / mode default
    int  freezeSeconds = -1;      // -1 = the map / mode default (Search & Destroy freeze phase)
    bool friendlyFire = false;
    bool infiniteAmmo = false;
    bool evolutionDogs = false; // host choice before deploy: tracker dogs replace recon drones
    bool evolutionChaos = false;  // opt-in Evolution events; locked after deploy, retained by rematch
    bool evolutionSlap = true;    // Evolution fun rules: also chosen before deploy and kept for the rematch
    bool evolutionGold = true;
    bool evolutionBox = true;
    bool evolutionBoost = true;
    int evolutionGunsPerRotation = 20; // host lobby choice: 20, 30 or 40; two rotations, then katana
    int infectionPreset = 0;
    int infectionRespawns = 20;   // host choice: respawns each zombie gets per round (0..20)
    bool infectionRescue = false;
    int infectionExtras = 247;    // InfectionExtra bits: music box, camping lights, last survivor boost, paranoia (0..3 << 3), decoy heart, Bell, Hunter's Hour
    int infectionPowers = 127;    // comeback powers, one bit per InfectionPower (all on)
    int christmasStageSelection = -1; // All three stages or a single Christmas stage.
    bool infiniteWarmup = false;  // the match never ends (no clock, no score limit) so players can practise
    bool autoBalance = false;     // keeps both teams within one player of each other by steering / moving bots
    bool allowTeamSwitch = true;
    bool cheats = false;
    bool godMode = false;         // only effective while cheats are on
    int  stamina = STAMINA_DEFAULT; // host rule: STAMINA_NONE (no sprint/slide/dash), 1..100 = percent of normal capacity, STAMINA_INFINITE
    // multiplier applied to every stamina drain / cost / regen: 0 = free (infinite), 1 = normal, 100 = a 1% tank
    float staminaScale() const { return stamina >= STAMINA_INFINITE ? 0.f : stamina <= 0 ? 1.f : 100.f / (float)stamina; }
    bool staminaNone() const { return stamina <= STAMINA_NONE; }
    bool staminaInfinite() const { return stamina >= STAMINA_INFINITE; }
    int evolutionFun() const { return (evolutionSlap ? 1 : 0) | (evolutionGold ? 2 : 0) | (evolutionBox ? 4 : 0) | (evolutionBoost ? 8 : 0); }   // EvoFunRule bits (pvp_evolution.h)
    void setEvolutionFun(int bits) { evolutionSlap = bits & 1; evolutionGold = (bits & 2) != 0; evolutionBox = (bits & 4) != 0; evolutionBoost = (bits & 8) != 0; }
    void clamp();
    bool godActive() const { return cheats && godMode; }
    bool operator==(const Config& o) const;
    bool operator!=(const Config& o) const { return !(*this == o); }
};

struct BotSlot { int id = 0, team = 0, skill = SKILL_NORMAL; };

// preset lists the Round duration / Freeze time rows step through (index 0 = map default)
int  roundPresetCount();
int  roundPresetValue(int index);                 // seconds (index 0 -> 0)
int  roundPresetIndex(int seconds);               // nearest preset
int  freezePresetCount();
int  freezePresetValue(int index);                // seconds (index 0 -> -1 = default)
int  freezePresetIndex(int seconds);

int  nextBotId(const std::vector<BotSlot>& roster);                 // lowest free id in [BOT_ID_BASE, BOT_ID_BASE + PLAYERS_MAX); -1 when full
int  botCap(int maxPlayers, int humans);                            // how many bots fit
int  pickTeam(int pick, int count0, int count1, bool autoBalance, unsigned& rng);   // 0 / 1; auto balance and random-with-tie use the smaller side
int  balanceDonor(int count0, int count1);                          // team to take a bot from so the sides differ by <= 1; -1 when balanced
const char* skillName(int skill);
int  clampSkill(int skill);

} // namespace matchset
