#pragma once
#include "render.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// Authored by the map capture pass, in deterministic building/cell/layer order.
// Captured material triangles and collision volumes are removed from static
// LevelKit geometry: these cells are the sole visual and physical shell.
struct ChristmasStructureSurface { int material=0; MeshBuilder mesh; bool glow=false; };
struct ChristmasStructureLamp { Vec3 pos,color; };
enum ChristmasStructureKind { CHS_NORMAL,CHS_HOUSE,CHS_DOOR,CHS_PORTAL,CHS_BARRICADE };
struct ChristmasStructureDef {
    AABB bounds;
    int shelter=0,layer=0,material=0;
    int kind=CHS_NORMAL,defense=-1;
    float health=70;
    Vec3 tint={.48f,.31f,.17f};
    std::vector<ChristmasStructureSurface> surfaces;
    std::vector<ChristmasStructureLamp> lamps;
};
const std::vector<ChristmasStructureDef>& christmasStructureLayout();
constexpr int CHRISTMAS_STRUCTURE_LIMIT=65535;
struct ChristmasStructurePiece {
    float health=0;
    unsigned seq=0;
    int collider=-1,chunk=-1;
    std::vector<int> lamps;
};
struct ChristmasStructureGroup { AABB bounds; std::vector<int> cells; };
struct ChristmasStructureChunk { AABB bounds; std::vector<int> cells; unsigned revision=1; };
struct ChristmasStructureShooter { int life=0,request=0; float firedAt=-10000; };
struct ChristmasStructureAssembly {
    unsigned revision=0,layout=0;
    int epoch=-1,turn=-1,stageSerial=0,total=0,parts=0,received=0;
    std::vector<std::string> text;
    float age=0;
};
struct ChristmasStructures {
    int map=-1,epoch=-1,turn=-1,request=0;
    int stageSerial=0,appliedStage=-1;
    unsigned generation=0,visualRevision=0,revision=0,layout=0;
    bool ready=false,navDirty=false,fullQueued=false;
    float sync=0,repair=0,navDelay=0,soundTime=-100;
    std::vector<ChristmasStructurePiece> items;
    std::vector<ChristmasStructureGroup> groups;
    std::vector<ChristmasStructureChunk> chunks;
    std::map<int,ChristmasStructureShooter> shooters;
    std::map<int,float> requests;
    std::set<int> dirty;
    ChristmasStructureAssembly assembly;
    std::vector<std::string> deferred;
    std::vector<std::string> outgoing;
    size_t outgoingAt=0;
    std::vector<int> house,doors,portals;
    std::vector<int> barriers[3];
    std::map<int,int> defenseRequests;
    std::map<int,float> defenseCooldown;
    float houseHealth=0,houseMaximum=0;
};
// Baselines are byte durability RLE (0 destroyed, 255 pristine), bounded and
// decoded atomically. Exposed for malformed/reordered snapshot regression tests.
std::string christmasStructureEncode(const std::vector<unsigned char>& health);
bool christmasStructureDecode(const std::string&,size_t count,std::vector<unsigned char>&);
class Game;
int runChristmasStructureTests(Game&);
int runChristmasStructureNetTests(Game&);
