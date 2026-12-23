#pragma once
// Loadouts screen, slot pickers and Gunsmith on the UI toolkit (ui/ui_core.h). Edits auto-save and can be undone;
// choosing a class makes it the active one. The screens only touch ClassContext.
#include "armory.h"
#include "loadout.h"
#include "ui/ui_core.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace prog { struct Profile; }
class Game;
struct HUD;

namespace armory {

// Editor presentation state owned by Game.
struct UiState {
    bool initialized = false, resumeOnClose = false, saveFailed = false, dragging = false;
    int returnPage = 0, wheel = 0;
    float yaw = 1.15f, pitch = -.12f, zoom = 1, dragX = 0, dragY = 0, noticeT = 0;
    std::string notice;
    std::string gunSearch;           // kept while the editor is open
    void cancelTransient() { dragging = false; wheel = 0; }
    void note(const std::string& text) { notice = text; noticeT = 6; }
};
inline void uiOrbit(UiState& ui, float dx, float dy, float dz = 0) {
    ui.yaw = std::remainder(ui.yaw + dx, 6.283185307f);
    ui.pitch = std::max(-1.15f, std::min(1.15f, ui.pitch + dy));
    ui.zoom = std::max(.65f, std::min(1.65f, ui.zoom + dz));
}

enum ClassAction { CA_BACK = 1, CA_CLASS, CA_NEW, CA_NAME, CA_DUPLICATE, CA_DELETE, CA_COPY_PRESET, CA_UNDO, CA_RETRY,
    CA_SLOT, CA_GUNSMITH, CA_CATEGORY, CA_PICK, CA_TAB, CA_ATTACH_SLOT, CA_OPTION, CA_QUICKKEY, CA_SEARCH, CA_FILTER, CA_SORT, CA_FAVOURITE, CA_CLEAR, CA_GUN };
// Gun picker. Saved in the profile (gunFilter, gunSort): never reorder.
enum PickFilter { PICK_ALL, PICK_USABLE, PICK_FAVOURITE, PICK_UNLOCKS, PICK_COUNT };
enum GunSort { SORT_TYPE, SORT_NAME, SORT_DAMAGE, SORT_FIRE_RATE, SORT_RANGE, SORT_HANDLING, SORT_XP, SORT_RECENT, SORT_COUNT };
// CA_SLOT values: the cards of one class.
enum ClassSlot { CS_GUN1, CS_GUN2, CS_GUN3, CS_GUN4, CS_MELEE, CS_LETHAL, CS_TACTICAL, CS_FIELD, CS_PERK1, CS_PERK2, CS_PERK3,
    CS_STREAK1, CS_STREAK2, CS_STREAK3, CS_COUNT };
loadout::Slot classPolicySlot(int classSlot);
const char* streakName(int id);
std::vector<int> classIds(const Inventory&);                 // custom slots, then PRESET_BASE + n
const Loadout* classById(const Inventory&, int id);

struct ClassContext {
    struct Snapshot { std::vector<Loadout> loadouts; int active = -1; std::array<int, 10> keys{}; };
    prog::Profile* profile = nullptr;
    UiState* ui = nullptr;
    Game* game = nullptr;                                    // weapon art and the 3D preview only
    loadout::LoadoutPolicy policy;
    int op = 0;                                              // operator (signature weapons)
    std::function<void()> changed;                           // something was saved: apply it to the live match
    bool closeRequested = false, streaksLocked = false;      // streak picks lock once this life has score
    std::vector<Snapshot> history;

    int view() const;                                        // the selected (= active) class id
    const Loadout& viewed() const;
    bool custom() const { return view() < PRESET_BASE; }
    bool edit(const std::function<void()>& change);          // snapshot, change, auto-save; false when nothing changed
    bool undo();
    bool save();
private:
    Snapshot snapshot() const;
};

std::unique_ptr<uikit::Screen> makeClassScreen(ClassContext&);
void drawGun(Game&, HUD&, const WeaponConfig&, uikit::Rect, float alpha = 1);   // cached picture of a build

} // namespace armory

int runArmoryUiTests();
