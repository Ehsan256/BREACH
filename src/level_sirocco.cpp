// Map slot/key retained for existing saves and lobby packets. Geometry now comes
// directly from the classic Dust II BSP through tools/import_dust2.py.
#include "level_sirocco.h"
#include "classic_dust2.h"
#include <cmath>
namespace { Vec3 P(float x,float y,float z){return dust2Point(x,y,z)+Vec3(0,.002f,0);} }
void siroccoFillDef(MapDef& d) {
    d.key="sirocco";d.name="DUST II - CLASSIC";d.hidden=false;
    d.bounds={-70.4f,-98.4f,51.2f,41.6f};
    d.light={Vec3(.68f,.66f,.57f),.0008f,normalize(Vec3(-.35f,.85f,.35f)),Vec3(.85f,.79f,.66f),Vec3(.45f,.43f,.39f),0,false,0,1.0f,8.0f,.75f};
    d.teamA={P(448,2464,-128),P(352,2464,-128),P(256,2464,-128),P(448,2112,-128),
             P(160,2464,-128),P(352,2112,-128),P(256,2112,-128),P(160,2112,-128),
             P(64,2112,-128),P(-96,2240,-128),P(448,2240,-128),P(352,2240,-128)};
    d.teamB={P(-832,-704,128),P(-832,-800,128),P(-832,-896,128.5f),P(-736,-896,128.5f),
             P(-736,-800,128),P(-736,-704,128),P(-640,-896,128.5f),P(-640,-800,128),
             P(-640,-704,128),P(-544,-896,128.5f),P(-544,-800,128),P(-544,-704,128)};
    d.playerSpawn=d.teamB.front();
    d.ffaSpawns={d.teamA[0],P(-1720,440,0),P(-1536,2688,0),P(1152,2496,96),
                 P(-448,1500,-128),P(-1700,0,0),P(1450,1500,0),P(1400,400,-136.8f),
                 P(720,400,0),P(-1720,1160,32),P(-1536,2400,0),P(1450,2200,0)};
    d.domPoints={P(-480,1960,-128),P(-400,800,-8),P(-1420,-400,128)};
    for(int i=0;i<9;i++)d.lanSpawns[i]=i%2?d.teamB[i/2]:d.teamA[i/2];
    d.modes=MM_DEATHMATCH|MM_PRACTICE|MM_TDM|MM_FFA|MM_DOM;
    d.meta={"amb_desert_wind_sand","thumb_sirocco","Classic Dust II: original layout, textures, tunnels, mid and bombsites.","classic|desert|pvp|evolution"};
}
PvpRules siroccoRules(const MapDef& d) {
    PvpRules r;r.modeMask=(1u<<PVP_COUNT)-1u;r.dangerRadius=13;r.losRange=110;
    for(int team=0;team<2;team++)for(const Vec3& p:team?d.teamB:d.teamA)r.team[team].push_back({p,team?0.0f:PI});
    for(const Vec3& p:d.ffaSpawns)r.ffa.push_back({p,std::atan2(p.x,p.z+28)});
    r.fallback=r.ffa;
    for(int i=0;i<3;i++)r.points.push_back({d.domPoints[i],3.2f,char('A'+i)});
    r.sites={{P(1152,2496,96),3.2f,'A'},{P(-1536,2688,0),4.0f,'B'}};
    r.hpOrder={1,0,2};r.sndRound=115;r.sndFreeze=5;r.hpRotate=50;
    return r;
}
