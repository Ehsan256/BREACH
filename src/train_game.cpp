#include "game.h"
#include "train_environment.h"
#include <algorithm>
#include <cmath>
#include <string>

// Phase 7 tombstone: The Train mode simulation is deleted (train_mode.cpp).
// trainOn() is always false, QS/QR lines are refused, and the symbols stay
// for call sites. trainEnvironmentRay stays: the Train map's passing
// scenery still collides in the surviving modes. See docs/PHASE7.md.
bool Game::trainOn()const{return false;}
void Game::trainReset(){train.reset(0);trainRt=TrainRuntime();}
bool Game::trainCanUseControl(int)const{return false;}
Vec3 Game::trainBotGoal(int,const Vec3& from)const{return from;}
std::string Game::trainSnapshot()const{return "";}
bool Game::trainRead(int,const std::string&){return false;}
void Game::trainUpdate(float){}
// Phase 7 tombstone: the Train native probe died with the mode; keep the
// symbol as a no-op so the demo update call site still links.
void trainNativeProbe(Game&,float) {}
bool Game::trainEnvironmentRay(const Vec3& ro,const Vec3& rd,float maxT,float& hit,Vec3& normal)const{
    if(mapIndex!=trainMapId())return false;
    std::array<AABB,5> boxes;trainEnvironmentSolids(trainEnvironmentClock(),boxes);
    bool found=false;float best=maxT;
    for(const auto& b:boxes){float enter,leave;if(!rayAABB(ro,rd,b,enter,leave)||enter<=.001f||enter>=best)continue;
        best=enter;found=true;Vec3 point=ro+rd*enter;float nearestFace=1e9f;
        const float distances[]={std::fabs(point.x-b.mn.x),std::fabs(point.x-b.mx.x),std::fabs(point.y-b.mn.y),std::fabs(point.y-b.mx.y),std::fabs(point.z-b.mn.z),std::fabs(point.z-b.mx.z)};
        const Vec3 normals[]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
        for(int k=0;k<6;k++)if(distances[k]<nearestFace){nearestFace=distances[k];normal=normals[k];}
    }
    if(found)hit=best;return found;
}
