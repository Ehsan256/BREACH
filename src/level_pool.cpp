// Original fy_pool_day coordinates, with game rules supplied by BREACH.
#include "level_pool.h"
#include "classic_dust2.h"
#include <fstream>
#include <cmath>

namespace {
Vec3 P(float x,float y,float z=0) { return dust2Point(x,y,z)+Vec3(0,.002f,0); }
}

int poolMapId() { return 27; }
bool poolAssetsAvailable() {
    for(const char* prefix:{"assets/maps/pool_day/","../assets/maps/pool_day/"}) {
        const std::string directory=prefix;
        if(std::ifstream(directory+"world.bin",std::ios::binary)&&
           std::ifstream(directory+"atlas0.png",std::ios::binary)&&
           std::ifstream(directory+"atlas1.png",std::ios::binary)&&
           std::ifstream(directory+"surfaces.bin",std::ios::binary)&&
           std::ifstream(directory+"sky.png",std::ios::binary))return true;
    }
    return false;
}

void poolFillDef(MapDef& d) {
    d.key="pool_day";d.name="POOL DAY - CLASSIC";d.hidden=!poolAssetsAvailable();
    // BSP model zero bounds. Coordinate conversion matches the Dust II importer.
    d.bounds={-22.4f,-38.4f,16.f,12.8f};
    d.light={Vec3(.64f,.70f,.75f),.0005f,normalize(Vec3(-.35f,.85f,.35f)),
        Vec3(.85f,.85f,.78f),Vec3(.45f,.45f,.43f),0,false,0,1.f,8.f,.75f};
    // Source entity XY is preserved. All 32 standing hulls settle at source Z=0;
    // source entity Z is a spawn centre, not the final feet height.
    d.teamA={P(-453,-53),P(-557,-54),P(-197,157),P(-329,-49),
        P(-197,-63),P(-74,-67),P(42,-116),P(61,150),P(-400,170),
        P(299,227),P(-564,210),P(-563,83),P(188,-113),P(181,9),P(265,117),P(81,-13)};
    d.teamB={P(-200,897),P(30,883),P(-289,1072),P(-160,1137),
        P(-68,1068),P(36,1133),P(100,1036),P(-576,845),P(-586,974),
        P(-590,1094),P(-450,1100),P(-403,847),P(-398,965),P(300,908),P(168,1136),P(160,876)};
    d.playerSpawn=d.teamA.front();
    for(int i=0;i<9;i++)d.lanSpawns[i]=i%2?d.teamB[i/2]:d.teamA[i/2];
    // The first two source entities see each other through the pool entrance.
    // Use another original red-room start for the primary LAN opposition;
    // preserve all original coordinates and the complete PvP candidate lists.
    d.lanSpawns[1]=d.teamB[7];
    // Original starts on both sides are retained. The first twelve are away
    // from the local insertion for the legacy practice enemy-spawn list.
    d.ffaSpawns=d.teamB;d.ffaSpawns.insert(d.ffaSpawns.end(),d.teamA.begin(),d.teamA.end());
    d.modes=MM_DEATHMATCH|MM_PRACTICE|MM_TDM|MM_FFA;
    d.meta={"amb_pool_water","thumb_pool_day",
        "Original Pool Day: tiled locker rooms, diving board, swimming pool and side passages.","classic|pool|small|pvp|evolution"};
}

void poolAddWater(Traversal& t) {
    // Exact bounds of source func_water models 1 and 19. The second is shallow.
    t.addWater(-8.f,-16.8f,1.6f,-10.4f,7.8f,5.6f,.65f,-1);
    t.addWater(8.8f,-16.8f,12.f,-13.6f,7.8f,6.8f,.65f,-1);
}

PvpRules poolRules(const MapDef& d) {
    PvpRules r;
    r.modeMask=(1u<<PVP_TDM)|(1u<<PVP_FFA)|(1u<<PVP_KC)|
        (1u<<PVP_HP)|(1u<<PVP_EVOLUTION)|(1u<<PVP_KNIVES);
    r.dangerRadius=7.f;r.losRange=65.f;
    for(int team=0;team<2;team++)for(const Vec3& p:team?d.teamB:d.teamA)
        r.team[team].push_back({p,team?PI:0.f});
    for(const Vec3& p:d.ffaSpawns)r.ffa.push_back({p,std::atan2(p.x+3.2f,p.z+12.8f)});
    r.fallback=r.ffa;
    // Native rules use existing dry floor areas; no source geometry is changed.
    // C sits on the flat south deck, clear of the source diving-board plinth.
    r.points={{P(-448,512),1.7f,'A'},{P(160,544),1.7f,'B'},{P(-32,320),1.7f,'C'}};
    r.hpOrder={0,2,1};r.hpRotate=35.f;
    return r;
}
