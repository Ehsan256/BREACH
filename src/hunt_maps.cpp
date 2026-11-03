#include "hunt_maps.h"
#include "mapdef.h"
#include <cmath>

namespace {
HuntFixture fixture(int kind,Vec3 p,Vec3 size,int group,const char* label){HuntFixture f;f.kind=kind;f.pos=p;f.size=size;f.group=group;f.label=label;return f;}
const std::vector<HuntFixture>& authored(int map){
    static const std::vector<HuntFixture> foundry={
        fixture(HD_SUPPLY,{-28,0,-15},{.9f,.55f,.55f},0,"WORKSHOP AMMUNITION"),
        fixture(HD_SUPPLY,{29.2f,0,-15},{.9f,.55f,.55f},0,"SERVICE AMMUNITION"),
        fixture(HD_SUPPLY,{9.2f,0,22},{.9f,.55f,.55f},0,"FURNACE AMMUNITION"),
        fixture(HD_MEDICAL,{-8,0,22},{.65f,.55f,.45f},0,"EMERGENCY MEDICAL"),
        fixture(HD_MEDICAL,{34.5f,0,-22.2f},{.65f,.55f,.45f},0,"SERVICE MEDICAL"),
        fixture(HD_GENERATOR,{-19,0,6.5f},{.8f,1.25f,.55f},1,"WORKSHOP POWER"),
        fixture(HD_LAMP,{-19,0,8.2f},{.35f,2.5f,.35f},1,"WORK LIGHT"),
        fixture(HD_LAMP,{.8f,0,10.5f},{.35f,2.5f,.35f},1,"WORK LIGHT"),
        fixture(HD_ALARM,{31.5f,0,8.5f},{.4f,1.35f,.3f},1,"YARD ALARM"),
        fixture(HD_DOOR,{38.5f,0,-11.25f},{2.6f,2.55f,.13f},0,"SERVICE DOOR"),
        fixture(HD_GLASS,{-32,0,-11.25f},{2.6f,2.5f,.08f},0,"WORKSHOP GLASS"),
        fixture(HD_POWDER,{11.2f,0,-19},{.65f,.95f,.65f},0,"PRESSURIZED CYLINDER")};
    static const std::vector<HuntFixture> village={
        fixture(HD_SUPPLY,{-17.2f,0,-19},{.9f,.55f,.55f},0,"HOUSE AMMUNITION"),
        fixture(HD_SUPPLY,{16,0,23},{.9f,.55f,.55f},0,"HOUSE AMMUNITION"),
        fixture(HD_SUPPLY,{-29,0,1.2f},{.9f,.55f,.55f},0,"CHURCH AMMUNITION"),
        fixture(HD_MEDICAL,{17.2f,0,-19},{.65f,.55f,.45f},0,"FIRST AID"),
        fixture(HD_MEDICAL,{-16,0,23},{.65f,.55f,.45f},0,"FIRST AID"),
        fixture(HD_GENERATOR,{28,0,13},{.8f,1.25f,.55f},2,"MARKET POWER"),
        fixture(HD_LAMP,{26,0,11},{.35f,2.5f,.35f},2,"SEARCH LIGHT"),
        fixture(HD_LAMP,{29.2f,0,-13},{.35f,2.5f,.35f},2,"SEARCH LIGHT"),
        fixture(HD_ALARM,{-28,0,-12},{.4f,1.35f,.3f},2,"CHURCH ALARM"),
        fixture(HD_DOOR,{16,0,-15},{2.65f,2.72f,.13f},0,"HOUSE DOOR"),
        fixture(HD_GLASS,{-16,0,15},{2.65f,2.72f,.08f},0,"HOUSE GLASS"),
        fixture(HD_POWDER,{28,0,-26},{.65f,.95f,.65f},0,"FUEL CYLINDER")};
    static const std::vector<HuntFixture> tower={
        fixture(HD_SUPPLY,{-17.2f,4,-22},{.9f,.55f,.55f},0,"WARD AMMUNITION"),
        fixture(HD_SUPPLY,{23.2f,4,-16},{.9f,.55f,.55f},0,"WARD AMMUNITION"),
        fixture(HD_SUPPLY,{-23.2f,4,16},{.9f,.55f,.55f},0,"WARD AMMUNITION"),
        fixture(HD_MEDICAL,{0,0,-18},{.65f,.55f,.45f},0,"TRIAGE MEDICAL"),
        fixture(HD_MEDICAL,{0,4,18},{.65f,.55f,.45f},0,"WARD MEDICAL"),
        fixture(HD_GENERATOR,{0,0,-29},{.8f,1.25f,.55f},3,"EMERGENCY POWER"),
        fixture(HD_LAMP,{2,0,-18},{.35f,2.5f,.35f},3,"TRIAGE LIGHT"),
        fixture(HD_LAMP,{-2,4,18},{.35f,2.5f,.35f},3,"WARD LIGHT"),
        fixture(HD_ALARM,{0,0,18},{.4f,1.35f,.3f},3,"EVACUATION ALARM"),
        fixture(HD_DOOR,{8,0,-14},{.13f,2.28f,1.7f},0,"WARD DOOR"),
        fixture(HD_GLASS,{-8,4,14},{.08f,2.28f,1.7f},0,"WARD GLASS"),
        fixture(HD_POWDER,{-2,0,-24},{.65f,.95f,.65f},0,"OXYGEN CYLINDER")};
    static const std::vector<HuntFixture> bunker={
        fixture(HD_SUPPLY,{-22,0,-176.8f},{.9f,.55f,.55f},0,"LAB AMMUNITION"),
        fixture(HD_SUPPLY,{22,0,-190.8f},{.9f,.55f,.55f},0,"LAB AMMUNITION"),
        fixture(HD_SUPPLY,{0,0,-147},{.9f,.55f,.55f},0,"SECURITY AMMUNITION"),
        fixture(HD_MEDICAL,{22,0,-204.8f},{.65f,.55f,.45f},0,"ISOLATION MEDICAL"),
        fixture(HD_MEDICAL,{-22,0,-190.8f},{.65f,.55f,.45f},0,"ISOLATION MEDICAL"),
        fixture(HD_GENERATOR,{-5,0,-166},{.8f,1.25f,.55f},4,"LABORATORY POWER"),
        fixture(HD_LAMP,{-5,0,-174},{.35f,2.5f,.35f},4,"QUARANTINE LIGHT"),
        fixture(HD_LAMP,{5,0,-215},{.35f,2.5f,.35f},4,"QUARANTINE LIGHT"),
        fixture(HD_ALARM,{5,0,-166},{.4f,1.35f,.3f},4,"CONTAINMENT ALARM"),
        fixture(HD_DOOR,{18,0,-180},{.13f,2.72f,3.4f},0,"ISOLATION DOOR"),
        fixture(HD_GLASS,{-18,0,-208},{.08f,2.72f,3.4f},0,"ISOLATION GLASS"),
        fixture(HD_POWDER,{5,0,-155},{.65f,.95f,.65f},0,"FUEL CYLINDER")};
    static const std::vector<HuntFixture> empty;
    switch(map){case 11:return foundry;case 24:return village;case 4:return tower;case 22:return bunker;default:return empty;}
}
HuntMap makeMap(int id,Vec3 lo,Vec3 hi,HuntSpawn prison,HuntSpawn release,std::vector<HuntSpawn> survivors,std::vector<Vec3> exits){
    HuntMap m;m.id=id;m.prisonMin=lo;m.prisonMax=hi;m.prison=prison;m.release=release;m.survivors=std::move(survivors);m.extractions=std::move(exits);
    for(const auto& f:authored(id))m.devices.push_back({f.pos,f.kind,2.5f});return m;
}
bool sane(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length(p)<10000;}
}
const HuntMap* huntMapFor(int id){
    static const HuntMap foundry=makeMap(11,{-41,0,-7},{-34,3,7},{{-38,0,0},-PI*.5f},{{-31.5f,0,0},-PI*.5f},
        {{{34.5f,0,-21},PI*.5f},{{28,0,-15},PI*.5f},{{10,0,-19},0},{{0,0,10.5f},0},{{8,0,22},PI},{{36,0,27},PI},{{33,0,22.5f},PI}},
        {{-36,0,27},{36,0,27},{10,0,-19}});
    static const HuntMap village=makeMap(24,{-6,0,34},{6,3,41},{{0,0,38},0},{{0,0,25},0},
        {{{-20,0,-38},PI},{{-12,0,-38},PI},{{4,0,-38},PI},{{20,0,-38},PI},{{-16,0,-19},0},{{16,0,-19},0},{{28,0,-13},0}},
        {{0,0,-38},{-29,0,0},{28,0,29}});
    static const HuntMap tower=makeMap(4,{-2.4f,0,26},{2.4f,3,32},{{0,0,30},0},{{0,0,22},0},
        {{{0,0,-30},PI},{{-30,0,0},-PI*.5f},{{30,0,0},PI*.5f},{{-16,4,-22},0},{{16,4,22},PI},{{22,4,-16},0},{{-22,4,16},PI}},
        {{0,0,-30},{30,0,0},{-30,0,0}});
    static const HuntMap bunker=makeMap(22,{-6,0,-125},{6,4,-117},{{0,0,-121},0},{{0,0,-132},0},
        {{{-22,0,-178},0},{{22,0,-178},0},{{-22,0,-192},0},{{22,0,-192},0},{{-22,0,-206},0},{{22,0,-206},0},{{0,0,-215},PI}},
        {{0,0,-220},{0,0,-166},{0,0,-151}});
    switch(id){case 11:return &foundry;case 24:return &village;case 4:return &tower;case 22:return &bunker;default:return nullptr;}
}
int huntDefaultMap(){return 11;}
const std::vector<HuntFixture>& huntFixtures(int map){return authored(map);}
const char* huntScenarioName(int map){switch(map){case 11:return "FOUNDRY // INDUSTRIAL LOCKDOWN";case 24:return "SAINT-MARTIN // DEAD VILLAGE";case 4:return "TOWER // EMERGENCY WARD";case 22:return "BLACKWATER // CONTAINMENT BUNKER";default:return "HUNT";}}
const char* huntScenarioDescription(int map){switch(map){case 11:return "Workshops, furnace lanes and a raised service bridge.";case 24:return "Ruined houses, market lanes and a church escape route.";case 4:return "Two floors of narrow ward corridors around an open atrium.";case 22:return "Isolation rooms and a furnace hall linked by a service road.";default:return "";}}
bool huntMapValid(const HuntMap& m,std::string& error){
    auto fail=[&](const char* why){error=why;return false;};
    if(m.id<0||m.id>=mapDefCount()||m.survivors.size()<7||m.extractions.size()<2||m.extractions.size()>8)return fail("Hunt map needs seven survivor spawns and multiple extraction routes");
    if(!sane(m.prisonMin)||!sane(m.prisonMax)||m.prisonMin.x>=m.prisonMax.x||m.prisonMin.y>=m.prisonMax.y||m.prisonMin.z>=m.prisonMax.z)return fail("Invalid Hunter preparation area");
    const auto& p=m.prison.pos;if(!sane(p)||p.x<m.prisonMin.x||p.x>m.prisonMax.x||p.y<m.prisonMin.y||p.y>m.prisonMax.y||p.z<m.prisonMin.z||p.z>m.prisonMax.z)return fail("Hunter spawn outside preparation area");
    if(!sane(m.release.pos))return fail("Invalid Hunter release spawn");
    for(size_t i=0;i<m.survivors.size();i++){if(!sane(m.survivors[i].pos)||length(m.survivors[i].pos-p)<12)return fail("Survivor spawn too close to Hunter");for(size_t j=0;j<i;j++)if(length(m.survivors[i].pos-m.survivors[j].pos)<1.2f)return fail("Overlapping Survivor spawns");}
    for(auto p:m.extractions)if(!sane(p))return fail("Invalid extraction candidate");
    if(m.devices.size()>64)return fail("Too many Hunt devices");
    error.clear();return true;
}
AABB huntFixtureBounds(const HuntFixture& f){const Vec3 c=f.pos+Vec3(0,f.size.y*.5f,0);return {c-f.size*.5f,c+f.size*.5f};}
bool huntFixtureSolid(const HuntFixture& f,bool open,bool broken){return !broken&&((f.kind==HD_DOOR&&!open)||f.kind==HD_GLASS);}
