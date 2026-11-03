#include "game.h"
#include "hud_layout.h"
#include "pvp_drone_model.h"
#include <cmath>
#include <cstdio>

namespace {
const char* bearing(Vec3 d){float a=std::atan2(d.x,-d.z);int i=((int)std::floor((a+PI/8)/(PI/4))+8)%8;static const char* n[]={"N","NE","E","SE","S","SW","W","NW"};return n[i];}
void buildProps(Mesh* out){
    MeshBuilder b[9];const Vec3 dark(.055f,.065f,.07f),steel(.22f,.25f,.27f),olive(.18f,.22f,.12f);
    for(int kind:{HD_SUPPLY,HD_MEDICAL}){
        Vec3 body=kind==HD_MEDICAL?Vec3(.48f,.50f,.44f):olive;
        b[kind].addRoundedBox({0,.22f,0},{.86f,.42f,.52f},.035f,body);
        b[kind].addBox({0,.46f,0},{.88f,.075f,.54f},body*.7f);
        for(int s:{-1,1}){b[kind].addBox({s*.27f,.25f,-.275f},{.05f,.20f,.025f},steel);b[kind].addBox({s*.27f,.25f,.275f},{.05f,.20f,.025f},steel);}
        b[kind].addBox({0,.50f,0},{.28f,.035f,.10f},dark);
        if(kind==HD_MEDICAL){b[kind].addBox({0,.25f,-.273f},{.19f,.055f,.015f},{.72f,.06f,.035f});b[kind].addBox({0,.25f,-.275f},{.055f,.19f,.017f},{.72f,.06f,.035f});}
        else for(int j=-2;j<=2;j++)b[kind].addCylinder({j*.075f,.49f,-.12f},.018f,.08f,10,{.45f,.31f,.10f});
    }
    b[HD_GENERATOR].addRoundedBox({0,.57f,0},{.8f,1.12f,.55f},.045f,steel);
    b[HD_GENERATOR].addBox({0,.88f,-.285f},{.56f,.26f,.03f},dark);
    for(int i=0;i<8;i++)b[HD_GENERATOR].addBox({0,.14f+i*.065f,-.286f},{.59f,.022f,.035f},dark);
    b[HD_GENERATOR].addBox({-.16f,.9f,-.31f},{.12f,.06f,.018f},{.13f,.25f,.18f});
    b[HD_GENERATOR].addCylinderMat(Mat4::translation({.18f,.89f,-.32f})*Mat4::rotationX(PI*.5f),.055f,.02f,16,{.65f,.15f,.04f});
    for(int s:{-1,1})b[HD_GENERATOR].addBox({s*.32f,1.18f,0},{.06f,.1f,.25f},dark);
    for(int kind:{HD_ALARM,HD_LAMP}){
        const float h=kind==HD_ALARM?1.15f:2.25f;
        b[kind].addCylinder({},.035f,h,12,steel);
        for(int j=0;j<3;j++){float a=j*PI*2/3;b[kind].addCapsule({0,.35f,0},{std::cos(a)*.32f,.03f,std::sin(a)*.32f},.023f,10,dark);}
        b[kind].addRoundedBox({0,h+.1f,0},{kind==HD_LAMP?.38f:.27f,.25f,.12f},.025f,dark);
        b[kind].addBox({0,h+.1f,-.07f},{kind==HD_LAMP?.30f:.19f,.16f,.025f},kind==HD_LAMP?Vec3(.6f,.7f,.7f):Vec3(.5f,.08f,.04f));
    }
    b[HD_POWDER].addLathe({{.20f,0},{.30f,.08f},{.32f,.72f},{.23f,.86f},{.09f,.9f}},24,{.3f,.13f,.075f});
    b[HD_POWDER].addCylinder({0,.88f,0},.055f,.08f,16,steel);
    b[HD_POWDER].addBox({0,.96f,0},{.19f,.035f,.035f},dark);
    b[HD_POWDER].addBox({0,.47f,-.324f},{.23f,.23f,.015f},{.65f,.39f,.08f});
    b[HD_PRESSURE].addRoundedBox({0,.07f,0},{.52f,.12f,.52f},.025f,dark);
    b[HD_PRESSURE].addBox({0,.14f,0},{.31f,.025f,.31f},olive);
    for(int s:{-1,1})b[HD_PRESSURE].addBox({s*.20f,.145f,0},{.025f,.025f,.38f},{.35f,.12f,.045f});
    for(int i=0;i<9;i++)if(!b[i].indices.empty())out[i]=b[i].build();
}
}
bool Game::huntThermalActive()const{
    const int id=gunshipLocalId();const auto* me=hunt.find(id);
    return huntOn()&&hunt.fighting()&&hunt.hunter(id)&&hunt.live(id)&&hunt.thermalUntil>hunt.clock&&hunt.overdriveUntil<=hunt.clock&&me&&me->empUntil<=hunt.clock;
}
float Game::huntHeat(int id,const Vec3& pos)const{
    const auto* target=hunt.find(id);
    if(!huntThermalActive()||!target||hunt.hunter(id)||!hunt.live(id)||target->jamUntil>hunt.clock||length(pos-player.pos)>hunt.rules.thermalRadius||!huntCanObserve(gunshipLocalId(),id))return 0;
    return 1;
}
void Game::huntWorldDraw(){
    if(!huntOn())return;const auto& fs=huntFixtures(mapIndex);if(huntWorld.items.size()!=fs.size())return;
    static Mesh props[9];if(!props[HD_SUPPLY].indexCount)buildProps(props);
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uRoughness",.72f);sceneShader.set1f("uSpecular",.15f);sceneShader.set1f("uHeat",0);
    auto box=[&](Vec3 pos,Vec3 size,Vec3 color){sceneShader.set3f("uBaseColor",color.x,color.y,color.z);sceneShader.setMat4("uModel",Mat4::translation(pos)*Mat4::scaling(size));cubeMesh.draw();};
    for(size_t i=0;i<fs.size();i++){
        const auto& f=fs[i];const auto& s=huntWorld.items[i];if(length2(f.pos-cameraPos())>105*105)continue;
        if(s.used)continue;
        if(s.broken){box(f.pos+Vec3(0,.025f,0),{.5f,.04f,.5f},{.08f,.075f,.065f});continue;}
        if(f.kind==HD_DOOR||f.kind==HD_GLASS){
            const bool alongX=f.size.x>f.size.z;const Vec3 wide=alongX?Vec3(f.size.x,0,0):Vec3(0,0,f.size.z),thin=alongX?Vec3(.065f,f.size.y,.12f):Vec3(.12f,f.size.y,.065f);
            for(int sign:{-1,1})box(f.pos+wide*(sign*.5f)+Vec3(0,f.size.y*.5f,0),thin,{.16f,.18f,.19f});
            box(f.pos+Vec3(0,f.size.y+.035f,0),alongX?Vec3(f.size.x+.1f,.07f,.14f):Vec3(.14f,.07f,f.size.z+.1f),{.16f,.18f,.19f});
            if(f.kind==HD_DOOR){
                const Vec3 hinge=f.pos-wide*.5f;const float angle=s.open?PI*.48f:0;
                const Mat4 pose=Mat4::translation(hinge)*Mat4::rotationY(angle)*Mat4::translation(wide*.5f+Vec3(0,f.size.y*.5f,0));
                sceneShader.setMat4("uModel",pose*Mat4::scaling(f.size));sceneShader.set3f("uBaseColor",.18f,.21f,.20f);cubeMesh.draw();
                sceneShader.setMat4("uModel",pose*Mat4::translation(alongX?Vec3(f.size.x*.32f,0,-.09f):Vec3(-.09f,0,f.size.z*.32f))*Mat4::scaling(alongX?Vec3(.16f,.035f,.035f):Vec3(.035f,.035f,.16f)));sceneShader.set3f("uBaseColor",.5f,.5f,.45f);cubeMesh.draw();
            }else{
                // Clear glass uses a restrained additive reflection; ordinary
                // depth still occludes it, and the collision pane is destructible.
                glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);glDepthMask(GL_FALSE);
                sceneShader.set1f("uSpecular",.45f);sceneShader.set1f("uRoughness",.08f);
                box(f.pos+Vec3(0,f.size.y*.5f,0),f.size,{.015f,.023f,.027f});
                glDepthMask(GL_TRUE);glDisable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);sceneShader.set1f("uSpecular",.15f);sceneShader.set1f("uRoughness",.72f);
                for(float y:{.42f,1.55f})box(f.pos+Vec3(0,y,0),alongX?Vec3(f.size.x,.018f,.012f):Vec3(.012f,.018f,f.size.z),{.23f,.28f,.29f});
            }
        }else if(props[f.kind].indexCount){sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::translation(f.pos)*Mat4::rotationY(f.yaw));props[f.kind].draw();}
        if(f.kind==HD_LAMP||f.kind==HD_ALARM||f.kind==HD_GENERATOR){
            bool powered=s.on&&s.disabledUntil<=hunt.clock;
            if(s.lamp>=0&&s.lamp<(int)lamps.size())powered=length2(lamps[s.lamp].color)>0;
            sceneShader.set1f("uEmissive",powered?1.f:0);
            box(f.pos+Vec3(0,f.kind==HD_LAMP?2.35f:f.kind==HD_ALARM?1.25f:.88f,-(f.kind==HD_GENERATOR?.32f:.085f)),f.kind==HD_LAMP?Vec3(.28f,.13f,.018f):Vec3(.07f,.04f,.018f),powered?(f.kind==HD_ALARM?Vec3(.7f,.1f,.025f):Vec3(.3f,.65f,.68f)):Vec3(.03f,.025f,.02f));sceneShader.set1f("uEmissive",0);
        }
    }
    for(const auto& trap:hunt.traps)if(trap.armed&&length2(trap.pos-cameraPos())<60*60){
        if(hunt.hunter(gunshipLocalId())&&!lineOfSight(cameraPos(),trap.pos+Vec3(0,.15f,0)))continue;
        sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::translation(trap.pos));props[HD_PRESSURE].draw();sceneShader.set1f("uEmissive",.5f);box(trap.pos+Vec3(.19f,.16f,0),{.02f,.02f,.06f},trap.disabledUntil>hunt.clock?Vec3(.1f,.25f,.3f):Vec3(.45f,.07f,.025f));sceneShader.set1f("uEmissive",0);
    }
    for(const auto& owner:hunt.players)if(hunt.live(owner.id)&&owner.reconUntil>hunt.clock&&owner.empUntil<=hunt.clock){
        if(length2(owner.pos-cameraPos())>70*70||(hunt.hunter(gunshipLocalId())&&!huntCanObserve(gunshipLocalId(),owner.id)))continue;
        const float left=owner.reconUntil-hunt.clock,age=7.f-left,rise=smoothstepf(0,.7f,age);
        const Vec3 origin=owner.pos+Vec3(0,1,0);float hit=0;Vec3 normal;
        const float clearance=rayWorld(origin,{0,1,0},1.25f,hit,normal)?clampf(hit-.25f,.15f,1.f):1.f;
        const Vec3 hover=origin+Vec3(0,clearance,0);
        const auto* peer=net.findById(owner.id);const float yaw=owner.id==gunshipLocalId()?player.yaw:peer?peer->rYaw:0;
        const Vec3 hand=owner.pos+Vec3(-std::sin(yaw)*.38f,1.3f,-std::cos(yaw)*.38f);
        const Vec3 at=lerp(hand,hover,rise)+Vec3(0,.012f*rise*std::sin(gameTime*5+owner.id),0);
        const Mat4 pose=Mat4::translation(at)*Mat4::rotationY(yaw+age*.18f)*Mat4::rotationZ(std::sin(gameTime*3+owner.id)*.025f*rise);
        pvpDrawDroneModel(sceneShader,pose,age*(45+95*rise),clampf(left/.4f,0,1)*(.78f+.22f*std::sin(gameTime*12)));
    }
    if(hunt.phase==HUNT_EXTRACTION&&!hunt.hunter(gunshipLocalId())){
        const auto* me=hunt.find(gunshipLocalId());if(me&&me->admitted){sceneShader.set1f("uEmissive",.65f);for(int i=0;i<24;i++){const float a=i*2*PI/24;box(hunt.extractionPoint+Vec3(std::cos(a)*hunt.rules.extractionRadius,.035f,std::sin(a)*hunt.rules.extractionRadius),{.16f,.045f,.16f},{.12f,.72f,.46f});}sceneShader.set1f("uEmissive",0);}
    }
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::huntHud(){
    if(!huntOn()||state==ST_MENU)return;
    const float u=hudLayout((float)width,(float)height).ui,cx=width*.5f;
    const int id=gunshipLocalId();const auto* me=hunt.find(id);const bool hunter=hunt.hunter(id);
    const Vec4 orange(1,.42f,.18f,1),mint(.4f,.9f,.8f,1),white(.9f,.94f,.95f,1),muted(.55f,.64f,.67f,1);
    if(hunt.phase==HUNT_FINISHED){
        const auto l=pvpPostLayout(width,height);const float s=l.ui;const Vec4 accent=hunt.winner==1?orange:mint;
        const bool stage=huntResultActive();
        if(stage){hud.rect(l.x,l.y,l.w,104*s,{.007f,.015f,.025f,.64f});hud.rect(l.x,l.readyY-76*s,l.w,67*s,{.007f,.015f,.025f,.64f});}
        else{hud.rect(0,0,(float)width,(float)height,{.007f,.015f,.025f,.94f});hud.rect(l.x,l.y,l.w,l.h,{.026f,.044f,.061f,1});}
        hud.rect(l.x,l.y,l.w,3*s,accent);
        const bool participated=me&&me->admitted,won=participated&&hunt.winner==(hunter?1:0);
        const char* title=hunt.winner<0?"MATCH INTERRUPTED":participated?(won?"VICTORY":"DEFEAT"):hunt.winner==1?"HUNTER WINS":"SURVIVORS WIN";
        const Vec4 resultColor=hunt.winner<0?muted:participated&&!won?orange:accent;
        int mobile=0,downed=0,lost=0;std::string extractedBy;
        for(const auto& p:hunt.players)if(p.admitted&&!hunt.hunter(p.id)){
            if(!p.connected||p.status>=HUNT_ELIMINATED)lost++;else if(p.status==HUNT_DOWNED)downed++;else mobile++;
            if(p.extractions>0){const auto* person=pvpm.find(p.id);if(!extractedBy.empty())extractedBy+=", ";extractedBy+=person?person->name:"SURVIVOR";}
        }
        const std::string heading=std::string("HUNT COMPLETE / ")+huntScenarioName(mapIndex);
        hud.text(fontSmall,l.x+20*s,l.y+17*s,.34f*s,muted,heading);
        hud.text(fontSmall,l.x+20*s,l.y+39*s,.84f*s,resultColor,title);
        std::string detail=huntOutcomeName(hunt.outcome);
        if(!extractedBy.empty())detail+=" / EXTRACTED BY "+extractedBy;
        else detail+=" / "+std::to_string(mobile)+" SURVIVING / "+std::to_string(downed)+" DOWNED / "+std::to_string(lost)+" LOST";
        hud.text(fontSmall,l.x+20*s,l.y+81*s,hudFit(.34f*s,fontSmall.measure(detail,.34f*s),l.w-40*s),muted,detail);
        char row[240];if(me){
            if(hunter)snprintf(row,sizeof row,"YOUR ROUND / HUNTER / %d ELIMINATIONS / DAMAGE %.0f DEALT / %.0f RECEIVED",me->eliminations,me->damageDealt,me->damageReceived);
            else snprintf(row,sizeof row,"YOUR ROUND / %s / SURVIVED %.0fs / UNDETECTED %.0fs / DAMAGE %.0f DEALT / %.0f RECEIVED",huntClassName(me->klass),me->survival,me->undetected,me->damageDealt,me->damageReceived);
            hud.text(fontSmall,l.x+20*s,stage?l.readyY-64*s:l.y+108*s,hudFit(.37f*s,fontSmall.measure(row,.37f*s),l.w-40*s),white,row);
        }
        if(!stage){
        const float cols[]={20,385,650,870};const char* heads[]={"PLAYER","ROLE","ROUND STATUS","REVIVES USED"};for(int i=0;i<4;i++)hud.text(fontSmall,l.x+cols[i]*s,l.tableY-20*s,.31f*s,muted,heads[i]);
        int index=0;for(const auto& p:hunt.players)if(p.admitted&&index<8){const auto* name=pvpm.find(p.id);const float y=l.tableY+index++*l.row;const bool self=p.id==id;hud.rect(l.x+20*s,y-2*s,l.w-40*s,l.row-1*s,self?Vec4(.65f,.85f,1,.09f):Vec4(1,1,1,.025f));
            hud.text(fontSmall,l.x+28*s,y+2*s,.37f*s,self?white:muted,(name?name->name:"PLAYER")+(self?" (YOU)":""));
            hud.text(fontSmall,l.x+385*s,y+2*s,.36f*s,hunt.hunter(p.id)?orange:mint,hunt.hunter(p.id)?"HUNTER":huntClassName(p.klass));
            hud.text(fontSmall,l.x+650*s,y+2*s,.36f*s,white,p.extractions>0?"EXTRACTED":!p.connected?"DISCONNECTED":p.status==HUNT_ALIVE?"SURVIVED":p.status==HUNT_DOWNED?"DOWNED":"ELIMINATED");
            hud.text(fontSmall,l.x+870*s,y+2*s,.36f*s,white,hunt.hunter(p.id)?"--":std::to_string(p.revivesUsed)+" / 1");
        }
        }
        if(me){
            if(hunter&&me->scanAttempts>0)snprintf(row,sizeof row,"DETECTION ACCURACY / %.0f%% / %d OF %d SCANS FOUND MOVEMENT / %d TARGET CONTACTS",100.f*me->scanSuccesses/me->scanAttempts,me->scanSuccesses,me->scanAttempts,me->recon);
            else if(hunter)snprintf(row,sizeof row,"DETECTION ACCURACY / NO SCANS USED / %d TARGET CONTACTS",me->recon);
            else snprintf(row,sizeof row,"YOUR CONTRIBUTION / %d REVIVES / %d ELIMINATIONS / %d TRAPS / %d RECON / %d EXTRACTIONS",me->revives,me->eliminations,me->traps,me->recon,me->extractions);
            hud.text(fontSmall,l.x+20*s,stage?l.readyY-38*s:l.y+360*s,hudFit(.31f*s,fontSmall.measure(row,.31f*s),l.w-40*s),mint,row);
        }
        return;
    }
    char text[180];int seconds=(int)std::ceil(hunt.phaseLeft);snprintf(text,sizeof text,"%s  /  %02d:%02d",huntPhaseName(hunt.phase),seconds/60,seconds%60);
    hud.rect(cx-202*u,21*u,404*u,49*u,{.025f,.035f,.04f,.93f});hud.rect(cx-202*u,21*u,3*u,49*u,hunter?orange:mint);
    hud.centered(fontSmall,cx,27*u,.48f*u,hunter?orange:mint,text);
    hud.centered(fontSmall,cx,49*u,.29f*u,muted,huntScenarioName(mapIndex));
    if(!me)return;
    hud.rect(24*u,24*u,238*u,50*u,{.025f,.035f,.04f,.92f});
    hud.text(fontSmall,36*u,30*u,.50f*u,hunter?orange:mint,hunter?"THE HUNTER":me->admitted?"SURVIVOR":"SPECTATOR");
    hud.text(fontSmall,36*u,53*u,.30f*u,white,hunter?"HEAVY ARMOR / NO REINFORCEMENTS":huntClassName(me->klass));
    if(hunt.phase==HUNT_PREPARATION&&hunt.started&&me->admitted&&hunt.clock<4.8f){
        const float alpha=clampf(hunt.clock/.35f,0,1)*clampf((4.8f-hunt.clock)/.7f,0,1),y=height*.32f;
        hud.rect(cx-280*u,y-12*u,560*u,81*u,{.01f,.025f,.035f,.85f*alpha});
        Vec4 color=hunter?orange:mint;color.w=alpha;hud.centered(fontSmall,cx,y,.66f*u,color,hunter?"YOU ARE THE HUNTER":"YOU ARE BEING HUNTED");
        hud.centered(fontSmall,cx,y+35*u,.30f*u,{.85f,.91f,.94f,alpha},hunter?"ARMOR / LIMITED TRACKING / ELIMINATE ALL SURVIVORS":"WORK TOGETHER / ONE REVIVE / KILL THE HUNTER OR EXTRACT");
    }
    float y=91*u;
    if(!hunter){
        for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted){const auto* q=pvpm.find(p.id);const char* status=p.status==HUNT_ALIVE?"ALIVE":p.status==HUNT_DOWNED?"DOWNED":p.status==HUNT_ELIMINATED?"LOST":"WATCHING";
            snprintf(text,sizeof text,"%-13.13s %s",q?q->name.c_str():"SURVIVOR",status);hud.text(fontSmall,30*u,y,.31f*u,p.status==HUNT_DOWNED?orange:p.status==HUNT_ALIVE?white:muted,text);y+=19*u;}
    }else{
        int active=0,down=0;for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted){if(p.status==HUNT_ALIVE)active++;if(p.status==HUNT_DOWNED)down++;}
        snprintf(text,sizeof text,"%d MOBILE  /  %d DOWNED",active,down);hud.text(fontSmall,30*u,y,.33f*u,white,text);y+=25*u;
        hud.text(fontSmall,30*u,y,.29f*u,muted,"EVIDENCE / APPROXIMATE ONLY");y+=20*u;
    }
    // Contacts are already recipient-authorized server observations, never the
    // live roster. Bearing and a broad uncertainty area remain intentionally vague.
    int contactCount=0;for(const auto& c:hunt.contacts)if(c.until>hunt.clock&&contactCount++<4){Vec3 d=c.pos-player.pos;snprintf(text,sizeof text,"%s  ~%dm  /  +/- %dm  %.0fs",bearing(d),(int)(length(d)/5)*5,(int)c.radius,c.until-hunt.clock);hud.text(fontSmall,30*u,y,.31f*u,orange,text);y+=20*u;}
    if(hunt.phase==HUNT_PREPARATION){hud.centered(fontSmall,cx,88*u,.36f*u,white,hunter?"CONTAINMENT LOCKED / STUDY YOUR SYSTEMS":"SCAVENGE / F1-F6 SELECT CLASS / ONE REVIVE");}
    if(hunt.phase==HUNT_PREPARATION&&!hunter)hud.centered(fontSmall,cx,109*u,.27f*u,muted,me->classLocked?"CLASS LOCKED FOR THIS ROUND":"F1 SCOUT  F2 ENGINEER  F3 MEDIC  F4 TECHNICIAN  F5 ASSAULT  F6 RECON");
    if(hunt.phase==HUNT_EXTRACTION){
        Vec3 d=hunt.extractionPoint-player.pos;
        snprintf(text,sizeof text,hunter?"INTERCEPT / %s SECTOR / APPROXIMATE":"EXTRACTION / %s / %dm",bearing(d),(int)length(d));
        hud.centered(fontSmall,cx,87*u,.39f*u,hunter?orange:mint,text);
        if(!hunter&&me->extractProgress>0){hud.rect(cx-130*u,112*u,260*u,8*u,{.05f,.08f,.08f,.9f});hud.rect(cx-130*u,112*u,260*u*clampf(me->extractProgress,0,1),8*u,mint);hud.centered(fontSmall,cx,126*u,.33f*u,white,"HOLD THE EXTRACTION ZONE");}
    }
    if(hunt.phase==HUNT_FINISHED){hud.rect(cx-260*u,height*.35f,520*u,80*u,{.025f,.035f,.04f,.94f});hud.centered(fontSmall,cx,height*.35f+17*u,.65f*u,hunt.winner==1?orange:mint,huntOutcomeName(hunt.outcome));}
    const float abilityY=height-186*u;
    if(hunter){
        struct Ability{const char* key;const char* label;float ready;};Ability abilities[]={{"T","THERMAL",hunt.thermalReady},{"Q","MOTION",hunt.scannerReady},{"Z","EMP",hunt.empReady},{"X","SHOCK",hunt.shockReady},{"C","OVERDRIVE",hunt.overdriveReady}};
        for(int i=0;i<5;i++){const float x= cx-265*u+i*106*u,cd=std::max(0.f,abilities[i].ready-hunt.clock);hud.rect(x,abilityY,100*u,48*u,{.025f,.035f,.04f,.9f});snprintf(text,sizeof text,"%s  %s",abilities[i].key,abilities[i].label);hud.centered(fontSmall,x+50*u,abilityY+6*u,.27f*u,muted,text);snprintf(text,sizeof text,cd>0?"%.0fs":"READY",cd);hud.centered(fontSmall,x+50*u,abilityY+25*u,.35f*u,cd>0?muted:orange,text);}
        if(huntThermalActive()){snprintf(text,sizeof text,"THERMAL / %.1fs / %.0fm / LINE OF SIGHT",hunt.thermalUntil-hunt.clock,hunt.rules.thermalRadius);hud.centered(fontSmall,cx,height-202*u,.32f*u,orange,text);}
    }else{
        static const char* ability[]={"FOCUS","PLACE TRAP","HEAL","JAMMER","EXTENDED AMMUNITION","RECON DRONE"};
        std::string control;
        if(me->klass==HUNT_ASSAULT)control=ability[me->klass];
        else {const bool medic=me->klass==HUNT_MEDIC;control=std::string(medic?"H ":"Q ")+ability[me->klass]+" / "+std::to_string(medic?me->healCharges:me->abilityCharges);if(me->classReady>hunt.clock)control+=" / "+std::to_string((int)std::ceil(me->classReady-hunt.clock))+"s";}
        control+="     F HOLD REVIVE     E INTERACT";
        hud.rect(cx-325*u,height-150*u,650*u,29*u,{.025f,.035f,.04f,.88f});
        const float scale=hudFit(.36f*u,fontSmall.measure(control,.36f*u),630*u);
        hud.centered(fontSmall,cx,height-143*u,scale,white,control);
    }
    if(me->status==HUNT_DOWNED){snprintf(text,sizeof text,"DOWNED / %.1fs / CRAWL TO COVER",me->bleed);hud.rect(cx-220*u,height*.68f,440*u,40*u,{.16f,.025f,.015f,.93f});hud.centered(fontSmall,cx,height*.68f+10*u,.42f*u,orange,text);if(me->reviveProgress>0){hud.rect(cx-180*u,height*.68f+48*u,360*u,7*u,{.07f,.1f,.1f,.9f});hud.rect(cx-180*u,height*.68f+48*u,360*u*me->reviveProgress,7*u,mint);}}
    if(me->holdTarget>0)if(const auto* target=hunt.find(me->holdTarget))if(target->status==HUNT_DOWNED&&target->reviveProgress>0){hud.centered(fontSmall,cx,height*.66f,.37f*u,mint,"HOLD F / REVIVING TEAMMATE");hud.rect(cx-150*u,height*.66f+26*u,300*u,7*u,{.07f,.1f,.1f,.9f});hud.rect(cx-150*u,height*.66f+26*u,300*u*clampf(target->reviveProgress,0,1),7*u,mint);}
    if(me->disorientedUntil>hunt.clock){hud.rect(0,0,(float)width,14*u,{.5f,.17f,.03f,.65f});hud.centered(fontSmall,cx,height*.3f,.45f*u,orange,"SHOCKWAVE / DISORIENTED");}
    if(me->empUntil>hunt.clock)hud.centered(fontSmall,cx,height*.33f,.34f*u,orange,"EMP / ELECTRONICS DISABLED");
    const auto& feedback=huntWorld.audio;
    if(me->status==HUNT_ALIVE&&feedback.feedback>=0&&feedback.feedbackUntil>hunt.clock){
        static const char* labels[]={"THERMAL ONLINE","MOTION SCAN SENT","EMP DISCHARGED","SHOCKWAVE DISCHARGED","OVERDRIVE ONLINE","EQUIPMENT DEPLOYED","TREATMENT APPLIED","SYSTEMS DISRUPTED","EFFECT ENDED"};
        const int cue=feedback.feedback;const float alpha=clampf((feedback.feedbackUntil-hunt.clock)*2,0,1);
        std::string message=labels[std::min(HA_COUNT-1,cue)];
        if(cue==HA_EMP||cue==HA_SHOCK){snprintf(text,sizeof text," / %.0fm RADIUS",cue==HA_EMP?hunt.rules.empRadius:hunt.rules.shockRadius);message+=text;
            const float progress=clampf(1-(feedback.feedbackUntil-hunt.clock)/1.8f,0,1),radius=(45+100*progress)*u;
            for(int i=0;i<32;i++){float a=i*2*PI/32,b=(i+.65f)*2*PI/32;hud.line(cx+std::cos(a)*radius,height*.43f+std::sin(a)*radius,cx+std::cos(b)*radius,height*.43f+std::sin(b)*radius,1.5f*u,{.65f,.82f,1,.3f*alpha*(1-progress)});}}
        hud.centered(fontSmall,cx,height*.55f,.32f*u,{.72f,.89f,1,alpha},message);
    }
    const auto& fs=huntFixtures(mapIndex);for(size_t i=0;i<fs.size()&&i<huntWorld.items.size();i++){const auto& f=fs[i];const auto& s=huntWorld.items[i];if(s.used||s.broken||length(f.pos-player.pos)>2.65f||f.kind==HD_LAMP)continue;Vec3 delta=f.pos+Vec3(0,f.size.y*.5f,0)-cameraPos();if(dot(normalize(delta),cameraForward(false))<.5f)continue;snprintf(text,sizeof text,"%s / %s",f.kind==HD_GLASS||f.kind==HD_POWDER?"SHOOT":"E",f.label);hud.centered(fontSmall,cx,height*.61f,.34f*u,white,text);break;}
}
