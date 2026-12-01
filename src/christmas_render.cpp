#include "game.h"
#include "christmas_models.h"
#include "christmas_audio.h"
#include "christmas_presentation.h"
#include "christmas_guidance.h"
#include "hud_layout.h"
#include "weapon_presentation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <deque>

namespace {
const Vec3 cranberry(.72f,.045f,.065f),mint(.35f,.85f,.65f),gold(1.f,.76f,.32f);
struct CookieMotion { Vec3 pos;float phase=0,stride=0,yaw=0,time=-1; };
std::map<std::pair<const Game*,int>,CookieMotion> motions;
CookieMotion& motion(const Game* owner,int id,const Vec3& at,float yaw,float t){
    auto& p=motions[{owner,id}];if(p.time<0||t<p.time||length(at-p.pos)>8){p.pos=at;p.phase=id*.7f;p.stride=0;p.yaw=yaw;}
    if(p.time!=t){const float dt=std::max(.001f,std::min(.1f,t-p.time));float distance=length(Vec3(at.x-p.pos.x,0,at.z-p.pos.z));
        p.phase+=distance*5.4f;p.stride=lerpf(p.stride,clampf(distance/dt/6.f,0,1),1-std::exp(-dt*16));p.pos=at;p.time=t;p.yaw=yaw;
    }return p;
}
float fit(const Font& font,const std::string& text,float scale,float width){return hudFit(scale,font.measure(text,scale),width);}
void disk(HUD& hud,float x,float y,float r,float stroke,Vec4 color){for(int i=0;i<20;i++){float a=i*2*PI/20,b=(i+1)*2*PI/20;hud.line(x+r*std::cos(a),y+r*std::sin(a),x+r*std::cos(b),y+r*std::sin(b),stroke,color);}}
float wrap(float x,float limit){return x-std::floor(x/limit)*limit;}
struct Frost {Shader shader;GLuint texture=0,vao=0;int w=0,h=0;bool attempted=false;};
Frost frost;
Mesh snow;
struct SnowRoofCache {
    const Game* owner=nullptr;unsigned generation=0,revision=0;
    std::map<std::pair<int,int>,float> roofHeight;
};
SnowRoofCache snowRoofs;
struct StageVisual {
    int epoch=-1,turn=-1,stage=-1;float stageAt=0,arrivalAt=0;
    ChristmasPresentationEvents events;
    std::deque<int> queue;
    std::vector<std::pair<Vec3,float>> splashes;
};
std::map<const Game*,StageVisual> stageVisuals;
StageVisual& stageVisual(const Game* game,const ChristmasState& state,float now){
    auto& v=stageVisuals[game];
    if(v.epoch!=state.epoch){v=StageVisual();v.epoch=state.epoch;}
    if(v.turn!=state.turn){v.turn=state.turn;v.stage=-1;v.queue.clear();v.splashes.clear();}
    if(v.stage!=state.stage){v.stage=state.stage;v.stageAt=now;}
    v.events.observe(state);
    for(int id:v.events.arrivals){if(v.queue.empty())v.arrivalAt=now;v.queue.push_back(id);}
    for(int id:v.events.escapes)if(const auto* p=state.find(id))v.splashes.push_back({p->pos,now});
    if(state.roundWinner>=0)v.queue.clear();
    if(!v.queue.empty()&&now-v.arrivalAt>3.1f){v.queue.pop_front();v.arrivalAt=now;}
    v.splashes.erase(std::remove_if(v.splashes.begin(),v.splashes.end(),[&](const auto& p){return now-p.second>2.4f;}),v.splashes.end());
    return v;
}
}

void christmasReleasePresentation(Game* owner){
    stageVisuals.erase(owner);
    for(auto i=motions.begin();i!=motions.end();)if(i->first.first==owner)i=motions.erase(i);else ++i;
    snowRoofs=SnowRoofCache();snow.destroy();
    if(frost.texture)glDeleteTextures(1,&frost.texture);
    if(frost.vao)glDeleteVertexArrays(1,&frost.vao);
    frost.shader.destroy();
    frost=Frost();christmasDestroyModels();christmasReleaseAudio(owner);
}

void Game::christmasDrawWorld(){
    if(!christmasOn())return;
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uDetail",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",0);
    const int local=pvpLocalId();
    auto& visual=stageVisual(this,christmas,gameTime);
    const float visualAge=net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0;
    for(const auto& p:christmas.players){
        if(!christmasActorVisible(christmas,&p)||p.id==christmas.santaId||(p.id==local&&!freecam))continue;
        auto found=christmasRt.renderPositions.find(p.id);Vec3 at=net.active()&&!net.isHost()&&found!=christmasRt.renderPositions.end()?found->second:p.pos;
        if(length2(at-cameraPos())>450.f*450.f)continue;
        float yaw=0;if(auto* peer=net.findById(p.id))yaw=peer->rYaw;else for(const auto& e:enemies)if(e.pvpBotId==p.id){yaw=e.yaw;break;}
        auto& pose=motion(this,p.id,at,yaw,gameTime);
        const float throwing=!christmasSnowPoseAllowed(christmas,&p)?0:p.id==local?clampf(christmasRt.throwAnim/.55f,0,1):clampf((p.throwReady-visualAge)/.8f,0,1);
        christmasCookieModel(sceneShader,Mat4::translation(at)*Mat4::rotationY(yaw),pose.phase,pose.stride,std::sin(throwing*PI),p.id);
        if(p.cookieGun>0&&christmas.stage!=CHRISTMAS_KINGDOM)christmasCookieGun(sceneShader,Mat4::translation(at+Vec3(0,1.05f,0))*Mat4::rotationY(yaw)*Mat4::translation({.18f,0,-.35f})*Mat4::scaling(Vec3(.78f)),p.cookieGun,p.gunReload>0?1-std::max(0.f,p.gunReload-visualAge)/christmasGun(p.cookieGun).reload:0,clampf((p.gunCooldown-visualAge)/christmasGun(p.cookieGun).interval,0,1));
        // Small orbiting icing crystals communicate protection to Santa and
        // teammates without hiding the cookie's silhouette or hit volume.
        if(p.guardLeft>0&&p.guardHealth>0){
            sceneShader.set1i("uUseTex",0);sceneShader.set1f("uEmissive",.65f);sceneShader.set3f("uBaseColor",mint);
            const float pulse=1+p.guardPulse*.65f;
            for(int i=0;i<14;++i){const float angle=i*2*PI/14+gameTime*1.7f;
                Vec3 center=at+Vec3(std::cos(angle)*.55f,.55f+(i%3)*.42f,std::sin(angle)*.55f);
                sceneShader.setMat4("uModel",Mat4::translation(center)*Mat4::rotationY(angle)*Mat4::scaling(Vec3(.23f,.42f,.23f)*pulse));christmasSnowballMesh().draw();
            }
        }
        sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
    }
    for(const auto& dog:christmas.dogs)if(dog.age<CHRISTMAS_DOG_SECONDS&&christmas.dogReveals(dog.target)){
        const Vec3 at=net.active()&&!net.isHost()?dog.renderPos:dog.pos;
        if(length2(at-cameraPos())<450.f*450.f){
            const float vanish=clampf((CHRISTMAS_DOG_SECONDS-dog.age)*4,0,1);
            christmasDogModel(sceneShader,Mat4::translation(at)*Mat4::rotationY(dog.yaw)*Mat4::scaling(Vec3(vanish)),dog.age,std::fabs(dog.vel.y)>.1f);
        }
    }
    if(christmasActorVisible(christmas,christmas.find(christmas.santaId))){
        const auto* peer=net.findById(christmas.santaId);float aimYaw=peer?peer->rYaw:christmas.sleighYaw,aimPitch=peer?peer->motion.pitch:0;
        if(!peer)for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId){aimYaw=e.yaw;aimPitch=e.operatorPitch;break;}
        if(christmas.santaId==local){aimYaw=player.yaw;aimPitch=player.pitch;}
        Vec3 santaAt=christmas.renderSleigh;
        if(christmas.stage!=CHRISTMAS_HUNT){const auto* cp=christmas.find(christmas.santaId);if(cp)santaAt=cp->pos;auto found=christmasRt.renderPositions.find(christmas.santaId);if(net.active()&&!net.isHost()&&found!=christmasRt.renderPositions.end())santaAt=found->second;}
        Mat4 root=Mat4::translation(santaAt)*Mat4::rotationY(christmas.sleighYaw);
        const bool body=christmas.santaId!=local||freecam;
        if(christmas.stage==CHRISTMAS_HUNT)christmasSantaRig(sceneShader,root,christmas.clock+visualAge,aimYaw-christmas.sleighYaw,aimPitch,body);
        else if(body){auto& walk=motion(this,christmas.santaId,santaAt,aimYaw,gameTime);christmasSantaWalker(sceneShader,Mat4::translation(santaAt)*Mat4::rotationY(aimYaw),walk.phase,walk.stride,aimPitch);}
        if(body){
            int weapon=peer?peer->weapon:0;for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId)weapon=e.operatorWeapon;
            // Held-weapon drawing lazily creates the cached mesh. Rebuilding
            // it for every Santa frame leaked GPU buffers on cookie clients.
            const int reported=weapon;weapon=clampInt(christmasVisibleSantaWeapon(christmas,weapon),0,WEAPON_COUNT-1);
            WeaponPresentation presentation=peer&&reported==weapon?peer->presentation:WeaponPresentation();auto pose=worldWeaponPose(weapon,presentation);
            Mat4 gun=Mat4::translation(santaAt+Vec3(0,christmas.stage==CHRISTMAS_HUNT?1.25f:1.37f,0))*Mat4::rotationY(aimYaw)*Mat4::rotationX(aimPitch)*Mat4::translation({.16f,-.05f,-.30f});
            for(int slot=0;slot<3;slot++)drawHeldWeaponPart(gun*pose.gun,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+slot,presentation);
            if(pose.drawMagazine)drawHeldWeaponPart(gun*pose.magazine,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+3,presentation);
            drawHeldWeaponPart(gun*pose.action,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+4,presentation);
        }
    }
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",.09f);sceneShader.set3f("uBaseColor",1,1,1);
    for(const auto& ball:christmas.balls){
        // Render between host snapshots; the authoritative ballistic state and
        // hit tests remain untouched. Prediction is bounded to one snapshot.
        Vec3 at=ball.pos+ball.vel*visualAge-Vec3(0,.5f*CHRISTMAS_SNOW_GRAVITY*visualAge*visualAge,0);
        sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::rotationX((ball.age+visualAge)*8));christmasSnowballMesh().draw();
    }
    for(const auto& ball:christmas.marshmallows){sceneShader.set3f("uBaseColor",1,.72f,.78f);sceneShader.setMat4("uModel",Mat4::translation(ball.pos+ball.vel*visualAge)*Mat4::rotationZ(ball.age*5)*Mat4::scaling({1.4f,1.2f,1.4f}));christmasSnowballMesh().draw();}
    if(christmas.stage!=CHRISTMAS_KINGDOM){const auto* me=christmas.find(local);int i=0;
        for(const auto& pickup:christmasGunPickups()){
            const bool hidden=me&&(me->lootMask&(1<<i));++i;if(hidden||length2(pickup.pos-cameraPos())>100*100)continue;
            christmasCookieGun(sceneShader,Mat4::translation(pickup.pos+Vec3(0,1.15f+std::sin(gameTime*2+i)*.05f,0))*Mat4::rotationY(gameTime*.4f+i)*Mat4::scaling(Vec3(1.3f)),pickup.gun);
        }
    }
    if(christmas.stage==CHRISTMAS_KINGDOM){
        sceneShader.set1i("uUseTex",0);sceneShader.set1f("uEmissive",.75f);sceneShader.set3f("uBaseColor",gold);
        // The portal is a moving arch of sparks, with an open centre so it
        // never hides the actual passage or resembles an impassable wall.
        for(int i=0;i<50;++i){float a=PI*(i/49.f),r=3.25f+.12f*std::sin(gameTime*3+i);Vec3 at(std::cos(a)*r,.25f+std::sin(a)*5.7f,CHRISTMAS_HOUSE_BACK_Z+.5f);
            sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling(Vec3(.32f+.10f*std::sin(gameTime*4+i))));christmasSnowballMesh().draw();}
        for(const auto& splash:visual.splashes){const float age=gameTime-splash.second;
            for(int i=0;i<42;++i){float a=i*2.39996f;Vec3 at=splash.first+Vec3(std::cos(a)*age*(2+i%4),.25f+age*(5+i%5)-4*age*age,std::sin(a)*age*(2+i%4));if(at.y<.12f)continue;
                sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling(Vec3(.7f*(1-age/2.4f))));christmasSnowballMesh().draw();}
        }
        if(cameraPos().z>CHRISTMAS_HOUSE_BACK_Z-15){for(int i=0;i<10;++i){const Vec3 at((i%2?1:-1)*(28.f+(i%3)*13),7.f+std::sin(gameTime*.6f+i)*1.4f,635.f+i*30);
            if(length2(at-cameraPos())<150*150)christmasCookieModel(sceneShader,Mat4::translation(at)*Mat4::rotationY(gameTime*.16f+i)*Mat4::scaling(Vec3(1.6f)),gameTime,0,0,i);}
        }
        sceneShader.set1f("uEmissive",.09f);sceneShader.set3f("uBaseColor",1,1,1);
    }
    const float hitPulse=std::max(0.f,christmas.snowHitPulse-visualAge);
    if(hitPulse>0){
        const float age=.8f-hitPulse,scale=clampf(hitPulse/.8f,0,1);
        sceneShader.set1f("uEmissive",.35f);
        for(int i=0;i<22;i++){
            const float seed=i*2.39996f+christmas.lastSnowHit;
            const Vec3 velocity(std::cos(seed)*(1.2f+(i%4)*.3f),.7f+(i%5)*.45f,std::sin(seed)*(1.2f+(i%3)*.35f));
            const auto* santa=christmas.find(christmas.santaId);const Vec3 at=(christmas.stage==CHRISTMAS_HUNT||!santa?christmas.renderSleigh:santa->pos)+Vec3(0,1.6f,0)+velocity*age-Vec3(0,2.4f*age*age,0);
            sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::rotationX(age*6+i)*Mat4::scaling(Vec3((.20f+(i%3)*.08f)*scale)));
            christmasSnowballMesh().draw();
        }
        sceneShader.set1f("uEmissive",.09f);
    }
    // Camera-centered deterministic flurries remain dense without generating
    // particles across the full valley. A single streamed batch per frame.
    MeshBuilder flakes;const Vec3 eye=cameraPos(),right=cameraRight(),up=normalize(cross(right,cameraForward()));
    if(snowRoofs.owner!=this||snowRoofs.generation!=christmasStructures.generation||snowRoofs.revision!=christmasStructures.visualRevision||snowRoofs.roofHeight.size()>4096){
        snowRoofs.owner=this;snowRoofs.generation=christmasStructures.generation;snowRoofs.revision=christmasStructures.visualRevision;snowRoofs.roofHeight.clear();
    }
    const int count=gfxQuality<=0?180:gfxQuality==1?320:520;
    flakes.vertices.reserve(count*4);flakes.indices.reserve(count*6);
    for(int i=0;i<count;i++){
        const float seed=i*17.173f,x=wrap(std::sin(seed)*517+gameTime*(.5f+(i%7)*.08f)-eye.x,72)-36+eye.x;
        const float z=wrap(std::cos(seed*1.31f)*313+gameTime*.55f-eye.z,72)-36+eye.z;
        const float y=wrap(i*7.773f-gameTime*(1.15f+(i%9)*.19f)-eye.y,28)-9+eye.y;
        if(y<.15f)continue;
        const bool golden=christmas.stage==CHRISTMAS_KINGDOM&&z>CHRISTMAS_HOUSE_BACK_Z;
        // Query actual current cover instead of five permanent shelter boxes.
        // A small spatial cache keeps snowfall cheap and invalidates on breaches.
        if(y<25){
            const std::pair<int,int> cell{(int)std::floor(x/.65f),(int)std::floor(z/.65f)};
            auto found=snowRoofs.roofHeight.find(cell);
            if(found==snowRoofs.roofHeight.end()){
                float distance=48;Vec3 normal;
                const Vec3 top{(cell.first+.5f)*.65f,48,(cell.second+.5f)*.65f};
                const bool covered=rayWorld(top,{0,-1,0},48,distance,normal);
                found=snowRoofs.roofHeight.emplace(cell,covered?48-distance:0).first;
            }
            if(y<found->second)continue;
        }
        Vec3 at(x+std::sin(gameTime*.8f+i)*.45f,y,z);const float r=.025f+(i%5)*.007f;
        Vec3 a=right*r,b=up*r;const float light=.65f+.35f*(i%3)/2;
        if(golden)at.y+=std::sin(gameTime*1.8f+i)*.7f;
        flakes.addQuad(at-a-b,at+a-b,at+a+b,at-a+b,cameraForward()*-1,{0,0},{1,0},{1,1},{0,1},(golden?Vec3(1,.70f,.22f):Vec3(.73f,.84f,1.f))*light);
    }
    if(!flakes.indices.empty()){
        if(!snow.vao)snow.upload(flakes.vertices,flakes.indices);else{glBindVertexArray(snow.vao);glBindBuffer(GL_ARRAY_BUFFER,snow.vbo);glBufferData(GL_ARRAY_BUFFER,flakes.vertices.size()*sizeof(Vertex),flakes.vertices.data(),GL_STREAM_DRAW);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,snow.ebo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,flakes.indices.size()*sizeof(uint32_t),flakes.indices.data(),GL_STREAM_DRAW);snow.indexCount=(int)flakes.indices.size();glBindVertexArray(0);}
        sceneShader.setMat4("uModel",Mat4());sceneShader.set1f("uEmissive",.20f);snow.draw();
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}

void Game::christmasDrawShadows(Shader& shader){
    if(!christmasOn())return;shader.use();
    for(const auto& p:christmas.players){
        if(!christmasActorVisible(christmas,&p)||p.id==christmas.santaId||length2(p.pos-cameraPos())>90*90)continue;
        auto found=christmasRt.renderPositions.find(p.id);Vec3 at=net.active()&&!net.isHost()&&found!=christmasRt.renderPositions.end()?found->second:p.pos;
        float yaw=0;if(auto* peer=net.findById(p.id))yaw=peer->rYaw;else for(const auto& e:enemies)if(e.pvpBotId==p.id){yaw=e.yaw;break;}
        auto& pose=motion(this,p.id,at,yaw,gameTime);
        christmasCookieModel(shader,Mat4::translation(at)*Mat4::rotationY(yaw),pose.phase,pose.stride,0,p.id,true);
    }
    for(const auto& dog:christmas.dogs)if(dog.age<CHRISTMAS_DOG_SECONDS&&christmas.dogReveals(dog.target)){
        const Vec3 at=net.active()&&!net.isHost()?dog.renderPos:dog.pos;
        christmasDogModel(shader,Mat4::translation(at)*Mat4::rotationY(dog.yaw)*Mat4::scaling(Vec3(clampf((CHRISTMAS_DOG_SECONDS-dog.age)*4,0,1))),dog.age,std::fabs(dog.vel.y)>.1f,true);
    }
    const auto* santa=christmas.find(christmas.santaId);Vec3 santaAt=christmas.stage==CHRISTMAS_HUNT||!santa?christmas.renderSleigh:santa->pos;
    if(christmas.stage!=CHRISTMAS_HUNT&&net.active()&&!net.isHost()){auto found=christmasRt.renderPositions.find(christmas.santaId);if(found!=christmasRt.renderPositions.end())santaAt=found->second;}
    if(christmasActorVisible(christmas,santa)&&length2(santaAt-cameraPos())<130*130){
        const auto* peer=net.findById(christmas.santaId);float yaw=peer?peer->rYaw:christmas.sleighYaw,pitch=peer?peer->motion.pitch:0;
        if(!peer)for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId){yaw=e.yaw;pitch=e.operatorPitch;break;}
        if(christmas.santaId==pvpLocalId()){yaw=player.yaw;pitch=player.pitch;}
        const float t=christmas.clock+(net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0);
        if(christmas.stage==CHRISTMAS_HUNT)christmasSantaRig(shader,Mat4::translation(santaAt)*Mat4::rotationY(christmas.sleighYaw),t,yaw-christmas.sleighYaw,pitch,true,true);
        else {auto& walk=motion(this,christmas.santaId,santaAt,yaw,gameTime);christmasSantaWalker(shader,Mat4::translation(santaAt)*Mat4::rotationY(yaw),walk.phase,walk.stride,pitch,true);}
    }
}

bool Game::christmasDrawViewmodel(){
    if(!christmasOn()||christmas.isSanta(pvpLocalId()))return false;
    const auto* me=christmas.find(pvpLocalId());if(!me||me->status!=CHRISTMAS_ALIVE||freecam)return true;
    glClear(GL_DEPTH_BUFFER_BIT);const Mat4 projection=Mat4::perspective(deg2rad(64),(float)width/std::max(1,height),.02f,20);
    vmShader.use();vmShader.setMat4("uVP",projection);vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1i("uUseRough",0);vmShader.set1i("uTex",0);vmShader.set1i("uGlass",0);
    vmShader.set1i("uTonemap",postEnabled&&gfxQuality>0?0:1);vmShader.set1f("uRough",.87f);vmShader.set1f("uMetal",0);vmShader.set1f("uFlashIntensity",0);
    vmShader.set1f("uLightScale",std::max(.55f,vmLightScale));vmShader.set3f("uBaseColor",1,1,1);
    const float throwing=christmasSnowPoseAllowed(christmas,me)?std::sin(clampf(christmasRt.throwAnim/.55f,0,1)*PI):0;
    const float visualAge=net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0;
    if(me->cookieGun>0&&christmas.stage!=CHRISTMAS_KINGDOM)christmasCookieGunHands(vmShader,me->cookieGun,gameTime,clampf(length(player.vel)/7,0,1),me->gunReload>0?1-std::max(0.f,me->gunReload-visualAge)/christmasGun(me->cookieGun).reload:0,clampf((me->gunCooldown-visualAge)/.12f,0,1),aiming);
    else christmasCookieHands(vmShader,gameTime,clampf(length(player.vel)/7,0,1),throwing,christmas.stage!=CHRISTMAS_SIEGE&&me->snowballs>0&&christmasRt.throwAnim<.12f);
    return true;
}

void Game::christmasPost(){
    if(!christmasOn()||!christmas.isSanta(pvpLocalId())||christmas.blur<=0||state==ST_MENU)return;
    if(!frost.attempted){frost.attempted=true;std::string error;
        const char* vs="#version 330 core\nout vec2 uv;void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=p;gl_Position=vec4(p*2.-1.,0.,1.);}";
        const char* fs="#version 330 core\nin vec2 uv;out vec4 color;uniform sampler2D uScene;uniform vec2 uPixel;uniform float uAmount;void main(){vec2 d=uPixel*(3.+uAmount*7.);vec3 c=texture(uScene,uv).rgb*.20;c+=texture(uScene,uv+d*vec2(1,0)).rgb*.12;c+=texture(uScene,uv+d*vec2(-1,0)).rgb*.12;c+=texture(uScene,uv+d*vec2(0,1)).rgb*.12;c+=texture(uScene,uv+d*vec2(0,-1)).rgb*.12;c+=texture(uScene,uv+d).rgb*.08;c+=texture(uScene,uv-d).rgb*.08;c+=texture(uScene,uv+d*vec2(1,-1)).rgb*.08;c+=texture(uScene,uv+d*vec2(-1,1)).rgb*.08;color=vec4(mix(texture(uScene,uv).rgb,mix(c,vec3(.74,.86,.93),.10*uAmount),uAmount),1);}";
        if(!frost.shader.compile(vs,fs,error)){logLine("[christmas] frost shader failed: %s",error.c_str());return;}glGenVertexArrays(1,&frost.vao);glGenTextures(1,&frost.texture);
    }
    if(!frost.shader.prog||!frost.texture)return;
    GLint oldProgram=0,oldVAO=0,oldActive=0;glGetIntegerv(0x8B8D,&oldProgram);glGetIntegerv(0x85B5,&oldVAO);glGetIntegerv(0x84E0,&oldActive);
    GLboolean depth=glIsEnabled(GL_DEPTH_TEST),blend=glIsEnabled(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,frost.texture);
    if(frost.w!=width||frost.h!=height){glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,width,height,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);frost.w=width;frost.h=height;}
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,width,height);frost.shader.use();frost.shader.set1i("uScene",0);frost.shader.set2f("uPixel",1.f/width,1.f/height);frost.shader.set1f("uAmount",clampf(christmas.blur/.5f,0,.92f));
    glBindVertexArray(frost.vao);glDrawArrays(GL_TRIANGLES,0,3);glBindVertexArray(oldVAO);glUseProgram(oldProgram);glActiveTexture(oldActive);if(depth)glEnable(GL_DEPTH_TEST);if(blend)glEnable(GL_BLEND);
}

void Game::christmasHud(){
    if(!christmasOn()||state==ST_MENU||wpnMenuOpen||gadgetPickOpen)return;
    const auto L=hudLayout((float)width,(float)height);const float u=L.ui;
    const Vec4 white(.94f,.97f,1,1),dim(.62f,.75f,.84f,1),goldInk(gold,1),green(mint,1),red(.98f,.20f,.24f,1);
    const bool santa=christmas.isSanta(pvpLocalId()),kingdom=christmas.stage==CHRISTMAS_KINGDOM,siege=christmas.stage==CHRISTMAS_SIEGE;
    const auto* me=christmas.find(pvpLocalId());auto& visual=stageVisual(this,christmas,gameTime);
    const bool syncing=net.active()&&!net.isHost()&&!christmasStructures.ready;
    const bool result=christmas.phase==CHRISTMAS_INTERMISSION||christmas.phase==CHRISTMAS_FINISHED;
    const Vec4 accent=kingdom?goldInk:siege?red:green,bg=kingdom?Vec4(.065f,.037f,.018f,.95f):Vec4(.018f,.035f,.055f,.95f);
    const Vec4 opaque(bg.x,bg.y,bg.z,1);
    auto text=[&](float x,float y,float w,const std::string& str,float size,Vec4 color){hud.text(fontSmall,x,y,fit(fontSmall,str,size*u,w),color,str);};
    char label[180];const int secs=std::max(0,(int)std::ceil(christmas.phaseLeft));
    const auto& status=L[HE_STATUS];hud.rect(status.x,status.y,status.w,status.h,bg);hud.rect(status.x,status.y,status.w,2*u,accent);
    if(christmas.stageSelection==CHRISTMAS_ALL_STAGES)std::snprintf(label,sizeof label,"%d / 3  %s  |  ROUND %d",christmas.stage+1,christmasStageName(christmas.stage),std::max(1,christmas.turn));
    else std::snprintf(label,sizeof label,"%s  |  STANDALONE",christmasStageName(christmas.stage));
    hud.centered(fontSmall,status.cx(),status.y+6*u,fit(fontSmall,label,.33f*u,status.w-12*u),accent,label);
    std::snprintf(label,sizeof label,"%02d:%02d",secs/60,secs%60);
    const bool urgent=(siege||kingdom)&&secs<=30&&!result;
    hud.centered(fontBig,status.cx(),status.y+24*u,.52f*u,urgent?Vec4(1,.24f,.08f,.7f+.3f*std::sin(gameTime*6)):white,label);
    if(urgent){float pulse=.10f+.06f*std::sin(gameTime*6);hud.rect(0,0,width,5*u,{1,.35f,.03f,pulse*4});hud.rect(0,height-5*u,width,5*u,{1,.35f,.03f,pulse*4});}
    std::string objective=syncing?"SYNCHRONIZING COVER / PLEASE WAIT":result?"ROUND COMPLETE / COMBAT FROZEN":
        christmas.prepLeft>0?"PREPARE THE HOUSE / SANTA ARRIVES IN "+std::to_string((int)std::ceil(christmas.prepLeft)):
        kingdom?(santa?"STOP THE ESCAPE / BASIC PISTOL ONLY":"REACH THE HONEY LAKE / SNOWBALLS SLOW SANTA"):
        siege?(santa?"BREAK IN / REACH YOUR KILL TARGET":"DEFEND THE HOUSE / REACH YOUR KILL TARGET"):
        santa?"BREAK THEIR COVER / HUNT THE COOKIES":me&&me->arrived?"HOUSE REACHED / COLLECT GUNS AND PREPARE DEFENSES":"FOLLOW THE SHELTERS TO THE CHRISTMAS HOUSE";
    const auto& obj=L[HE_OBJECTIVE];hud.rect(obj.x,obj.y,obj.w,obj.h,bg);hud.centered(fontSmall,obj.cx(),obj.y+8*u,fit(fontSmall,objective,.30f*u,obj.w-14*u),accent,objective);
    const auto& card=L[HE_TEAMMATES];hud.rect(card.x,card.y,card.w,133*u,bg);hud.rect(card.x,card.y,3*u,133*u,accent);
    std::snprintf(label,sizeof label,"%d POINTS",me?me->score:0);hud.text(fontBig,card.x+10*u,card.y+8*u,.47f*u,goldInk,label);
    text(card.x+10*u,card.y+47*u,card.w-18*u,santa?"YOU ARE SANTA":"YOU ARE A COOKIE",.31f,white);
    if(siege){
        std::snprintf(label,sizeof label,"COOKIES  %d / %d KILLS",christmas.siegeCookieKills,christmas.cookieGoal());text(card.x+10*u,card.y+70*u,card.w-18*u,label,.29f,green);
        std::snprintf(label,sizeof label,"SANTA  %d / %d KILLS",christmas.siegeSantaKills,christmas.santaGoal());text(card.x+10*u,card.y+92*u,card.w-18*u,label,.29f,red);
        text(card.x+10*u,card.y+113*u,card.w-18*u,"FIRST TO TARGET / 3 MINUTES",.24f,accent);
    }else{
        std::snprintf(label,sizeof label,"%d ALIVE  /  %d ESCAPED",christmas.liveCookies(),christmas.escapedCookies());text(card.x+10*u,card.y+70*u,card.w-18*u,label,.29f,dim);
        text(card.x+10*u,card.y+92*u,card.w-18*u,kingdom?"THE LAKE IS YOUR ONLY ESCAPE":"REACH HOME EARLY TO PREPARE",.26f,dim);
        if(christmas.stageSelection==CHRISTMAS_ALL_STAGES){std::snprintf(label,sizeof label,"CYCLE %d / NEW SANTA EVERY ROUND",std::max(1,christmas.cycle));text(card.x+10*u,card.y+113*u,card.w-18*u,label,.24f,accent);}
    }
    const auto& map=L[HE_MINIMAP];hud.rect(map.x,map.y,map.w,map.h,bg);
    text(map.x+9*u,map.y+8*u,map.w-18*u,kingdom?"THE GOLDEN WAY OUT":siege?"HOUSE DEFENSE":"THE LONG WAY HOME",.29f,white);
    const float lineX=map.x+28*u,top=map.y+34*u,bottom=map.b()-20*u,z=me?me->pos.z:CHRISTMAS_START_Z;
    if(siege){
        const float integrity=christmasHouseIntegrity();std::snprintf(label,sizeof label,"HOUSE COVER  %d%%",int(integrity*100));text(map.x+10*u,top,map.w-20*u,label,.29f,accent);
        hud.rect(map.x+10*u,top+23*u,map.w-20*u,5*u,dim);hud.rect(map.x+10*u,top+23*u,(map.w-20*u)*integrity,5*u,green);
        std::snprintf(label,sizeof label,"%d BUILDING MATERIALS",me?me->materials:0);text(map.x+10*u,top+43*u,map.w-20*u,label,.27f,white);
        text(map.x+10*u,top+66*u,map.w-20*u,"F: SUPPLY / REPAIR / SET TRAP",.23f,goldInk);
        for(int i=0;i<2;++i){std::snprintf(label,sizeof label,"TRAP %d: %s",i+1,(christmas.trapSpentMask&(1<<i))?"TRIGGERED":(christmas.trapsMask&(1<<i))?"ARMED":"AVAILABLE");text(map.x+10*u,top+(89+i*21)*u,map.w-20*u,label,.25f,dim);}
    }else{
        hud.line(lineX,top,lineX,bottom,2*u,dim);
        const int count=kingdom?4:5;
        const char* stops[4]={"GOLDEN GATE","HONEY VILLAGE","SUGAR GROVE","HONEY LAKE"};
        for(int i=0;i<count;++i){float pointZ=kingdom?600+i*120.f:CHRISTMAS_SHELTERS[i].z;
            float f=kingdom?(pointZ-CHRISTMAS_HOUSE_BACK_Z)/(960-CHRISTMAS_HOUSE_BACK_Z):(pointZ-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z);
            float y=bottom-clampf(f,0,1)*(bottom-top);bool reached=z>=pointZ;
            disk(hud,lineX,y,4*u,2*u,reached?accent:dim);
            if(kingdom)std::snprintf(label,sizeof label,"%s",stops[i]);else std::snprintf(label,sizeof label,"SHELTER %d",i+1);
            text(lineX+12*u,y-4*u,map.w-49*u,label,.23f,reached?accent:dim);
        }
        if(!kingdom){disk(hud,lineX,top,7*u,2*u,goldInk);text(lineX+13*u,top-5*u,map.w-49*u,"CHRISTMAS HOUSE",.24f,goldInk);}
        if(!santa){float f=kingdom?(z-CHRISTMAS_HOUSE_BACK_Z)/(960-CHRISTMAS_HOUSE_BACK_Z):(z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z);float py=bottom-clampf(f,0,1)*(bottom-top);hud.rect(lineX-5*u,py-3*u,10*u,6*u,white);}
    }
    if(christmas.stage==CHRISTMAS_HUNT){
        const Mat4 vp=Mat4::perspective(deg2rad(currentFov()),width/(float)std::max(1,height),.045f,1450.f)*Mat4::lookAt(cameraPos(),cameraPos()+cameraForward(),cameraUp());
        if(santa){const auto& gadget=L[HE_GRENADE];std::snprintf(label,sizeof label,"G  TRACKER DOGS  %d LEFT",christmas.dogCharges);hud.rect(gadget.x,gadget.y,gadget.w,54*u,bg);text(gadget.x+8*u,gadget.y+7*u,gadget.w-16*u,label,.31f,goldInk);text(gadget.x+8*u,gadget.y+29*u,gadget.w-16*u,"THROW / REVEAL ONE COOKIE / 5s",.24f,dim);}
        for(const auto& dog:christmas.dogs)if(dog.age<CHRISTMAS_DOG_SECONDS&&christmas.dogReveals(dog.target)){
            const auto* target=christmas.find(dog.target);const float left=CHRISTMAS_DOG_SECONDS-dog.age;
            if(santa){
                float sx,sy;bool visible;projectToScreen(vp,target->pos+Vec3(0,2.2f,0),sx,sy,visible);
                if(!visible){const Vec3 d=normalize(target->pos-cameraPos());sx=width*.5f+dot(d,cameraRight())*width*.43f;sy=height*.25f;}
                sx=clampf(sx,90*u,width-90*u);sy=clampf(sy,130*u,height-160*u);
                const float pulse=(12+3*std::sin(gameTime*9))*u;disk(hud,sx,sy,pulse,2.5f*u,red);hud.line(sx-pulse-5*u,sy,sx+pulse+5*u,sy,1.5f*u,red);
                const auto* body=pvpm.find(dog.target);const std::string name=body?body->name:"COOKIE";
                std::snprintf(label,sizeof label,"%s / %dm / %.1fs",name.c_str(),int(length(target->pos-player.pos)),left);
                hud.centered(fontSmall,sx,sy+19*u,fit(fontSmall,label,.31f*u,220*u),red,label);
                const float mx=map.x+map.w*.5f+clampf(target->pos.x/CHRISTMAS_WORLD_HALF_X,-1,1)*(map.w*.5f-12*u);
                const float my=bottom-(bottom-top)*clampf((target->pos.z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z),0,1);disk(hud,mx,my,6*u,2*u,red);
            }else if(me&&dog.target==me->id){std::snprintf(label,sizeof label,"TRACKER DOG / SANTA CAN SEE YOU / %.1fs",left);hud.centered(fontSmall,width*.5f,height*.32f,.38f*u,red,label);}
        }
    }
    const auto& progress=L[HE_BOSS];hud.rect(progress.x,progress.y,progress.w,progress.h,bg);
    float fraction=0;
    if(siege||kingdom){std::snprintf(label,sizeof label,"SANTA  %d / 1000 HP",int(std::ceil(christmas.santaHealth)));fraction=christmas.santaHealth/1000.f;}
    else {std::snprintf(label,sizeof label,santa?"%d COOKIES ON THE RUN":"HOME / %dm",santa?christmas.liveCookies():int(std::max(0.f,CHRISTMAS_FINISH_Z-z)));fraction=santa?1-christmas.phaseLeft/CHRISTMAS_TURN_SECONDS:clampf((z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z),0,1);}
    hud.centered(fontSmall,progress.cx(),progress.y+8*u,.29f*u,dim,label);hud.rect(progress.x+12*u,progress.y+31*u,progress.w-24*u,5*u,{.09f,.17f,.20f,1});hud.rect(progress.x+12*u,progress.y+31*u,(progress.w-24*u)*clampf(fraction,0,1),5*u,siege||kingdom?red:green);
    if(!santa&&me){
        const auto& ammo=L[HE_AMMO];const auto& gadget=L[HE_GRENADE];hud.rect(ammo.x,L[HE_SLOTS].y,ammo.w,gadget.b()-L[HE_SLOTS].y,opaque);
        const int gun=kingdom?0:me->cookieGun;
        text(ammo.x+12*u,ammo.y+5*u,ammo.w-24*u,gun?christmasGun(gun).name:siege?"COOKIE HANDS":"FRESHLY PACKED SNOW",.33f,white);
        if(gun)std::snprintf(label,sizeof label,"%d / %d",me->cookieMag[gun-1],me->cookieReserve[gun-1]);else if(siege)std::snprintf(label,sizeof label,"--");else std::snprintf(label,sizeof label,"%d / %d",me->snowballs,CHRISTMAS_SNOW_MAX);
        hud.text(fontBig,ammo.x+12*u,ammo.y+30*u,.76f*u,accent,label);
        text(ammo.x+12*u,gadget.y+2*u,ammo.w-24*u,gun?(siege?"CLICK FIRE / RMB AIM / R RELOAD":"READY FOR SIEGE / 4 TO HOLD SNOW"):siege?"F / COLLECT A COOKIE GUN":"LEFT CLICK / THROW AT SANTA",.27f,dim);
        text(ammo.x+12*u,gadget.y+25*u,ammo.w-24*u,kingdom?"HOLD F AT SUGAR PILES":siege?"1-3 GUNS / 4 HANDS / F COLLECT":gun?"1-3 GUNS / 4 SNOW / F COLLECT":"F: PACK SNOW / COLLECT IN HOUSE",.25f,dim);
        if(gun&&me->gunReload>0){float filled=1-me->gunReload/christmasGun(gun).reload;hud.rect(ammo.x+12*u,ammo.y+24*u,(ammo.w-24*u)*clampf(filled,0,1),3*u,goldInk);}
        std::string prompt=christmasHousePrompt(me->id);
        if(prompt.empty()&&christmas.stage!=CHRISTMAS_SIEGE)for(const auto& p:christmasSnowPiles())if(length(player.pos-p)<3.2f&&me->snowballs<CHRISTMAS_SNOW_MAX){prompt=kingdom?"HOLD F / PACK SUGAR SNOW":"HOLD F / PACK SNOWBALLS";break;}
        if(!prompt.empty()&&me->status==CHRISTMAS_ALIVE){const auto& area=L[HE_PROMPT];hud.rect(area.x,area.y,area.w,area.h,bg);hud.centered(fontSmall,area.cx(),area.y+5*u,fit(fontSmall,prompt,.32f*u,area.w-16*u),green,prompt);}
        const auto& area=L[HE_POWERUPS];const float y0=std::max(area.y,card.y+145*u);
        if(christmas.stage==CHRISTMAS_HUNT)text(area.x,y0,area.w,"HUNT SPEED / 1.65x ALWAYS ON",.29f,goldInk);
        const float y=y0+(christmas.stage==CHRISTMAS_HUNT?36.f:0.f)*u;
        const bool sheltered=christmas.stage==CHRISTMAS_HUNT&&christmasHouseContains(me->pos);
        const bool usable=christmas.fighting()&&me->status==CHRISTMAS_ALIVE&&!syncing&&!sheltered;
        hud.rect(area.x,y,area.w,64*u,bg);hud.rect(area.x,y,3*u,64*u,usable?green:dim);text(area.x+10*u,y+7*u,area.w-20*u,"[E] ICING GUARD",.30f,green);
        if(!usable)std::snprintf(label,sizeof label,sheltered?"SAFE HOUSE / WAIT FOR SIEGE":"WAIT FOR THE CHASE");else if(me->guardLeft>0)std::snprintf(label,sizeof label,"%d ICING HP / %.1fs",int(me->guardHealth),me->guardLeft);else if(me->guardCooldown>0)std::snprintf(label,sizeof label,"READY IN %.0fs",std::ceil(me->guardCooldown));else std::snprintf(label,sizeof label,"READY / ABSORB 45 DAMAGE");
        text(area.x+10*u,y+28*u,area.w-20*u,label,.26f,usable?white:dim);
        const float fill=!usable?0:me->guardLeft>0?me->guardLeft/CHRISTMAS_GUARD_SECONDS:1-me->guardCooldown/CHRISTMAS_GUARD_COOLDOWN;
        hud.rect(area.x+10*u,y+53*u,area.w-20*u,3*u,dim);hud.rect(area.x+10*u,y+53*u,(area.w-20*u)*clampf(fill,0,1),3*u,green);
        if(me->guardLeft>0&&me->guardHealth>0)for(int side:{-1,1}){float x=width*.5f+side*48*u;hud.line(x,height*.5f-15*u,x+side*8*u,height*.5f,2*u,{mint,.6f});hud.line(x+side*8*u,height*.5f,x,height*.5f+15*u,2*u,{mint,.6f});}
        if(christmas.lastSnowHit==me->id&&christmas.snowHitPulse>0)hud.centered(fontSmall,width*.5f,height*.61f,.35f*u,goldInk,"SNOW HIT / SANTA STAGGERED");
        if(christmas.fighting()&&me->status==CHRISTMAS_ALIVE&&!syncing&&!freecam&&!siege){
            Vec3 target;int shelter=5;
            if(kingdom){
                const auto& route=christmasKingdomRoute();target={0,0,960};float nearest=1e20f;size_t segment=0;Vec3 here=player.pos;here.y=0;
                for(size_t i=1;i<route.size();++i){Vec3 delta=route[i]-route[i-1];delta.y=0;float span=length2(delta),t=span>.001f?clampf(dot(here-route[i-1],delta)/span,0,1):0;Vec3 point=route[i-1]+delta*t;float d=length2(point-here);if(d<nearest){nearest=d;segment=i-1;target=point;}}
                float ahead=nearest>24*24?0.f:14.f;
                for(size_t i=segment+1;i<route.size()&&ahead>0;++i){Vec3 delta=route[i]-target;float span=length(delta);if(span>ahead){target+=delta*(ahead/span);break;}target=route[i];ahead-=span;}
            }
            else{const auto guide=christmasGuidance(player.pos);target=guide.target;shelter=guide.shelter;}
            Vec3 direction=target-player.pos;direction.y=0;if(length2(direction)>.01f)direction=normalize(direction);
            Vec3 forward=cameraForward();forward.y=0;if(length2(forward)>.001f)forward=normalize(forward);else forward={0,0,-1};Vec3 right=cameraRight();right.y=0;if(length2(right)>.001f)right=normalize(right);
            float dx=dot(direction,right),dy=-dot(direction,forward),x=width*.5f-133*u,y=progress.b()+9*u;hud.rect(x,y,266*u,42*u,bg);float ax=x+21*u,ay=y+21*u;disk(hud,ax,ay,13*u,1.2f*u,accent);
            hud.line(ax-dx*5*u,ay-dy*5*u,ax+dx*10*u,ay+dy*10*u,2.2f*u,accent);hud.line(ax+dx*10*u,ay+dy*10*u,ax+(-dy*5+dx*3)*u,ay+(dx*5+dy*3)*u,2*u,accent);hud.line(ax+dx*10*u,ay+dy*10*u,ax+(dy*5+dx*3)*u,ay+(-dx*5+dy*3)*u,2*u,accent);
            if(kingdom)std::snprintf(label,sizeof label,"HONEY LAKE / %dm",int(length(Vec3(0,0,960)-player.pos)));else if(shelter<5)std::snprintf(label,sizeof label,"SHELTER %d / %dm",shelter+1,int(length(CHRISTMAS_SHELTERS[shelter]-player.pos)));else std::snprintf(label,sizeof label,"WARM HOUSE / %dm",int(std::max(0.f,CHRISTMAS_FINISH_Z-z)));
            text(x+43*u,y+6*u,215*u,label,.30f,white);text(x+43*u,y+24*u,215*u,kingdom?"TAKE COVER / KEEP SANTA BEHIND":"FOLLOW THE MINT ROUTE MARKERS",.23f,accent);
            const Mat4 vp=Mat4::perspective(deg2rad(currentFov()),width/(float)std::max(1,height),.045f,1450.f)*Mat4::lookAt(cameraPos(),cameraPos()+cameraForward(),cameraUp());
            Vec3 crumb=target;for(int i=0;i<7;++i){float sx,sy;bool visible;Vec3 marker=crumb+Vec3(0,.35f,0);projectToScreen(vp,marker,sx,sy,visible);
                if(visible&&sx>map.r()+20*u&&sx<L[HE_AMMO].x-10*u&&sy>y+57*u&&sy<L[HE_PROMPT].y-10*u&&length2(marker-player.pos)<100*100&&lineOfSight(cameraPos(),marker)){float r=(8-i*.65f)*u;hud.line(sx-r,sy+r*.5f,sx,sy-r*.4f,2.5f*u,accent);hud.line(sx,sy-r*.4f,sx+r,sy+r*.5f,2.5f*u,accent);}
                if(kingdom)break;const auto next=christmasGuidance(crumb+Vec3(0,0,.1f));if(length2(next.target-crumb)<1)break;crumb=next.target;
            }
        }
    }
    const auto& help=L[HE_HELP];hud.rect(help.x,help.y,help.w,help.h,opaque);
    std::string controls=santa?(kingdom?"WASD CHASE  CLICK PISTOL  R RELOAD  /  STOP THE COOKIES REACHING THE LAKE":siege?"WASD MOVE  CLICK FIRE  R RELOAD  /  BREAK BARRICADES AND HUNT INSIDE":"AIM / SHOOT  X WEAPONS  REINDEER PILOT AUTOMATICALLY  TAB SCORES"):(siege?"WASD MOVE  CLICK FIRE  RMB AIM  R RELOAD  1-3 GUNS  4 HANDS  F INTERACT  Q RUSH  E GUARD":"WASD RUN  SHIFT SPRINT  SPACE JUMP  CLICK SNOWBALL  Q RUSH  E GUARD  F INTERACT  TAB SCORES");
    hud.centered(fontSmall,help.cx(),help.y+2*u,fit(fontSmall,controls,.26f*u,help.w-12*u),white,controls);
    const auto& box=L[HE_BANNER];std::string title,subtitle;Vec4 bannerInk=goldInk;
    if(result){
        title=christmas.roundWinner==0?"COOKIES WIN!":christmas.roundWinner==1?"SANTA WINS!":"ROUND DRAW";
        subtitle=christmas.phase==CHRISTMAS_FINISHED?(siege&&christmas.roundWinner<0?"TIME EXPIRED / NEITHER TEAM REACHED ITS TARGET":"ROUND COMPLETE / ESC FOR MATCH SETTINGS"):
            "ROUND FROZEN / NEXT SANTA IN "+std::to_string(secs)+" SECONDS";
        bannerInk=christmas.roundWinner==0?green:christmas.roundWinner==1?red:goldInk;
    }
    else if(christmas.paused){title="WAITING FOR ANOTHER PLAYER";subtitle="THE CHASE RESUMES WHEN BOTH ROLES ARE PRESENT";}
    else if(me&&me->status==CHRISTMAS_ELIMINATED){title="CRUMBLED / OUT THIS ROUND";subtitle="WATCH YOUR TEAM / YOU RETURN NEXT ROUND";}
    else if(me&&me->status==CHRISTMAS_ESCAPED){title="SWEET ESCAPE!";subtitle="SAFE IN THE HONEY LAKE / CHEER ON YOUR TEAM";}
    else if(me&&me->status==CHRISTMAS_RESPAWNING){title="CRUMBLED";subtitle=std::string(siege?(santa?"OUTSIDE HOUSE IN ":"INSIDE HOUSE IN "):"BACK TO START IN ")+std::to_string(std::max(1,(int)std::ceil(me->respawn)));}
    else if(christmas.phase==CHRISTMAS_PREPARATION){title="THE SLEIGH IS COMING";subtitle="FIND SHELTER / THE HOUSE IS AT THE FAR END OF THE VALLEY";}
    else if(!visual.queue.empty()){title="A COOKIE HAS REACHED THE HOUSE!";const auto* who=pvpm.find(visual.queue.front());subtitle=(who?who->name:"COOKIE "+std::to_string(visual.queue.front()))+"  /  +100 POINTS / PREPARING DEFENSES";}
    else if(gameTime-visual.stageAt<4&&christmas.stage!=CHRISTMAS_HUNT){
        title=kingdom?(christmas.siegeWinner==0?"COOKIES WON THE SIEGE":christmas.siegeWinner==1?"SANTA WON THE SIEGE":"THE COOKIE KINGDOM HAS OPENED!"):"SANTA IS COMING INSIDE!";
        subtitle=kingdom?"THROUGH THE GOLDEN GATE / REACH THE HONEY LAKE":"ARM UP / REPAIR COVER / HOLD THE HOUSE";
    }
    if(!title.empty()){hud.rect(box.x,box.y,box.w,82*u,bg);hud.rect(box.x,box.y,box.w,3*u,bannerInk);hud.centered(fontBig,box.cx(),box.y+10*u,fit(fontBig,title,.53f*u,box.w-22*u),bannerInk,title);hud.centered(fontSmall,box.cx(),box.y+58*u,fit(fontSmall,subtitle,.30f*u,box.w-20*u),white,subtitle);}
    if(result){
        std::vector<const ChristmasPlayer*> order;for(const auto& p:christmas.players)if(p.connected)order.push_back(&p);std::sort(order.begin(),order.end(),[](auto a,auto b){return a->score!=b->score?a->score>b->score:a->id<b->id;});
        float x=width*.5f-220*u,y=box.y+94*u;int rows=std::min(10,(int)order.size());hud.rect(x,y,440*u,(56+rows*25)*u,bg);hud.centered(fontSmall,width*.5f,y+10*u,.31f*u,goldInk,siege?"PLAYER                SIEGE KILLS   DEATHS   POINTS":"PLAYER                ESCAPES   KILLS   POINTS");
        for(int i=0;i<rows;++i){const auto* p=order[i];const auto* record=pvpm.find(p->id);text(x+12*u,y+(34+i*25)*u,234*u,record?record->name:"PLAYER "+std::to_string(p->id),.30f,p->id==pvpLocalId()?goldInk:white);std::snprintf(label,sizeof label,"%d      %d      %d",siege?p->siegeKills:p->escapes,siege?p->deaths:p->kills,p->score);text(x+255*u,y+(34+i*25)*u,173*u,label,.28f,green);}
    }
    if(santa&&christmas.blur>0){const float a=clampf(christmas.blur/.5f,0,1);for(int i=0;i<14;++i){float x=(i*79%997)/997.f*width,y=i%2?height-18*u:18*u,d=i%2?-1:1;hud.line(x,y,x+16*u,y+d*44*u,3*u,{.74f,.91f,1,a*.7f});}hud.centered(fontSmall,width*.5f,height*.72f,.43f*u,{.85f,.96f,1,a},christmas.santaFreeze>0?"WEAPON FROZEN! / SHAKE OFF THE SNOW":"SNOW IN YOUR BEARD!");}
}
