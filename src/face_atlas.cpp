#include "face_atlas.h"
#include <algorithm>
#include <cmath>
#include <cstddef>

EnemyFaceCrop enemyFaceCrop(int id) {
    static const EnemyFaceCrop crops[20]={
        {.54f,.56f,.59f,.52f,0}, {.53f,.56f,.59f,.54f,0}, {.53f,.56f,.59f,.52f,0},
        {.53f,.56f,.60f,.52f,.10f}, {.53f,.56f,.59f,.52f,0},
        {.53f,.55f,.59f,.52f,-.12f}, {.54f,.55f,.62f,.52f,.30f},
        {.52f,.51f,.60f,.54f,-1.25f}, {.52f,.56f,.59f,.54f,-.20f}, {.54f,.55f,.62f,.54f,.08f},
        {.53f,.57f,.59f,.52f,0}, {.53f,.56f,.59f,.54f,0}, {.52f,.56f,.59f,.48f,-.08f},
        {.53f,.54f,.60f,.52f,0}, {.51f,.55f,.61f,.52f,.15f},
        {.49f,.54f,.60f,.54f,.50f}, {.54f,.56f,.59f,.52f,0}, {.53f,.56f,.59f,.52f,0},
        {.55f,.63f,.58f,.40f,-.12f}, {.53f,.54f,.62f,.54f,.45f}
    };
    return crops[std::max(0,std::min(id,19))];
}

bool buildEnemyFaceAtlas(const std::vector<unsigned char>& source,int width,int height,std::vector<unsigned char>& atlas) {
    if(width<80||height<64||source.size()!=(size_t)width*height*4)return false;
    constexpr int cols=ENEMY_FACE_COLS, rows=ENEMY_FACE_ROWS, tile=ENEMY_FACE_TILE;
    const float cw=(float)width/cols,ch=(float)height/rows;
    atlas.resize((size_t)cols*rows*tile*tile*4);
    for(int id=0;id<20;id++) {
        const auto crop=enemyFaceCrop(id);float ca=std::cos(crop.angle),sa=std::sin(crop.angle);
        int cardX=id%cols,cardY=id/cols;
        for(int y=0;y<tile;y++)for(int x=0;x<tile;x++) {
            float u=((x+.5f)/tile-.5f)*2,v=((y+.5f)/tile-.5f)*2;
            float radius=std::sqrt(u*u+v*v);
            if(radius>.94f){u*=.94f/radius;v*=.94f/radius;}
            float dx=u*.5f*crop.width*cw,dy=v*.5f*crop.height*ch;
            // Clamp within this card, never sample a neighbouring expression/caption.
            float sx=std::max(.5f,std::min(cw-1.5f,crop.cx*cw+dx*ca-dy*sa))+cardX*cw;
            float sy=std::max(.5f,std::min(ch*.85f,crop.cy*ch+dx*sa+dy*ca))+cardY*ch;
            int ix=(int)sx,iy=(int)sy;float fx=sx-ix,fy=sy-iy;
            size_t dst=((size_t)(cardY*tile+y)*cols*tile+cardX*tile+x)*4;
            for(int k=0;k<3;k++) {
                float a=source[((size_t)iy*width+ix)*4+k],b=source[((size_t)iy*width+ix+1)*4+k];
                float c=source[((size_t)(iy+1)*width+ix)*4+k],d=source[((size_t)(iy+1)*width+ix+1)*4+k];
                atlas[dst+k]=(unsigned char)((a*(1-fx)+b*fx)*(1-fy)+(c*(1-fx)+d*fx)*fy);
            }
            atlas[dst+3]=255;
        }
    }
    return true;
}
