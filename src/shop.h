#pragma once
// Zombie-mode shop objects (shop.cpp): wall-buy weapon plaques, the mystery box and the pack-a-punch machine, placed on every map by a
// deterministic placer (walls found with rays around nav-reachable points) so they work on all maps without per-map data.
// The pure rules (prices, box pool, purchase validation, wire lines) are free of Game so the headless test (zombie_test: shopChecks) can pin them.
//
// Multiplayer is host-authoritative and rides the existing "UP " reliable lines (no new packet type, NET_PROTO unchanged):
//   client -> host   "UP S B <obj> <heldWeapon>"                       interact request
//   host -> owner    "UP S R <ok> <obj> <weapon> <level> <points>"      result (weapon = granted weapon, level = new PaP level or -1)
//   host -> everyone "UP S X <obj> <weapon> <player>"                   mystery box opened (feed message; the weapon was rolled on the host)
// PaP raises the upgrade level through the normal level table (upg.table + "UP L" broadcast), so the shared team points and
// weapon levels behave exactly like the upgrade menu. Points are the shared team score the host already owns.
#include "math.h"
#include <string>
#include <vector>
#include <cstdint>
#include "weapon_bits.h"

enum ShopKind { SH_WALL = 0, SH_BOX = 1, SH_PAP = 2, SH_COUNT };

struct ShopObj {
    int id = 0, kind = SH_WALL;
    Vec3 pos;             // stand point in front of the object (free floor)
    Vec3 wall;            // plaque position on the wall
    float yaw = 0;        // direction the plaque faces (away from the wall)
    int weapon = 0;       // wall buy: the weapon sold
};

static const int SHOP_BOX_COST = 950;
static const int SHOP_PAP_COST = 2500;
static const int SHOP_PAP_LEVELS = 2;       // levels added to the held weapon (capped at UPG_MAX_LEVEL)
static const float SHOP_RANGE = 2.1f;       // flat metres from the stand point

int shopWallPrice(int weapon);                         // full price of a weapon at a wall plaque (0 = not sold on walls)
int shopWallAmmoPrice(int weapon);                     // refill price when the weapon is already owned (half)
bool shopBoxEligible(int weapon);                      // can the mystery box roll it
int shopBoxRoll(uint32_t& rng, int heldWeapon, WeaponBits ownedMask);   // random eligible weapon, never the held one

struct ShopResult { bool ok = false; int cost = 0; int weapon = -1; int newLevel = -1; bool ammoOnly = false; const char* why = ""; };
// Pure purchase: `points` is the shared pool, `lv` the buyer's upgrade levels, `owned` the weapons the buyer owns (bit per weapon).
ShopResult shopPurchase(const ShopObj& o, int heldWeapon, int* lvl /*UPG_SLOTS entries*/, int& points, WeaponBits& owned, uint32_t& rng, bool inRange);

std::string shopEncodeBuy(int obj, int held);
bool shopDecodeBuy(const char* line, int& obj, int& held);
std::string shopEncodeReply(bool ok, int obj, int weapon, int level, int points);
bool shopDecodeReply(const char* line, bool& ok, int& obj, int& weapon, int& level, int& points);
std::string shopEncodeBox(int obj, int weapon, int player);
bool shopDecodeBox(const char* line, int& obj, int& weapon, int& player);

class Game;
int runShopChecks(Game& g);    // zombie_test.cpp calls it; log tag [zombietest]
std::string shopHandoffEncode(int retiringHost);
bool shopHandoffRestore(const std::string& line,int newHost,bool validateOnly=false);
