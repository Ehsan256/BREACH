#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>

namespace {
const Vec3 blue(.18f,.57f,1.f),red(1.f,.24f,.16f),gold(1.f,.78f,.27f);
struct StadiumMeshes { Mesh ball,seams,ring,labels;std::array<Mesh,10> digits;bool ready=false; };

void triangle(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,const Vec3& color) {
    if(dot(cross(c-a,d-a),a+c+d)<0)std::swap(c,d);
    const uint32_t first=(uint32_t)b.vertices.size();
    for(Vec3 p:{a,c,d})b.vertices.push_back({p,normalize(p),{std::atan2(p.z,p.x)/(2*PI)+.5f,std::acos(clampf(p.y,-1,1))/PI},color});
    b.indices.insert(b.indices.end(),{first,first+1,first+2});
}
void curvedTriangle(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,const Vec3& color,int depth=3) {
    if(!depth){triangle(b,a,c,d,color);return;}
    const Vec3 ac=normalize(a+c),cd=normalize(c+d),da=normalize(d+a);
    curvedTriangle(b,a,ac,da,color,depth-1);curvedTriangle(b,ac,c,cd,color,depth-1);
    curvedTriangle(b,da,cd,d,color,depth-1);curvedTriangle(b,ac,cd,da,color,depth-1);
}
void panel(MeshBuilder& b,MeshBuilder& seams,const std::vector<Vec3>& corners,bool dark,int index) {
    Vec3 center;for(const auto& p:corners)center+=p;center=normalize(center);
    const Vec3 color=dark?Vec3(.025f,.040f,.058f):Vec3(.90f,.93f,.90f)*(1-.012f*(index%4));
    for(size_t j=0;j<corners.size();j++) {
        const Vec3 a=normalize(lerp(corners[j],center,.035f)),c=normalize(lerp(corners[(j+1)%corners.size()],center,.035f));
        curvedTriangle(b,center,a,c,color);
        // Thin inset pentagon piping is real curved geometry. It keeps the
        // ball locatable in darkness without lighting the entire stadium.
        if(dark)for(int step=0;step<8;step++) {
            const Vec3 p=normalize(lerp(a,c,step/8.f))*1.002f,q=normalize(lerp(a,c,(step+1)/8.f))*1.002f;
            const Vec3 r=normalize(lerp(p,center,.025f))*1.003f,s=normalize(lerp(q,center,.025f))*1.003f;
            triangle(seams,p,q,s,Vec3(1));triangle(seams,p,s,r,Vec3(1));
        }
    }
}
const char* glyph(char c) {
    switch(c) {
    case 'A':return "01110100011000111111100011000110001";
    case 'B':return "11110100011000111110100011000111110";
    case 'D':return "11110100011000110001100011000111110";
    case 'E':return "11111100001000011110100001000011111";
    case 'G':return "01111100001000010111100011000101111";
    case 'H':return "10001100011000111111100011000110001";
    case 'I':return "11111001000010000100001000010011111";
    case 'L':return "10000100001000010000100001000011111";
    case 'M':return "10001110111010110101100011000110001";
    case 'N':return "10001110011010110011100011000110001";
    case 'O':return "01110100011000110001100011000101110";
    case 'R':return "11110100011000111110101001001010001";
    case 'S':return "01111100001000001110000010000111110";
    case 'T':return "11111001000010000100001000010000100";
    case 'U':return "10001100011000110001100011000101110";
    default:return "00000000000000000000000000000000000";
    }
}
void pixelText(MeshBuilder& b,const char* text,float x,float y,float px,const Vec3& color) {
    const int len=(int)std::strlen(text);x-=len*px*3;
    for(int i=0;i<len;i++){const char* shape=glyph(text[i]);for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(shape[row*5+col]=='1')
        b.addBox({x+(i*6+col)*px,y+(3-row)*px,0},{px*.81f,px*.81f,.025f},color);}
}
StadiumMeshes& meshes() {
    static StadiumMeshes m;if(m.ready||!glGenVertexArrays)return m;m.ready=true;
    MeshBuilder ball,seams;
    ball.addSphere({},Vec3(.987f),{.035f,.048f,.060f},48,32);
    const float t=(1+std::sqrt(5.f))/2;
    std::vector<Vec3> points={{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    for(auto& v:points)v=normalize(v);
    const int faces[20][3]={{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    auto edge=[&](int a,int b){return normalize(points[a]*2+points[b]);};
    std::array<std::vector<int>,12> neighbors;
    for(int f=0;f<20;f++) {
        const int a=faces[f][0],b=faces[f][1],c=faces[f][2];
        panel(ball,seams,{edge(a,b),edge(b,a),edge(b,c),edge(c,b),edge(c,a),edge(a,c)},false,f);
        for(int j=0;j<3;j++){const int v=faces[f][j],w=faces[f][(j+1)%3];neighbors[v].push_back(w);neighbors[w].push_back(v);}
    }
    for(int i=0;i<12;i++) {
        auto& list=neighbors[i];std::sort(list.begin(),list.end());list.erase(std::unique(list.begin(),list.end()),list.end());
        const Vec3 n=points[i],x=normalize(cross(n,std::fabs(n.y)<.8f?Vec3(0,1,0):Vec3(1,0,0))),y=cross(n,x);
        std::sort(list.begin(),list.end(),[&](int a,int b){const Vec3 av=edge(i,a)-n,bv=edge(i,b)-n;return std::atan2(dot(av,y),dot(av,x))<std::atan2(dot(bv,y),dot(bv,x));});
        std::vector<Vec3> corners;for(int v:list)corners.push_back(edge(i,v));panel(ball,seams,corners,true,i);
    }
    m.ball=ball.build();m.seams=seams.build();
    MeshBuilder ring;for(int i=0;i<64;i++) {
        const float a=2*PI*i/64,b=2*PI*(i+.84f)/64;const Vec3 p(std::sin(a),0,std::cos(a)),q(std::sin(b),0,std::cos(b));
        ring.addQuad(p*.93f,p,q,q*.93f,{0,1,0},{0,0},{1,0},{1,1},{0,1},Vec3(1));
    }m.ring=ring.build();
    // Real 3D seven-segment LED modules, cached once for both end boards.
    const int segments[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    const Vec3 positions[7]={{0,.88f,0},{.42f,.44f,0},{.42f,-.44f,0},{0,-.88f,0},{-.42f,-.44f,0},{-.42f,.44f,0},{0,0,0}};
    for(int digit=0;digit<10;digit++){MeshBuilder b;for(int segment=0;segment<7;segment++)if(segments[digit]&(1<<segment))
        b.addRoundedBox(positions[segment],segment==0||segment==3||segment==6?Vec3(.70f,.14f,.05f):Vec3(.14f,.65f,.05f),.05f,Vec3(1),2);m.digits[digit]=b.build();}
    MeshBuilder labels;pixelText(labels,"THUNDERDOME",0,2.35f,.095f,{.70f,.82f,.90f});
    pixelText(labels,"BLUE",-7.4f,1.9f,.085f,blue);pixelText(labels,"RED",7.4f,1.9f,.085f,red);
    pixelText(labels,"TIME",0,.75f,.07f,{.70f,.78f,.82f});
    pixelText(labels,"GOALS",-7.4f,-1.55f,.065f,blue);pixelText(labels,"GOALS",7.4f,-1.55f,.065f,red);
    m.labels=labels.build();return m;
}
void hudCircle(HUD& h,float x,float y,float radius,float thickness,const Vec4& ink,int segments=24) {
    for(int i=0;i<segments;i++){const float a=2*PI*i/segments,b=2*PI*(i+1)/segments;h.line(x+std::cos(a)*radius,y+std::sin(a)*radius,x+std::cos(b)*radius,y+std::sin(b)*radius,thickness,ink);}
}
float textScale(const Font& font,const std::string& text,float wanted,float width,float height) {
    float row=1;for(unsigned char c:text)if(c>=32&&c<=126)row=std::max(row,font.glyphs[c-32].h);
    return std::min(wanted,std::min(width/std::max(1.f,font.measure(text,1)),height/row));
}
}

void Game::knockoutDrawWorld() {
    if(!knockoutOn())return;auto& m=meshes();if(!m.ready)return;
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);
    sceneShader.set1f("uRoughness",.56f);sceneShader.set1f("uSpecular",.15f);sceneShader.set1f("uEmissive",0);
    sceneShader.set3f("uBaseColor",1,1,1);
    const Vec3 at=knockout.renderPos;
    const Mat4 model=Mat4::translation(at)*Mat4::rotationX(knockout.spin.x)*Mat4::rotationY(knockout.spin.y)*Mat4::rotationZ(knockout.spin.z)*Mat4::scaling(Vec3(KNOCKOUT_BALL_RADIUS));
    sceneShader.setMat4("uModel",model);m.ball.draw();
    const Vec3 ink=knockout.lastTouchTeam==0?blue:knockout.lastTouchTeam==1?red:gold;
    sceneShader.set1f("uEmissive",.40f);sceneShader.set3f("uBaseColor",ink);m.seams.draw();
    const float floor=groundHeightAt(at.x,at.z,.12f,at.y,.01f);
    sceneShader.set1f("uEmissive",.22f);sceneShader.set3f("uBaseColor",ink*.65f);
    const float halo=1.07f+std::min(2.f,std::max(0.f,at.y-KNOCKOUT_BALL_RADIUS))*.10f;
    sceneShader.setMat4("uModel",Mat4::translation({at.x,floor+.028f,at.z})*Mat4::scaling({halo,1,halo}));m.ring.draw();
    // A bounded, geometric motion wake makes fast shots legible. The dim
    // rings remain behind the actual ball and never affect its collision.
    if(length2(knockout.vel)>36&&!knockoutWaiting())for(int i=1;i<=3;i++) {
        const Vec3 p=at-knockout.vel*(.012f*i);const float radius=.48f-.09f*i;
        sceneShader.set3f("uBaseColor",ink*(.18f/(float)i));
        sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::rotationX(PI*.5f)*Mat4::scaling({radius,1,radius}));m.ring.draw();
    }
    const int score[2]={std::max(pvpm.teamScore[0],knockout.teamScore[0]),std::max(pvpm.teamScore[1],knockout.teamScore[1])};
    const int time=std::max(0,(int)std::ceil(pvpm.timeLeft));
    sceneShader.set1f("uRoughness",.7f);sceneShader.set1f("uSpecular",.03f);sceneShader.set1f("uEmissive",.65f);
    for(int side:{-1,1}) {
        const Mat4 board=Mat4::translation({0,11.6f,side*38.83f})*Mat4::rotationY(side>0?PI:0);
        sceneShader.setMat4("uModel",board);sceneShader.set3f("uBaseColor",1,1,1);m.labels.draw();
        auto digit=[&](int n,float x,float y,float scale,const Vec3& color){sceneShader.set3f("uBaseColor",color);sceneShader.setMat4("uModel",board*Mat4::translation({x,y,.06f})*Mat4::scaling(Vec3(scale)));m.digits[clampInt(n,0,9)].draw();};
        for(int team=0;team<2;team++) {
            const Vec3 color=team?red:blue;const float x=team?7.4f:-7.4f;const int n=clampInt(score[team],0,999);
            if(n>=100)digit(n/100,x-1.50f,.1f,1.04f,color);
            if(n>=10)digit(n/10%10,x-.48f,.1f,1.04f,color);
            digit(n%10,x+.54f,.1f,1.04f,color);
            const int goals=clampInt(knockout.goals[team],0,99);
            digit(goals/10,x-.23f,-2.22f,.36f,color*.8f);digit(goals%10,x+.23f,-2.22f,.36f,color*.8f);
        }
        const Vec3 clockColor=pvpm.riotOvertime?gold:Vec3(.75f,.91f,.80f);
        digit(time/60/10,-1.7f,-.45f,.65f,clockColor);digit(time/60%10,-.85f,-.45f,.65f,clockColor);
        digit(time%60/10,.85f,-.45f,.65f,clockColor);digit(time%10,1.7f,-.45f,.65f,clockColor);
        sceneShader.set3f("uBaseColor",clockColor);
        for(float y:{-.25f,-.65f}){sceneShader.setMat4("uModel",board*Mat4::translation({0,y,.06f})*Mat4::scaling({.12f,.12f,.045f}));cubeMesh.draw();}
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uSpecular",.02f);sceneShader.set3f("uBaseColor",1,1,1);
}

void Game::knockoutHud() {
    if(!knockoutOn()||state==ST_MENU||wpnMenuOpen||gadgetPickOpen||upg.open||scopeFade>.5f)return;
    const auto L=hudLayout((float)width,(float)height);const float u=L.ui;
    const Vec4 white(.96f,.97f,.94f,1),dim(.65f,.76f,.80f,1),goldInk(gold,1),blueInk(blue,1),redInk(red,1);
    const auto& status=L[HE_STATUS];
    const int score[2]={std::max(pvpm.teamScore[0],knockout.teamScore[0]),std::max(pvpm.teamScore[1],knockout.teamScore[1])};
    hud.rect(status.x-10*u,status.y,status.w+20*u,status.h,{.008f,.018f,.028f,.96f});
    hud.rect(status.x-10*u,status.y,3*u,status.h,blueInk);hud.rect(status.r()+7*u,status.y,3*u,status.h,redInk);
    hud.text(fontSmall,status.x+7*u,status.y+5*u,.33f*u,blueInk,"BLUE");hud.text(fontSmall,status.r()-39*u,status.y+5*u,.33f*u,redInk,"RED");
    const std::string bs=std::to_string(score[0]),rs=std::to_string(score[1]);
    const float blueScale=textScale(fontBig,bs,.60f*u,70*u,37*u),redScale=textScale(fontBig,rs,.60f*u,70*u,37*u);
    hud.text(fontBig,status.x+6*u,status.y+20*u,blueScale,white,bs);
    hud.text(fontBig,status.r()-8*u-fontBig.measure(rs,redScale),status.y+20*u,redScale,white,rs);
    char clock[24];const int t=std::max(0,(int)std::ceil(pvpm.timeLeft));std::snprintf(clock,sizeof clock,"%02d:%02d",t/60,t%60);
    hud.centered(fontSmall,width*.5f,status.y+6*u,.34f*u,dim,"SHOTGUN KNOCKOUT");
    const std::string timeText=pvpm.riotOvertime?"OVERTIME":clock;
    hud.centered(fontBig,width*.5f,status.y+23*u,textScale(fontBig,timeText,.48f*u,170*u,33*u),pvpm.riotOvertime?goldInk:white,timeText);
    hud.centered(fontSmall,width*.5f,L[HE_OBJECTIVE].y+7*u,.31f*u,dim,pvpm.riotOvertime?"NEXT TEAM LEAD WINS":"GOAL +5   /   ELIMINATION +1   /   MOST POINTS WINS");
    const auto* me=pvpm.find(pvpLocalId());const int ownTeam=me?clampInt(me->team,0,1):0;const Vec4 ownInk=ownTeam?redInk:blueInk;
    const auto& card=L[HE_TEAMMATES];
    hud.rect(card.x,card.y,card.w,99*u,{.008f,.021f,.028f,.94f});hud.rect(card.x,card.y,card.w,2*u,ownInk);
    hud.text(fontSmall,card.x+10*u,card.y+8*u,.31f*u,ownInk,ownTeam?"RED / ATTACK BLUE GOAL":"BLUE / ATTACK RED GOAL");
    char record[64];std::snprintf(record,sizeof record,"YOUR KILLS %d   TEAM GOALS %d",me?me->kills:0,knockout.goals[ownTeam]);
    hud.text(fontSmall,card.x+10*u,card.y+29*u,textScale(fontSmall,record,.31f*u,card.w-20*u,13*u),white,record);
    hud.text(fontSmall,card.x+10*u,card.y+50*u,.30f*u,dim,"BLAST THE BALL INTO THEIR NET");
    hud.text(fontSmall,card.x+10*u,card.y+67*u,.30f*u,riot.jumpFlash>0?goldInk:dim,riot.jumpFlash>0?"ROCKET JUMP / AIRBORNE":"AIM DOWN / FIRE TO ROCKET JUMP");
    hud.text(fontSmall,card.x+10*u,card.y+84*u,.28f*u,dim,"TEAMMATES TAKE NO BLAST DAMAGE");
    if(keys[VK_TAB]||pvpm.over)return;
    if(knockout.goalPulse>0&&knockout.lastGoalTeam>=0&&!hfx.pvpKill.active()) {
        const float elapsed=KNOCKOUT_KICKOFF_TIME-knockout.goalPulse,enter=smoothstepf(0,.20f,elapsed),alpha=std::min(enter,knockout.goalPulse/.4f);
        const Vec4 ink(knockout.lastGoalTeam?red:blue,alpha);const auto& banner=L[HE_BANNER];
        const float y=banner.y+10*u*(1-enter),cx=width*.5f;
        hud.rect(banner.x,y,banner.w,100*u,{.006f,.016f,.024f,.93f*alpha});hud.rect(banner.x,y,banner.w*enter,3*u,ink);
        const std::string title=knockout.lastGoalTeam?"RED GOAL  +5":"BLUE GOAL  +5";
        hud.centered(fontBig,cx,y+8*u,textScale(fontBig,title,(.66f+.04f*(1-enter))*u,banner.w-40*u,46*u),ink,title);
        const auto* scorer=pvpm.find(knockout.lastScorer);
        const std::string credit=scorer?scorer->name+"  /  GOAL SCORED":"TEAM GOAL  /  BALL RESET";
        hud.centered(fontSmall,cx,y+62*u,textScale(fontSmall,credit,.34f*u,banner.w-30*u,14*u),{.93f,.96f,.98f,alpha},credit);
        char countdown[32];std::snprintf(countdown,sizeof countdown,"KICKOFF IN %d",std::max(1,(int)std::ceil(knockout.kickoff)));
        hud.centered(fontSmall,cx,y+82*u,.28f*u,{.67f,.77f,.82f,alpha},countdown);
        // A short outward burst of team-colored chevrons celebrates the goal
        // without a full-screen flash or covering the crosshair.
        for(int side:{-1,1})for(int i=0;i<4;i++) {
            const float x=cx+side*(240+18*i+elapsed*16)*u,yy=y+42*u;
            hud.line(x-side*9*u,yy-11*u,x,yy,2*u,ink);hud.line(x,yy,x-side*9*u,yy+11*u,2*u,ink);
        }
    } else if((knockout.waiting||knockout.kickoff>0)&&!hfx.pvpKill.active()) {
        const auto& banner=L[HE_BANNER];hud.rect(banner.x+65*u,banner.y,banner.w-130*u,53*u,{.008f,.02f,.03f,.92f});
        char text[64];std::snprintf(text,sizeof text,"KICKOFF IN %d",std::max(1,(int)std::ceil(knockout.kickoff)));
        hud.centered(fontSmall,width*.5f,banner.y+9*u,.40f*u,goldInk,knockout.waiting?"WAITING FOR BOTH TEAMS":text);
        hud.centered(fontSmall,width*.5f,banner.y+34*u,.25f*u,dim,"RPG ONLY / BIG JUMPS / GOALS AND KILLS SCORE");
    }
    const Vec3 target=knockout.renderPos+Vec3(0,1.15f,0);const float dist=length(knockout.renderPos-cameraPos());
    const Vec4 clip=sceneFrame.vp*Vec4(target,1);
    const float minX=width*.20f,maxX=width*.80f,minY=L[HE_BANNER].b()+14*u,maxY=height-150*u;
    float x=width*.5f,y=height*.5f;bool off=true;
    if(std::fabs(clip.w)>.01f) {
        x=(clip.x/clip.w*.5f+.5f)*width;y=(.5f-clip.y/clip.w*.5f)*height;
        if(clip.w<0){x=width-x;y=height-y;}
        off=clip.w<=.05f||x<minX||x>maxX||y<minY||y>maxY;
    }
    if(off){const float dx=x-width*.5f,dy=y-height*.5f;const float ax=std::fabs(dx),ay=std::fabs(dy);const float scale=std::min((maxX-width*.5f)/std::max(1.f,ax),(height*.5f-minY)/std::max(1.f,ay));x=clampf(width*.5f+dx*scale,minX,maxX);y=clampf(height*.5f+dy*scale,minY,maxY);}
    if(dist>3||off) {
        const Vec4 ink(knockout.lastTouchTeam==0?blue:knockout.lastTouchTeam==1?red:gold,.90f);
        hudCircle(hud,x,y,8*u,1.5f*u,ink,20);
        if(off){float dx=x-width*.5f,dy=y-height*.5f;const float len=std::max(1.f,std::sqrt(dx*dx+dy*dy));dx/=len;dy/=len;hud.line(x+dx*18*u,y+dy*18*u,x+(dx*10-dy*5)*u,y+(dy*10+dx*5)*u,2*u,ink);hud.line(x+dx*18*u,y+dy*18*u,x+(dx*10+dy*5)*u,y+(dy*10-dx*5)*u,2*u,ink);}
        char text[32];std::snprintf(text,sizeof text,"BALL %dm",(int)dist);hud.centered(fontSmall,x,y+13*u,.25f*u,ink,text);
    }
}
