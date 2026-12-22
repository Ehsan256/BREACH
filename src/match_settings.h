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
// Host dropkick rule (dropkick.h Setting): 0 off, 1 normal (35 dmg + knockdown), 2 heavy (55 dmg + knockdown)
constexpr int DROPKICK_OFF = 0, DROPKICK_NORMAL = 1, DROPKICK_HEAVY = 2;
const char* dropkickName(int setting);   // "OFF" / "NORMAL" / "HEAVY"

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
    int evolutionGunsPerRotation = 20; // host lobby choice: 10 (short), 20, 30 or 40; two rotations, then katana
    int infectionPreset = 0;
    int infectionRespawns = 20;   // host choice: respawns each zombie gets per round (0..20)
    bool infectionRescue = false;
    // Infection comeback powers (hostcfg "inf_*", default ON).
    bool infAntidote = true, infLastStand = true, infSiren = true, infUv = true;
    bool infAlpha = true, infBlackout = true, infNest = true;
    int christmasStageSelection = -1; // All three stages or a single Christmas stage.
    bool infiniteWarmup = false;  // the match never ends (no clock, no score limit) so players can practise
    bool autoBalance = false;     // keeps both teams within one player of each other by steering / moving bots
    bool allowTeamSwitch = true;
    bool cheats = false;
    bool godMode = false;         // only effective while cheats are on
    int  stamina = STAMINA_DEFAULT; // host rule: STAMINA_NONE (no sprint/slide/dash), 1..100 = percent of normal capacity, STAMINA_INFINITE
    int  dropkick = DROPKICK_NORMAL; // host rule: DROPKICK_OFF / NORMAL / HEAVY (docs/DROPKICK.md)
    bool mutatorsEnabled = true;
    // Mutator derived-rules bookkeeping (mutators::applyDerived): the host's
    // own infiniteAmmo/dropkick/stamina captured before derivation, restored
    // when the mutators go away so they never leak into later matches.
    bool mutatorDerived = false;
    bool mutatorBaseInfiniteAmmo = false;
    int mutatorBaseDropkick = DROPKICK_NORMAL;
    int mutatorBaseStamina = STAMINA_DEFAULT;  // host master toggle for mutators (hostcfg "mutators", default ON; docs/MUTATORS.md)
    int  mutatorMask = 0;         // mutators::Bit mask, host-selected, synced on HC1, locked after deploy
    bool chaosPlaylist = false;   // hostcfg "chaos_playlist" (default OFF, stop-bleeding): Quick Play / chaos rematch rolls mutators
    // Phase 3 mode feature toggles (hostcfg, default ON): OFF removes the mode
    // from selection / Quick Play / start on the host and every client.
    bool skyfallEnabled = true, propPanicEnabled = true, derbyEnabled = true;
    bool lootRunEnabled = true, evolveEnabled = true;
    // Phase 4 feature toggles (hostcfg, default ON; docs/PHASE4.md).
    bool botAbilities = true;       // #5 infection bot abilities + survivor bot gadgets
    bool evoAssist = true;          // #6 Evolution assist promotion + bot katana dash
    bool partyLobby = true;         // #7 next-mode queue, team shuffle, handicaps
    bool playOfMatch = true;        // #8 superlative cards on the postmatch screen
    bool huntRaceBots = true;       // #9 Hunt + Death Race bot fill
    bool newGadgets = true;         // #13 Breach Charge + Trophy System
    bool wallRun = true;            // #14 wall-run momentum
    bool captionsVoice = true;      // #15 captions + per-player voice mute
    bool perfScaling = true;        // #16 quality-tier perf scaling
    // Phase 5 feature toggles (hostcfg, default ON; docs/PHASE5.md).
    bool skyfallShrink = true;      // #1 staged shrinking Skyfall platform
    bool grappleAll = false;         // #2 grappling hook for everyone
    bool derbyFfa = true;           // #5 N-car FFA derby (OFF = legacy 2v2)
    bool propMultiHunter = true;    // #7 extra Prop Panic hunters in big lobbies
    bool evolveAbilities = true;    // #6 Evolve! per-form abilities
    bool potmReplay = true;         // #8 Play-of-the-Match ghost replay
    // Phase 6 feature toggles (hostcfg, default ON; docs/PHASE6.md).
    bool blackBoxEnabled = true;    // #9 BLACK BOX mode
    bool convoyEnabled = true;       // #10 CONVOY AMBUSH mode (dedicated AMBUSH PASS map)
    bool mutationDraft = true;      // #11 Zombie/Gauntlet mutation draft
    bool dynamicEvents = false;      // #12 dynamic map events
    // Phase 7 feature toggles (hostcfg, default ON; docs/PHASE7.md).
    bool photoMode = true;          // #13 photo free-cam + hidden HUD ([)
    bool emotes = false;             // #13 emote / taunt wheel (hold U)
    bool mapEditor = false;          // #14 Skyfall/Derby arena layout editor (])
    bool enemyBatching = true;      // #15 instanced enemy draw-call merge
    // multiplier applied to every stamina drain / cost / regen: 0 = free (infinite), 1 = normal, 100 = a 1% tank
    float staminaScale() const { return stamina >= STAMINA_INFINITE ? 0.f : stamina <= 0 ? 1.f : 100.f / (float)stamina; }
    bool staminaNone() const { return stamina <= STAMINA_NONE; }
    bool staminaInfinite() const { return stamina >= STAMINA_INFINITE; }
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
