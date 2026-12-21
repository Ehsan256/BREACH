#include "game.h"
#include "hud_layout.h"
#include "pvp_drone_model.h"
#include "hunt_props.h"
#include <cmath>
#include <cstdio>

namespace {
const char* bearing(Vec3 d){float a=std::atan2(d.x,-d.z);int i=((int)std::floor((a+PI/8)/(PI/4))+8)%8;static const char* n[]={"N","NE","E","SE","S","SW","W","NW"};return n[i];}

}
bool Game::huntThermalActive()const{
    return false;
}
float Game::huntHeat(int id,const Vec3& pos)const{
    (void)id;(void)pos;return 0;
}
void Game::huntWorldDraw(){
    if(!huntOn())return;const auto& fs=huntFixtures(mapIndex);if(huntWorld.items.size()!=fs.size())return;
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
        }else if(huntFixtureMesh(f.kind).indexCount){sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::translation(f.pos)*Mat4::rotationY(f.yaw));huntFixtureMesh(f.kind).draw();}
        if(f.kind==HD_LAMP||f.kind==HD_ALARM||f.kind==HD_GENERATOR){
            bool powered=s.on&&s.disabledUntil<=hunt.clock;
            if(s.lamp>=0&&s.lamp<(int)lamps.size())powered=length2(lamps[s.lamp].color)>0;
            if(f.kind==HD_GENERATOR)huntDrawGeneratorLight(sceneShader,Mat4::translation(f.pos)*Mat4::rotationY(f.yaw),powered);
            else {sceneShader.set1f("uEmissive",powered?1.f:0);
                box(f.pos+Vec3(0,f.kind==HD_LAMP?2.35f:1.25f,-.085f),f.kind==HD_LAMP?Vec3(.28f,.13f,.018f):Vec3(.07f,.04f,.018f),powered?(f.kind==HD_ALARM?Vec3(.7f,.1f,.025f):Vec3(.3f,.65f,.68f)):Vec3(.03f,.025f,.02f));sceneShader.set1f("uEmissive",0);}
        }
    }
    for(const auto& trap:hunt.traps)if(trap.armed&&length2(trap.pos-cameraPos())<60*60){
        if(hunt.hunter(gunshipLocalId())&&!lineOfSight(cameraPos(),trap.pos+Vec3(0,.15f,0)))continue;
        sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::translation(trap.pos));huntFixtureMesh(HD_PRESSURE).draw();sceneShader.set1f("uEmissive",.5f);box(trap.pos+Vec3(.19f,.16f,0),{.02f,.02f,.06f},trap.disabledUntil>hunt.clock?Vec3(.1f,.25f,.3f):Vec3(.45f,.07f,.025f));sceneShader.set1f("uEmissive",0);
    }
    for(const auto& owner:hunt.players)if(hunt.live(owner.id)&&owner.reconUntil>hunt.clock&&owner.empUntil<=hunt.clock){
        if(huntPlayerDisguised(hunt,owner.id))continue;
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
    if(!hunt.propPanic&&hunt.phase==HUNT_EXTRACTION&&!hunt.hunter(gunshipLocalId())){
        const auto* me=hunt.find(gunshipLocalId());if(me&&me->admitted){sceneShader.set1f("uEmissive",.65f);for(int i=0;i<24;i++){const float a=i*2*PI/24;box(hunt.extractionPoint+Vec3(std::cos(a)*hunt.rules.extractionRadius,.035f,std::sin(a)*hunt.rules.extractionRadius),{.16f,.045f,.16f},{.12f,.72f,.46f});}sceneShader.set1f("uEmissive",0);}
    }
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::huntHud(){
    if(!huntOn()||state==ST_MENU)return;
    const float u=hudLayout((float)width,(float)height).ui,cx=width*.5f;
    const int id=gunshipLocalId();const auto* me=hunt.find(id);const bool hunter=hunt.hunter(id);const bool prop=hunt.propPanic;
    const int scanPool=std::max(huntScanPool(hunt),hunt.scanCharges);   // Prop pool is 2+props/2, never the Hunt 6
    const Vec4 orange(1,.42f,.18f,1),mint(.4f,.9f,.8f,1),white(.9f,.94f,.95f,1),muted(.55f,.64f,.67f,1);
    if(hunt.phase==HUNT_FINISHED){
        const auto l=pvpPostLayout(width,height);const float s=l.ui;const Vec4 accent=hunt.winner==1?orange:mint;
        const bool stage=huntResultActive();
        if(stage){hud.rect(l.x,l.y,l.w,104*s,{.007f,.015f,.025f,.64f});hud.rect(l.x,l.readyY-76*s,l.w,67*s,{.007f,.015f,.025f,.64f});}
        else{hud.rect(0,0,(float)width,(float)height,{.007f,.015f,.025f,.94f});hud.rect(l.x,l.y,l.w,l.h,{.026f,.044f,.061f,1});}
        hud.rect(l.x,l.y,l.w,3*s,accent);
        const bool participated=me&&me->admitted,won=participated&&hunt.winner==(hunter?1:0);
        const char* title=hunt.winner<0?"MATCH INTERRUPTED":participated?(won?"VICTORY":"DEFEAT"):prop?(hunt.winner==1?"HUNTERS WIN":"PROPS WIN"):hunt.winner==1?"HUNTER WINS":"SURVIVORS WIN";
        const Vec4 resultColor=hunt.winner<0?muted:participated&&!won?orange:accent;
        int mobile=0,downed=0,lost=0;std::string extractedBy;
        for(const auto& p:hunt.players)if(p.admitted&&!hunt.hunter(p.id)){
            if(!p.connected||p.status>=HUNT_ELIMINATED)lost++;else if(p.status==HUNT_DOWNED)downed++;else mobile++;
            if(p.extractions>0){const auto* person=pvpm.find(p.id);if(!extractedBy.empty())extractedBy+=", ";extractedBy+=person?person->name:"SURVIVOR";}
        }
        const std::string heading=std::string(prop?"PROP PANIC COMPLETE / ":"HUNT COMPLETE / ")+huntScenarioName(mapIndex);
        hud.text(fontSmall,l.x+20*s,l.y+17*s,.34f*s,muted,heading);
        hud.text(fontSmall,l.x+20*s,l.y+39*s,.84f*s,resultColor,title);
        std::string detail=huntOutcomeName(hunt.outcome);
        if(!extractedBy.empty())detail+=" / EXTRACTED BY "+extractedBy;
        else if(prop)detail+=" / "+std::to_string(mobile)+" PROPS SURVIVING / "+std::to_string(lost)+" FOUND";
        else detail+=" / "+std::to_string(mobile)+" SURVIVING / "+std::to_string(downed)+" DOWNED / "+std::to_string(lost)+" LOST";
        hud.text(fontSmall,l.x+20*s,l.y+81*s,hudFit(.34f*s,fontSmall.measure(detail,.34f*s),l.w-40*s),muted,detail);
        char row[240];if(me){
            if(hunter)snprintf(row,sizeof row,"YOUR ROUND / HUNTER / %d ELIMINATIONS / DAMAGE %.0f DEALT / %.0f RECEIVED",me->eliminations,me->damageDealt,me->damageReceived);
            else if(prop)snprintf(row,sizeof row,"YOUR ROUND / PROP / SURVIVED %.0fs / UNDETECTED %.0fs",me->survival,me->undetected);
            else snprintf(row,sizeof row,"YOUR ROUND / %s / SURVIVED %.0fs / UNDETECTED %.0fs / DAMAGE %.0f DEALT / %.0f RECEIVED",huntClassName(me->klass),me->survival,me->undetected,me->damageDealt,me->damageReceived);
            hud.text(fontSmall,l.x+20*s,stage?l.readyY-64*s:l.y+108*s,hudFit(.37f*s,fontSmall.measure(row,.37f*s),l.w-40*s),white,row);
        }
        if(!stage){
        const float cols[]={20,385,650,870};const char* heads[]={"PLAYER","ROLE","ROUND STATUS",prop?"":"REVIVES USED"};for(int i=0;i<4;i++)hud.text(fontSmall,l.x+cols[i]*s,l.tableY-20*s,.31f*s,muted,heads[i]);
        int index=0;for(const auto& p:hunt.players)if(p.admitted&&index<8){const auto* name=pvpm.find(p.id);const float y=l.tableY+index++*l.row;const bool self=p.id==id;hud.rect(l.x+20*s,y-2*s,l.w-40*s,l.row-1*s,self?Vec4(.65f,.85f,1,.09f):Vec4(1,1,1,.025f));
            hud.text(fontSmall,l.x+28*s,y+2*s,.37f*s,self?white:muted,(name?name->name:"PLAYER")+(self?" (YOU)":""));
            hud.text(fontSmall,l.x+385*s,y+2*s,.36f*s,hunt.hunter(p.id)?orange:mint,hunt.hunter(p.id)?"HUNTER":prop?"PROP":huntClassName(p.klass));
            hud.text(fontSmall,l.x+650*s,y+2*s,.36f*s,white,p.extractions>0?"EXTRACTED":!p.connected?"DISCONNECTED":p.status==HUNT_ALIVE?"SURVIVED":p.status==HUNT_DOWNED?"DOWNED":"ELIMINATED");
            if(!prop)hud.text(fontSmall,l.x+870*s,y+2*s,.36f*s,white,hunt.hunter(p.id)?"--":std::to_string(p.revivesUsed)+" / 1");
        }
        }
        if(me){
            if(hunter&&me->scanAttempts>0)snprintf(row,sizeof row,"DETECTION ACCURACY / %.0f%% / %d OF %d SCANS FOUND %s / %d TARGET CONTACTS",100.f*me->scanSuccesses/me->scanAttempts,me->scanSuccesses,me->scanAttempts,prop?"PROPS":"SURVIVORS",me->recon);
            else if(hunter)snprintf(row,sizeof row,"DETECTION ACCURACY / NO SCANS USED / %d TARGET CONTACTS",me->recon);
            else if(prop)snprintf(row,sizeof row,"YOUR CONTRIBUTION / SURVIVED %.0fs / UNDETECTED %.0fs",me->survival,me->undetected);
            else snprintf(row,sizeof row,"YOUR CONTRIBUTION / %d REVIVES / %d ELIMINATIONS / %d TRAPS / %d RECON / %d EXTRACTIONS",me->revives,me->eliminations,me->traps,me->recon,me->extractions);
            hud.text(fontSmall,l.x+20*s,stage?l.readyY-38*s:l.y+121*s,hudFit(.31f*s,fontSmall.measure(row,.31f*s),l.w-40*s),mint,row);
        }
        return;
    }
    char text[180];int seconds=(int)std::ceil(hunt.phaseLeft);snprintf(text,sizeof text,"%02d:%02d",seconds/60,seconds%60);
    ModeHud m;
    {
        int mobile=0,down=0;for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted){if(p.status==HUNT_ALIVE)mobile++;if(p.status==HUNT_DOWNED)down++;}
        m.score.show=true;m.score.clock=text;
        m.score.caption=prop?(hunt.phase==HUNT_PREPARATION?"HIDE":hunt.phase==HUNT_FINISHED?"ROUND COMPLETE":"THE HUNT"):huntPhaseName(hunt.phase);
        m.score.captionColor=hunter?orange:mint;
        if(prop){int found=0;for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted&&p.status>=HUNT_ELIMINATED)found++;
            m.score.left={"PROPS LEFT",std::to_string(mobile),mint};m.score.right={"FOUND",std::to_string(found),orange};}
        else{m.score.left={"SURVIVORS",std::to_string(mobile),mint};m.score.right={"DOWNED",std::to_string(down),orange};}
    }
    if(!me){drawModeHud(m,sceneFrame.vp);return;}
    hud.rect(24*u,24*u,238*u,50*u,uitheme::alpha(uitheme::PANEL,uitheme::HUD_PANEL_ALPHA));
    hud.text(fontSmall,36*u,30*u,.50f*u,hunter?orange:mint,hunter?(prop?"HUNTER":"THE HUNTER"):me->admitted?(prop?"PROP":"SURVIVOR"):"SPECTATOR");
    hud.text(fontSmall,36*u,53*u,.30f*u,white,prop?(hunter?"WRONG SHOTS COST HP":huntPlayerDisguised(hunt,id)?huntPropName(me->prop):"UNDISGUISED"):hunter?"HEAVY ARMOR / NO REINFORCEMENTS":huntClassName(me->klass));
    if(hunt.phase==HUNT_PREPARATION&&hunt.started&&me->admitted&&hunt.clock<4.8f){
        const float alpha=clampf(hunt.clock/.35f,0,1)*clampf((4.8f-hunt.clock)/.7f,0,1);
        m.banner=prop?hudw::Banner{hunter?"YOU ARE THE HUNTER":"YOU ARE A PROP",
            hunter?"FIND EVERY PROP / WRONG SHOTS COST HP":"X DISGUISE / AIM AT AN OBJECT + X TO COPY IT / SURVIVE THE CLOCK","",hunter?orange:mint,alpha,height*.30f}
        :hudw::Banner{hunter?"YOU ARE THE HUNTER":"YOU ARE BEING HUNTED",hunter?"SIX AREA SCANS / WATCH FOR MOVING OBJECTS":"X DISGUISE / KILL THE HUNTER OR EXTRACT","",hunter?orange:mint,alpha,height*.30f};
    }
    float y=91*u;
    if(!hunter){
        for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted){const auto* q=pvpm.find(p.id);const char* status=p.status==HUNT_ALIVE?"ALIVE":p.status==HUNT_DOWNED?"DOWNED":p.status==HUNT_ELIMINATED?"LOST":"WATCHING";
            snprintf(text,sizeof text,"%-13.13s %s",q?q->name.c_str():"SURVIVOR",status);hud.text(fontSmall,30*u,y,.31f*u,p.status==HUNT_DOWNED?orange:p.status==HUNT_ALIVE?white:muted,text);y+=19*u;}
    }else{
        int active=0,down=0;for(const auto& p:hunt.players)if(!hunt.hunter(p.id)&&p.admitted){if(p.status==HUNT_ALIVE)active++;if(p.status==HUNT_DOWNED)down++;}
        if(prop)snprintf(text,sizeof text,"%d PROPS LEFT",active);else snprintf(text,sizeof text,"%d MOBILE  /  %d DOWNED",active,down);hud.text(fontSmall,30*u,y,.33f*u,white,text);y+=25*u;
        // This north-up map consumes only authorized, quantized scan areas.
        // Its cells remain frozen after E; never project the live player roster.
        const float x=24*u,top=y,side=238*u,mx=x+12*u,my=top+31*u,ms=side-24*u;
        hud.rect(x,top,side,side+49*u,{.018f,.031f,.035f,.93f});
        hud.text(fontSmall,x+12*u,top+9*u,.30f*u,muted,"AREA SCANNER");
        hud.text(fontSmall,x+side-23*u,top+9*u,.30f*u,white,"N");
        hud.rect(mx,my,ms,ms,{.055f,.08f,.08f,.9f});
        // Cover the full playable extent: survivors may hide beyond the
        // authored fixture/spawn cluster, especially in Blackwater.
        const Vec3 low(bounds.minX,0,bounds.minZ),high(bounds.maxX,0,bounds.maxZ);
        const float span=std::max(48.f,std::max(high.x-low.x,high.z-low.z));
        const float ox=(low.x+high.x-span)*.5f,oz=(low.z+high.z-span)*.5f;
        auto point=[&](float wx,float wz){return Vec2(mx+(wx-ox)*ms/span,my+(wz-oz)*ms/span);};
        auto clippedBox=[&](Vec2 a,Vec2 b,const Vec4& color){
            a.x=clampf(a.x,mx,mx+ms);a.y=clampf(a.y,my,my+ms);
            b.x=clampf(b.x,mx,mx+ms);b.y=clampf(b.y,my,my+ms);
            if(b.x>a.x&&b.y>a.y)hud.rect(a.x,a.y,b.x-a.x,b.y-a.y,color);
        };
        for(const auto& wall:colliders){
            const Vec3 size=wall.size();if(size.y<1.6f||size.x*size.z<.8f)continue;
            clippedBox(point(wall.mn.x,wall.mn.z),point(wall.mx.x,wall.mx.z),{.38f,.48f,.46f,.19f});
        }
        for(float wx=std::ceil(ox/HUNT_SCAN_CELL)*HUNT_SCAN_CELL;wx<ox+span;wx+=HUNT_SCAN_CELL){const float px=point(wx,oz).x;hud.line(px,my,px,my+ms,u,{.4f,.6f,.55f,.16f});}
        for(float wz=std::ceil(oz/HUNT_SCAN_CELL)*HUNT_SCAN_CELL;wz<oz+span;wz+=HUNT_SCAN_CELL){const float py=point(ox,wz).y;hud.line(mx,py,mx+ms,py,u,{.4f,.6f,.55f,.16f});}
        std::vector<Vec2> drawn;
        for(const auto& contact:hunt.contacts){
            if(contact.until<=hunt.clock||contact.kind!=HUNT_NOISE_SCAN+1)continue;
            bool duplicate=false;for(const auto& cell:drawn)if(cell.x==contact.pos.x&&cell.y==contact.pos.z){duplicate=true;break;}
            if(duplicate)continue;drawn.push_back({contact.pos.x,contact.pos.z});
            const float half=HUNT_SCAN_CELL*.5f,fade=clampf((contact.until-hunt.clock)/.65f,0,1);
            Vec2 a=point(contact.pos.x-half,contact.pos.z-half),b=point(contact.pos.x+half,contact.pos.z+half);
            a.x=clampf(a.x,mx,mx+ms);a.y=clampf(a.y,my,my+ms);b.x=clampf(b.x,mx,mx+ms);b.y=clampf(b.y,my,my+ms);
            if(b.x<=a.x||b.y<=a.y)continue;
            clippedBox(a,b,{1,.36f,.14f,.26f*fade});
            const Vec4 edge(1,.47f,.2f,.8f*fade);
            hud.line(a.x,a.y,b.x,a.y,1.5f*u,edge);hud.line(a.x,b.y,b.x,b.y,1.5f*u,edge);
            hud.line(a.x,a.y,a.x,b.y,1.5f*u,edge);hud.line(b.x,a.y,b.x,b.y,1.5f*u,edge);
        }
        Vec2 self=point(player.pos.x,player.pos.z);self.x=clampf(self.x,mx+6*u,mx+ms-6*u);self.y=clampf(self.y,my+6*u,my+ms-6*u);
        const float fx=-std::sin(player.yaw),fz=-std::cos(player.yaw),rx=std::cos(player.yaw),rz=-std::sin(player.yaw);
        hud.line(self.x+fx*6*u,self.y+fz*6*u,self.x-fx*4*u+rx*3*u,self.y-fz*4*u+rz*3*u,2*u,white);
        hud.line(self.x+fx*6*u,self.y+fz*6*u,self.x-fx*4*u-rx*3*u,self.y-fz*4*u-rz*3*u,2*u,white);
        if(hunt.scanUntil>hunt.clock)snprintf(text,sizeof text,"SNAPSHOT %.1fs / 24m AREAS",hunt.scanUntil-hunt.clock);
        else snprintf(text,sizeof text,"E SCAN / %d OF %d REMAINING",hunt.scanCharges,scanPool);
        hud.text(fontSmall,x+12*u,my+ms+10*u,.29f*u,hunt.scanUntil>hunt.clock?orange:muted,text);
        hud.text(fontSmall,x+12*u,my+ms+28*u,.26f*u,muted,"SEARCH THE AREA / NOT LIVE TRACKING");
    }
    // Survivor recon keeps its existing authorized observations. Hunter scans
    // intentionally have no world marker, bearing, target name or distance readout.
    if(!hunter){int contactCount=0;for(const auto& c:hunt.contacts)if(c.until>hunt.clock&&contactCount++<4){Vec3 d=c.pos-player.pos;snprintf(text,sizeof text,"%s  ~%dm  /  +/- %dm  %.0fs",bearing(d),(int)(length(d)/5)*5,(int)c.radius,c.until-hunt.clock);hud.text(fontSmall,30*u,y,.31f*u,orange,text);y+=20*u;}}
    if(hunt.phase==HUNT_PREPARATION){
        if(prop)m.objective={hunter?"PROPS ARE HIDING / YOU ARE RELEASED SOON":"HIDE / CHANGES ARE FREE WHILE HIDING",
            hunter?"":huntPlayerDisguised(hunt,id)?"HOLD RMB + MOUSE TO ROTATE / AIM AT AN OBJECT + X TO COPY IT":"AIM AT AN OBJECT + X TO COPY IT / X ALONE ROLLS RANDOM",hunter?orange:mint};
        else m.objective={hunter?"CONTAINMENT LOCKED / SIX AREA SCANS":"SCAVENGE / F1-F6 SELECT CLASS / ONE REVIVE",
            hunter?"":huntPlayerDisguised(hunt,id)?"X RETURN TO HUMAN BEFORE CHANGING CLASS":me->classLocked?"CLASS LOCKED FOR THIS ROUND":"F1 SCOUT  F2 ENGINEER  F3 MEDIC  F4 TECHNICIAN  F5 ASSAULT  F6 RECON",hunter?orange:mint};
    }
    if(!prop&&hunt.phase==HUNT_EXTRACTION){
        Vec3 d=hunt.extractionPoint-player.pos;
        snprintf(text,sizeof text,hunter?"INTERCEPT / %s SECTOR / APPROXIMATE":"EXTRACTION / %s / %dm",bearing(d),(int)length(d));
        m.objective={text,!hunter&&me->extractProgress>0?"HOLD THE EXTRACTION ZONE":"",hunter?orange:mint,!hunter&&me->extractProgress>0?me->extractProgress:-1};
        // Survivors get the exact beacon; the Hunter only ever receives the sector.
        if(!hunter&&me->admitted){hudw::Waypoint w;w.pos=hunt.extractionPoint+Vec3(0,2,0);w.label="EXTRACTION";w.color=mint;w.icon=ICON_EXTRACT;m.waypoints.push_back(w);}
    }
    const float abilityY=height-186*u;
    if(hunter){
        hud.rect(cx-162*u,abilityY,324*u,49*u,{.025f,.035f,.04f,.92f});
        hud.centered(fontSmall,cx,abilityY+7*u,.34f*u,hunt.scanCharges>0?orange:muted,"E  AREA SCAN");
        if(hunt.scanUntil>hunt.clock)snprintf(text,sizeof text,"SNAPSHOT %.1fs / %d CHARGES LEFT",hunt.scanUntil-hunt.clock,hunt.scanCharges);
        else snprintf(text,sizeof text,"%d / %d CHARGES / 6 SECOND SNAPSHOT",hunt.scanCharges,scanPool);
        hud.centered(fontSmall,cx,abilityY+28*u,.29f*u,muted,text);
    }else{
        if(me->admitted&&me->status==HUNT_ALIVE){
            const bool disguised=huntPlayerDisguised(hunt,id);const float cooldown=std::max(0.f,me->propReady-hunt.clock);
            hud.rect(cx-232*u,height-211*u,464*u,52*u,{.025f,.035f,.04f,.90f});
            if(disguised){
                const float yaw=me->propVisualValid?me->propVisualYaw:me->propYaw;
                const float degrees=std::fmod(std::round((yaw*180.f/PI+360.f)*10.f)/10.f,360.f);
                snprintf(text,sizeof text,"%s / %05.1f DEG",huntPropName(me->prop),degrees);
            }else snprintf(text,sizeof text,"HUMAN FORM");
            hud.centered(fontSmall,cx,height-205*u,.35f*u,mint,text);
            if(cooldown>0)snprintf(text,sizeof text,"FORM SETTLING / %.1fs",cooldown);
            else{
                float wall=6.f;Vec3 normal;const Vec3 eye=cameraPos(),dir=cameraForward(false);
                if(rayWorld(eye,dir,6.f,wall,normal))wall=std::max(0.f,wall-.02f);else wall=6.f;
                const int aimed=huntAimedPropKind(mapIndex,eye,dir,wall);
                if(aimed>=0&&aimed!=me->prop)snprintf(text,sizeof text,"X  COPY %s",huntPropName(aimed));
                else if(prop&&!pvpm.nm.hidePhase){const auto* q=pvpm.nm.find(id);
                    snprintf(text,sizeof text,"X  %s / %d CHANGE%s LEFT",disguised?"RETURN TO HUMAN":"DISGUISE (RANDOM)",
                             q?q->charges:0,(q?q->charges:0)==1?"":"S");}
                else snprintf(text,sizeof text,"X  %s",disguised?"RETURN TO HUMAN / AIM+X COPY":"DISGUISE (RANDOM) / AIM+X COPY OBJECT");
            }
            hud.centered(fontSmall,cx,height-184*u,.30f*u,muted,text);
            if(cooldown>0)hud.rect(cx-232*u,height-161*u,464*u*(1-clampf(cooldown/HUNT_PROP_COOLDOWN,0,1)),2*u,mint);
        }
        static const char* ability[]={"FOCUS","PLACE TRAP","HEAL","JAMMER","EXTENDED AMMUNITION","RECON DRONE"};
        std::string control;
        if(me->klass==HUNT_ASSAULT)control=ability[me->klass];
        else {const bool medic=me->klass==HUNT_MEDIC;control=std::string(medic?"H ":"Q ")+ability[me->klass]+" / "+std::to_string(medic?me->healCharges:me->abilityCharges);if(me->classReady>hunt.clock)control+=" / "+std::to_string((int)std::ceil(me->classReady-hunt.clock))+"s";}
        if(prop)control=huntPlayerDisguised(hunt,id)?"HOLD RMB + MOUSE ROTATE / RELEASE TO LOCK":"AIM AT AN OBJECT + X TO COPY IT";
        else if(huntPlayerDisguised(hunt,id))control="HOLD RMB + MOUSE ROTATE / RELEASE TO LOCK / EQUIPMENT STOWED";
        else control+="     F HOLD REVIVE     E INTERACT";
        hud.rect(cx-325*u,height-150*u,650*u,29*u,{.025f,.035f,.04f,.88f});
        const float scale=hudFit(.36f*u,fontSmall.measure(control,.36f*u),630*u);
        hud.centered(fontSmall,cx,height-143*u,scale,white,control);
    }
    if(me->status==HUNT_DOWNED){snprintf(text,sizeof text,"DOWNED / %.1fs / CRAWL TO COVER",me->bleed);hud.rect(cx-220*u,height*.68f,440*u,40*u,{.16f,.025f,.015f,.93f});hud.centered(fontSmall,cx,height*.68f+10*u,.42f*u,orange,text);if(me->reviveProgress>0){hud.rect(cx-180*u,height*.68f+48*u,360*u,7*u,{.07f,.1f,.1f,.9f});hud.rect(cx-180*u,height*.68f+48*u,360*u*me->reviveProgress,7*u,mint);}}
    if(me->holdTarget>0)if(const auto* target=hunt.find(me->holdTarget))if(target->status==HUNT_DOWNED&&target->reviveProgress>0)m.prompt={"F","REVIVING TEAMMATE",mint,target->reviveProgress,height*.66f};
    if(me->disorientedUntil>hunt.clock){hud.rect(0,0,(float)width,14*u,{.5f,.17f,.03f,.65f});hud.centered(fontSmall,cx,height*.3f,.45f*u,orange,"SHOCKWAVE / DISORIENTED");}
    if(me->empUntil>hunt.clock)hud.centered(fontSmall,cx,height*.33f,.34f*u,orange,"EMP / ELECTRONICS DISABLED");
    const auto& feedback=huntWorld.audio;
    if(me->status==HUNT_ALIVE&&feedback.feedback>=0&&feedback.feedbackUntil>hunt.clock){
        static const char* labels[]={"THERMAL ONLINE","AREA SNAPSHOT CAPTURED","EMP DISCHARGED","SHOCKWAVE DISCHARGED","OVERDRIVE ONLINE","EQUIPMENT DEPLOYED","TREATMENT APPLIED","SYSTEMS DISRUPTED","EFFECT ENDED","FORM CHANGED"};
        const int cue=feedback.feedback;const float alpha=clampf((feedback.feedbackUntil-hunt.clock)*2,0,1);
        std::string message=labels[std::min(HA_COUNT-1,cue)];
        if(cue==HA_EMP||cue==HA_SHOCK){snprintf(text,sizeof text," / %.0fm RADIUS",cue==HA_EMP?hunt.rules.empRadius:hunt.rules.shockRadius);message+=text;
            const float progress=clampf(1-(feedback.feedbackUntil-hunt.clock)/1.8f,0,1),radius=(45+100*progress)*u;
            for(int i=0;i<32;i++){float a=i*2*PI/32,b=(i+.65f)*2*PI/32;hud.line(cx+std::cos(a)*radius,height*.43f+std::sin(a)*radius,cx+std::cos(b)*radius,height*.43f+std::sin(b)*radius,1.5f*u,{.65f,.82f,1,.3f*alpha*(1-progress)});}}
        hud.centered(fontSmall,cx,height*.55f,.32f*u,{.72f,.89f,1,alpha},message);
    }
    if(!prop&&!hunter&&me->status==HUNT_ALIVE&&!huntPlayerDisguised(hunt,id)){
        const auto& fs=huntFixtures(mapIndex);for(size_t i=0;i<fs.size()&&i<huntWorld.items.size();i++){const auto& f=fs[i];const auto& s=huntWorld.items[i];if(s.used||s.broken||length(f.pos-player.pos)>2.65f||f.kind==HD_LAMP||f.kind>=HD_CRATE)continue;Vec3 delta=f.pos+Vec3(0,f.size.y*.5f,0)-cameraPos();if(dot(normalize(delta),cameraForward(false))<.5f)continue;snprintf(text,sizeof text,"%s / %s",f.kind==HD_GLASS||f.kind==HD_POWDER?"SHOOT":"E",f.label);hud.centered(fontSmall,cx,height*.61f,.34f*u,white,text);break;}
    }
    drawModeHud(m,sceneFrame.vp);
}
