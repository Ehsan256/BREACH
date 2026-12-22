#include "match_settings.h"
#include <algorithm>
#include <cstdlib>

namespace matchset {

const char* const SKILL_NAMES[SKILL_COUNT] = { "EASY", "NORMAL", "HARD", "EXPERT" };
const char* dropkickName(int s) { return s <= DROPKICK_OFF ? "OFF" : s >= DROPKICK_HEAVY ? "HEAVY" : "NORMAL"; }

namespace {
const int ROUND_PRESETS[] = { 0, 60, 90, 120, 180, 300, 420, 600, 900, 1200, 1800 };
const int FREEZE_PRESETS[] = { -1, 0, 3, 5, 8, 10, 15, 20, 30 };
template <size_t N> int nearest(const int (&a)[N], int v) {
    int best = 0;
    for (size_t i = 0; i < N; i++) if (std::abs(a[i] - v) < std::abs(a[best] - v)) best = (int)i;
    return best;
}
}

void Config::clamp() {
    if(evolutionGunsPerRotation!=10&&evolutionGunsPerRotation!=30&&evolutionGunsPerRotation!=40)evolutionGunsPerRotation=20;
    infectionPreset = std::clamp(infectionPreset,0,2);
    infectionRespawns = std::clamp(infectionRespawns,0,20);
    christmasStageSelection = std::clamp(christmasStageSelection,-1,2);
    maxPlayers = std::max(PLAYERS_MIN, std::min(PLAYERS_MAX, maxPlayers));
    roundSeconds = roundSeconds <= 0 ? 0 : ROUND_PRESETS[roundPresetIndex(roundSeconds)];
    freezeSeconds = freezeSeconds < 0 ? -1 : FREEZE_PRESETS[freezePresetIndex(freezeSeconds)];
    if (!cheats) godMode = false;
    stamina = std::max(STAMINA_NONE, std::min(STAMINA_INFINITE, stamina));
    dropkick = std::max(DROPKICK_OFF, std::min(DROPKICK_HEAVY, dropkick));
    mutatorMask &= (1 << 11) - 1;   // mutators::ALL_MASK (11 bits); mode compat is mutators::sanitizeMask
}
bool Config::operator==(const Config& o) const {
    return maxPlayers == o.maxPlayers && roundSeconds == o.roundSeconds && freezeSeconds == o.freezeSeconds && friendlyFire == o.friendlyFire &&
           infiniteAmmo == o.infiniteAmmo && evolutionDogs == o.evolutionDogs && evolutionChaos == o.evolutionChaos && evolutionGunsPerRotation==o.evolutionGunsPerRotation && infiniteWarmup == o.infiniteWarmup && autoBalance == o.autoBalance &&
           allowTeamSwitch == o.allowTeamSwitch && mutatorsEnabled == o.mutatorsEnabled && mutatorMask == o.mutatorMask && chaosPlaylist == o.chaosPlaylist && skyfallEnabled == o.skyfallEnabled && propPanicEnabled == o.propPanicEnabled && derbyEnabled == o.derbyEnabled && lootRunEnabled == o.lootRunEnabled && evolveEnabled == o.evolveEnabled && botAbilities == o.botAbilities && evoAssist == o.evoAssist && partyLobby == o.partyLobby && playOfMatch == o.playOfMatch && huntRaceBots == o.huntRaceBots && newGadgets == o.newGadgets && wallRun == o.wallRun && captionsVoice == o.captionsVoice && perfScaling == o.perfScaling && skyfallShrink == o.skyfallShrink && grappleAll == o.grappleAll && derbyFfa == o.derbyFfa && propMultiHunter == o.propMultiHunter && evolveAbilities == o.evolveAbilities && potmReplay == o.potmReplay && photoMode == o.photoMode && emotes == o.emotes && mapEditor == o.mapEditor && enemyBatching == o.enemyBatching && cheats == o.cheats && godMode == o.godMode && stamina == o.stamina && dropkick == o.dropkick && blackBoxEnabled == o.blackBoxEnabled && convoyEnabled == o.convoyEnabled && mutationDraft == o.mutationDraft && dynamicEvents == o.dynamicEvents &&
           infectionPreset == o.infectionPreset && infectionRespawns == o.infectionRespawns && infectionRescue == o.infectionRescue &&
           infAntidote == o.infAntidote && infLastStand == o.infLastStand && infSiren == o.infSiren && infUv == o.infUv &&
           infAlpha == o.infAlpha && infBlackout == o.infBlackout && infNest == o.infNest &&
           christmasStageSelection == o.christmasStageSelection;
}

int roundPresetCount() { return (int)(sizeof(ROUND_PRESETS) / sizeof(int)); }
int roundPresetValue(int i) { return ROUND_PRESETS[std::max(0, std::min(roundPresetCount() - 1, i))]; }
int roundPresetIndex(int s) { return s <= 0 ? 0 : std::max(1, nearest(ROUND_PRESETS, s)); }
int freezePresetCount() { return (int)(sizeof(FREEZE_PRESETS) / sizeof(int)); }
int freezePresetValue(int i) { return FREEZE_PRESETS[std::max(0, std::min(freezePresetCount() - 1, i))]; }
int freezePresetIndex(int s) { return s < 0 ? 0 : std::max(1, nearest(FREEZE_PRESETS, s)); }

int nextBotId(const std::vector<BotSlot>& roster) {
    for (int id = BOT_ID_BASE; id < BOT_ID_BASE + PLAYERS_MAX; id++) {
        bool used = false;
        for (const auto& b : roster) if (b.id == id) used = true;
        if (!used) return id;
    }
    return -1;
}
int botCap(int maxPlayers, int humans) {
    return std::max(0, std::min(maxPlayers, PLAYERS_MAX) - std::max(1, humans));
}
int pickTeam(int pick, int c0, int c1, bool autoBalance, unsigned& rng) {
    if (autoBalance || (pick != PICK_A && pick != PICK_B)) {
        if (c0 != c1) return c0 < c1 ? 0 : 1;
        rng = rng * 1664525u + 1013904223u;
        return (int)((rng >> 16) & 1u);
    }
    return pick == PICK_B ? 1 : 0;
}
int balanceDonor(int c0, int c1) {
    if (c0 - c1 > 1) return 0;
    if (c1 - c0 > 1) return 1;
    return -1;
}
const char* skillName(int s) { return SKILL_NAMES[clampSkill(s)]; }
int clampSkill(int s) { return std::max(0, std::min(SKILL_COUNT - 1, s)); }

} // namespace matchset
