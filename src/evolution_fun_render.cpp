// Evolution fun rules on screen: box, chicken, glow, particles, message cards, roulette, effect chips and wall marks.
#include "game.h"
#include "hud_layout.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
unsigned mixed(unsigned x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
Vec4 a4(const Vec3& c,float a){return {c.x,c.y,c.z,a};}
Vec3 rainbow(float h){h-=std::floor(h);return {clampf(std::fabs(h*6-3)-1,0,1),clampf(2-std::fabs(h*6-2),0,1),clampf(2-std::fabs(h*6-4),0,1)};}
const Vec3 GOLD(1.f,.78f,.22f),PURPLE(.62f,.40f,1.f);
Particle speck(const Vec3& p,const Vec3& v,const Vec3& c,float life,float size,float alpha,int additive,int tex){
    Particle q;q.pos=p;q.vel=v;q.color=c;q.life=q.maxLife=life;q.size0=size;q.size1=size*.4f;q.alpha=alpha;q.additive=additive;q.texKind=tex;return q;
}
}

// ---- particles ----
void Game::evoFunBurst(const Vec3& at,int count,bool party){
    count=party?count:fxCount(count);if(!fxRoom(count))count/=3;
    for(int i=0;i<count;i++){
        const float a=rnd01()*2*PI,s=party?1.5f+rnd01()*3.4f:.6f+rnd01()*1.4f;
        const Vec3 v(std::sin(a)*s,party?1.8f+rnd01()*3.6f:.3f+rnd01()*.8f,std::cos(a)*s);
        auto p=speck(at,v,party?rainbow(rnd01()):Vec3(.86f,.82f,.76f),party?1.1f+rnd01()*1.2f:.5f+rnd01()*.4f,party?.055f+rnd01()*.05f:.12f,party?.95f:.4f,0,party?0:3);
        p.gravity=party?4.f:.4f;p.drag=party?1.6f:2.f;p.size1=party?p.size0:p.size0*2.2f;p.rotVel=rndRange(-6,6);p.bounce=party?1:0;fx.ps.push_back(p);
    }
}
void Game::evoFunSparkle(float dt){
    if(gameTime<evoLocal.sparkAt&&evoLocal.sparkAt-gameTime<1)return;
    evoLocal.sparkAt=gameTime+.07f;(void)dt;
    const auto close=[&](const Vec3& p){return length2(p-cameraPos())<45*45&&fxRoom(24);};
    for(const auto& q:pvpm.pl){
        if(!q.present||!q.alive||q.health<=0)continue;
        const bool self=q.id==pvpLocalId();const Vec3 feet=self?player.pos:q.pos;if(!close(feet))continue;
        const float scale=evoFunBodyScale(q.id);
        const auto ring=[&](const Vec3& c,float r,float h,float life,float size,int tex,float up){
            const float a=rnd01()*2*PI;auto p=speck(feet+Vec3(std::sin(a)*r,h*scale,std::cos(a)*r),Vec3(0,up,0),c,life,size,.9f,1,tex);fx.ps.push_back(p);
        };
        // Your own effects stay out of your eyes: only what others need to see is drawn on a body.
        if(evoFunGolden(q.id)&&!self){ring(GOLD,.32f+.25f*rnd01(),.2f+1.6f*rnd01(),.7f,.10f,1,.7f);ring(Vec3(1,.62f,.12f),.15f,.1f,.5f,.16f,0,1.1f);}
        if(evoFunFx(q.id,EFX_BUBBLE)&&!self)for(int i=0;i<2;i++)ring(Vec3(.35f,.8f,1),.62f,.15f+1.6f*rnd01(),.35f,.13f,4,.05f);
        if(evoFunFx(q.id,EFX_SPEED)||evoFunFx(q.id,EFX_TURBO))ring(Vec3(.45f,1,.55f),.25f,.15f,.4f,.09f,1,.2f);
        if(evoFunFx(q.id,EFX_JETPACK)&&!self){auto p=speck(feet+Vec3(0,.9f*scale,0),Vec3(rndRange(-.3f,.3f),-2.6f,rndRange(-.3f,.3f)),Vec3(1,.55f,.16f),.35f,.16f,.9f,1,5);fx.ps.push_back(p);}
        if(evoFunFx(q.id,EFX_FAMOUS)&&!self)ring(Vec3(1,.9f,.95f),.5f*rnd01(),1.2f+rnd01(),.18f,.30f,2,0);           // camera flashes
        if(evoFunFx(q.id,EFX_ICE))ring(Vec3(.6f,.9f,1),.25f,.05f,.5f,.07f,1,.1f);
    }
    if(evoFunFx(pvpLocalId(),EFX_DISCO)&&fxRoom(30))for(int i=0;i<2;i++){           // drifting spots of light, no flashing
        const float a=rnd01()*2*PI,r=2+rnd01()*9;Vec3 p=player.pos+Vec3(std::sin(a)*r,0,std::cos(a)*r);
        p.y=groundHeightAt(p.x,p.z,.1f,player.pos.y,1)+.05f;auto s=speck(p,Vec3(),rainbow(gameTime*.21f+rnd01()*.35f),1.6f,.55f,.5f,1,0);s.orient=1;s.size1=.9f;fx.ps.push_back(s);
    }
}

// ---- operators ----
void Game::evoFunLook(int id,EnemyLook& look)const{
    if(!evoFunOn())return;
    if(evoFunFx(id,EFX_DISCO)){
        const Vec3 c=rainbow(gameTime*.16f+(id%8)*.125f);const Vec3 d=rainbow(gameTime*.16f+(id%8)*.125f+.4f);
        for(int s:{SL_UNI,SL_VEST})look.col[s]=c*1.5f;for(int s:{SL_UNI2,SL_HELM,SL_BOOT,SL_GLOVE})look.col[s]=d*1.3f;
    }
    if(evoFunGolden(id)){
        const float pulse=.92f+.12f*std::sin(gameTime*3.2f);
        for(int s:{SL_UNI,SL_UNI2,SL_VEST,SL_HELM,SL_BOOT,SL_GEAR,SL_GLOVE})look.col[s]=Vec3(2.6f,1.72f,.34f)*pulse*(s==SL_UNI2||s==SL_GEAR?.78f:1.f);
        look.col[SL_SKIN]=lerp(look.col[SL_SKIN],Vec3(1.1f,.78f,.30f),.45f);look.col[SL_ACCENT]=Vec3(2.8f,2.f,.6f);
    }
}

// ---- world ----
void Game::evoFunDrawWorld(){
    if(!evoFunOn()||!wglGetCurrentContext())return;
    const auto& box=evoFun.box;const bool showBox=box.phase!=EVB_NONE,showBird=evoFun.chicken.until>pvpm.t&&evoFun.chicken.serial>0;
    if(!showBox&&!showBird)return;
    static Mesh crate,trim,lid,mark,chute,cords,halo,body,comb,beak,wing,leg,eye;static HGLRC context=nullptr;
    if(context!=wglGetCurrentContext()){for(Mesh* m:{&crate,&trim,&lid,&mark,&chute,&cords,&halo,&body,&comb,&beak,&wing,&leg,&eye})*m=Mesh();context=wglGetCurrentContext();}
    if(!crate.indexCount){
        const Vec3 w(1);
        {MeshBuilder b;b.addRoundedBox({0,.36f,0},{.74f,.66f,.74f},.05f,w);crate=b.build();}
        {MeshBuilder b;for(int x:{-1,1})for(int z:{-1,1})b.addRoundedBox({x*.35f,.36f,z*.35f},{.12f,.74f,.12f},.03f,w);
            for(int s:{-1,1}){b.addRoundedBox({0,.06f,s*.355f},{.72f,.10f,.09f},.02f,w);b.addRoundedBox({s*.355f,.06f,0},{.09f,.10f,.72f},.02f,w);}trim=b.build();}
        {MeshBuilder b;b.addRoundedBox({0,.05f,0},{.84f,.12f,.84f},.04f,w);b.addRoundedBox({0,.13f,0},{.20f,.06f,.86f},.02f,w);lid=b.build();}
        {   // a question mark on four sides
            MeshBuilder b;const float px[]={-.12f,-.06f,.03f,.11f,.12f,.06f,0,0},py[]={.52f,.60f,.62f,.56f,.47f,.40f,.34f,.27f};
            for(int side=0;side<4;side++){const Mat4 r=Mat4::rotationY(side*PI*.5f);
                for(int i=0;i<7;i++){const float x=(px[i]+px[i+1])*.5f,y=(py[i]+py[i+1])*.5f,dx=px[i+1]-px[i],dy=py[i+1]-py[i];
                    b.addBoxMat(r*Mat4::translation(Vec3(x,y,.375f))*Mat4::rotationZ(std::atan2(dy,dx)),Vec3(std::sqrt(dx*dx+dy*dy)+.045f,.055f,.03f),w);}
                b.addBoxMat(r*Mat4::translation(Vec3(0,.17f,.375f)),Vec3(.065f,.065f,.03f),w);}
            mark=b.build();}
        {MeshBuilder b;std::vector<Vec2> dome;for(int i=0;i<=8;i++){const float a=i*PI*.5f/8;dome.push_back({1.15f*std::cos(a),.62f*std::sin(a)});}b.addLathe(dome,20,w,{0,0,0},false);chute=b.build();}
        {MeshBuilder b;for(int i=0;i<8;i++){const float a=i*PI/4;const Vec3 p(std::sin(a)*1.12f,0,std::cos(a)*1.12f),q(std::sin(a)*.3f,-1.35f,std::cos(a)*.3f);b.addCapsule(q,p,.008f,6,w);}cords=b.build();}
        {MeshBuilder b;for(int i=0;i<24;i++){const float a=i*PI/12;b.addBoxMat(Mat4::translation(Vec3(std::sin(a),0,std::cos(a)))*Mat4::rotationY(a),Vec3(.17f,.03f,.045f),w);}halo=b.build();}
        {MeshBuilder b;b.addSphere({0,.34f,.02f},{.17f,.16f,.23f},w,16,10);b.addSphere({0,.50f,-.15f},{.085f,.15f,.085f},w,14,8);b.addSphere({0,.62f,-.18f},{.095f,.09f,.10f},w,14,8);
            b.addSphere({0,.42f,.24f},{.05f,.12f,.07f},w,10,6);body=b.build();}
        {MeshBuilder b;for(int i=0;i<3;i++)b.addSphere({0,.715f-.015f*i*i,-.23f+i*.055f},{.022f,.045f,.035f},w,10,6);b.addSphere({0,.545f,-.275f},{.018f,.04f,.018f},w,8,6);comb=b.build();}
        {MeshBuilder b;b.addSphere({0,.625f,-.295f},{.032f,.022f,.06f},w,10,6);for(int s:{-1,1}){b.addBox({s*.075f,.015f,-.02f},{.05f,.02f,.12f},w);}beak=b.build();}
        {MeshBuilder b;b.addSphere({0,-.02f,.06f},{.03f,.095f,.15f},w,12,8);wing=b.build();}
        {MeshBuilder b;b.addCylinder({0,0,0},.014f,.22f,8,w);leg=b.build();}
        {MeshBuilder b;for(int s:{-1,1})b.addSphere({s*.078f,.645f,-.225f},{.018f,.022f,.018f},w,8,6);eye=b.build();}
    }
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uSpecular",.25f);sceneShader.set1f("uMetal",0);sceneShader.set1f("uHeat",0);
    const auto draw=[&](const Mesh& m,const Mat4& at,const Vec3& c,float glow,float rough=.5f){
        sceneShader.set1f("uEmissive",glow);sceneShader.set1f("uRoughness",rough);sceneShader.set1f("uRough",rough);
        sceneShader.set3f("uBaseColor",c.x,c.y,c.z);sceneShader.setMat4("uModel",at);m.draw();
    };
    if(showBox&&length2(box.pos-cameraPos())<130*130){
        const float t=pvpm.t,age=t-box.at;Vec3 at=box.place(t);
        const auto& item=evoItem(std::max(0,box.item));
        float wiggle=0,open=0,size=1;
        if(box.phase==EVB_LANDED){const float hop=std::max(0.f,1-age*2.2f);at.y+=.22f*std::fabs(std::sin(age*11))*hop;wiggle=std::fmod(t,2.6f)<.45f?std::sin(t*38)*.05f:0;}
        if(box.phase==EVB_ROLL){const float u=clampf(age/EVB_ROLL_TIME,0,1);wiggle=std::sin(t*44)*.07f*(1-u*.5f);size=1+.05f*std::sin(t*20);}
        if(box.phase==EVB_RESULT){open=1-std::exp(-age*9);size=1-smoothstepf(EVB_SHOW-.5f,EVB_SHOW,age);}
        const float spin=box.phase==EVB_FALLING?t*.9f:box.serial*1.7f;
        const Mat4 base=Mat4::translation(at)*Mat4::rotationY(spin)*Mat4::rotationZ(wiggle)*Mat4::scaling(Vec3(size));
        const Vec3 glow=box.phase==EVB_RESULT?evoItemColor(item.kind):box.shy&&box.hops>0?Vec3(1,.45f,.75f):GOLD;
        const float beat=.8f+.2f*std::sin(t*4);
        draw(crate,base,Vec3(.34f,.13f,.62f),.10f,.45f);draw(trim,base,Vec3(1.f,.66f,.12f),.25f,.35f);draw(mark,base,GOLD*1.2f,1.1f*beat);
        draw(lid,base*Mat4::translation(Vec3(0,.70f+open*.42f,-open*.34f))*Mat4::rotationX(-open*1.25f),Vec3(.46f,.19f,.80f),.12f,.4f);
        if(box.phase==EVB_FALLING){
            const float sway=std::sin(t*2.1f)*.08f;const Mat4 rig=Mat4::translation(at+Vec3(0,2.15f,0))*Mat4::rotationZ(sway);
            draw(chute,rig,Vec3(.95f,.32f,.50f),.25f,.8f);draw(cords,rig,Vec3(.9f),.1f,.9f);
        }
        if(box.phase!=EVB_RESULT){                                       // the landing place is marked from the first second
            const Vec3 floor=box.phase==EVB_FALLING?box.pos:Vec3(at.x,box.pos.y,at.z);
            for(int i=0;i<3;i++){
                const float u=std::fmod(t*.55f+i/3.f,1.f);const float r=.75f+.55f*u;
                draw(halo,Mat4::translation(floor+Vec3(0,.04f+u*1.5f,0))*Mat4::rotationY((i%2?1:-1)*t*.8f)*Mat4::scaling(Vec3(r,1,r)),glow*(1-u),1.2f);
            }
        }
    }
    if(showBird){
        const auto& c=evoLocal;const float walk=gameTime*13,left=evoFun.chicken.until-pvpm.t,size=1.15f*clampf(left/.4f,0,1);
        const Mat4 at=Mat4::translation(c.chicken+Vec3(0,std::fabs(std::sin(walk))*.05f,0))*Mat4::rotationY(c.chickenYaw)*Mat4::rotationZ(std::sin(walk)*.10f)*Mat4::scaling(Vec3(std::max(.01f,size)));
        const Mat4 bob=at*Mat4::translation(Vec3(0,.12f+.02f*std::sin(walk*2),0));
        draw(body,bob,Vec3(1.f,.80f,.16f),.28f,.6f);draw(comb,bob,Vec3(.95f,.12f,.10f),.25f,.6f);draw(eye,bob,Vec3(.02f),0,.2f);
        draw(beak,bob,Vec3(1.f,.45f,.06f),.2f,.5f);
        for(int s:{-1,1}){
            draw(wing,bob*Mat4::translation(Vec3(s*.17f,.38f,-.02f))*Mat4::rotationZ(s*(.35f+.55f*std::fabs(std::sin(walk*1.3f)))),Vec3(1.f,.70f,.10f),.25f,.6f);
            draw(leg,at*Mat4::translation(Vec3(s*.07f,.24f,0))*Mat4::rotationX(std::sin(walk+(s>0?PI:0))*.65f)*Mat4::translation(Vec3(0,-.22f,0)),Vec3(1.f,.45f,.06f),.2f,.5f);
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uRough",.55f);sceneShader.set1f("uSpecular",.02f);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4());
}

// ---- HUD ----
float Game::evoFunRollOffset(float u)const{return 22*(1-std::pow(1-clampf(u,0,1),3.f));}
int Game::evoFunRollItem(int slot)const{return slot==22?std::max(0,evoFun.box.item):(int)(mixed((unsigned)evoFun.box.serial*977u+(unsigned)slot*131u)%EVI_COUNT);}

// One look for every event: a slanted colour tile with the icon, a joke in big letters, and small type for the facts.
void Game::evoFunDrawCard(const EvoMsg& m,float age,float y){
    const float ui=hudUi((float)width,(float)height),cx=width*.5f,left=m.seconds-age;if(left<=0)return;
    const bool calm=g_set.reduceMotion;
    const float in=clampf(age/.24f,0,1),k=1-std::pow(1-in,3.f),fade=clampf(left/.28f,0,1),a=std::min(1.f,in*1.6f)*fade;
    std::string tag=m.tag;
    if(m.kind<EVM_CARDS&&!tag.empty()&&tag.rfind("+",0)==0)if(const auto* p=pvpm.find(pvpLocalId()))if(p->evolutionStage<pvpm.evolutionStageCount()-1)
        tag+=std::string(m.kind==EVM_SLAP||m.kind==EVM_SLAP_SOFT||m.kind==EVM_SLAP_BACK?"":std::string("  /  NOW ")+WEAPONS[pvpm.evolutionGun(*p)].name);
    const float H=86*ui,slant=18*ui,tile=82*ui,most=std::min(500*ui,width-32*ui);
    float hs=.50f*ui;const float room=most-tile-46*ui;
    hs=hudFit(hs,fontBig.measure(m.head,hs),room);
    const float ls=hudFit(.40f*ui,fontSmall.measure(m.line,.40f*ui),room),ks=.29f*ui;
    const float labels=fontSmall.measure(m.label,ks)+(tag.empty()?0:fontSmall.measure(tag,ks)+26*ui);
    const float w=clampf(std::max({fontBig.measure(m.head,hs),fontSmall.measure(m.line,ls),labels})+tile+46*ui,300*ui,most);
    const float slide=calm?0:(1-k)*-70*ui,x=cx-w*.5f+slide,lift=calm?0:(1-fade)*-10*ui,top=y+lift;
    const Vec3 c=m.color;const auto skew=[&](float x0,float x1,float y0,float y1,const Vec4& l,const Vec4& r){
        const float s0=slant*(1-(y0-top)/H),s1=slant*(1-(y1-top)/H);const Vec2 p[4]={{x0+s0,y0},{x1+s0,y0},{x1+s1,y1},{x0+s1,y1}};const Vec4 q[4]={l,r,r,l};hud.quad(p,q);
    };
    skew(x+5*ui,x+w+5*ui,top+5*ui,top+H,Vec4(0,0,0,.30f*a),Vec4(0,0,0,.10f*a));                                   // shadow
    skew(x+tile-1*ui,x+w,top,top+H,Vec4(.030f+c.x*.075f,.034f+c.y*.075f,.050f+c.z*.075f,.95f*a),Vec4(.020f,.024f,.036f,.86f*a));
    for(int i=0;i<4;i++){const float sx=x+w-(34+i*30)*ui;skew(sx,sx+(15-i*3)*ui,top,top+H-3*ui,a4(c,(.17f-i*.035f)*a),a4(c,(.11f-i*.025f)*a));}   // speed stripes
    skew(x,x+tile,top,top+H,a4(c*1.05f,a),a4(c*.72f,a));                                                            // tile
    skew(x+tile-13*ui,x+tile-8*ui,top,top+H,Vec4(1,1,1,.20f*a),Vec4(1,1,1,.20f*a));
    skew(x+tile,x+tile+3*ui,top,top+H,Vec4(1,1,1,.85f*a),Vec4(1,1,1,.85f*a));
    skew(x+tile+3*ui,x+tile+3*ui+(w-tile-3*ui)*clampf(left/m.seconds,0,1),top+H-3*ui,top+H,a4(c,.95f*a),a4(c,.35f*a)); // time left
    if(!calm){
        const float sweep=age/.55f;                                                                                // one glint across the card
        if(sweep>0&&sweep<1){const float sx=x+tile+(w-tile-40*ui)*sweep;skew(sx,sx+38*ui,top,top+H,Vec4(1,1,1,0),Vec4(1,1,1,.16f*(1-sweep)*a));}
        if(m.priority>=7&&age<.8f)for(int i=0;i<10;i++){                                                           // big moments throw a few sparks
            const float ang=-1.15f+i*.255f+(i%2?.06f:0),r0=(34+age*(110+i%3*46))*ui,r1=r0+(20-18*age)*ui,ox=x+tile*.5f+slant*.5f,oy=top+H*.5f;
            hud.line(ox-std::cos(ang)*r0,oy+std::sin(ang)*r0*.8f,ox-std::cos(ang)*r1,oy+std::sin(ang)*r1*.8f,2.5f*ui,a4(c,a*(1-age/.8f)));
        }
    }
    const float pop=calm?1:1+.55f*std::exp(-age*9)*std::cos(age*22),swing=calm?0:.30f*std::exp(-age*6)*std::sin(age*20);
    const Vec4 dark(.05f,.035f,.07f,a);
    uiIcon(hud,(UiIcon)m.icon,x+tile*.5f+slant*.5f-4*ui,top+H*.5f,52*ui*pop,dark,0,swing);
    const float tx=x+tile+slant+9*ui;
    hud.text(fontSmall,tx,top+7*ui,ks,a4(c*.55f+Vec3(.45f),a),m.label);
    if(!tag.empty())hud.text(fontSmall,x+w-12*ui+slant*.9f-fontSmall.measure(tag,ks),top+7*ui,ks,Vec4(.72f,1.f,.76f,a),tag);
    // The headline lands letter by letter, then stands still.
    if(calm||age>.62f)hud.text(fontBig,tx,top+17*ui,hs,Vec4(1,1,1,a),m.head);
    else for(size_t i=0;i<m.head.size();i++){
        const float u=clampf((age-.05f-.30f*i/(float)std::max<size_t>(8,m.head.size()))/.17f,0,1),e=1-(1-u)*(1-u)*(1-u);if(u<=0)continue;
        const Vec3 tint=lerp(c*.6f+Vec3(.5f),Vec3(1),u);
        hud.text(fontBig,tx+fontBig.measure(m.head.substr(0,i),hs),top+17*ui-(1-e)*20*ui+std::sin(u*PI)*3*ui,hs,a4(tint,a*u),m.head.substr(i,1));
    }
    hud.text(fontSmall,tx-8*ui,top+57*ui,ls,Vec4(.84f,.88f,.95f,a*(calm?1:clampf((age-.22f)/.2f,0,1))),m.line);
}
void Game::evoFunDrawFeed(){
    const auto L=hudLayout((float)width,(float)height);const float ui=L.ui,x1=width-22*ui;
    float y=L[HE_STATS].b()+10*ui+(evoChaos.enabled&&evoChaos.phase()?95*ui:0);
    for(auto it=evoMsg.feed.rbegin();it!=evoMsg.feed.rend();++it){
        const float age=gameTime-it->at,left=it->seconds-age,a=clampf(age/.15f,0,1)*clampf(left/.5f,0,1);
        const float s=hudFit(.36f*ui,fontSmall.measure(it->head,.36f*ui),300*ui),w=fontSmall.measure(it->head,s)+40*ui,x=x1-w+(g_set.reduceMotion?0:(1-clampf(age/.2f,0,1))*50*ui);
        hud.gradientH(x-20*ui,y,20*ui,25*ui,Vec4(.02f,.026f,.04f,0),Vec4(.02f,.026f,.04f,.78f*a));hud.rect(x,y,w,25*ui,Vec4(.02f,.026f,.04f,.78f*a));
        hud.rect(x+w-3*ui,y,3*ui,25*ui,a4(it->color,a));
        uiIcon(hud,(UiIcon)it->icon,x+10*ui,y+12.5f*ui,17*ui,a4(it->color,a));
        hud.text(fontSmall,x+24*ui,y+5*ui,s,Vec4(.94f,.95f,.98f,a),it->head);y+=29*ui;
    }
}
void Game::evoFunDrawRoulette(float y){
    const float ui=hudUi((float)width,(float)height),cx=width*.5f,age=pvpm.t-evoFun.box.at,w=std::min(500*ui,width-32*ui),h=72*ui,x=cx-w*.5f;
    const float a=clampf(age/.12f,0,1),offset=evoFunRollOffset(age/EVB_ROLL_TIME),cell=92*ui;
    hud.rect(x,y,w,h,Vec4(.030f,.022f,.060f,.94f*a));hud.rect(x,y,w,2*ui,a4(PURPLE,a));hud.rect(x,y+h-2*ui,w,2*ui,a4(PURPLE,a));
    hud.pushClip(x,y,w,h);
    for(int i=std::max(0,(int)offset-3);i<=(int)offset+4;i++){
        const auto& item=evoItem(evoFunRollItem(i));const float px=cx+(i-offset)*cell,d=std::fabs(px-cx)/(w*.5f),k=clampf(1-d,0,1)*a;
        const float big=1+.35f*clampf(1-std::fabs(i-offset)*1.4f,0,1);const Vec3 c=evoItemColor(item.kind);
        hud.rect(px-cell*.46f,y+6*ui,cell*.92f,h-12*ui,a4(c*.22f,.75f*k));
        uiIcon(hud,(UiIcon)item.icon,px,y+29*ui,28*ui*big,a4(c,k));
        const float s=hudFit(.27f*ui,fontSmall.measure(item.name,.27f*ui),cell*.86f);hud.centered(fontSmall,px,y+52*ui,s,Vec4(.92f,.92f,1,k),item.name);
    }
    hud.popClip();
    hud.gradientH(x,y+2*ui,70*ui,h-4*ui,Vec4(.03f,.022f,.06f,a),Vec4(.03f,.022f,.06f,0));hud.gradientH(x+w-70*ui,y+2*ui,70*ui,h-4*ui,Vec4(.03f,.022f,.06f,0),Vec4(.03f,.022f,.06f,a));
    hud.outline(cx-cell*.5f,y-3*ui,cell,h+6*ui,2.5f*ui,a4(GOLD,a));
}
void Game::evoFunDrawChips(){
    const auto L=hudLayout((float)width,(float)height);const float ui=L.ui;const auto& Z=L[HE_POWERUPS];
    const int me=pvpLocalId();float y=Z.b()-32*ui;int shown=0;
    const auto chip=[&](const char* name,const char* hint,int icon,const Vec3& c,float left,float fraction){
        if(shown++>=5)return;
        hud.gradientH(Z.x,y,226*ui,31*ui,Vec4(.025f,.03f,.045f,.90f),Vec4(.025f,.03f,.045f,.35f));hud.rect(Z.x,y,31*ui,31*ui,a4(c,left<3&&!g_set.reduceMotion?.70f+.3f*std::sin(gameTime*9):1));
        uiIcon(hud,(UiIcon)icon,Z.x+15.5f*ui,y+15.5f*ui,24*ui,Vec4(.05f,.035f,.07f,1));
        hud.text(fontSmall,Z.x+38*ui,y+3*ui,.36f*ui,Vec4(1,1,1,1),name);hud.text(fontSmall,Z.x+38*ui,y+17*ui,hudFit(.28f*ui,fontSmall.measure(hint,.28f*ui),156*ui),Vec4(.80f,.84f,.91f,1),hint);
        if(left>0){char n[12];std::snprintf(n,sizeof n,"%d",(int)std::ceil(left));hud.text(fontSmall,Z.x+219*ui-fontSmall.measure(n,.44f*ui),y+8*ui,.44f*ui,a4(c,1),n);}
        hud.rect(Z.x+31*ui,y+29*ui,195*ui*clampf(fraction,0,1),2*ui,a4(c,.9f));y-=35*ui;
    };
    if(evoFunGolden(me))chip("GOLDEN KATANA","10% FASTER / EVERYBODY SEES YOU",ICON_KNIFE,GOLD,0,1);
    if(const auto* p=pvpm.find(me);p&&evoFun.shuffleUntil>pvpm.t&&evoFun.shuffle>0&&p->evolutionStage<pvpm.evolutionStageCount()-1)
        chip("GUN SHUFFLE","BORROWED GUN, KILLS STILL COUNT",ICON_EVO_DICE,Vec3(1,.47f,.76f),evoFun.shuffleUntil-pvpm.t,(evoFun.shuffleUntil-pvpm.t)/10);
    for(int fx=0;fx<EFX_COUNT;fx++){
        const float left=evoFxLeft(evoFun,pvpm,me,fx);if(left<=0)continue;const auto& d=evoFxDef(fx);
        chip(d.name,d.hint,d.icon,d.color,left,left/(fx==EFX_SKIP?45.f:15.f));
    }
}
void Game::evoFunDrawHud(){
    if(!pvpEvolutionOn()||pvpm.over)return;
    const auto L=hudLayout((float)width,(float)height);const float ui=L.ui,W=(float)width,H=(float)height;const Mat4& vp=sceneFrame.vp;
    const int me=pvpLocalId();
    // Wall marks: a ping of where they were, fading until the next one.
    for(const auto& kv:evoLocal.pings){
        const int mark=kv.first>0?evoFunMark(kv.first):-1;if(mark<0)continue;
        static const Vec3 tint[]={GOLD,{1,.45f,.62f},{1,.66f,.24f},{.40f,.84f,1}};static const UiIcon icons[]={ICON_KNIFE,ICON_PING_ENEMY,ICON_PERK_TRACKER,ICON_PING_ENEMY};
        const float age=gameTime-kv.second.at;hudw::Waypoint w;w.pos=kv.second.pos+Vec3(0,2.25f,0);w.icon=icons[mark];w.color=a4(tint[mark],(mark==3?.75f:1)*(1-.45f*clampf(age/1.5f,0,1)));
        w.label=mark==3?"":evoFunName(kv.first);w.edge=mark!=3;w.pulse=mark==0?clampf(1-age*2.5f,0,1):0;w.distance=mark!=3;
        if(mark!=3&&length2(kv.second.pos-cameraPos())<13*13){w.label="";w.distance=false;}   // that close the name plate says it
        hudWaypoint(vp,w);
    }
    const auto& box=evoFun.box;const float age=pvpm.t-box.at;
    if(box.phase==EVB_FALLING||box.phase==EVB_LANDED){
        hudw::Waypoint w;w.pos=box.place(pvpm.t)+Vec3(0,1.25f,0);w.icon=ICON_EVO_GIFT;w.color=a4(Vec3(.80f,.64f,1),1);w.pulse=.35f+.35f*std::sin(gameTime*4);
        char n[40];if(box.phase==EVB_FALLING){std::snprintf(n,sizeof n,"LANDS IN %d",std::max(1,(int)std::ceil(EVB_FALL-age)));w.pos=box.pos+Vec3(0,1.25f,0);}
        else std::snprintf(n,sizeof n,"MYSTERY BOX");
        w.label=n;w.ring=box.phase==EVB_LANDED?1-age/EVB_LIFE:-1;hudWaypoint(vp,w);
    } else if(box.phase==EVB_ROLL&&box.opener!=me&&length2(box.pos-cameraPos())<40*40){
        const auto& item=evoItem(evoFunRollItem((int)(evoFunRollOffset(age/EVB_ROLL_TIME)+.5f)));
        hudw::Waypoint w;w.pos=box.pos+Vec3(0,1.55f,0);w.icon=(UiIcon)item.icon;w.color=a4(evoItemColor(item.kind),1);w.label=item.name;w.edge=false;w.distance=false;w.pulse=1;hudWaypoint(vp,w);
    }
    if(state==ST_PAUSE)return;
    // Soft colour at the screen edge: gold for the holder, slow rainbow for the disco, blue for the bubble.
    const auto edge=[&](const Vec3& c,float a){const float b=64*ui;const Vec4 on=a4(c,a),off=a4(c,0);hud.gradientV(0,0,W,b,on,off);hud.gradientV(0,H-b,W,b,off,on);hud.gradientH(0,0,b,H,on,off);hud.gradientH(W-b,0,b,H,off,on);};
    if(player.health>0&&state!=ST_DEAD){
        if(evoFunGolden(me))edge(GOLD,.17f+.04f*std::sin(gameTime*2.4f));
        else if(evoFunFx(me,EFX_BUBBLE))edge(Vec3(.35f,.82f,1),.16f);
        if(evoFunFx(me,EFX_DISCO))edge(rainbow(gameTime*.16f),.17f);
        const float slap=gameTime-evoLocal.squash;
        if(evoLocal.squash>0&&slap>=0&&slap<.9f)edge(Vec3(1,.36f,.52f),.42f*(1-slap/.9f));
        evoFunDrawChips();
    }
    evoFunDrawFeed();
    // One slot for large things, between the ladder and the crosshair.
    const float y=std::min(std::max(L[HE_STATUS].y+156*ui,H*.225f),L[HE_RETICLE].y-92*ui);
    if(box.phase==EVB_ROLL&&box.opener==me&&player.health>0)evoFunDrawRoulette(y);
    else if(evoMsg.showing(gameTime))evoFunDrawCard(evoMsg.card,gameTime-evoMsg.cardAt,y);
}
