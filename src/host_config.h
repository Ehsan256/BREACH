#pragma once
// Host-config framework: reusable host-owned feature toggles for match settings.
//
// One registry entry per toggle drives everything, so later phases (mutators, new modes,
// movement, gadgets) add a feature toggle by (1) adding an int/bool field to
// matchset::Config with an ON default, (2) adding one row to the registry in
// host_config.cpp, and (3) reading the field where the feature is enforced. No menu,
// lobby, save-file or wire-format edits are needed per toggle:
//   * defaults      - ToggleDef::defaultValue; feature toggles default ON (non-zero).
//   * host-set      - rows are generated in the setup/lobby pages (menu.cpp) and in
//                     Match Settings > Match (match_settings_ui.cpp); only the host
//                     (or an offline player) can change them, clients see the host value.
//   * synced        - Net::configureSession appends hostcfg::encode() ("HC1:key=value,...")
//                     to the LCFG lobby line; clients hostcfg::decode() it over their
//                     sessionRules, so the host value always wins on clients.
//   * persisted     - the host's choices are saved as hostcfg_<key>=<value> in breach.cfg
//                     (settings.cpp) and re-applied by Game::msScopeReset().
//   * host-enforced - enforcement reads matchApplied on the host (e.g. the dropkick
//                     damage cap / gate); a client cannot re-enable a disabled feature
//                     because its own matchApplied is overwritten by the host sync.
//
// Migrated toggles: dropkick (OFF/NORMAL/HEAVY, default NORMAL) and team_switch
// (OFF/ON, default ON). Their legacy LCFG flag bits are still written for readability
// of old logs, but the HC1 token is authoritative. See docs/host-config.md.
#include "match_settings.h"
#include <map>
#include <string>

namespace hostcfg {

struct ToggleDef {
    const char* key;                    // stable save/wire key: [a-z0-9_], never rename
    const char* label;                  // menu row label
    const char* help;                   // one-line explanation for docs/tooltips
    int defaultValue;                   // feature toggles default ON (non-zero)
    int valueCount;                     // values are 0..valueCount-1 (0 = OFF)
    const char* const* valueNames;      // valueCount entries, index = value
    int matchset::Config::*intField;    // exactly one of intField / boolField is set
    bool matchset::Config::*boolField;
    bool teamModesOnly;                 // row disabled outside team modes
};

const ToggleDef* toggles();
int toggleCount();
const ToggleDef* findToggle(const char* key);   // nullptr for unknown keys

int get(const ToggleDef& def, const matchset::Config& cfg);
void set(const ToggleDef& def, matchset::Config& cfg, int value);   // clamped to range
int cycle(const ToggleDef& def, matchset::Config& cfg, int dir);    // returns new value
const char* valueName(const ToggleDef& def, int value);             // clamped
void applyDefaults(matchset::Config& cfg);

// Wire format: "HC1:dropkick=1,team_switch=1" (no spaces; appended to LCFG).
// decode() ignores unknown keys (a newer host's extra toggles), clamps values, and
// returns false only for a malformed token; cfg is left untouched on failure.
// One registry entry per toggle keeps growing the token; it is already ~500 chars
// for the current 32 toggles, so the legacy 255-byte token buffer truncated it and
// made clients reject every LCFG. Callers must keep at least WIRE_TOKEN_MAX bytes.
constexpr int WIRE_TOKEN_MAX = 2048;
std::string encode(const matchset::Config& cfg);
bool decode(const std::string& token, matchset::Config& cfg);

// Host preference persistence (breach.cfg hostcfg_<key> lines via settings.cpp).
void capturePrefs(const matchset::Config& cfg, std::map<std::string, int>& prefs);
void applyPrefs(const std::map<std::string, int>& prefs, matchset::Config& cfg);

} // namespace hostcfg
