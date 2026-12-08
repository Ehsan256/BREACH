#include "game.h"
#include "weapon_handling.h"
#include <cmath>

// One small, cached mesh fitted to the weapon's existing receiver socket. No
// billboard, extra light, translucent overlay or per-frame geometry allocation.
void Game::infectionShapeVeins(Shader& shader,const Mat4& root,int weapon) {
    if(weapon<0||weapon>=WEAPON_COUNT)return;
    if(!infectionParasiteMesh.vao){
        MeshBuilder b;
        for(int side:{-1,1})for(int strand=0;strand<3;++strand){
            const unsigned base=unsigned(b.vertices.size());
            constexpr int steps=14,sides=6;
            for(int i=0;i<=steps;++i){
                const float t=float(i)/steps;
                const Vec3 p(side*(.04f+.001f*std::sin(t*9+strand)),
                    (strand-1)*.011f+.004f*std::sin(t*12+strand),-.09f+t*(strand==0?.18f:.12f));
                const float radius=.0018f*std::sin(PI*(.08f+.84f*t));
                for(int j=0;j<sides;++j){
                    const float a=j*2*PI/sides;const Vec3 n(std::cos(a),std::sin(a),0);
                    b.vertices.push_back({p+n*radius,n,{t,float(j)/sides},{1,1,1}});
                    if(i<steps){const unsigned v=base+i*sides+j,k=base+i*sides+(j+1)%sides;
                        for(unsigned index:{v,k,k+sides,v,k+sides,v+sides})b.indices.push_back(index);}
                }
            }
        }
        infectionParasiteMesh.upload(b.vertices,b.indices);
    }
    const auto& socket=weaponHandling(weapon).geometry;
    const float width=clampf(std::fabs(socket.eject.x),.022f,.07f)+.002f;
    const float length=socket.pistolHand?.62f:1.f;
    shader.setMat4("uModel",root*Mat4::translation({0,socket.eject.y,socket.eject.z})*Mat4::scaling({width/.04f,1,length}));
    shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);
    shader.set1i("uOperatorSurface",0);shader.set1f("uMetal",0);
    shader.set3f("uBaseColor",{.60f+.08f*std::sin(gameTime*2.4f),.006f,.018f});
    shader.set1f("uEmissive",1.6f);infectionParasiteMesh.draw();
    shader.set1f("uEmissive",0);shader.set3f("uBaseColor",{1,1,1});shader.setMat4("uModel",root);
}
