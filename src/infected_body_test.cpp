#include "game.h"
#include "extraction_assets.h"
#include "infection_shape.h"
#include "infection_animation.h"
#include "models.h"
#include <array>

int runInfectedBodyTests(Game&) {
    int passed=0,failed=0;
    auto ck=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infected-body] %s %s",ok?"PASS":"FAIL",name);};
    std::array<float,3> headHeight{};
    for(int kind=0;kind<3;++kind){
        Enemy e;e.alive=true;e.creature=kind==2?XC_CHOIR:XC_HUNTER;e.seed=0;
        e.flightForm=kind==0;e.knightmareForm=kind==1;e.teleportForm=kind==2;
        std::vector<Vertex> idle,first,current;std::vector<uint32_t> indices;
        bool valid=extractionSampleImported(e,0,idle,&indices);
        // Material tags are decoded by the loader; evaluate the actual bounds.
        float top=0;for(auto& p:idle)top=std::max(top,p.pos.y);headHeight[kind]=top;
        ck("complete authored character fits parser and triangle budgets",valid&&idle.size()>5000&&idle.size()<=16384&&indices.size()>20000&&indices.size()<=98304);
        e.animReach=1;e.animSpd=7;float movement=0;bool bounded=true;
        for(int step=0;step<=16;++step){
            e.walkPhase=2*PI*step/16;bounded&=extractionSampleImported(e,0,current);
            if(step==0)first=current;
            float low=10;for(size_t i=0;i<current.size();++i){const auto p=current[i].pos;low=std::min(low,p.y);bounded&=std::isfinite(length2(p))&&p.y>=-.001f&&p.y<2.5f&&std::fabs(p.x)<1.5f&&std::fabs(p.z)<1.6f;
                if(step==8&&i<first.size())movement=std::max(movement,length(p-first[i].pos));}
            bounded&=low<.12f;
        }
        float seam=0;for(size_t i=0;i<current.size();++i)seam=std::max(seam,length(current[i].pos-first[i].pos));
        ck("locomotion keeps feet near the floor and the full mesh bounded",bounded);
        ck("distinct gait articulates limbs and closes its loop",movement>.10f&&seam<.004f);
        e.animReach=0;e.atkKind=1;e.tele=.60f;extractionSampleImported(e,0,first);e.tele=1;extractionSampleImported(e,0,current);
        movement=0;for(size_t i=0;i<current.size();++i)movement=std::max(movement,length(current[i].pos-first[i].pos));
        ck("attack windup and contact are different articulated poses",movement>.20f);
        e.alive=false;e.deathTime=1.5f;extractionSampleImported(e,0,first);e.deathTime=4;extractionSampleImported(e,0,current);
        float height=0;seam=0;for(size_t i=0;i<current.size();++i){height=std::max(height,current[i].pos.y);seam=std::max(seam,length(current[i].pos-first[i].pos));}
        ck("death settles near the floor and never loops",height<.85f&&seam<.001f);
        e.alive=true;e.passive=true;e.atkKind=0;e.tele=0;e.pos={};e.animInit=false;e.animSpd=0;e.scale=.92f;
        enemyAnimUpdate(e,1.f/60,0);infectionAnimateRemoteBody(e,1.f/60);
        for(int frame=0;frame<60;++frame){e.pos.z-=.075f;enemyAnimUpdate(e,1.f/60,frame/60.f);infectionAnimateRemoteBody(e,1.f/60);}
        ck("real remote movement drives the imported gait instead of a static idle",e.walkPhase>2*PI&&e.walkPhase==e.animPhase&&e.animReach>.95f);
        for(int frame=0;frame<60;++frame){enemyAnimUpdate(e,1.f/60,1+frame/60.f);infectionAnimateRemoteBody(e,1.f/60);}
        ck("remote body returns to rest when the player stops",e.animReach<.01f);
    }
    ck("Harpy is quadrupedal while Knightmare and Teleporter remain upright",headHeight[0]<1.35f&&headHeight[1]>1.8f&&headHeight[2]>1.8f);
    AABB body,head;infectionHarpyBoxes({},0,false,body,head);float a,b;
    ck("old standing head is not a Harpy bullet target",!rayAABB({0,1.7f,4},{0,0,-1},body,a,b)&&!rayAABB({0,1.7f,4},{0,0,-1},head,a,b));
    ck("low visible face remains a precision target",rayAABB({0,1.05f,-4},{0,0,1},head,a,b)&&a>0&&!rayAABB({0,1.05f,-4},{0,0,1},body,a,b));
    infectionHarpyBoxes({12,3,8},PI*.5f,true,body,head);
    ck("airborne hit volumes follow the moving rotated actor",head.mn.x>11&&head.mx.x<13&&head.mn.y>4&&head.mx.z<9);
    logLine("[infected-body] summary %d passed %d failed",passed,failed);return failed;
}
