#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "face_atlas.h"
#include "models.h"
#include "level_audit.h"
#include "level_pool.h"
#include "level_shipment_source.h"
#include "level_kit.h"

int runNativePolishTests(Game& g) {
    int failures=0;auto check=[&](bool ok,const char* name){logLine("[polishtest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    g.mute=true;g.demo=false;g.net.leave();g.pvpStop();
    std::memset(g.keys,0,sizeof(g.keys));std::memset(g.pressed,0,sizeof(g.pressed));
    std::memset(g.mouseDown,0,sizeof(g.mouseDown));std::memset(g.mousePressed,0,sizeof(g.mousePressed));
    {
        std::vector<unsigned char> source(250*240*4),atlas;
        for(int y=0;y<240;y++)for(int x=0;x<250;x++){int id=(y/60)*5+x/50;size_t p=((size_t)y*250+x)*4;source[p]=id*10;source[p+1]=80;source[p+2]=120;source[p+3]=255;}
        bool ok=buildEnemyFaceAtlas(source,250,240,atlas);
        for(int id=0;id<20&&ok;id++){auto c=enemyFaceCrop(id);ok=std::isfinite(c.angle)&&c.width>0&&c.height>0;
            for(int y=0;y<256&&ok;y+=17)for(int x=0;x<256;x+=17){size_t p=((size_t)((id/5)*256+y)*1280+(id%5)*256+x)*4;if(atlas[p]!=id*10||atlas[p+3]!=255)ok=false;}}
        check(ok,"all 20 portrait crops/rotations stay within their own cards, with padded edges");
        check(!buildEnemyFaceAtlas(source,10,10,atlas),"invalid face-sheet dimensions/buffer are rejected");
    }
    {
        Enemy target;target.passive=true;target.faceId=3;target.animAim=1;
        check(enemyFaceFor(target)==3,"passive face previews keep the selected portrait instead of all becoming the aiming card");
        MeshBuilder face;buildFacePatch(face,0,0,.2f,.25f);
        bool valid=!face.indices.empty();for(const auto& v:face.vertices)if(!std::isfinite(v.pos.x+v.pos.y+v.pos.z)||v.uv.x<0||v.uv.x>.2f||v.uv.y<0||v.uv.y>.25f)valid=false;
        check(valid,"anatomical face geometry has finite positions and UVs inside its atlas tile");
    }
    {
        std::vector<AABB> cols;std::vector<Lamp> lamps;std::vector<Ramp> ramps;LevelKit kit(cols,lamps,ramps);
        kit.plane(MAT_CONCRETE,{-2,0,0},4,4,Vec3(1),2,0);kit.plane(MAT_CONCRETE,{2,0,0},4,4,Vec3(1),2,0);
        bool ok=true;int shared=0;auto& v=kit.mb[MAT_CONCRETE].vertices;
        for(int a=0;a<4;a++)for(int b=4;b<8;b++)if(length2(v[a].pos-v[b].pos)<1e-8f){shared++;if(std::fabs(v[a].uv.x-v[b].uv.x)>1e-5f||std::fabs(v[a].uv.y-v[b].uv.y)>1e-5f)ok=false;}
        check(ok&&shared==2,"adjoining floor planes share continuous texture coordinates");
        for(int facing=0;facing<3;facing++)kit.windowGrid({0,2,0},facing,1,1,2,2,123,.5f,Vec3(1));
        bool winding=true;auto& windows=kit.mb[MAT_WHITE];
        for(size_t i=0;i<windows.indices.size();i+=3){auto& a=windows.vertices[windows.indices[i]];auto& b=windows.vertices[windows.indices[i+1]];auto& c=windows.vertices[windows.indices[i+2]];if(dot(cross(b.pos-a.pos,c.pos-a.pos),a.normal)<=0)winding=false;}
        check(winding,"windows on every facade face outward instead of disappearing under backface culling");
        kit.drumLying({0,0,0},.4f,Vec3(.5f));check(cols.back().mat==MAT_METAL,"lying drums retain metal impact material");
    }
    {
        bool ok=true;
        for(int kind=0;kind<6;kind++) {
            std::vector<AABB> base;std::vector<Lamp> lamps;std::vector<Ramp> ramps;LevelKit a(base,lamps,ramps);a.car({0,0,0},0,Vec3(.5f),false,kind);
            for(float yaw:{.4f,1.5707963f,2.7f}) {
                std::vector<AABB> rotated;LevelKit b(rotated,lamps,ramps);Vec3 position(3,0,7);b.car(position,yaw,Vec3(.5f),false,kind);
                if(base.size()!=rotated.size()){ok=false;continue;}
                auto matrix=matTY(position,yaw);
                for(size_t i=0;i<base.size();i++){auto expected=matrix.transformPoint((base[i].mn+base[i].mx)*.5f);auto actual=(rotated[i].mn+rotated[i].mx)*.5f;if(length2(expected-actual)>1e-7f||rotated[i].mat!=MAT_METAL)ok=false;}
            }
        }
        check(ok,"all six vehicle types rotate every collision section with the visible vehicle");
    }
    {
        g.mapIndex=MAP_STREET;g.colliders.clear();g.ramps.clear();surfZonesReset();surfZoneAdd(0,0,20,20,MAT_ASPHALT);
        g.colliders.push_back({{.1f,0,-1},{1,2,1}});g.colliders.back().mat=MAT_WOOD;g.buildCollisionGrid();
        check(g.stepSoundAt({0,0,0})==SND_STEP_ASPHALT,"nearby wooden wall does not replace asphalt footsteps");
        g.colliders.clear();g.buildCollisionGrid();surfZonesReset();surfZoneAdd(0,0,20,20,MAT_SAND,0);surfZoneAdd(0,0,10,10,MAT_METAL,3);
        check(g.stepSoundAt({0,3,0})==SND_STEP_METAL&&g.stepSoundAt({0,0,0})==SND_STEP_SAND,"surface material lookup distinguishes elevated floors from ground beneath them");
        check(g.surfaceKindAt({0,.02f,0})==SURF_SAND,"upper floor texture does not leak into ground-level bullet impacts");
    }
    int pvpMap=-1;
    for(int m=0;m<mapDefCount();m++)if(std::string(mapDef(m).key)=="rust")pvpMap=m;
    check(pvpMap>=0,"PvP-capable regression map exists");
    if(pvpMap>=0) {
        for(int mode:{MODE_SURVIVAL,MODE_ZOMBIE,MODE_PRACTICE,MODE_DEATHMATCH}) {
            g.mapIndex=pvpMap;g.gameMode=mode;g.hostilesEnabled=true;g.deploy();
            bool expected=mode==MODE_DEATHMATCH?g.pvpm.active:(g.gameMode==mode&&!g.pvpm.active);
            char name[150];snprintf(name,sizeof name,"deploying %s on a PvP-capable map preserves the selected rules",MODE_NAMES[mode]);check(expected,name);
            if(mode==MODE_PRACTICE){g.weapons[W_M4].mag=1;g.weapons[W_M4].reserve=0;g.updateWeapons(0);check(g.weapons[W_M4].mag==1&&g.weapons[W_M4].reserve==upgMaxReserve(W_M4),"Practice restores reserve ammo while preserving magazine/reload training");}
            if(mode==MODE_DEATHMATCH){g.weapons[W_M4].reserve=0;g.updateWeapons(0);check(g.weapons[W_M4].reserve==0,"competitive matches keep finite ammunition despite internal Practice state");}
        }
    }
    g.pvpStop();g.gameMode=MODE_SURVIVAL;g.hostilesEnabled=true;g.wave=1;g.toSpawn=0;g.bossPending=false;g.enemies.clear();g.waveClear=false;
    for(auto& w:g.weapons)w.reserve=0;
    g.updateWaves(.01f);bool resupply=true;
    for(int w=0;w<WEAPON_COUNT;w++)if(WEAPONS[w].startReserve>=4&&upgMaxReserve(w)>0&&g.weapons[w].reserve<=0)resupply=false;
    check(resupply,"Survival intermission resupplies all ammunition-based weapon families");
    int reserve=g.weapons[W_M4].reserve;g.updateWaves(.01f);check(g.weapons[W_M4].reserve==reserve,"wave-clear ammunition is awarded once, not every tick");

    {
        LevelMeshAudit audit;g_levelMeshAudit=&audit;
        char path[MAX_PATH]={};GetModuleFileNameA(nullptr,path,MAX_PATH);char* slash=strrchr(path,'\\');if(slash)slash[1]=0;
        FILE* csv=fopen((std::string(path)+"map-material-audit.csv").c_str(),"wb");
        check(csv!=nullptr,"map material audit report can be written");
        if(csv)fprintf(csv,"map,material,vertices,triangles,invalid,degenerate,reversed,unmapped,area_m2\n");
        for(int m=0;m<mapDefCount();m++) {
            if(m==poolMapId()&&!poolAssetsAvailable()) {
                logLine("[polishtest] SKIP Pool Day: optional original assets not installed");
                continue;
            }
            if(std::string(mapDef(m).key)=="mp_shipment"&&!shipmentSourceAssetsAvailable()) {
                logLine("[polishtest] SKIP Shipment Source: optional original assets not installed");
                continue;
            }
            g.mapIndex=m;g.buildLevel();size_t invalid=0,triangles=0;
            for(int mat=0;mat<MAT_COUNT;mat++){auto& a=audit.material[mat];invalid+=a.invalid+a.degenerate+a.reversed+a.unmapped;triangles+=a.triangles;
                if(csv)fprintf(csv,"%s,%s,%zu,%zu,%zu,%zu,%zu,%zu,%.3f\n",mapDef(m).key,materialDesc(mat).name,a.vertices,a.triangles,a.invalid,a.degenerate,a.reversed,a.unmapped,a.area);}
            for(auto& b:g.colliders)if(!std::isfinite(b.mn.x+b.mn.y+b.mn.z+b.mx.x+b.mx.y+b.mx.z)||b.mn.x>b.mx.x||b.mn.y>b.mx.y||b.mn.z>b.mx.z||b.mat < -1||b.mat>=MAT_COUNT)invalid++;
            char name[160];snprintf(name,sizeof name,"%s: valid world geometry/UVs/winding, ordered colliders and material tags",mapDef(m).key);check(invalid==0&&triangles>0,name);
            int nodes=0,blocked=0;
            for(size_t cell=0;cell<g.nav.nLay.size();cell++) {
                Vec3 point=g.nav.cellCenter((int)cell%g.nav.dimX,(int)cell/g.nav.dimX);
                for(int layer=0;layer<g.nav.nLay[cell];layer++) {
                    point.y=g.nav.lay[cell*NavGrid::MAXL+layer];nodes++;
                    if(g.circleBlocked(point.x,point.z,point.y,.34f,1.82f,.5f))blocked++;
                }
            }
            logLine("[polishtest] %s walkable sweep: %d nodes, %d blocked",mapDef(m).key,nodes,blocked);
            snprintf(name,sizeof name,"%s: every navigable ground/floor layer fits the physical walker hull",mapDef(m).key);check(nodes>0&&blocked==0,name);

        }
        if(csv)fclose(csv);g_levelMeshAudit=nullptr;
    }
    g.upg.open=false;g.pvpStop();g.gameMode=MODE_SURVIVAL;g.mapIndex=MAP_STREET;g.buildLevel();
    logLine("[polishtest] ---- %d failed ----",failures);return failures;
}
