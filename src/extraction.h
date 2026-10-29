#pragma once
// Blackwater campaign rules. No renderer or socket dependencies; Net carries these
// snapshots over the existing reliable channel and the host alone advances them.
#include "math.h"
#include <string>
#include <vector>
#include <functional>
#include <cstdint>

enum ExtractCreature { XC_STALKER, XC_BRUTE, XC_SIREN, XC_LURKER, XC_SPITTER, XC_HUNTER,
                       XC_WARDEN, XC_CHOIR, XC_HARROW, XC_COUNT };
struct ExtractCreatureDef { const char* name; float hp, speed, scale, damage, windup, cooldown; };
extern const ExtractCreatureDef EX_CREATURES[XC_COUNT];
struct ExtractChapter { const char* name; const char* objective; const char* radio; Vec3 terminal; float gateZ; int boss; };
extern const ExtractChapter EX_CHAPTERS[7];
struct ExtractCache { Vec3 pos; int kind; const char* name; }; // 0 supply, 1 medicine, 2 intel, 3 armory
extern const ExtractCache EX_CACHES[10];
struct ExtractParticipant { int id=1; Vec3 pos; bool alive=true, use=false; };
struct ExtractHazard { int id=0, kind=0; Vec3 pos; float radius=2, delay=1, life=5, damage=12, tick=0; };
struct ExtractionState {
    int epoch=0, seq=0, stage=0, result=0, reason=0; // result 1 extracted, 2 failed; reason 1 wipe,2 missed flight,3 host lost,4 mission time
    int participants=1, peakPlayers=1, bossId=0, bosses=0, slain=0, caches=0, intel=0, boarded=0;
    unsigned lootMask=0;
    float elapsed=0, stageTime=0, hold=0, timer=0, wipe=0;
    bool bossStarted=false, bossDefeated=false;
    void reset(int run);
    Vec3 objective() const;
    float gate() const;
    void tick(float dt, const std::vector<ExtractParticipant>& team);
    void fail(int why);
};
float extractionHpScale(int players, bool boss);
float extractionDamageScale(int players);
int extractionEncounterCount(int stage, int players);
std::string extractionEncode(const ExtractionState& s);
bool extractionDecode(const char* line, ExtractionState& s);
std::string extractionHazardsEncode(int epoch, int seq, const std::vector<ExtractHazard>& hazards);
bool extractionHazardsDecode(const char* line, int epoch, int& seq, std::vector<ExtractHazard>& hazards);

struct Enemy; struct MeshBuilder; struct MapDef; class Game;
static const int EXTRACTION_MESH_ID=90000;
void extractionMapDef(MapDef& d);
void extractionBuildMesh(int kind, int part, MeshBuilder& b);
void extractionEmitParts(const Enemy& e, float time, const std::function<void(const Mat4&,int)>& emit);
void extractionDrawMesh(int id);
void extractionDestroyMeshes();
bool extractionRay(const Enemy& e,const Vec3& ro,const Vec3& rd,float maxT,float& t,float& mult);
int runExtractionTests(Game& g);
int runExtractionNetTests(Game& g);
