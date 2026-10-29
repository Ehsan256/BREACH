#include "game.h"
#include "hud_layout.h"
#include <cmath>
#include <cstdio>

void Game::extractionLoadMaterials() {
    if(!wglGetCurrentContext())return;
    const char* names[]={"concrete_floor","rusty_painted_metal"};
    for(int i=0;i<2;i++)if(!exMaterials[i].albedo.id) {
        auto load=[&](const char* suffix){std::string p=std::string("assets/extraction/materials/")+names[i]+suffix+".jpg";Texture t=loadTextureFile(p.c_str(),true,true);if(!t.id)t=loadTextureFile(("../"+p).c_str(),true,true);return t;};
        exMaterials[i].albedo=load("_albedo");exMaterials[i].normal=load("_normal");exMaterials[i].rough=load("_rough");
    }
    if(exHeli.indexCount)return;
    MeshBuilder b;Vec3 body(.19f,.23f,.20f),edge(.10f,.12f,.12f),glass(.10f,.25f,.30f),orange(.85f,.31f,.06f);
    b.addSphere({0,1.25f,0},{1.2f,1.05f,2.6f},body,28,18);
    b.addSphere({0,1.52f,-1.65f},{1.06f,.65f,1.1f},glass,24,14);
    b.addCapsule({0,1,-2.65f},{0,2,-1.4f},.045f,10,edge);
    b.addRoundedBox({0,2.13f,.15f},{2.2f,.35f,2.4f},.13f,body);
    for(int s:{-1,1}) {
        b.addSphere({s*.67f,2.36f,.65f},{.36f,.35f,.98f},edge,18,10);
        b.addRoundedBox({s*1.13f,1.18f,.38f},{.08f,1.15f,1.6f},.03f,Vec3(.025f)); // open cabin aperture
        b.addRoundedBox({s*1.16f,.70f,.4f},{.10f,.16f,1.5f},.025f,body);
        b.addCapsule({s*.7f,.65f,-1.1f},{s*1.35f,-.10f,-1.1f},.075f,10,edge);
        b.addCapsule({s*.7f,.65f,1.2f},{s*1.35f,-.10f,1.2f},.075f,10,edge);
        b.addCapsule({s*1.35f,-.10f,-2.3f},{s*1.35f,-.10f,2.3f},.09f,12,edge);
        b.addRoundedBox({s*1.2f,1.75f,.9f},{.03f,.20f,.65f},.01f,orange);
    }
    b.addCapsule({0,1.4f,1.8f},{0,2.1f,6.3f},.28f,16,body);
    b.addRoundedBox({0,2.8f,6.1f},{.16f,1.7f,.8f},.05f,body);
    b.addRoundedBox({0,2.0f,4.8f},{3.2f,.13f,.5f},.04f,body);
    b.addCylinderSmooth({0,2.3f,0},.14f,.7f,16,edge);
    exHeli=b.build();MeshBuilder r;
    for(int i=0;i<4;i++)r.addBoxMat(Mat4::rotationY(i*PI*.5f)*Mat4::translation({2.8f,0,0}),{5.8f,.035f,.24f},edge);
    r.addSphere({0,0,0},{.25f,.12f,.25f},body,16,8);exRotor=r.build();
    MeshBuilder ring;for(int i=0;i<48;i++) {
        float a=i*2*PI/48,b=(i+1)*2*PI/48;
        ring.addQuad({std::cos(a),0,std::sin(a)},{std::cos(a)*.94f,0,std::sin(a)*.94f},{std::cos(b)*.94f,0,std::sin(b)*.94f},{std::cos(b),0,std::sin(b)},{0,1,0},{0,0},{1,0},{1,1},{0,1},Vec3(1));
    }exRing=ring.build();
}
void Game::extractionDrawWorld() {
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uRoughness",.75f);sceneShader.set1f("uSpecular",.08f);
    auto box=[&](Vec3 p,Vec3 s,Vec3 c,float yaw=0.f){sceneShader.set3f("uBaseColor",c);sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::rotationY(yaw)*Mat4::scaling(s));cubeMesh.draw();};
    auto ring=[&](Vec3 p,float r,Vec3 c){sceneShader.set3f("uBaseColor",c);sceneShader.setMat4("uModel",Mat4::translation(p+Vec3(0,.08f,0))*Mat4::scaling({r,1,r}));exRing.draw();};
    if(ex.stage<7&&!ex.result) {
        float z=ex.gate();
        for(int i=0;i<5;i++)box({0,.5f+i*.7f,z},{18,.055f,.08f},{1.4f,.19f,.06f});
        Vec3 obj=ex.objective();ring(obj,1.7f,{.20f,1.1f,.85f});
    }
    for(auto& e:enemies)if(e.creature>=0&&e.alive&&e.tele>0) {
        Vec3 c(1.6f,.25f,.06f);float r=e.atkKind==5?8+e.exPhase:e.creature>=XC_WARDEN?3.8f:2;
        ring(e.atkKind==5?e.pos:e.atkAim,r,c);
        if(e.atkKind==2||e.atkKind==6) {
            Vec3 d=e.atkAim-e.pos;float len=length(d);
            box((e.atkAim+e.pos)*.5f+Vec3(0,.055f,0),{.18f,.03f,len},c,std::atan2(d.x,d.z));
        }
    }
    for(auto& h:exHazards) {
        Vec3 c=h.delay>0?Vec3(1.4f,.5f,.04f):h.kind==0?Vec3(.25f,.8f,.09f):Vec3(.25f,.65f,.95f);
        ring(h.pos,h.radius,c);
        if(h.delay<=0){sceneShader.set3f("uBaseColor",c*.7f);sceneShader.setMat4("uModel",Mat4::translation(h.pos+Vec3(0,.035f,0))*Mat4::scaling({h.radius*1.8f,.07f,h.radius*1.8f}));sphereMesh.draw();}
    }
    for(int i=0;i<10;i++)if(EX_CACHES[i].kind!=1&&!(ex.lootMask&(1u<<i)))ring(EX_CACHES[i].pos,.8f,{.95f,.58f,.12f});
    for(auto& c:exAmmo.supplies)if(c.active) {
        box(c.pos+Vec3(0,.3f,0),{.9f,.6f,.65f},{.21f,.28f,.17f});
        box(c.pos+Vec3(0,.53f,0),{.95f,.08f,.7f},{.33f,.36f,.22f});
        ring(c.pos,.65f,{.65f,.7f,.25f});
    }
    for(int i=0;i<4;i++)if(exLife.medicine[i]>0) {
        Vec3 p=EX_MEDICINE[i]+Vec3(0,.28f,0);
        box(p,{.65f,.48f,.45f},{.73f,.72f,.61f});
        box(p+Vec3(0,0,.235f),{.32f,.085f,.02f},{.12f,.55f,.4f});
        box(p+Vec3(0,0,.24f),{.085f,.32f,.02f},{.12f,.55f,.4f});
        ring(EX_MEDICINE[i],.55f,{.24f,.65f,.5f});
    }
    for(auto& s:exLife.slots)if(s.present&&s.status==XL_DOWN&&!ex.result) {
        Vec3 p=s.pos+Vec3(0,1.05f,0);
        box(p,{.28f,.055f,.055f},{1.1f,.18f,.08f});box(p,{.055f,.28f,.055f},{1.1f,.18f,.08f});
    }
    if(ex.stage>=7) {
        ring({0,0,-326},6,{.18f,1.25f,.7f});
        float approach=ex.stage==7?clampf(1-ex.timer/18,0,1):1;
        if(approach>0) {
            float t=smoothstepf(0,1,approach),depart=ex.result==1?exEndT:0;
            Vec3 p(lerpf(28,0,t),lerpf(32,.5f,t)+depart*3,-326+lerpf(-65,0,t)-depart*6);
            Mat4 m=Mat4::translation(p);sceneShader.set3f("uBaseColor",Vec3(1));sceneShader.setMat4("uModel",m);exHeli.draw();
            sceneShader.setMat4("uModel",m*Mat4::translation({0,3,0})*Mat4::rotationY(gameTime*34));exRotor.draw();
            sceneShader.setMat4("uModel",m*Mat4::translation({.35f,2.9f,6.1f})*Mat4::rotationZ(PI*.5f)*Mat4::rotationY(gameTime*51)*Mat4::scaling(Vec3(.18f)));exRotor.draw();
            // Warm landing light follows the descending aircraft.
            ring({p.x,0,p.z-2},lerpf(8,3,t),{.9f,.84f,.55f});
        }
    }
    sceneShader.set3f("uBaseColor",Vec3(1));
}
void Game::extractionDrawHud(const Mat4& vp) {
    float W=(float)width,H=(float)height,cx=W*.5f,ui=hudUi(W,H);HudLayout L=hudLayout(W,H);
    Vec4 teal(.55f,.89f,.82f,1),white(.94f,.95f,.91f,1),amber(1,.69f,.31f,1);
    auto centered=[&](float y,float scale,Vec4 c,const std::string& text,float max=600.f){float s=hudFit(scale*ui,fontSmall.measure(text,scale*ui),max*ui);hud.centered(fontSmall,cx,y,s,c,text);};
    const HudRect& o=L[HE_OBJECTIVE];
    std::string chapter=ex.stage<7?EX_CHAPTERS[ex.stage].name:ex.stage==7?"08 / HOLD THE LANDING ZONE":"09 / THE LAST FLIGHT";
    std::string obj=ex.stage<7?EX_CHAPTERS[ex.stage].objective:ex.stage==7?"RESCUE DELAY / DEFEND UNTIL TOUCHDOWN":"ALL LIVING TEAMMATES INSIDE THE GREEN RING";
    hud.rect(o.x-20*ui,o.y-3*ui,o.w+40*ui,44*ui,{.015f,.03f,.035f,.82f});
    centered(o.y,.47f,teal,chapter);centered(o.y+18*ui,.40f,white,obj);
    if(!exReceived)centered(H*.45f,.65f,amber,"WAITING FOR THE HOST TO DEPLOY");
    if(exReceived && !ex.result && ex.stage<7 && ex.stageTime<10 && !wpnMenuOpen) {
        std::string radio=EX_CHAPTERS[ex.stage].radio;
        size_t cut=radio.size()>72?radio.rfind(' ',72):std::string::npos;
        float y=H*.72f;
        hud.rect(cx-430*ui,y-7*ui,860*ui,cut==std::string::npos?32*ui:53*ui,{.01f,.025f,.03f,.84f});
        centered(y,.44f,teal,cut==std::string::npos?radio:radio.substr(0,cut),820);
        if(cut!=std::string::npos)centered(y+21*ui,.44f,white,radio.substr(cut+1),820);
    }
    if(ex.stage>=7){char b[96];snprintf(b,sizeof b,ex.stage==7?"RESCUE ETA  %02d:%02d":"DEPARTURE  %02d:%02d",(int)std::ceil(ex.timer)/60,(int)std::ceil(ex.timer)%60);centered(L[HE_BANNER].y,.85f,amber,b);}
    else if(ex.stageTime<12) {
        std::string line=ex.stage==0?"SOLO OR LAN CO-OP / GATHER AT THE RADIO, THEN HOLD E":"FOLLOW THE AMBER LAMPS / OPTIONAL CACHES ARE OFF THE MAIN ROUTE";
        centered(L[HE_BANNER].y,.38f,Vec4(teal.x,teal.y,teal.z,clampf((12-ex.stageTime)/2,0,1)),line);
    }
    if(!ex.result&&player.health>0&&!wpnMenuOpen) {
        Vec3 dest=ex.objective();float d=length(player.pos-dest);std::string prompt;
        if(d<3.2f && ex.stage<7)prompt=ex.stage>=3&&ex.stage<=5&&!ex.bossDefeated?"THE TERMINAL IS LOCKED / ELIMINATE THE BOSS":"HOLD E / "+std::string(ex.stage==0?"BEGIN MISSION":ex.stage==6?"SIGNAL RESCUE":"OPERATE TERMINAL");
        for(int i=0;i<10;i++)if(EX_CACHES[i].kind!=1&&!(ex.lootMask&(1u<<i))&&length(player.pos-EX_CACHES[i].pos)<3)prompt=std::string("HOLD E / ")+EX_CACHES[i].name+" / TEAM REWARD";
        for(auto& c:exAmmo.supplies)if(c.active&&length(player.pos-c.pos)<3)prompt="HOLD E / "+std::string(WEAPONS[c.weapon].name)+" / +"+std::to_string(c.amount)+" ROUNDS";
        for(int i=0;i<4;i++)if(exLife.medicine[i]>0&&length(player.pos-EX_MEDICINE[i])<2.3f)prompt="HOLD E / MEDICAL PACK / "+std::to_string(exLife.medicine[i])+" LEFT";
        if(!prompt.empty()&&reviveNearIdx()<0)centered(L[HE_PROMPT].y,.47f,amber,prompt);
        if(ex.hold>0&&ex.stage<7) {
            float total=ex.stage==0?2:ex.stage==6?5:3;
            hud.rect(cx-100*ui,L[HE_PROMPT].y+21*ui,200*ui,5*ui,{.1f,.2f,.2f,.8f});
            hud.rect(cx-100*ui,L[HE_PROMPT].y+21*ui,200*ui*clampf(ex.hold/total,0,1),5*ui,teal);
        }
        float sx,sy;bool visible;projectToScreen(vp,dest+Vec3(0,2.7f,0),sx,sy,visible);
        if(visible && d<65 && d>4) {
            hud.rect(sx-3*ui,sy-3*ui,6*ui,6*ui,teal);
            hud.centered(fontSmall,sx,sy+8*ui,.38f*ui,teal,std::to_string((int)d)+" M / OBJECTIVE");
        }
        for(auto& e:enemies)if(e.alive&&e.creature>=XC_WARDEN&&e.tele>0) {
            centered(L[HE_BANNER].y+25*ui,.55f,{1,.4f,.2f,1},e.atkKind==5?"SONIC RUPTURE / GET BEHIND SOLID COVER":"CHARGE / LEAVE THE MARKED PATH");break;
        }
    }
    float x=L[HE_POWERUPS].x,y=L[HE_POWERUPS].y;
    hud.text(fontSmall,x,y,.4f*ui,teal,"BLACKWATER / "+std::to_string(ex.participants)+" OPERATORS");
    hud.text(fontSmall,x,y+17*ui,.38f*ui,white,"RECORDS "+std::to_string(ex.intel)+"/3   CACHES "+std::to_string(ex.caches)+"/10");
    hud.text(fontSmall,x,y+33*ui,.36f*ui,white,"BOSSES "+std::to_string(ex.bosses)+"/3   KILLS "+std::to_string(ex.slain));
    hud.text(fontSmall,x,y+49*ui,.34f*ui,amber,EX_AMMO[curWeapon].rare?"RARE AMMUNITION / FIXED WEAPON STATS":"LIMITED RESERVES / FIXED WEAPON STATS");
    const auto& self=exLife.slots[extractionLocalId()];
    if(!ex.result) {
        hud.text(fontSmall,x,y+65*ui,.34f*ui,teal,"MEDICAL PACKS "+std::to_string(self.kits)+" / HOLD H TO TREAT");
        for(int id=1;id<32;id++) {
            const auto& s=exLife.slots[id];if(!s.present||s.status!=XL_DOWN)continue;
            float sx,sy;bool visible;projectToScreen(vp,s.pos+Vec3(0,1.35f,0),sx,sy,visible);
            if(visible&&id!=extractionLocalId()) {
                std::string name="OPERATOR "+std::to_string(id);if(auto* p=net.findById(id))name=p->name;
                hud.centered(fontSmall,sx,sy,.40f*ui,{1,.4f,.25f,1},"+ "+name+" / "+std::to_string((int)std::ceil(s.bleed))+"s");
            }
        }
        int nearest=reviveNearIdx();
        if(self.status==XL_ACTIVE&&nearest>=0) {
            const auto& s=exLife.slots[nearest];
            centered(L[HE_PROMPT].y,.48f,teal,s.reviver>=0&&s.reviver!=extractionLocalId()?"TEAMMATE IS PROVIDING AID":"HOLD F / REVIVE / KEEP STILL");
            hud.rect(cx-110*ui,L[HE_PROMPT].y+20*ui,220*ui,7*ui,{.04f,.08f,.07f,.85f});
            hud.rect(cx-110*ui,L[HE_PROMPT].y+20*ui,220*ui*s.progress,7*ui,teal);
        }
        if(self.heal>0)centered(H*.62f,.5f,teal,"TREATING WOUNDS / "+std::to_string((int)(self.heal*100))+"% / KEEP STILL");
        if(self.status==XL_DOWN) {
            // Restrained static tint and edge shade; no flashing or unreadable blur.
            hud.rect(0,0,W,H,{.12f,.015f,.01f,.10f});
            hud.rect(0,H*.88f,W,H*.12f,{.06f,.005f,.005f,.3f});
            centered(H*.38f,.8f,{1,.45f,.3f,1},"YOU'RE DOWNED / CALL FOR HELP!");
            centered(H*.44f,.65f,white,std::to_string((int)std::ceil(self.bleed))+" SECONDS / TEAMMATE MUST HOLD F");
            centered(H*.49f,.45f,teal,self.reviver>=0?"TIMER PAUSED / BEING REVIVED / "+std::to_string((int)(self.progress*100))+"%":"NO SELF-REVIVE / NO RESPAWNS");
        } else if(self.status==XL_ELIMINATED) {
            centered(H*.33f,.75f,{1,.45f,.3f,1},"PERMANENTLY ELIMINATED");
            std::string name="WAITING FOR SURVIVORS";if(auto* p=net.findById(prt.spec.target))name="SPECTATING "+p->name;
            centered(H*.39f,.5f,white,name);centered(H*.44f,.42f,teal,"Q / E  CHANGE TEAMMATE / NEXT LIFE AT NEW ATTEMPT");
        }
    }
    if(ex.result) {
        hud.rect(0,0,W,H,{.008f,.018f,.022f,.83f});
        hud.centered(fontBig,cx,H*.22f,1.0f*ui,ex.result==1?teal:Vec4(1,.3f,.18f,1),ex.result==1?"EXTRACTED":"SIGNAL LOST");
        const char* why[]={"", "NO SURVIVORS REMAIN", "THE HELICOPTER HAD TO LEAVE", "CONNECTION TO HOST LOST", "THE QUARANTINE WINDOW EXPIRED"};
        centered(H*.35f,.55f,white,ex.result==1?"ECHO: YOU MADE IT. BLACKWATER IS BEHIND US.":why[clampInt(ex.reason,0,4)]);
        char b[160];snprintf(b,sizeof b,"TIME %02d:%02d    HOSTILES %d    BOSSES %d/3",(int)ex.elapsed/60,(int)ex.elapsed%60,ex.slain,ex.bosses);centered(H*.44f,.55f,white,b);
        snprintf(b,sizeof b,"RECORDS %d/3    CACHES %d/10    EXTRACTED %d",ex.intel,ex.caches,ex.boarded);centered(H*.50f,.5f,teal,b);
        centered(H*.60f,.55f,amber,(!net.active()||net.isHost())?"ENTER / NEW ATTEMPT     ESC / MENU":"WAITING FOR HOST TO RESTART     ESC / MENU");
    }
}
