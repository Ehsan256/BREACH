#pragma once
// What the menus say about a mode or a map. Modes: goal, how it plays, one tip. Maps: what it is, where to go, one tip.
#include <string>

struct ModeGuide { std::string goal, play, tip; };
struct MapGuide { const char* look; const char* places; const char* tip; const char* range; };
namespace matchset { struct Config; }

ModeGuide modeGuide(int game, int pvp);          // pvp is only read when game is MODE_DEATHMATCH
const MapGuide& mapGuide(int map);
std::string mapFacts(int map);                   // "SMALL, 52 X 42 M / CLOSE FIGHTS / DAY"
std::string matchLimits(int pvp, int map, const matchset::Config& rules);   // "FIRST TO 50 KILLS / 7 MINUTES", from the rules that will run

// Which mode a menu row stands for (mode cards, Quick Play ticks, the solo buttons). False for every other row.
bool rowMode(int row, int& game, int& pvp);
const char* modeArtKey(int game, int pvp);       // assets/ui/modes/<key>.jpg, "" for modes without their own picture

class HUD;
namespace uikit { struct Painter; struct Rect; }
void rowArt(HUD& hud, int row, int map, float x, float y, float w, float h);           // the mode's own picture, else the map's
struct GuideText { std::string title, facts, limits; std::string head[3], body[3]; };  // three labelled parts; empty ones are skipped
GuideText modeGuideText(int game, int pvp, int map, const matchset::Config* rules);
GuideText mapGuideText(int map);
void guidePanel(uikit::Painter& p, const uikit::Rect& r, int row, int map, const GuideText& text);   // picture above, text below; the picture shrinks before any text is cut
