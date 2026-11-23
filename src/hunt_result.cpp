#include "game.h"
#include "hunt_result.h"
#include "models.h"
#include "armory_preview.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float RESULT_SECONDS=5.5f;
void buildResultStage(Mesh* mesh){
    MeshBuilder ground,ruins,metal,wood;
    ground.addBox({0,-.16f,3},{24,.32f,26},{.42f,.45f,.43f});
    // A ruined service courtyard with an open extraction gate; original level
    // materials keep this small presentation scene consistent with the game.
    for(int side:{-1,1}){
        ruins.addBox({side*6.1f,1.30f,6},{7.2f,2.6f,.55f},{.34f,.37f,.39f});
        ruins.addBox({side*5.8f,2.9f,6.05f},{6.6f,.5f,.45f},{.29f,.31f,.33f});
        ruins.addBox({side*4.6f,.43f,2.9f},{2.8f,.86f,.65f},{.43f,.44f,.41f});
        for(int n=0;n<3;n++){
            const float x=side*(4.05f+n*.61f);
            ruins.addBoxMat(Mat4::translation({x,.10f,1.1f+n*.33f})*Mat4::rotationY(side*(.24f+n*.31f)),{.54f,.20f,.33f},{.34f,.35f,.32f});
        }
        metal.addBox({side*2.35f,1.65f,6},{.14f,3.3f,.18f},{.18f,.21f,.22f});
        metal.addBox({side*2.55f,.65f,4.1f},{.11f,1.3f,.11f},{.22f,.25f,.25f});
        wood.addBox({side*5.4f,.42f,-.2f},{1.2f,.84f,.85f},{.32f,.25f,.17f});
        for(int band:{-1,1})metal.addBox({side*5.4f+band*.38f,.44f,-.2f},{.055f,.88f,.90f},{.17f,.19f,.18f});
    }
    metal.addBox({0,3.25f,6},{4.8f,.17f,.20f},{.18f,.21f,.22f});
    for(int n=0;n<9;n++){
        const float x=-3.4f+n*.85f;
        ruins.addBoxMat(Mat4::translation({x,.035f,3.8f+(n%3)*.28f})*Mat4::rotationY(n*.71f),{.19f,.07f,.30f},{.28f,.29f,.27f});
    }
    mesh[0]=ground.build();mesh[1]=ruins.build();mesh[2]=metal.build();mesh[3]=wood.build();
}
}

std::vector<HuntResultActor> huntResultActors(const HuntState& state,float age){
    std::vector<HuntResultActor> result;
    if(state.phase!=HUNT_FINISHED||state.winner<0||state.winner>1||!std::isfinite(age)||age<0||age>=RESULT_SECONDS)return result;
    const float settle=smoothstepf(0,1.4f,std::max(0.f,age));
    if(state.winner==1){
        if(const auto* hunter=state.find(state.hunterId))if(hunter->admitted)
            result.push_back({hunter->id,huntKit(true,hunter->klass).primary,true,false,false,{0,0,.6f*(1-settle)},-.12f});
        for(const auto& p:state.players)if(p.admitted&&p.connected&&!state.hunter(p.id)&&p.status==HUNT_ELIMINATED&&result.size()<4){
            const int i=(int)result.size()-1;
            result.push_back({p.id,huntKit(false,p.klass).primary,false,false,true,{i==0?-1.7f:i==1?1.8f:-2.4f,0,i<2?.9f:2.0f},i%2?1.15f:-.85f});
        }
    }else{
        std::vector<const HuntPlayer*> survivors;
        for(const auto& p:state.players)if(p.admitted&&!state.hunter(p.id)&&(p.extractions>0||(p.connected&&p.status<=HUNT_DOWNED)))survivors.push_back(&p);
        std::stable_sort(survivors.begin(),survivors.end(),[](const HuntPlayer* a,const HuntPlayer* b){return a->extractions!=b->extractions?a->extractions>b->extractions:a->id<b->id;});
        const int count=std::min(7,(int)survivors.size()),front=std::min(3,count),back=count-front;
        for(int i=0;i<count;i++){
            const auto& p=*survivors[i];const bool rear=i>=front;
            const float x=rear?(i-front-(back-1)*.5f)*1.55f:(i-(front-1)*.5f)*1.6f;
            result.push_back({p.id,huntKit(false,p.klass).primary,false,p.status==HUNT_DOWNED,false,{x,0,(rear?1.6f:0)+.5f*(1-settle)},x*.07f});
        }
    }
    return result;
}

bool Game::huntResultActive()const{
    return huntOn()&&pvpm.over&&hunt.phase==HUNT_FINISHED&&hunt.winner>=0&&hunt.winner<=1&&state!=ST_MENU&&std::isfinite(pvpPost.age)&&pvpPost.age>=0&&pvpPost.age<RESULT_SECONDS;
}

void Game::huntResultDraw(){
    if(!huntResultActive())return;
    const float age=clampf(pvpPost.age,0,RESULT_SECONDS);
    const auto plan=huntResultActors(hunt,age);if(plan.empty())return;
    std::vector<Enemy> actors;actors.reserve(plan.size());
    // Resting floor contact scans the CPU mesh; measure each display rig once.
    struct RestPose {int id=-1,skin=-1,weapon=-1;float lift=0;};
    static RestPose rest[8];static const Game* restOwner=nullptr;static int restEpoch=-1;
    if(restOwner!=this||restEpoch!=hunt.epoch){for(auto& pose:rest)pose=RestPose();restOwner=this;restEpoch=hunt.epoch;}
    const float arrival=1-smoothstepf(.45f,1.4f,age);
    for(const auto& entry:plan){
        Enemy e;e.pos=entry.pos;e.yaw=entry.yaw;e.huntHunter=entry.hunter;e.operatorWeapon=entry.weapon;
        const auto* peer=net.findById(entry.id);e.operatorId=peer?peer->skin:entry.id==pvpLocalId()?g_set.skin:0;
        e.operatorId=clampInt(e.operatorId,0,SKIN_COUNT-1);e.type=ET_RIFLEMAN;e.seed=entry.id*.137f;e.passive=true;e.targetId=-2;
        e.animInit=true;e.animAge=age+2;e.animPos=e.pos;e.animYaw=e.yaw;e.animAim=.18f;e.animSpd=entry.downed||entry.defeated?0:.35f*arrival;
        e.animPhase=(1-arrival)*4.8f;e.animHdY=std::sin(age*.55f+e.seed)*.06f;e.rescuePose=entry.downed?1.f:0;
        if(entry.defeated){
            e.alive=false;e.deathTime=3;e.deathKind=entry.id%3;e.deathRoll=.35f;
            auto& pose=rest[actors.size()];
            if(pose.id!=entry.id||pose.skin!=e.operatorId||pose.weapon!=e.operatorWeapon){pose.id=entry.id;pose.skin=e.operatorId;pose.weapon=e.operatorWeapon;pose.lift=enemyRestSink(e);}
            e.deathLift=pose.lift;
        }
        actors.push_back(e);
    }
    static Mesh stage[4];if(!stage[0].indexCount)buildResultStage(stage);
    const bool hunterWin=hunt.winner==1;
    const int standing=(int)std::count_if(plan.begin(),plan.end(),[](const HuntResultActor& a){return !a.defeated;});
    const float wide=standing>3?1.6f:standing>1?.65f:0;
    const float glide=smoothstepf(0,RESULT_SECONDS,age);
    const Vec3 camera(lerpf(2.2f,1.65f,glide),1.65f+wide*.15f,-5.1f-wide),focus(0,.95f,standing>3?.6f:0);
    const Mat4 view=Mat4::lookAt(camera,focus,{0,1,0});
    const Mat4 vp=Mat4::perspective(deg2rad(43.f+wide*2),(float)width/std::max(1,height),.08f,65)*view;
    const Vec3 light=normalize(Vec3(-.55f,.82f,-.45f));
    const Mat4 lightVP=Mat4::ortho(-9,9,-9,9,1,45)*Mat4::lookAt(light*20+Vec3(0,0,1),{0,0,1},{0,1,0});
    const bool shadows=shadow.fbo&&shadow.tex&&shadow.size>0;
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);
    if(shadows){
        shadow.begin();shadowShader.use();shadowShader.setMat4("uVP",lightVP);shadowShader.setMat4("uModel",Mat4());
        for(auto& mesh:stage)mesh.draw();
        for(auto& e:actors)enemyEmitParts(e,age,true,[&](const Mat4& transform,int id){
            if(id==ENEMY_FLASH_ID)return;shadowShader.setMat4("uModel",transform);
            if(id>=WORLD_WEAPON_ID&&id<WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE){
                const int weapon=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,slot=(id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;
                if(slot<3)vmGun[weapon][slot].draw();else if(slot==3)vmMag[weapon].draw();else if(slot==4)vmExtra[weapon].draw();else if(weapon==W_BASTION&&slot==5)vmBastionCover.draw();
                else {armory::WeaponConfig config;config.weapon=weapon;drawArmoryWeaponShadow(*this,shadowShader,transform,config,slot);}
            }else enemyDrawMesh(id);
        });
        shadow.end(width,height);
    }
    glViewport(0,0,width,height);glClearColor(.018f,.028f,.041f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    const int oldVariant=sceneVarCur;sceneSelect(2);sceneShader.use();
    sceneShader.setMat4("uVP",vp);sceneShader.setMat4("uModel",Mat4());sceneShader.setMat4("uShadowVP",lightVP);
    sceneShader.set3f("uViewPos",camera);sceneShader.set3f("uLightDir",light);sceneShader.set3f("uBounceDir",normalize(Vec3(-light.x,.2f,-light.z)));
    sceneShader.set3f("uLightColor",1.55f,1.35f,1.12f);sceneShader.set3f("uAmbient",.22f,.27f,.34f);
    sceneShader.set3f("uFogColor",.018f,.028f,.041f);sceneShader.set1f("uFogDensity",.026f);
    sceneShader.set1i("uTex",0);sceneShader.set1i("uNormalMap",2);sceneShader.set1i("uRoughMap",3);sceneShader.set1i("uShadowMap",1);
    sceneShader.set1i("uShadowOn",shadows?1:0);sceneShader.set1f("uShadowTexel",shadows?1.f/shadow.size:1.f/1024);sceneShader.set1f("uShadowSpan",18);sceneShader.set1f("uShadowFit",0);sceneShader.set2f("uShadowLod",30,45);sceneShader.set1i("uShadowTaps",4);
    sceneShader.set1i("uPointCount",0);sceneShader.set1f("uSpotI",0);sceneShader.set1i("uThermal",0);sceneShader.set1f("uHeat",0);sceneShader.set1i("uTonemap",1);sceneShader.set1i("uFaceMask",0);sceneShader.set1i("uBakedMap",0);
    sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uDetail",0);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.85f);sceneShader.set1f("uSpecular",.06f);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,shadow.tex);glActiveTexture(GL_TEXTURE0);
    const GLuint textures[]={texAsphalt.id,texConcrete.id,texMetal.id,texWood.id};
    for(int i=0;i<4;i++){sceneShader.set1i("uUseTex",textures[i]?1:0);glBindTexture(GL_TEXTURE_2D,textures[i]);sceneShader.set3f("uBaseColor",1,1,1);stage[i].draw();}
    // Small real beacons identify the secured perimeter or extraction circle.
    sceneShader.set1i("uUseTex",0);sceneShader.set1f("uEmissive",.75f+.15f*std::sin(age*3));sceneShader.set3f("uBaseColor",hunterWin?Vec3(.8f,.12f,.025f):Vec3(.12f,.65f,.45f));
    for(int i=0;i<20;i++){const float angle=i*PI*.1f;sceneShader.setMat4("uModel",Mat4::translation({std::cos(angle)*3.4f,.022f,std::sin(angle)*2.9f+.5f})*Mat4::scaling({.12f,.04f,.12f}));cubeMesh.draw();}
    sceneShader.set1f("uEmissive",0);
    for(auto& e:actors){const EnemyLook look=enemyLookForEnemy(e);enemyEmitParts(e,age,true,[&](const Mat4& transform,int id){
        if(id==ENEMY_FLASH_ID)return;
        if(drawHeldWeaponPart(transform,id,e.presentation))return;
        const int slot=enemyMeshSlot(id);const GLuint head=operatorHeadTextureForMesh(id);const bool cloth=slot==SL_UNI||slot==SL_UNI2||slot==SL_VEST||slot==SL_HELM;
        const GLuint texture=head?head:cloth?texCamo.id:0;const EnemySurface surface=enemySurfaceForSlot(slot);
        sceneShader.setMat4("uModel",transform);sceneShader.set1i("uUseTex",texture?1:0);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
        sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",head&&slot==SL_HELM?3:slot==SL_SKIN?1:cloth?2:0);
        sceneShader.set1f("uRoughness",surface.roughness);sceneShader.set1f("uSpecular",surface.specular);sceneShader.set1f("uEmissive",0);
        sceneShader.set3f("uBaseColor",(head?Vec3(1):look.col[slot])*(e.alive?1.f:.68f));enemyDrawMesh(id);
    });}
    glActiveTexture(GL_TEXTURE0);glDisable(GL_BLEND);glDepthMask(GL_TRUE);glCullFace(GL_BACK);glViewport(0,0,width,height);
    sceneSelect(oldVariant);sceneShader.use();sceneUploadFrame();sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uBakedMap",0);
    sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);sceneShader.set1f("uDetail",0);
}
