#include "palace_structure.h"
#include "wooden_palace.h"

const std::vector<PalaceStructureDef>& palaceStructureLayout() {
    static const auto pieces=[] {
        std::vector<PalaceStructureDef> out;
        auto add=[&](Vec3 c,Vec3 size,int kind,int team,float hp,Vec3 tint){out.push_back({c,size,kind,team,hp,tint});};
        const Vec3 oak(.48f,.30f,.16f),boards(.60f,.43f,.27f),roof(.27f,.19f,.12f);
        for(int team=0;team<2;team++) {
            const float s=WoodenPalace::side(team);
            for(int floor=0;floor<4;floor++) {
                const float y=floor*5.f;
                if(!floor)for(float z:{-39.f,-22.f,-7.5f,7.5f,22.f,39.f})
                    add({s*42,y+1.85f,z},{.8f,3.7f,std::fabs(z)==39?8.f:std::fabs(z)==22?7.f:6.f},PS_WALL,team,300,boards);
                else for(float z:{-30.f,-18.f,-6.f,6.f,18.f,30.f})
                    add({s*42,y+1.85f,z},{.8f,3.7f,5.8f},PS_WALL,team,300,boards);
                for(int edge:{-1,1}) {
                    add({s*76,y+1.85f,edge*46.f},{8.f,3.7f,.8f},PS_WALL,team,300,boards);
                    add({s*(floor?58.f:62.5f),y+1.85f,edge*46.f},{floor?9.f:3.5f,3.7f,.8f},PS_WALL,team,300,boards);
                }
                for(int side:{-1,1}) {
                    add({s*61,y+1.85f,side*6.5f},{.4f,3.7f,5.5f},PS_WALL,team,180,oak);
                    add({s*61,y+1.60f,side*12.5f},{.22f,3.2f,4.9f},PS_DOOR,team,80,oak);
                }
                for(float z:{-38.f,38.f}) {
                    for(float offset:{-.85f,.85f})add({s*87+offset,y+.8f,z},{1.6f,1.6f,1.6f},PS_COVER,team,65,boards);
                    add({s*55,y+.64f,z},{4.8f,1.28f,1.5f},PS_COVER,team,95,oak);
                }
                for(float z:{-7.f,7.f}) {
                    add({s*53,y+.64f,z},{4.f,1.28f,1.1f},PS_COVER,team,80,oak);
                    add({s*71,y+.9f,z},{1.1f,1.8f,4.f},PS_COVER,team,85,boards);
                }
                for(float z:{-24.f,24.f})add({s*45.1f,y+.49f,z},{1.1f,.98f,4.5f},PS_COVER,team,90,boards);
            }
            // The timber deck is the roof: every visible tile has exactly one
            // removable collision box. No hidden pitched mesh spans a breach.
            const float dx=55.6f/7,dz=93.6f/12;
            for(int x=0;x<7;x++)for(int z=0;z<12;z++)
                add({s*(41.2f+(x+.5f)*dx),20.2f,-46.8f+(z+.5f)*dz},{dx,.6f,dz},PS_ROOF,team,420,roof);
        }
        for(int side:{-1,1})for(float z:{-61.f,61.f}) {
            for(float offset:{-1.45f,0.f,1.45f})add({side*15.f+offset,.7f,z},{1.4f,1.4f,1.4f},PS_COVER,-1,65,boards);
            add({side*35.f,1.f,z+3.f},{2.f,2.f,2.f},PS_COVER,-1,95,oak);
        }
        // Tall supply stacks occupy open gardens and castle approaches, never
        // the vaulted lanes or cistern. Each vertical stack is one piece, so a
        // destroyed lower crate cannot leave unsupported upper cover floating.
        auto stacks=[&](float x,float z) {
            for(float offset:{-.8f,.8f})
                add({x,1.6f,z+offset},{1.6f,3.2f,1.6f},PS_COVER,-1,140,boards);
        };
        for(int side:{-1,1}) {
            for(float z:{-55.f,0.f,55.f})stacks(side*14.f,z);
            for(float z:{-54.f,-14.f,14.f,54.f})stacks(side*35.f,z);
        }
        return out;
    }();
    return pieces;
}
