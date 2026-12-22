#pragma once
// Shared between menu.cpp (row model and actions), menu_draw.cpp (art, help, pause list) and menu_screens.cpp.
#include "settings.h"
#include <vector>
class HUD;

// One main-menu shelf row: a favourite or recent match that still resolves
// against the map registry (unresolvable entries are pruned, not shown).
struct MenuShelfEntry { RecentMatch match; bool favorite = false; int map = 0; };
std::vector<MenuShelfEntry> menuShelfEntries();

constexpr int MENU_PAD_SLOTS = 7;                     // rebindable controller buttons (PadConfig)

int  menuFixedArenaMap(int pvp,int current=-1);                      // Christmas / Knockout / Rocket Riot arena
bool menuMapAllowed(int map, int mode, int pvp);      // may this mode use this battlefield?
bool menuQuickMode(int pvp);                          // can Quick Play fill this mode with bots?
void menuSliderSet(int id, float t);                  // t = 0..1 of the row's range
float menuSliderStep(int id);                         // one step as a fraction of the range
void menuSaveSettings();                              // breach.cfg and breach_pad.cfg when dirty
int  menuArtworkMap(int row, int current);
void menuArt(HUD& hud, int map, float x, float y, float w, float h, float alpha = 1);
void modeObjective(HUD& hud, int row, float x, float y, float size);
