#include "game.h"
#include "christmas_models.h"
#include "christmas_guidance.h"
#include "hud_layout.h"
#include "weapon_presentation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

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
struct SnowRoofCache {
    const Game* owner=nullptr;unsigned generation=0,revision=0;
    std::map<std::pair<int,int>,float> roofHeight;
};
SnowRoofCache snowRoofs;
}

void Game::christmasDrawWorld(){
    if(!christmasOn())return;
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uDetail",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",0);
    const int local=pvpLocalId();
    const float visualAge=net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0;
    for(const auto& p:christmas.players){
        if(!p.connected||p.id==christmas.santaId||(p.id==local&&!freecam)||p.status==CHRISTMAS_RESPAWNING)continue;
        auto found=christmasRt.renderPositions.find(p.id);Vec3 at=net.active()&&!net.isHost()&&found!=christmasRt.renderPositions.end()?found->second:p.pos;
        if(length2(at-cameraPos())>450.f*450.f)continue;
        float yaw=0;if(auto* peer=net.findById(p.id))yaw=peer->rYaw;else for(const auto& e:enemies)if(e.pvpBotId==p.id){yaw=e.yaw;break;}
        auto& pose=motion(this,p.id,at,yaw,gameTime);
        const float throwing=p.id==local?clampf(christmasRt.throwAnim/.55f,0,1):clampf((p.throwReady-visualAge)/.8f,0,1);
        christmasCookieModel(sceneShader,Mat4::translation(at)*Mat4::rotationY(yaw),pose.phase,pose.stride,std::sin(throwing*PI),p.id);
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
        if(p.rushLeft>0){
            sceneShader.set1i("uUseTex",0);sceneShader.set1f("uEmissive",.45f);sceneShader.set3f("uBaseColor",gold);
            for(int i=0;i<7;++i){const float age=wrap(gameTime*1.5f+i*.143f,1);const Vec3 back(std::sin(yaw),0,std::cos(yaw));
                sceneShader.setMat4("uModel",Mat4::translation(at+back*(age*1.6f)+Vec3((i%2?1:-1)*.22f,.15f+age*.45f,0))*Mat4::scaling(Vec3((1-age)*.24f)));christmasSnowballMesh().draw();
            }
        }
        sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
    }
    if(christmas.started&&christmas.santaId>0){
        const auto* peer=net.findById(christmas.santaId);float aimYaw=peer?peer->rYaw:christmas.sleighYaw,aimPitch=peer?peer->motion.pitch:0;
        if(!peer)for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId){aimYaw=e.yaw;aimPitch=e.operatorPitch;break;}
        if(christmas.santaId==local){aimYaw=player.yaw;aimPitch=player.pitch;}
        Mat4 root=Mat4::translation(christmas.renderSleigh)*Mat4::rotationY(christmas.sleighYaw);
        const bool body=christmas.santaId!=local||freecam;
        christmasSantaRig(sceneShader,root,christmas.clock+visualAge,aimYaw-christmas.sleighYaw,aimPitch,body);
        if(body){
            int weapon=peer?peer->weapon:0;for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId)weapon=e.operatorWeapon;
            // Held-weapon drawing lazily creates the cached mesh. Rebuilding
            // it for every Santa frame leaked GPU buffers on cookie clients.
            weapon=clampInt(weapon,0,WEAPON_COUNT-1);
            WeaponPresentation presentation=peer?peer->presentation:WeaponPresentation();auto pose=worldWeaponPose(weapon,presentation);
            Mat4 gun=Mat4::translation(christmas.renderSleigh+Vec3(0,1.25f,0))*Mat4::rotationY(aimYaw)*Mat4::rotationX(aimPitch)*Mat4::translation({.16f,-.05f,-.30f});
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
    const float hitPulse=std::max(0.f,christmas.snowHitPulse-visualAge);
    if(hitPulse>0){
        const float age=.8f-hitPulse,scale=clampf(hitPulse/.8f,0,1);
        sceneShader.set1f("uEmissive",.35f);
        for(int i=0;i<22;i++){
            const float seed=i*2.39996f+christmas.lastSnowHit;
            const Vec3 velocity(std::cos(seed)*(1.2f+(i%4)*.3f),.7f+(i%5)*.45f,std::sin(seed)*(1.2f+(i%3)*.35f));
            const Vec3 at=christmas.renderSleigh+Vec3(0,1.6f,0)+velocity*age-Vec3(0,2.4f*age*age,0);
            sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::rotationX(age*6+i)*Mat4::scaling(Vec3((.20f+(i%3)*.08f)*scale)));
            christmasSnowballMesh().draw();
        }
        sceneShader.set1f("uEmissive",.09f);
    }
    // Camera-centered deterministic flurries remain dense without generating
    // particles across the full valley. A single streamed batch per frame.
    static Mesh snow;MeshBuilder flakes;const Vec3 eye=cameraPos(),right=cameraRight(),up=normalize(cross(right,cameraForward()));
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
        flakes.addQuad(at-a-b,at+a-b,at+a+b,at-a+b,cameraForward()*-1,{0,0},{1,0},{1,1},{0,1},Vec3(.73f,.84f,1.f)*light);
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
        if(!p.connected||p.id==christmas.santaId||p.status==CHRISTMAS_RESPAWNING||length2(p.pos-cameraPos())>90*90)continue;
        auto found=christmasRt.renderPositions.find(p.id);Vec3 at=net.active()&&!net.isHost()&&found!=christmasRt.renderPositions.end()?found->second:p.pos;
        float yaw=0;if(auto* peer=net.findById(p.id))yaw=peer->rYaw;else for(const auto& e:enemies)if(e.pvpBotId==p.id){yaw=e.yaw;break;}
        auto& pose=motion(this,p.id,at,yaw,gameTime);
        christmasCookieModel(shader,Mat4::translation(at)*Mat4::rotationY(yaw),pose.phase,pose.stride,0,p.id,true);
    }
    if(christmas.started&&length2(christmas.renderSleigh-cameraPos())<130*130){
        const auto* peer=net.findById(christmas.santaId);float yaw=peer?peer->rYaw:christmas.sleighYaw,pitch=peer?peer->motion.pitch:0;
        if(!peer)for(const auto& e:enemies)if(e.pvpBotId==christmas.santaId){yaw=e.yaw;pitch=e.operatorPitch;break;}
        if(christmas.santaId==pvpLocalId()){yaw=player.yaw;pitch=player.pitch;}
        const float t=christmas.clock+(net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0);
        christmasSantaRig(shader,Mat4::translation(christmas.renderSleigh)*Mat4::rotationY(christmas.sleighYaw),t,yaw-christmas.sleighYaw,pitch,true,true);
    }
}

bool Game::christmasDrawViewmodel(){
    if(!christmasOn()||christmas.isSanta(pvpLocalId()))return false;
    const auto* me=christmas.find(pvpLocalId());if(!me||me->status!=CHRISTMAS_ALIVE||freecam)return true;
    glClear(GL_DEPTH_BUFFER_BIT);const Mat4 projection=Mat4::perspective(deg2rad(64),(float)width/std::max(1,height),.02f,20);
    vmShader.use();vmShader.setMat4("uVP",projection);vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1i("uUseRough",0);vmShader.set1i("uTex",0);vmShader.set1i("uGlass",0);
    vmShader.set1i("uTonemap",postEnabled&&gfxQuality>0?0:1);vmShader.set1f("uRough",.87f);vmShader.set1f("uMetal",0);vmShader.set1f("uFlashIntensity",0);
    vmShader.set1f("uLightScale",std::max(.55f,vmLightScale));vmShader.set3f("uBaseColor",1,1,1);
    const float throwing=std::sin(clampf(christmasRt.throwAnim/.55f,0,1)*PI);
    christmasCookieHands(vmShader,gameTime,clampf(length(player.vel)/7,0,1),throwing,me->snowballs>0&&christmasRt.throwAnim<.12f);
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
    const auto L=hudLayout((float)width,(float)height);const float u=L.ui;const Vec4 white(.94f,.97f,1,1),dim(.62f,.75f,.84f,1),goldInk(gold,1),green(mint,1),red(cranberry,1);
    const bool santa=christmas.isSanta(pvpLocalId());const auto* me=christmas.find(pvpLocalId());
    const auto& status=L[HE_STATUS];hud.rect(status.x,status.y,status.w,status.h,{.018f,.035f,.055f,.96f});hud.rect(status.x,status.y,status.w,2*u,goldInk);
    hud.centered(fontSmall,status.cx(),status.y+6*u,.35f*u,goldInk,"CHRISTMAS NIGHTMARE");
    char label[100];const int secs=std::max(0,(int)std::ceil(christmas.phaseLeft));std::snprintf(label,sizeof label,"%02d:%02d   /   SANTA %d OF %d",secs/60,secs%60,std::max(1,christmas.turn),(int)christmas.order.size());
    hud.centered(fontBig,status.cx(),status.y+25*u,fit(fontBig,label,.42f*u,status.w-15*u),white,label);
    hud.rect(L[HE_OBJECTIVE].x,L[HE_OBJECTIVE].y,L[HE_OBJECTIVE].w,L[HE_OBJECTIVE].h,{.018f,.035f,.055f,.93f});
    const bool syncing=net.active()&&!net.isHost()&&!christmasStructures.ready;
    const char* objective=syncing?"SYNCHRONIZING SHELTERS / PLEASE WAIT":santa?"BREAK THEIR COVER / HUNT THE COOKIES":"SHELTERS CAN BREAK / KEEP MOVING HOME";
    hud.centered(fontSmall,status.cx(),L[HE_OBJECTIVE].y+8*u,fit(fontSmall,objective,.30f*u,L[HE_OBJECTIVE].w-16*u),santa?red:green,objective);
    const auto& card=L[HE_TEAMMATES];hud.rect(card.x,card.y,card.w,133*u,{.018f,.035f,.055f,.94f});hud.rect(card.x,card.y,3*u,133*u,santa?red:green);
    std::snprintf(label,sizeof label,"%d POINTS",me?me->score:0);hud.text(fontBig,card.x+10*u,card.y+8*u,.47f*u,goldInk,label);
    hud.text(fontSmall,card.x+10*u,card.y+47*u,.31f*u,white,santa?"YOU ARE SANTA":"YOU ARE GINGERBREAD");
    hud.text(fontSmall,card.x+10*u,card.y+70*u,.29f*u,dim,santa?"ELIMINATE COOKIES  +10":"SHELTERS +10 / HOME +100");
    hud.text(fontSmall,card.x+10*u,card.y+92*u,.28f*u,dim,santa?"EVERY WEAPON AVAILABLE":"DEATH RETURNS YOU TO START");
    hud.text(fontSmall,card.x+10*u,card.y+113*u,.27f*u,santa?red:green,santa?"SNOWBALLS FREEZE YOUR WEAPON":"Q: RUSH / E: ICING GUARD");
    const auto& map=L[HE_MINIMAP];hud.rect(map.x,map.y,map.w,map.h,{.014f,.03f,.048f,.97f});hud.text(fontSmall,map.x+9*u,map.y+8*u,.29f*u,white,"THE LONG WAY HOME");
    const float lineX=map.x+33*u,top=map.y+34*u,bottom=map.b()-20*u;hud.line(lineX,top,lineX,bottom,2*u,dim);
    const float z=me?me->pos.z:CHRISTMAS_START_Z;
    for(int i=0;i<5;i++){float y=bottom-(CHRISTMAS_SHELTERS[i].z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z)*(bottom-top);bool reached=me&&(me->progressMask&(1<<i));disk(hud,lineX,y,4*u,2*u,reached?green:dim);std::snprintf(label,sizeof label,"SHELTER %d",i+1);hud.text(fontSmall,lineX+13*u,y-4*u,.23f*u,reached?green:dim,label);}
    disk(hud,lineX,top,7*u,2*u,goldInk);hud.text(fontSmall,lineX+13*u,top-5*u,.24f*u,goldInk,"CHRISTMAS HOUSE");
    if(!santa){float py=bottom-clampf((z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z),0,1)*(bottom-top);hud.rect(lineX-5*u,py-3*u,10*u,6*u,white);}
    const auto& progress=L[HE_BOSS];hud.rect(progress.x,progress.y,progress.w,progress.h,{.015f,.03f,.045f,.93f});
    int remaining=0;for(const auto& p:christmas.players)if(p.connected&&p.id!=christmas.santaId&&p.status!=CHRISTMAS_ESCAPED)remaining++;
    if(santa)std::snprintf(label,sizeof label,"%d COOKIES STILL OUT IN THE COLD",remaining);else std::snprintf(label,sizeof label,"HOME  %dm  /  SHELTER HOP TO SURVIVE",(int)std::max(0.f,CHRISTMAS_FINISH_Z-z));
    hud.centered(fontSmall,progress.cx(),progress.y+8*u,.29f*u,dim,label);
    float fraction=clampf((z-CHRISTMAS_START_Z)/(CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z),0,1);if(santa)fraction=1-christmas.phaseLeft/CHRISTMAS_TURN_SECONDS;
    hud.rect(progress.x+12*u,progress.y+31*u,progress.w-24*u,5*u,{.09f,.17f,.20f,1});hud.rect(progress.x+12*u,progress.y+31*u,(progress.w-24*u)*fraction,5*u,santa?red:green);
    if(santa){const auto& slots=L[HE_SLOTS];hud.rect(slots.x,slots.y,slots.w,slots.h,{.015f,.03f,.045f,1});hud.centered(fontSmall,slots.cx(),slots.y+7*u,.32f*u,goldInk,"[X] ALL WEAPONS");}
    if(!santa){const auto& ammo=L[HE_AMMO];const auto& gadget=L[HE_GRENADE];hud.rect(ammo.x,L[HE_SLOTS].y,ammo.w,gadget.b()-L[HE_SLOTS].y,{.015f,.03f,.045f,1});
        hud.text(fontSmall,ammo.x+12*u,ammo.y+5*u,.35f*u,white,"FRESHLY PACKED SNOW");std::snprintf(label,sizeof label,"%d / %d",me?me->snowballs:0,CHRISTMAS_SNOW_MAX);hud.text(fontBig,ammo.x+12*u,ammo.y+30*u,.8f*u,green,label);
        hud.text(fontSmall,ammo.x+12*u,gadget.y+2*u,.30f*u,dim,"LEFT CLICK  THROW AT SANTA");hud.text(fontSmall,ammo.x+12*u,gadget.y+25*u,.30f*u,dim,"HOLD F  PACK AT A SNOW PILE");
        bool pile=false;for(const auto& p:christmasSnowPiles())if(length(player.pos-p)<3.2f){pile=true;break;}
        if(pile&&me&&me->status==CHRISTMAS_ALIVE&&me->snowballs<CHRISTMAS_SNOW_MAX){const auto& prompt=L[HE_PROMPT];hud.rect(prompt.x,prompt.y,prompt.w,prompt.h,{.025f,.05f,.07f,.9f});hud.centered(fontSmall,prompt.cx(),prompt.y+5*u,.34f*u,green,"HOLD F / PACK SNOWBALLS");hud.rect(prompt.x,prompt.b()+2*u,prompt.w*clampf(christmasRt.refillHold/.6f,0,1),3*u,white);}
    }
    if(!santa&&me){
        const float age=net.active()&&!net.isHost()?clampf(christmas.receivedAge,0,.12f):0;
        const auto& area=L[HE_POWERUPS];const float y0=std::max(area.y,card.y+145*u);
        for(int i=0;i<2;++i){
            const bool rush=i==0;const float left=std::max(0.f,rush?me->rushLeft:me->guardLeft);
            const float cooldown=std::max(0.f,rush?me->rushCooldown:me->guardCooldown);
            const float duration=rush?CHRISTMAS_RUSH_SECONDS:CHRISTMAS_GUARD_SECONDS;
            const float wait=rush?CHRISTMAS_RUSH_COOLDOWN:CHRISTMAS_GUARD_COOLDOWN;
            const Vec4 ink=rush?goldInk:green;const float y=y0+i*70*u;
            const bool usable=christmas.fighting()&&me->status==CHRISTMAS_ALIVE&&!syncing;
            hud.rect(area.x,y,area.w,64*u,{.014f,.03f,.048f,.95f});hud.rect(area.x,y,3*u,64*u,usable?ink:dim);
            hud.text(fontSmall,area.x+10*u,y+7*u,.30f*u,ink,rush?"[Q] SUGAR RUSH":"[E] ICING GUARD");
            if(!usable)std::snprintf(label,sizeof label,"WAIT FOR THE CHASE");
            else if(left>0&&rush)std::snprintf(label,sizeof label,"BOOST  %.1fs",left);
            else if(left>0)std::snprintf(label,sizeof label,"%d ICING HP / %.1fs",int(me->guardHealth),left);
            else if(cooldown>0)std::snprintf(label,sizeof label,"READY IN %.0fs",std::ceil(cooldown));
            else std::snprintf(label,sizeof label,rush?"READY / 3s SPEED BURST":"READY / ABSORB 45 DAMAGE");
            hud.text(fontSmall,area.x+10*u,y+28*u,fit(fontSmall,label,.26f*u,area.w-20*u),usable?white:dim,label);
            const float fill=!usable?0:left>0?left/duration:1-cooldown/wait;
            hud.rect(area.x+10*u,y+53*u,area.w-20*u,3*u,{.13f,.21f,.24f,1});hud.rect(area.x+10*u,y+53*u,(area.w-20*u)*clampf(fill,0,1),3*u,ink);
        }
        if(me->guardLeft>0&&me->guardHealth>0){
            const float pulse=.45f+me->guardPulse*.6f;
            for(int side:{-1,1}){const float x=width*.5f+side*48*u;hud.line(x,height*.5f-15*u,x+side*8*u,height*.5f,2*u,{mint,pulse});hud.line(x+side*8*u,height*.5f,x,height*.5f+15*u,2*u,{mint,pulse});}
        }
        if(christmas.lastSnowHit==me->id&&christmas.snowHitPulse>age)hud.centered(fontSmall,width*.5f,height*.61f,.38f*u,goldInk,"SNOW HIT / SANTA'S WEAPON FROZEN");
        if(christmas.fighting()&&me->status==CHRISTMAS_ALIVE&&!syncing&&!freecam){
            const auto guide=christmasGuidance(player.pos);Vec3 direction=guide.target-player.pos;direction.y=0;
            if(length2(direction)>.01f)direction=normalize(direction);
            Vec3 forward=cameraForward();forward.y=0;if(length2(forward)>.001f)forward=normalize(forward);else forward={0,0,-1};
            Vec3 right=cameraRight();right.y=0;if(length2(right)>.001f)right=normalize(right);else right={1,0,0};
            const float dx=dot(direction,right),dy=-dot(direction,forward);
            const float x=width*.5f-133*u,y=L[HE_BOSS].b()+9*u;
            hud.rect(x,y,266*u,42*u,{.014f,.03f,.048f,.93f});
            const float ax=x+21*u,ay=y+21*u;
            disk(hud,ax,ay,13*u,1.2f*u,{mint,.45f});
            hud.line(ax-dx*5*u,ay-dy*5*u,ax+dx*10*u,ay+dy*10*u,2.2f*u,green);
            hud.line(ax+dx*10*u,ay+dy*10*u,ax+(-dy*5+dx*3)*u,ay+(dx*5+dy*3)*u,2*u,green);
            hud.line(ax+dx*10*u,ay+dy*10*u,ax+(dy*5+dx*3)*u,ay+(-dx*5+dy*3)*u,2*u,green);
            const Vec3 goal=guide.shelter<5?CHRISTMAS_SHELTERS[guide.shelter]:Vec3(0,0,CHRISTMAS_FINISH_Z);
            if(guide.shelter<5)std::snprintf(label,sizeof label,"SHELTER %d / %dm",guide.shelter+1,int(length(goal-player.pos)));else std::snprintf(label,sizeof label,"WARM HOUSE / %dm",int(length(goal-player.pos)));
            hud.text(fontSmall,x+43*u,y+6*u,.30f*u,white,label);hud.text(fontSmall,x+43*u,y+24*u,.23f*u,green,"FOLLOW THE MINT ROUTE MARKERS");
            // Small projected breadcrumbs are only shown when visible from
            // the player, so no arrows imply a path straight through a wall.
            const Mat4 vp=Mat4::perspective(deg2rad(currentFov()),width/(float)std::max(1,height),.045f,1450.f)*Mat4::lookAt(cameraPos(),cameraPos()+cameraForward(),cameraUp());
            Vec3 crumb=guide.target;
            for(int i=0;i<7;++i){
                float sx,sy;bool visible;const Vec3 marker=crumb+Vec3(0,.35f,0);projectToScreen(vp,marker,sx,sy,visible);
                if(visible&&sx>map.r()+20*u&&sx<L[HE_AMMO].x-10*u&&sy>y+57*u&&sy<L[HE_PROMPT].y-10*u&&length2(marker-player.pos)<100*100&&lineOfSight(cameraPos(),marker)){
                    const float size=(8.f-i*.65f)*u;const float alpha=.90f-i*.075f;
                    hud.line(sx-size,sy+size*.5f,sx,sy-size*.4f,2.5f*u,{mint,alpha});hud.line(sx,sy-size*.4f,sx+size,sy+size*.5f,2.5f*u,{mint,alpha});
                }
                const auto next=christmasGuidance(crumb+Vec3(0,0,.1f));if(length2(next.target-crumb)<1)break;crumb=next.target;
            }
        }
    }
    const auto& help=L[HE_HELP];hud.rect(help.x,help.y,help.w,help.h,{.015f,.03f,.045f,1});hud.centered(fontSmall,help.cx(),help.y+2*u,.27f*u,white,santa?"AIM / SHOOT   X WEAPONS   REINDEER PILOT AUTOMATICALLY   TAB SCORES":"WASD RUN  SHIFT SPRINT  SPACE JUMP  CLICK SNOWBALL  Q RUSH  E GUARD  HOLD F PACK  TAB SCORES");
    if(christmas.phase!=CHRISTMAS_ACTIVE||christmas.paused||(me&&(me->status==CHRISTMAS_ESCAPED||me->status==CHRISTMAS_RESPAWNING))){
        const auto& box=L[HE_BANNER];hud.rect(box.x,box.y,box.w,82*u,{.025f,.035f,.048f,.95f});hud.rect(box.x,box.y,box.w,3*u,goldInk);
        std::string title=christmas.paused?"WAITING FOR ANOTHER PLAYER":christmas.phase==CHRISTMAS_PREPARATION?"THE SLEIGH IS COMING":christmas.phase==CHRISTMAS_INTERMISSION?"A NEW SANTA IS NEXT":christmas.phase==CHRISTMAS_FINISHED?"CHRISTMAS SURVIVOR":me&&me->status==CHRISTMAS_ESCAPED?"WELCOME HOME  +100":me&&me->status==CHRISTMAS_RESPAWNING?"CRUMBLED":"CHRISTMAS NIGHTMARE";
        hud.centered(fontBig,box.cx(),box.y+10*u,fit(fontBig,title,.53f*u,box.w-22*u),goldInk,title);
        const auto* sp=pvpm.find(christmas.santaId);std::string sub=me&&me->status==CHRISTMAS_RESPAWNING?"BACK TO START IN "+std::to_string(std::max(1,(int)std::ceil(me->respawn))):me&&me->status==CHRISTMAS_ESCAPED?"YOU ARE SAFE / EVERYONE GETS A SANTA TURN":sp?"SANTA: "+sp->name:"RUN TO THE LIGHTS AT THE FAR END OF THE VALLEY";
        hud.centered(fontSmall,box.cx(),box.y+58*u,fit(fontSmall,sub,.32f*u,box.w-20*u),white,sub);
    }
    if(santa&&christmas.blur>0){const float a=clampf(christmas.blur/.5f,0,1);for(int i=0;i<14;i++){float x=(i*79%997)/997.f*width,y=i%2?height-18*u:18*u;float d=i%2?-1:1;hud.line(x,y,x+16*u,y+d*44*u,3*u,{.74f,.91f,1,a*.7f});hud.line(x+8*u,y+d*22*u,x-7*u,y+d*28*u,2*u,{.82f,.95f,1,a*.65f});}hud.centered(fontSmall,width*.5f,height*.72f,.45f*u,{.85f,.96f,1,a},christmas.santaFreeze>0?"WEAPON FROZEN! / SHAKE OFF THE SNOW":"SNOW IN YOUR BEARD!");}
    if(christmas.phase==CHRISTMAS_FINISHED){std::vector<const ChristmasPlayer*> order;for(const auto& p:christmas.players)order.push_back(&p);std::sort(order.begin(),order.end(),[](auto a,auto b){return a->score!=b->score?a->score>b->score:a->id<b->id;});
        float x=width*.5f-220*u,y=height*.42f;const int rows=std::min(8,(int)order.size());hud.rect(x,y,440*u,(116+rows*26)*u,{.015f,.025f,.035f,.96f});
        const auto* winner=pvpm.find(christmas.winner);std::string result=christmas.winner<0?"TIED CHRISTMAS / SHARED HONOURS":winner?winner->name+" WINS CHRISTMAS":"CHRISTMAS SURVIVOR";
        hud.centered(fontSmall,width*.5f,y+9*u,fit(fontSmall,result,.40f*u,410*u),goldInk,result);
        for(int i=0;i<rows;i++){const auto* p=order[i];const auto* record=pvpm.find(p->id);std::string name=record?record->name:"PLAYER "+std::to_string(p->id);std::snprintf(label,sizeof label,"%d  %s",i+1,name.c_str());hud.text(fontSmall,x+12*u,y+(38+i*26)*u,fit(fontSmall,label,.32f*u,250*u),p->id==christmas.winner?goldInk:white,label);std::snprintf(label,sizeof label,"E%d K%d  %d",p->escapes,p->kills,p->score);hud.text(fontSmall,x+280*u,y+(38+i*26)*u,.29f*u,green,label);}
        const float fy=y+(43+rows*26)*u;bool ready=false;for(const auto& p:pvpPost.lobby.p)if(p.id==pvpLocalId())ready=p.ready;
        std::string action=ready?"[ENTER] CANCEL READY":"[ENTER] READY FOR REMATCH";
        if(pvpPost.lobby.countdown>=0)action="NEXT ROTATION IN "+std::to_string((int)std::ceil(pvpPost.lobby.countdown))+" / ENTER TO CANCEL";
        hud.rect(x+12*u,fy,416*u,32*u,{.07f,.22f,.18f,.95f});hud.centered(fontSmall,width*.5f,fy+8*u,fit(fontSmall,action,.36f*u,400*u),green,action);
        std::snprintf(label,sizeof label,"%d / %d READY   /   E: ESCAPES   K: SANTA KILLS",pvpPost.lobby.readyCount(),(int)pvpPost.lobby.p.size());hud.centered(fontSmall,width*.5f,fy+41*u,.25f*u,dim,label);hud.centered(fontSmall,width*.5f,fy+57*u,.28f*u,white,"ESC  RETURN TO MENU");
    }
}
