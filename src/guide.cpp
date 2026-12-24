// See guide.h. Every line here describes what the level files and rules really contain; numbers that a map or the host can
// change are never written into the text, matchLimits() reads them.
#include "guide.h"
#include "game.h"
#include "mapdef.h"
#include "settings.h"
#include "menu_internal.h"
#include "menu_layout.h"
#include "mode_catalog.h"
#include "match_settings.h"
#include "pvp.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"
#include <algorithm>
#include <cmath>
#include <cstring>

ModeGuide modeGuide(int game, int pvp) {
    auto key = [](int act) { return keyName(g_set.key[act]); };
    switch (game) {
        case MODE_SURVIVAL: return {"Stay alive for as many waves as you can.",
            "Each wave is bigger and tougher. Optional field contracts between fights pay out points, ammunition and health.",
            "Contracts never hold up the next wave. Skip one if it would get you killed."};
        case MODE_PRACTICE: return {"Get to know the weapons. Nothing is at stake.",
            "Reserve ammunition never runs out, and hits are measured so you can see your accuracy.",
            "Try a new attachment here before you take it into a match."};
        case MODE_ZOMBIE: return {"Survive round after round of the dead.",
            "Kills earn points for upgrades, sentries and ammunition. Special zombies join from round three, and bosses come later.",
            "Never fight with your back to a wall. Always know your way out."};
        case MODE_EXTRACTION: return {"Fight through Blackwater and get on the helicopter.",
            "A story in seven sectors, alone or with friends. Find the objectives, search side rooms for supplies and beat three bosses.",
            "Ammunition is limited. The torch drives Stalkers back without a shot."};
        default: break;
    }
    switch (pvp) {
        case PVP_TDM: return {"Your team reaches the kill limit first.",
            "Two teams, and every kill scores one. You are back in the fight a moment after you die.",
            "Stay near a teammate. Two guns win most fights."};
        case PVP_FFA: return {"You reach the kill limit first. Everyone else is an enemy.",
            "No teams, and every kill scores one. You return a moment after you die, away from the others when possible.",
            "Move after every kill. Someone heard it."};
        case PVP_DOM: return {"Hold more of the three points than the other team.",
            "Stand on A, B or C to take it. Every point you own scores one every five seconds, even after you leave.",
            "Two points held are enough to win. Defend them before you chase the third."};
        case PVP_SND: return {"Win six rounds. You have one life in each.",
            "Attackers plant the bomb at A or B. Defenders stop them, or defuse it within 40 seconds. The teams swap sides halfway.",
            "Planting takes four seconds and defusing seven. Clear the area first."};
        case PVP_HP: return {"Be the team inside the zone.",
            "Your team scores every second it is alone in the zone. After a while the zone moves to another place.",
            "Leave early for the next zone. Whoever arrives first gets to defend."};
        case PVP_EVOLUTION: return {"Work through every gun, then finish with a katana kill.",
            "Each kill gives you the next gun of a shared random ladder. Dying costs nothing, unless it is a melee slap: that sends you back one gun. The host can switch slaps, mystery boxes and boosts off.",
            "The katana needs two clean hits, and nobody can take it away from you. Three deaths on one gun make your reloads faster."};
        case PVP_WW2: return {"Allies against Axis. First team to the kill limit wins.",
            "You carry three period weapons of your side: a rifle, a submachine gun and a pistol, plus grenades and smoke.",
            "Rifles win across the square. Switch to the submachine gun before you enter a house."};
        case PVP_CASTEL: return {"Steal the enemy flag and bring it home. One delivery wins.",
            "The flag stands on the fourth floor of each castle. Doors, wooden walls and roofs can be shot or blown open.",
            "Dying returns the flag to its castle. Bring someone to cover the runner."};
        case PVP_TRAIN: return {"Red crashes the train. Blue stops it.",
            "Red holds F in the cab for three seconds to arm the dead end. Blue needs ten seconds there to brake. You have ten minutes.",
            "Every quarter of the braking stays done, so short attacks still count."};
        case PVP_KNIVES: return {"Throwing knives only. One hit kills.",
            "Everyone for themselves, first to the kill limit. Thrown blades stay in walls and floors until someone picks them up.",
            "Keep one knife back for whoever comes to collect."};
        case PVP_ROCKET_RIOT: return {"Get the most kills in five minutes.",
            "Everyone has a fast-loading RPG with endless rockets. Wooden cover splinters, and events such as low gravity or rocket rain hit everyone.",
            "Fire at your feet to jump higher. Your own rockets hurt you less here."};
        case PVP_KNOCKOUT: return {"Blast the ball into the enemy goal.",
            "Red against blue with rockets. A goal scores five and a kill scores one. A tie after five minutes goes to overtime.",
            "Aim beside the ball, not at it. The blast sends it the other way."};
        case PVP_CHRISTMAS: return {"Escape from Santa. Then it is your turn to be Santa.",
            "Run between snow shelters to the warm house, defend it, then flee through Cookie Land. Players take turns as Santa.",
            "Snowballs blind Santa. Throw one before you leave cover."};
        case PVP_INFECTION: return {"Survivors: outlast the clock. Infected: catch everyone.",
            "One player starts infected, and everyone they catch joins them. Infected lives are limited. No explosives. "
                "A Swapper trades places with you and a Leash chains you. Each infected has one Music Box (M) that flashes until a human carries it off with E. "
                "Staying within 10 m weakens your lights, then your nerves. A Shape Shifter kills with one claw, a Harpy with three. "
                "The last survivor gets 150 HP, endless stamina and a light nobody can put out. "
                "Humans strike back: throw a decoy heart (Y selects it, " + key(ACT_GRENADE) + " throws) and whoever attacks the fake human is stunned and lit up. "
                "Hold E on the Bell for 4 seconds and no infected has a power for 12, twice per match. "
                "Lose nobody for 90 seconds and Hunter's Hour makes the infected glow, slow down and lose two lives per death.",
            "Keep moving and stay together. Break line of sight on a Swapper. The host sets these rules in Match Rules."};
        case PVP_DEATH_RACE: return {"Finish two laps first, or wreck the others.",
            "Four seats in two cars, a driver and a gunner in each. Bots take the seats people leave empty. With three racers everyone gets a car. "
                + key(ACT_VEHICLE_SWAP) + " swaps seats, " + key(ACT_VEHICLE_OIL) + " drops oil and " + key(ACT_GRIP) + " hooks the car ahead. The gunner holds " + key(ACT_CROUCH) + " to repair.",
            "Gold turnouts slip past a crossing train. Bump a rival to pass on the Hot Potato, or shoot it off your rear deck."};
        case PVP_SKYFALL: return {"Knock six rivals off the platform.",
            "The Flint-Knock hardly hurts, but every hit throws people. Falling on your own costs you a point. Four minutes.",
            "Stay near the middle. At the edge one shove is enough."};
        default: return {PVP_MODE_DESC[std::max(0, std::min(pvp, PVP_COUNT - 1))], "", ""};
    }
}

namespace {
struct Entry { const char* key; MapGuide text; };
const Entry MAPS[] = {
    {"street", {"A walled compound at dusk, split by one long road.",
        "Hangar with an upper floor in the west, two-storey barracks in the east, a garage roof, a fuel stop and a watchtower.",
        "The road is the longest line of fire. Cross it behind the wrecks.", "MIXED FIGHTS"}},
    {"dock", {"A harbour with a cargo ship you can board.",
        "Warehouse with a ramp to its roof, stacked containers, a crane over the quay and the deck of the ship.",
        "The deck looks over the whole quay. Watch the gangway if you hold it.", "MIXED FIGHTS"}},
    {"desert", {"A desert outpost with long, open lines of fire.",
        "Two-storey fort house, domed shrine, market stalls, tents, an oasis and a rock plateau with a ramp.",
        "Bring a rifle for the open ground. The market and tents get you close.", "LONG RANGE"}},
    {"night", {"A rail yard at night, lit by lamps and fires.",
        "Four tracks full of wagons, a warehouse with a roof stair, a two-deck signal tower and a tank farm.",
        "Lamplight shows you to everyone. Move between the wagons.", "MIXED FIGHTS"}},
    {"tower", {"Two floors of tight rooms around an open atrium.",
        "Balcony ring above the atrium, four wings of small rooms, a server hall, an office, storage and a canteen.",
        "Every room has two doors. Check the one behind you.", "CLOSE FIGHTS"}},
    {"firingrange", {"A training range around a central watchtower.",
        "Main road, container yard, two-storey shoot house and a dirt lane behind the screens.",
        "The tower sees the whole centre, but there is only one ladder up.", "MIXED FIGHTS"}},
    {"foundry", {"A working metal yard with three lanes.",
        "Raised bridge on the north side, a furnace court in the middle and two roofed workshops on the south side.",
        "The bridge has stairs at both ends. Watch the one behind you.", "MIXED FIGHTS"}},
    {"highrise", {"Two unfinished rooftops joined by three bridges.",
        "Centre bridge with a tunnel inside it, a steel walkway north, a plank bridge south and a ledge along the edge.",
        "The tunnel crosses under the centre bridge without being seen.", "MIXED FIGHTS"}},
    {"maze", {"A small freight yard where every corner is close.",
        "Container passage north, repair shed south, loading bay east and an open square in the middle.",
        "Go through the hollow containers instead of over the square.", "CLOSE FIGHTS"}},
    {"nuketown", {"Two houses face each other across a short street.",
        "Upstairs windows over the street, fenced back yards, side alleys and a garden shed.",
        "Upstairs windows only cover the street. Come in through the back door.", "CLOSE FIGHTS"}},
    {"oldquarter", {"An old town square with a tram junction.",
        "Tram hall west, market arcade east, civic building with an upper floor north and a delivery alley south.",
        "A bridge leads from the civic building to the shop roofs.", "MIXED FIGHTS"}},
    {"raid", {"A villa by the sea, built around a swimming pool.",
        "Pool courtyard in the middle, garage and drive west, two-storey mansion east and gardens along the sea wall.",
        "Wading through the pool slows you down. Use the screens and planters around it.", "MIXED FIGHTS"}},
    {"relay", {"A lonely radio station in dry country.",
        "Raised pad with a cable trench through it, a tower with two decks, sheds west and a broken wall east.",
        "The trench takes you under the tower while everyone looks up.", "MIXED FIGHTS"}},
    {"rust", {"A small oil yard around a steel tower.",
        "Stairs and ladders to two decks, side bridges and low cover around the edge.",
        "The top deck sees the whole yard, and the whole yard sees you.", "CLOSE FIGHTS"}},
    {"shipment", {"A tiny container yard with nowhere to rest.",
        "Two lanes that cross in the middle, containers you can walk through and a loading dock at each end.",
        "Bring a shotgun or submachine gun, and look behind you often.", "CLOSE FIGHTS"}},
    {"shoothouse", {"A training yard with three clear lanes.",
        "Containers and a two-floor office north, a wrecked bus in the middle and a junkyard south.",
        "Do not step into the toxic pit in the junkyard. It kills.", "MIXED FIGHTS"}},
    {"sirocco", {"The classic Dust II, with its original layout.",
        "Long A, the short way up, mid with its double doors and the tunnels into B.",
        "Long A suits a sniper. The tunnels suit a shotgun.", "LONG RANGE"}},
    {"skyworks", {"A building site around a concrete core.",
        "Open ground floor and unfinished upper floor in the core, a scaffold bridge, a crane base and a site office.",
        "Mind the open lift shafts in the core. The fall kills.", "MIXED FIGHTS"}},
    {"standoff", {"A country crossroads with buildings on every corner.",
        "General store, diner, hostel and corner house around the water tower, with a graveyard and an orchard outside.",
        "The road is watched. The graveyard and orchard take you around.", "MIXED FIGHTS"}},
    {"summit", {"A research station on a snowy mountain top.",
        "Control hall with a catwalk in the middle, machine wings on both sides and paths along the ledges.",
        "Stay inside the guard fences. The crevasse behind them is deadly.", "MIXED FIGHTS"}},
    {"terminal", {"An airport terminal and the runway side of it.",
        "Concourse with check-in counters, gate lounges with an upper floor, two jet bridges and a parked airliner.",
        "Lounge windows stop bullets. The concourse glass does not.", "MIXED FIGHTS"}},
    {"saint_martin", {"A ruined French village in 1944.",
        "Church with a balcony, a fountain square with a dead tank, broken houses and a garden lane on each side.",
        "The church balcony is the only high place. Expect someone there.", "MIXED FIGHTS"}},
    {"wooden_palace", {"Two four-storey castles across one courtyard.",
        "Two stairways in each castle, covered tunnels that meet in a cistern, and gardens with shelters and crates.",
        "Cross through the tunnels. The upper windows cover the courtyard.", "LONG RANGE"}},
    {"the_train", {"A moving train, twelve carriages long.",
        "Aisles inside, a catwalk on each side, a way over the roofs and three open freight cars.",
        "Falling off kills you. Under a roof, air support cannot see you.", "LONG RANGE"}},
    {"pool_day", {"The classic tiled swimming pool hall.",
        "Deep pool with a diving board, locker rooms and side passages.",
        "In the water you are slow and easy to see. Stay on the tiles.", "CLOSE FIGHTS"}},
    {"rocket_riot", {"A foundry floor built for rockets.",
        "Four broad ramps, raised decks on both sides and wooden crates that splinter.",
        "Cover does not last here. Keep to the high decks.", "CLOSE FIGHTS"}},
    {"knockout_stadium", {"A round football stadium with a goal at each end.",
        "Open pitch, ramps to raised decks on both sides and a live scoreboard over each stand.",
        "Rocket-jump from the side decks to get above the ball.", "MIXED FIGHTS"}},
    {"christmas_valley", {"A frozen valley more than a kilometre long.",
        "Shelters, freight yards and small villages on the way to the warm house.",
        "Go from shelter to shelter. A roof only helps until it is shot away.", "LONG RANGE"}},
    {"cookie_land", {"A golden land of biscuit castles and candy.",
        "Honey village, candy gardens, bridges and the honey lake.",
        "Use the castles and candy as cover. The bridges have little.", "MIXED FIGHTS"}},
    {"frostlight_infected", {"The snowy Christmas valley, overrun by the infected.",
        "Forest, freight yards, small villages and cabins with open windows.",
        "Infected come through open windows. Do not stand in front of one.", "LONG RANGE"}},
    {"night_city", {"Three dark towers with neon edges.",
        "Violet, Azure and Amber towers with stairs, two lifts, skybridges, outside galleries and roofs.",
        "Three rooms light up for five seconds, then stay dark for forty.", "CLOSE FIGHTS"}},
    {"death_race", {"A winter circuit through Frostlight Valley.",
        "Forest bends, village streets, a train crossing and five side roads: ice lake, timber, ridge, rooftop and subway.",
        "Side roads differ in grip and height. Learn one good one first.", "RACE TRACK"}},
    {"death_race_canyon", {"A desert circuit between red cliffs.",
        "Salt flat, old trestle, mesa ledge, gorge jump and mine shaft, with a sandstorm that travels the lap.",
        "Shoot the red targets beside the road to drop rocks or water on a rival.", "RACE TRACK"}},
    {"skyfall", {"A round platform without rails, high above the fog.",
        "Twenty-eight metres across, a little cover and nothing below.",
        "Keep the middle at your back, never the edge.", "CLOSE FIGHTS"}},
    {"blackwater", {"A quarantined town and the works beyond it.",
        "Empty village, drowned pump works, furnace, containment and the rescue field.",
        "Side rooms hold supplies and records. Records bring the helicopter sooner.", "CLOSE FIGHTS"}},
};
}
const MapGuide& mapGuide(int map) {
    static const MapGuide none{"A battlefield for this mode.", "", "", ""};
    if (map < 0 || map >= mapDefCount()) return none;
    for (const Entry& e : MAPS) if (!std::strcmp(e.key, mapDef(map).key)) return e.text;
    return none;
}
std::string mapFacts(int map) {
    const MapGuide& g = mapGuide(map);
    if (!*g.range) return "";
    const MapDef& d = mapDef(map);
    const int w = (int)std::lround(d.bounds.maxX - d.bounds.minX), l = (int)std::lround(d.bounds.maxZ - d.bounds.minZ), side = std::max(w, l);
    std::string out = std::string(side <= 45 ? "TINY" : side <= 70 ? "SMALL" : side <= 110 ? "MEDIUM" : "LARGE") + ", " + std::to_string(w) + " X " + std::to_string(l) + " M";
    return out + " / " + g.range + (d.light.skyNight > .5f ? " / NIGHT" : "");
}

std::string matchLimits(int pvp, int map, const matchset::Config& rules) {
    if (pvp == PVP_INFECTION) return "3 TO 5 MINUTES A ROUND";   // brings its own rules, so it also runs on maps without a PvP manifest (Blackout Street, Night Depot)
    const PvpRules* base = map >= 0 && map < mapDefCount() ? pvpRulesForMap(map) : nullptr;
    if (!base || pvp < 0 || pvp >= PVP_COUNT) return "";
    PvpRules r = *base;
    msApplyRuleOverrides(r, rules, pvp);
    const int score = r.scoreLimit[pvp], seconds = (int)std::lround(r.timeLimit[pvp]);
    std::string time = seconds <= 0 ? "" : seconds % 60 ? std::to_string(seconds) + " SECONDS" : std::to_string(seconds / 60) + (seconds == 60 ? " MINUTE" : " MINUTES");
    auto first = [&](const char* unit) { return "FIRST TO " + std::to_string(score) + " " + unit + (time.empty() ? "" : " / " + time); };
    switch (pvp) {
        case PVP_TDM: case PVP_FFA: case PVP_WW2: case PVP_KNIVES: return first("KILLS");
        case PVP_DOM: return first("POINTS");
        case PVP_HP: return first("POINTS") + " / ZONE MOVES EVERY " + std::to_string((int)r.hpRotate) + " S";
        case PVP_SND: return "FIRST TO " + std::to_string(score) + " ROUNDS / " + std::to_string((int)r.sndRound) + " S A ROUND";
        case PVP_EVOLUTION: return std::to_string(rules.evolutionGunsPerRotation * 2) + " GUNS, THEN THE KATANA / NO TIME LIMIT";
        case PVP_CASTEL: return "ONE FLAG WINS / NO TIME LIMIT";
        case PVP_TRAIN: return time;
        case PVP_ROCKET_RIOT: return "MOST KILLS IN " + time;
        case PVP_KNOCKOUT: return time + " / GOAL 5, KILL 1";
        case PVP_CHRISTMAS: return "EVERYONE IS SANTA ONCE";
        case PVP_DEATH_RACE: return "2 LAPS";
        case PVP_SKYFALL: return first("RING-OUTS");
        default: return "";
    }
}

bool rowMode(int row, int& game, int& pvp) {
    game = MODE_DEATHMATCH; pvp = 0;
    if (row >= 500 && row < 500 + PVP_COUNT) { pvp = row - 500; return true; }
    game = row == RID_CAMPAIGN ? MODE_EXTRACTION : row == RID_SURVIVAL ? MODE_SURVIVAL : row == RID_ZOMBIE ? MODE_ZOMBIE
         : row >= RID_MODE0 && row < RID_MODE0 + MODE_COUNT ? row - RID_MODE0 : -1;
    return game >= 0;
}
const char* modeArtKey(int game, int pvp) {
    static const char* solo[MODE_COUNT] = {"survival", "", "practice", "zombie", "extraction"};
    static const char* competitive[PVP_COUNT] = {"team_deathmatch", "free_for_all", "domination", "search_destroy", "", "hardpoint", "evolution", "world_war_2",
        "castel", "", "train", "throwing_knives", "", "rocket_riot", "knockout", "christmas", "infection", "death_race", "", "skyfall"};
    return game == MODE_DEATHMATCH ? (pvp >= 0 && pvp < PVP_COUNT ? competitive[pvp] : "") : game >= 0 && game < MODE_COUNT ? solo[game] : "";
}

GuideText modeGuideText(int game, int pvp, int map, const matchset::Config* rules) {
    const ModeGuide m = modeGuide(game, pvp);
    GuideText t;
    t.title = modeName(game, pvp); t.facts = modeFacts(game, pvp);
    if (rules && game == MODE_DEATHMATCH) t.limits = matchLimits(pvp, map, *rules);
    t.head[0] = "GOAL"; t.body[0] = m.goal; t.head[1] = "HOW IT PLAYS"; t.body[1] = m.play; t.head[2] = "TIP"; t.body[2] = m.tip;
    return t;
}
GuideText mapGuideText(int map) {
    const MapGuide& m = mapGuide(map);
    GuideText t;
    t.title = mapDisplayName(map); t.facts = mapFacts(map);
    t.head[0] = "THE PLACE"; t.body[0] = m.look; t.head[1] = "WHERE TO GO"; t.body[1] = m.places; t.head[2] = "TIP"; t.body[2] = m.tip;
    return t;
}

void guidePanel(uikit::Painter& p, const uikit::Rect& r, int row, int map, const GuideText& t) {
    namespace T = uitheme;
    const float s = p.s, x = r.x + 14 * s, w = r.w - 28 * s;
    float text = 40 * s + (t.facts.empty() ? 0 : 26 * s) + (t.limits.empty() ? 0 : 26 * s) + 6 * s;
    for (int i = 0; i < 3; i++) if (!t.body[i].empty()) text += 24 * s + p.wrappedHeight(w, T::TYPE_BODY, t.body[i]) + 10 * s;
    const float art = std::min(w * 9 / 16, r.h - 14 * s - 14 * s - text);
    float y = r.y + 14 * s;
    if (art > 60 * s) {
        rowArt(p.hud, row, map, x, y, w, art);
        modeObjective(p.hud, row, x + w - 56 * s, y + 10 * s, 46 * s);
        y += art + 14 * s;
    }
    p.text(x, y, T::TYPE_HEADING, T::INK, t.title, w); y += 40 * s;
    if (!t.facts.empty()) { p.text(x, y, T::TYPE_LABEL, T::AMBER, t.facts, w); y += 26 * s; }
    if (!t.limits.empty()) { p.text(x, y, T::TYPE_LABEL, T::AMBER, t.limits, w); y += 26 * s; }
    y += 6 * s;
    for (int i = 0; i < 3; i++) if (!t.body[i].empty()) {
        p.text(x, y, T::TYPE_LABEL, T::DIM, t.head[i], w); y += 24 * s;
        y += p.wrapped({x, y, w, r.bottom() - y}, T::TYPE_BODY, T::INK, t.body[i]) + 10 * s;
    }
}
