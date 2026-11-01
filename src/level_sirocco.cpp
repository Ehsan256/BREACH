// SIROCCO: an original North African arena inspired by Dust II's route topology.
// North = blue spawn, south = red spawn; A is northeast, B northwest.
// All visible architecture, doors, stairs, cover and signs are native geometry.
#include "level_sirocco.h"
#include "level_kit.h"
#include "pvp.h"
#include <cmath>
#include <string>

namespace {
using V = Vec3;
const V sand(.73f,.63f,.45f), plaster(.83f,.75f,.61f), stone(.67f,.57f,.41f);
const V pale(.91f,.84f,.70f), clay(.66f,.42f,.29f), blue(.22f,.37f,.43f);
const V wood(.39f,.27f,.16f), iron(.22f,.23f,.22f), red(.67f,.17f,.12f);

struct Builder {
    std::vector<GeoItem> items;
    GeoItem& add(const std::string& id, GeoKind kind, V p, V size, int mat, V c) {
        GeoItem g; g.id = "sir_" + id; g.kind = kind; g.pos = p; g.dim = size; g.mat = mat; g.color = c;
        g.cat = kind == GK_SLAB ? GC_FLOOR : kind == GK_WALL ? GC_WALL : GC_PROP;
        items.push_back(g); return items.back();
    }
    GeoItem& mass(const std::string& id, float x0,float z0,float x1,float z1,float h,V c,float base=0) {
        return add(id,GK_BOX,V((x0+x1)*.5f,base,(z0+z1)*.5f),V(x1-x0,h,z1-z0),MAT_CONCRETE,c);
    }
    void wall(const std::string& id,bool alongX,float fixed,float a,float b,float h,V c,
              std::vector<GeoOpening> openings={},float base=0,float thick=.55f) {
        auto& g=add(id,GK_WALL,alongX?V((a+b)*.5f,base,fixed):V(fixed,base,(a+b)*.5f),V(b-a,h,thick),MAT_CONCRETE,c);
        g.yawDeg=alongX?0:90; g.ops=openings;
    }
    void floor(const std::string& id,float x0,float z0,float x1,float z1,float y,V c,int mat=MAT_CONCRETE) {
        auto& g=add(id,GK_SLAB,V((x0+x1)*.5f,y,(z0+z1)*.5f),V(x1-x0,.08f,z1-z0),mat,c);
        g.flags=GF_VISUAL_ONLY;
    }
    void crate(const std::string& id,float x,float z,float size,float y=0) {
        add(id,GK_CRATE,V(x,y,z),V(size,size,size),MAT_WOOD,wood);
    }
};

// Relief lettering built from small bars. Fixed map signs use geometry, not an
// opaque decal that can detach from its wall or require a new runtime texture.
void letter(LevelKit& k,Vec3 p,char glyph,float scale,float yaw,V c) {
    const char* bits=glyph=='A'?"01110100011000111111100011000110001":
                     glyph=='B'?"11110100011000111110100011000111110":
                     glyph=='M'?"10001110111010110101100011000110001":
                     glyph=='L'?"10000100001000010000100001000011111":
                                "00100011001111100100001000010000100";
    Mat4 m=matTY(p,yaw);
    for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(bits[row*5+col]=='1')
        k.boxM(MAT_CONCRETE,m*Mat4::translation(V((col-2)*scale,(6-row)*scale,0)),V(scale*.98f,scale*.98f,.025f),c,1);
}

void doorLeaves(LevelKit& k,V c,bool alongX,float gap,float height) {
    // The leaves are folded into the jambs. The visible panels and colliders
    // agree, and the central clearance remains at least 3.6 m.
    for(int s:{-1,1}) {
        V p=c+(alongX?V(s*(gap*.5f+.38f),0,.18f):V(.18f,0,s*(gap*.5f+.38f)));
        V size=alongX?V(.60f,height,1.9f):V(1.9f,height,.60f);
        k.box(MAT_WOOD,p+V(0,height*.5f,0),size,wood,true,.55f);
        for(float h:{.35f,height*.5f,height-.32f})
            k.box(MAT_METAL,p+V(0,h,0),alongX?V(.66f,.10f,1.97f):V(1.97f,.10f,.66f),iron,false,.5f);
    }
}

void facade(LevelKit& k,float x0,float z0,float x1,float z1,float h,V tint,int count) {
    // Roof parapets, sun-bleached cornices and recessed shutter relief stay on
    // solid building faces. Small trim does not introduce movement snags.
    k.box(MAT_CONCRETE,V((x0+x1)*.5f,h+.17f,(z0+z1)*.5f),V(x1-x0+.25f,.34f,z1-z0+.25f),tint*.91f,false,2);
    for(int i=0;i<count;i++) {
        float x=x0+(x1-x0)*(i+.5f)/count;
        for(float z:{z0-.025f,z1+.025f}) {
            float yy=h>7?4.6f:3.7f;
            k.box(MAT_CONCRETE,V(x,yy,z),V(1.28f,1.82f,.09f),stone*.75f,false,1);
            k.box(MAT_WOOD,V(x,yy,z+(z<z0?-.055f:.055f)),V(1.05f,1.54f,.04f),blue*(.85f+.10f*(i%3)),false,.45f);
            for(int sl=0;sl<6;sl++)k.box(MAT_WOOD,V(x,yy-.62f+sl*.24f,z+(z<z0?-.085f:.085f)),V(1.05f,.045f,.05f),pale*.55f,false,1);
        }
    }
    const int sideCount=std::max(1,int((z1-z0)/6));
    for(int i=0;i<sideCount;i++) {
        float z=z0+(z1-z0)*(i+.5f)/sideCount;
        for(float x:{x0-.025f,x1+.025f}) {
            float sign=x<x0?-1.0f:1.0f;
            // High shutters give the long and mid facades scale without adding
            // dark player-sized recesses at ground level.
            float yy=h>7?5.6f:3.7f;
            k.box(MAT_CONCRETE,V(x,yy,z),V(.09f,1.90f,1.4f),pale*.86f,false,1);
            k.box(MAT_WOOD,V(x+sign*.055f,yy,z),V(.04f,1.61f,1.16f),blue*(.85f+.10f*(i%3)),false,.45f);
            for(int sl=0;sl<7;sl++)
                k.box(MAT_WOOD,V(x+sign*.085f,yy-.68f+sl*.22f,z),V(.05f,.045f,1.16f),pale*.55f,false,1);
            k.box(MAT_CONCRETE,V(x+sign*.10f,yy-1.0f,z),V(.25f,.14f,1.58f),pale,false,1);
        }
    }
}
}

std::vector<GeoItem> siroccoManifest() {
    Builder b;
    b.floor("sand",-76,-76,76,76,0,sand,MAT_SAND);
    b.floor("mid_paving",-7,-37,7,38,.015f,V(.74f,.69f,.57f));
    b.floor("long_paving",34,-21,50,27,.018f,V(.77f,.71f,.59f));
    b.floor("blue_paving",-18,-49,18,-35,.012f,V(.67f,.66f,.60f));
    b.floor("red_paving",-19,36,19,49,.012f,V(.77f,.67f,.51f));
    b.floor("b_court",-50,-49,-20,-18,.014f,V(.70f,.61f,.46f));

    // Continuous physical perimeter. Buildings outside it provide the skyline.
    b.wall("per_n",true,-50,-52,52,7.6f,stone);
    b.wall("per_s",true,50,-52,52,7.6f,stone);
    b.wall("per_w",false,-52,-50,50,8,plaster);
    b.wall("per_e",false,52,-50,50,8,plaster);

    // Two protected spawn pockets; exits left and right, never a cross-spawn ray.
    b.wall("blue_baffle",true,-38,-6.5f,6.5f,3.1f,plaster);
    b.wall("red_baffle",true,38,-6.5f,6.5f,3.1f,plaster);
    b.mass("north_w_house",-23,-50,-15,-42,8.5f,stone);
    b.mass("north_e_house",15,-50,23,-42,9.2f,plaster);
    b.mass("blue_side_screen",-10,-43,-8,-36,3.0f,stone);
    b.mass("south_w_house",-25,38,-17,50,8,clay);
    b.mass("south_e_house",17,38,27,50,8.4f,plaster);

    // Mid: a long but deliberately narrow duel and the classic double doors.
    b.mass("mid_w_n",-25,-18,-8,3,7.2f,stone);
    b.mass("mid_w_s",-25,10,-8,29,7.8f,plaster);
    b.mass("mid_e",15,-20,33,20,8.4f,plaster);
    b.wall("mid_doors",true,-22,-20,7,6.4f,stone,{{17.2f,22.8f,0,4.8f}});
    b.crate("mid_box",-4.6f,17,1.55f);
    b.mass("mid_corner",5.2f,-9,6.6f,-5,1.2f,stone);

    // B upper tunnels + lower tunnel connector into middle.
    b.mass("west_houses",-52,-16,-41,34,8.5f,stone);
    b.wall("tunnel_e_n",false,-25,-18,3,4.6f,stone);
    b.wall("tunnel_e_s",false,-25,10,25,4.6f,stone);
    b.wall("tunnel_n_gate",true,-18,-41,-20,5.0f,stone,{{4,12,0,3.8f}});
    b.wall("tunnel_s_gate",true,25,-41,-25,5.0f,stone,{{4.2f,10.8f,0,3.8f}});
    b.mass("tunnel_roof_n",-41,-18,-25,-4, .35f,stone,4.3f);
    b.mass("tunnel_roof_s",-41,2,-25,25,.35f,stone,4.3f);
    b.mass("lower_roof",-25,3,-8,10,.35f,stone,4.3f);
    b.mass("tunnel_pier",-40.5f,12,-31,16,4.3f,stone);
    b.mass("lower_tunnel_pier",-32,3,-30,10,4.3f,stone);
    b.crate("tunnel_box",-38.5f,-8,1.5f);

    // B site has three readable entrances: upper tunnel, doors and mantle window.
    b.wall("b_divider",false,-20,-50,-18,6.0f,stone,{{17,23,0,3.8f},{8,12,.65f,3.5f}});
    b.crate("b_stack_1",-37,-35,2.0f); b.crate("b_stack_2",-39.1f,-35,2.0f);
    b.crate("b_stack_top",-38.1f,-35,1.6f,2);
    b.mass("b_corner_cover",-42,-34,-39,-30,2.0f,stone);
    b.mass("b_back_cover",-46,-45,-42,-38,1.85f,stone);
    b.mass("b_default",-30,-29,-26,-26,2.0f,stone);
    b.mass("mid_blue_cover",-9,-30,-7.5f,-24,2.4f,stone);

    // Short/catwalk rises naturally from top mid and turns toward A.
    // Native stairs feed a solid platform; there is no floating bridge underside.
    auto& stair=b.add("short_stairs",GK_STAIRS,V(10.8f,0,17),V(5.6f,2.4f,1.0f),MAT_CONCRETE,plaster);
    stair.yawDeg=270; stair.cat=GC_STAIRS;
    b.mass("catwalk",8,-23,14,12.65f,2.4f,stone);
    b.wall("catwalk_rail",false,7.8f,-18,11,1.05f,plaster,{},2.4f,.35f);
    b.mass("short_elbow",8,-27,27,-20,2.4f,stone);
    b.wall("short_n_rail",true,-27,8,20,1.0f,plaster,{},2.4f,.35f);
    b.wall("short_screen",false,17,-26,-23,2.2f,stone,{},2.4f,.45f);

    // A platform: long ramp from the east, short from the southwest, blue ramp
    // from the west. Three approaches, enough space around both cover stacks.
    b.mass("a_platform",25,-43,50,-27,2.4f,plaster);
    b.mass("a_long_landing",37,-27,50,-24,2.4f,plaster);
    b.wall("a_back",true,-43,24,51,5.0f,plaster,{},2.4f);
    b.mass("a_default",34,-37,38,-34,1.2f,stone,2.4f);
    b.crate("a_stack",43,-31,1.7f,2.4f); b.crate("a_top",43,-31,1.2f,4.1f);
    b.wall("a_south_ledge",true,-27,28,35,1.05f,plaster,{},2.4f,.35f);

    // Long doors feed a broad turn, with a low corner pit and a car position.
    b.mass("long_entry_shop",22,23,32,34,6.4f,clay);
    b.mass("long_shop_corner",23,20,26,23,3.0f,clay);
    b.wall("long_gate",true,22,32,52,6.4f,plaster,{{5,11,0,4.6f}});
    b.mass("pit_west",34,10,35.1f,19,1.45f,stone);
    b.mass("pit_north",35,10,45,11.1f,1.45f,stone);
    b.mass("pit_south",35,19,39,20.1f,1.45f,stone);
    b.mass("pit_east",45,10,46.1f,20,1.45f,stone);
    b.mass("long_corner",34,-2,36.5f,2,1.25f,stone);

    // Side streets retain a second path around each spawn screen. Tall corner
    // masses also stop a clear east-west sightline across the whole map.
    b.mass("south_market",-7,30,7,34,4.0f,plaster);
    b.mass("south_mid_screen",-.4f,34,.4f,38,3.1f,plaster);
    b.mass("south_w_screen",-30.4f,31,-29.6f,40,3.0f,stone);
    b.mass("south_e_screen",34.6f,31,35.4f,39,3.0f,stone);
    b.mass("north_market",-7,-34,7,-30,3.8f,plaster);
    b.mass("west_south_store",-48,38,-34,49,7.1f,plaster);
    b.mass("east_south_store",39,36,51,49,7.1f,stone);
    b.mass("a_hotel",25,-50,51,-44,12.0f,plaster);
    b.crate("red_side_cover",-12,33,1.6f); b.crate("blue_side_cover",10,-36,1.5f);
    return b.items;
}

void siroccoGeometry(LevelKit& k) {
    k.rngState=0x51A0CC0u;
    buildManifest(k,siroccoManifest());
    // Fully walkable slope geometry and collision share the same definition.
    k.ramp(MAT_CONCRETE,V(43.5f,0,-18),V(13,0,12),3,2.4f,plaster);
    k.ramp(MAT_CONCRETE,V(19,0,-34),V(12,0,7),0,2.4f,plaster);
    // The long pit is visibly recessed relative to its surrounding ledges;
    // its open southeast entrance lets a grounded player leave without jumping.
    k.stairs(MAT_CONCRETE,V(36,0,17.5f),0,3.2f,1.2f,stone,false,.42f,.30f,.8f);
    k.box(MAT_CONCRETE,V(38.5f,1.05f,17.5f),V(1.4f,.3f,3.2f),stone,true,1.5f);

    doorLeaves(k,V(0,0,-22),true,4.2f,3.8f);
    doorLeaves(k,V(40,0,22),true,4.6f,3.8f);
    doorLeaves(k,V(-20,0,-30),false,4.6f,3.5f);
    // Arches are only placed around passages; no invisible collision fills them.
    k.arch(V(-33,0,-18),0,7.5f,5.3f,.65f,.40f,pale);
    k.arch(V(-33,0,25),0,6.1f,4.9f,.65f,.40f,pale);
    // Tunnel daylight gap and warm lamps keep opponents readable in shade.
    for(float z:{-12.0f,7.0f,20.0f})k.fluoStrip(V(-33,4.05f,z),3.2f,true,0,true,true,4.0f);
    k.fluoStrip(V(-16,4.05f,6.5f),3.0f,true,0,true,true,3.5f);
    for(float z:{-14.0f,4.0f,18.0f}) {
        k.box(MAT_CONCRETE,V(-40.55f,2.05f,z),V(.55f,4.1f,.65f),pale,false,1.5f);
        k.box(MAT_CONCRETE,V(-25.45f,2.05f,z),V(.55f,4.1f,.65f),pale,false,1.5f);
    }
    k.car(V(48,0,-5),0,V(.35f,.43f,.41f),true,0);
    k.car(V(-47,0,-24),.12f,V(.50f,.42f,.29f),true,1);
    facade(k,-25,-18,-8,3,7.2f,stone,4);
    facade(k,-25,10,-8,29,7.8f,plaster,4);
    facade(k,15,-20,33,20,8.4f,plaster,4);
    facade(k,22,23,32,34,6.4f,clay,3);
    facade(k,25,-50,51,-44,12.0f,plaster,6);
    facade(k,-25,38,-17,50,8,clay,2);
    facade(k,17,38,27,50,8.4f,plaster,2);
    // Shop awnings do not collide; all player paths stay free of decorative poles.
    k.awning(V(27,0,34.05f),2,7,1.8f,3.2f,blue);
    k.awning(V(-16.5f,0,29.05f),2,8,1.5f,3.2f,V(.51f,.35f,.25f));
    k.awning(V(24,0,20.05f),2,9,1.6f,3.4f,V(.55f,.37f,.23f));
    // Site and direction relief signs, deliberately different colors per side.
    letter(k,V(30,4.15f,-42.70f),'A',.31f,0,red);
    letter(k,V(-51.68f,1.5f,-37),'B',.31f,PI*.5f,red);
    letter(k,V(14.67f,4.2f,5),'A',.23f,-PI*.5f,red);
    letter(k,V(-8.03f,1.45f,18),'B',.22f,-PI*.5f,red);
    letter(k,V(-4.5f,1.25f,-21.68f),'M',.18f,0,blue);
    letter(k,V(34.2f,1.7f,22.33f),'L',.23f,0,red);
    // Paint rings sit just above the walkable surface and read under sun/shadow.
    auto ring=[&](V p,float r) {
        for(int i=0;i<32;i++) {
            float a=i*2*PI/32,b=(i+1)*2*PI/32;
            k.tube(MAT_CONCRETE,p+V(std::cos(a)*r,0,std::sin(a)*r),p+V(std::cos(b)*r,0,std::sin(b)*r),.035f,red,false,4);
        }
    };
    ring(V(30,2.43f,-31),2.8f); ring(V(-33,.04f,-30),2.8f);
    // Off-play skyline: domed kasbah, minaret, water tanks and roof antennas.
    k.tower(V(-57,0,-42),3.8f,16,stone,true);
    k.cyl(MAT_CONCRETE,V(-55,0,-4),5.4f,10.2f,plaster,true,24,3);
    k.ellipsoid(MAT_CONCRETE,Mat4::translation(V(-55,10,-4)),V(5.2f,3.8f,5.2f),pale,24,12,0,17,3);
    k.tower(V(57,0,13),2.5f,21,plaster,false);
    for(int i=0;i<5;i++) {
        V p(-44+i*21.0f,0,55);
        k.box(MAT_CONCRETE,p+V(0,4.5f+(i%2),0),V(14,9.0f+2*(i%2),8),i%2?stone:plaster,true,3);
        k.tankV(p+V(1,9.0f+2*(i%2),0),1.25f,1.8f,V(.58f,.54f,.44f),false);
    }
    for(V p:{V(-47,0,34),V(49,0,30),V(-48,0,-46)})k.palm(p,8.8f,.12f,.4f);
    k.pipeRun(V(15.03f,6.3f,-12),V(15.03f,6.3f,12),.055f,iron,6);
    k.pipeRun(V(-7.95f,6,12),V(-7.95f,6,26),.05f,iron,4);
}

void siroccoFillDef(MapDef& d) {
    d.key="sirocco";d.name="SIROCCO";d.hidden=false;d.bounds={-52,-50,52,50};
    d.light={V(.72f,.72f,.65f),.0032f,normalize(V(-.44f,.78f,.39f)),V(1.28f,1.18f,1.00f),V(.31f,.33f,.34f),0,false,6,1.0f,8.0f,.75f};
    d.playerSpawn=V(0,0,44);
    d.teamA={V(0,0,-44),V(-4,0,-44),V(4,0,-44),V(-4,0,-47),V(4,0,-47),V(0,0,-41)};
    d.teamB={V(0,0,44),V(-4,0,44),V(4,0,44),V(-4,0,47),V(4,0,47),V(0,0,41)};
    d.ffaSpawns={V(0,0,-44),V(-32,0,30),V(40,0,31),V(-47,0,-34),V(28,2.4f,-39),
                 V(-33,0,0),V(43,0,7),V(1,0,11),V(-12,0,-31),V(11,2.4f,-16),V(-33,0,-29),
                 V(47,0,-11),V(-29,0,21),V(10,0,34),V(40,0,16),V(0,0,44)};
    // Domination points stay on the floor; bomb sites occupy A and B proper.
    d.domPoints={V(0,0,-27),V(0,0,0),V(0,0,27)};
    for(int i=0;i<9;i++)d.lanSpawns[i]=i%2?d.teamB[(i/2)%6]:d.teamA[(i/2)%6];
    d.modes=MM_DEATHMATCH|MM_PRACTICE|MM_TDM|MM_FFA|MM_DOM;
    d.meta={"amb_desert_wind_sand","thumb_sirocco","Desert lanes: long A, raised short, mid doors and B tunnels.","medium|desert|pvp|evolution"};
}

PvpRules siroccoRules(const MapDef& d) {
    PvpRules r;r.modeMask=(1u<<PVP_COUNT)-1u;r.dangerRadius=13;r.losRange=90;
    for(int team=0;team<2;team++)for(const V& p:team?d.teamB:d.teamA)r.team[team].push_back({p,team?0.0f:PI});
    for(const V& p:d.ffaSpawns)r.ffa.push_back({p,std::atan2(p.x,p.z)});
    r.fallback=r.ffa;
    for(int i=0;i<3;i++)r.points.push_back({d.domPoints[i],4.1f,char('A'+i)});
    r.sites={{V(30,2.4f,-31),4.2f,'A'},{V(-33,0,-30),4.2f,'B'}};
    r.hpOrder={1,0,2};r.sndRound=115;r.sndFreeze=5;r.hpRotate=50;
    return r;
}
