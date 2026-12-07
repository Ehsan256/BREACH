#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
Vec4 eventInk(int kind) {
    switch(kind) {
    case RIOT_EVENT_BLACKOUT:return {.64f,.68f,1.f,1};
    case RIOT_EVENT_LOW_GRAVITY:return {.35f,.80f,1.f,1};
    case RIOT_EVENT_SPEED_DEMON:return {1.f,.83f,.20f,1};
    case RIOT_EVENT_EARTHQUAKE:return {1.f,.57f,.25f,1};
    case RIOT_EVENT_REVERSE_CONTROLS:return {.95f,.42f,.85f,1};
    case RIOT_EVENT_BOUNCY_WORLD:return {.45f,1.f,.66f,1};
    case RIOT_EVENT_DOUBLE_EXPLOSIONS:return {1.f,.38f,.20f,1};
    case RIOT_EVENT_ROCKET_RAIN:return {1.f,.62f,.22f,1};
    case RIOT_EVENT_SLOW_MOTION:return {.43f,.82f,.84f,1};
    case RIOT_EVENT_INSTANT_RELOAD:return {1.f,.55f,.28f,1};
    default:return {.42f,.77f,.83f,1};
    }
}
void eventIcon(HUD& h,float x,float y,float r,int kind,const Vec4& color) {
    // Lightweight vector badges stay sharp at every HUD scale. Their motion
    // is a slow breathing outline, never a full-screen flash or strobe.
    for(int i=0;i<6;i++) {
        const float a=PI/3*i-PI/6,b=a+PI/3;
        h.line(x+std::cos(a)*r,y+std::sin(a)*r,x+std::cos(b)*r,y+std::sin(b)*r,1.6f,color);
    }
    if(kind==RIOT_EVENT_BLACKOUT) {
        for(int i=0;i<12;i++) {const float a=PI*.45f+PI*1.5f*i/12,b=a+PI*1.5f/12;
            h.line(x+std::cos(a)*r*.60f,y+std::sin(a)*r*.60f,x+std::cos(b)*r*.60f,y+std::sin(b)*r*.60f,2,color);}
        h.line(x-r*.08f,y-r*.61f,x+r*.27f,y,2,color);
        h.line(x+r*.27f,y,x+r*.12f,y+r*.57f,2,color);
    } else if(kind==RIOT_EVENT_REVERSE_CONTROLS) {
        h.line(x-r*.55f,y-r*.20f,x+r*.5f,y-r*.20f,2,color);
        h.line(x-r*.55f,y-r*.20f,x-r*.22f,y-r*.46f,2,color);
        h.line(x+r*.55f,y+r*.20f,x-r*.5f,y+r*.20f,2,color);
        h.line(x+r*.55f,y+r*.20f,x+r*.22f,y+r*.46f,2,color);
    } else {
        h.line(x+r*.12f,y-r*.65f,x-r*.30f,y,2,color);
        h.line(x-r*.30f,y,x+r*.27f,y,2,color);
        h.line(x+r*.27f,y,x-r*.10f,y+r*.64f,2,color);
    }
}
}

void Game::rocketRiotHud() {
    if(!rocketArenaOn()||pvpm.over||state==ST_MENU)return;
    const bool knockoutMode=knockoutOn();
    const bool kickoff=knockoutMode&&knockout.kickoff>0;
    auto eventHint=[&](){
        if(knockoutMode)switch(riotEvents.kind){
        case RIOT_EVENT_DOUBLE_EXPLOSIONS:return "9 METRE BLASTS / FIND SOLID COVER";
        case RIOT_EVENT_LOW_GRAVITY:return "DOUBLE JUMP HEIGHT / SLOW FALLS";
        case RIOT_EVENT_EARTHQUAKE:return "EXTREME QUAKES / KEEP YOUR FOOTING";
        }
        return rocketRiotEventHint(riotEvents.kind);
    };
    const auto L=hudLayout((float)width,(float)height);const float u=L.ui;
    const auto* me=pvpm.find(pvpLocalId());const int kills=me?me->kills:0;
    int best=0;for(const auto& p:pvpm.pl)if(p.present&&p.id!=pvpLocalId())best=std::max(best,p.kills);
    const int phase=riotEvents.phase();
    const int displayEvent=riotEvents.serial*3+phase;
    if(riotSeenEpoch!=pvpm.epoch) {riotSeenEpoch=pvpm.epoch;riotSeenEvent=-1;riotSeenScore=kills;riotScorePulse=0;riotAnnounce=0;}
    if(riotSeenEvent!=displayEvent) {
        riotSeenEvent=displayEvent;riotAnnounce=phase>0?2.6f:0;
        if(!mute&&!pvpm.riotWaiting&&phase>0)audio.play(phase==1?SND_UI:SND_EQUIP,phase==1?.32f:.42f,0,phase==1?.80f:1.10f);
    }
    if(kills>riotSeenScore) {riotSeenScore=kills;riotScorePulse=.65f;}
    if(state!=ST_PAUSE) {
        riotScorePulse=std::max(0.f,riotScorePulse-frameTime);
        if(!hfx.pvpKill.active())riotAnnounce=std::max(0.f,riotAnnounce-frameTime);
    }
    if(wpnMenuOpen||gadgetPickOpen||upg.open||scopeFade>.5f)return;
    const Vec4 white(.95f,.97f,.98f,1),dim(.65f,.76f,.80f,1),cyan(.25f,.94f,.91f,1),red(1,.34f,.22f,1);
    const Vec4 ink=pvpm.riotWaiting?dim:phase?eventInk(riotEvents.kind):cyan;
    const auto& panel=L[HE_BOSS];
    hud.rect(panel.x,panel.y,panel.w,panel.h,{.012f,.023f,.032f,.94f});
    hud.rect(panel.x,panel.y,3*u,panel.h,ink);
    eventIcon(hud,panel.x+23*u,panel.y+22*u,13*u,phase?riotEvents.kind:RIOT_EVENT_NONE,ink);
    const char* title=pvpm.riotWaiting?(knockoutMode?"STADIUM / GET READY":"ROCKET RIOT / GET READY"):kickoff?"STADIUM / KICKOFF":phase?rocketRiotEventName(riotEvents.kind):knockoutMode?"STADIUM / OPEN PLAY":"ROCKET RIOT / OPEN SEASON";
    hud.text(fontSmall,panel.x+45*u,panel.y+6*u,hudFit(.37f*u,fontSmall.measure(title,.37f*u),panel.w-120*u),white,title);
    float seconds=pvpm.riotWaiting?0:std::max(0.f,(phase==1?riotEvents.beginsAt:phase==2?riotEvents.endsAt:riotEvents.nextAt)-riotEvents.clock);
    char timer[40];std::snprintf(timer,sizeof timer,"%s %02d",phase==1?"IN":phase==2?"LEFT":"NEXT",(int)std::ceil(seconds));
    if(!pvpm.riotWaiting&&!kickoff)hud.text(fontSmall,panel.r()-fontSmall.measure(timer,.27f*u)-10*u,panel.y+10*u,.27f*u,ink,timer);
    const char* hint=pvpm.riotWaiting?(knockoutMode?"WAITING FOR BOTH TEAMS":"WAITING FOR TWO PLAYERS"):kickoff?"EVENT CLOCK PAUSED FOR KICKOFF":phase?eventHint():knockoutMode?"GOAL +5 / ENEMY KILL +1 / WATCH THE NEXT EVENT":"MOST KILLS WINS / WATCH THE NEXT EVENT";
    hud.text(fontSmall,panel.x+45*u,panel.y+25*u,hudFit(.25f*u,fontSmall.measure(hint,.25f*u),panel.w-55*u),ink,hint);
    const float duration=phase==1?std::max(.01f,riotEvents.beginsAt-riotEvents.warningAt):phase==2?std::max(.01f,riotEvents.endsAt-riotEvents.beginsAt):6.f;
    if(phase)hud.rect(panel.x,panel.b()-2*u,panel.w*clampf(seconds/duration,0,1),2*u,ink);
    if(!knockoutMode) {
    hud.centered(fontSmall,width*.5f,L[HE_OBJECTIVE].y+7*u,.29f*u,pvpm.riotOvertime?red:dim,
        pvpm.riotOvertime?"SUDDEN DEATH / TAKE THE KILL LEAD":"FIVE MINUTES / MOST KILLS WINS");

    const auto& card=L[HE_TEAMMATES];
    hud.rect(card.x,card.y,card.w,110*u,{.012f,.025f,.032f,.92f});
    hud.rect(card.x,card.y,card.w,2*u,cyan);
    hud.text(fontSmall,card.x+11*u,card.y+10*u,.31f*u,cyan,"YOUR KILLS");
    hud.text(fontSmall,card.x+11*u,card.y+32*u,(.91f+.13f*riotScorePulse)*u,white,std::to_string(kills));
    char rival[48];std::snprintf(rival,sizeof rival,"BEST RIVAL  %d",best);
    hud.text(fontSmall,card.x+11*u,card.y+69*u,.27f*u,dim,rival);
    if(riotScorePulse>0)hud.text(fontSmall,card.r()-40*u,card.y+(32-12*(1-riotScorePulse/.65f))*u,.58f*u,{cyan.x,cyan.y,cyan.z,riotScorePulse/.65f},"+1");
    hud.text(fontSmall,card.x+11*u,card.y+87*u,.25f*u,riot.jumpFlash>0?cyan:dim,riot.jumpFlash>0?"BLAST JUMP / AIRBORNE":"AIM DOWN / BLAST TO JUMP");
    hud.text(fontSmall,card.x+11*u,card.y+100*u,.22f*u,dim,"EVENTS AFFECT EVERY PLAYER");
    }

    if(rocketRiotEventActive(RIOT_EVENT_ROCKET_RAIN))for(const auto& strike:riotEvents.rain) {
        if(riotEvents.clock>strike.launchAt+.9f)continue;
        const Vec4 clip=sceneFrame.vp*Vec4(strike.target+Vec3(0,.6f,0),1);
        if(clip.w<=.05f||clip.z< -clip.w||std::fabs(clip.x)>clip.w||std::fabs(clip.y)>clip.w)continue;
        const float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
        if(y< L[HE_BANNER].b()||y>height-150*u)continue;
        eventIcon(hud,x,y,10*u,RIOT_EVENT_ROCKET_RAIN,red);
        char text[32];std::snprintf(text,sizeof text,"%s %.1fs",riotEvents.clock<strike.launchAt?"CLEAR AREA":"INCOMING",std::max(0.f,strike.launchAt+.6f-riotEvents.clock));
        hud.centered(fontSmall,x,y+15*u,.25f*u,red,text);
    }
    if(phase&&riotAnnounce>0&&!pvpm.riotWaiting&&(!knockoutMode||(!kickoff&&knockout.goalPulse<=0))&&state==ST_PLAY&&!hfx.pvpKill.active()&&!keys[VK_TAB]) {
        const auto& b=L[HE_BANNER];const float enter=smoothstepf(0,.22f,2.6f-riotAnnounce),alpha=std::min(enter,riotAnnounce/.6f);
        const float y=b.y-(1-enter)*10*u;
        hud.rect(b.x,y,b.w,78*u,{.012f,.026f,.037f,.94f*alpha});
        hud.rect(b.x,y,b.w*enter,3*u,{ink.x,ink.y,ink.z,alpha});
        eventIcon(hud,b.x+32*u,y+39*u,19*u,riotEvents.kind,{ink.x,ink.y,ink.z,alpha});
        hud.text(fontSmall,b.x+64*u,y+9*u,.26f*u,{ink.x,ink.y,ink.z,alpha},phase==1?"INCOMING ARENA EVENT":"ARENA EVENT ACTIVE");
        hud.text(fontSmall,b.x+64*u,y+27*u,.57f*u,{white.x,white.y,white.z,alpha},rocketRiotEventName(riotEvents.kind));
        hud.text(fontSmall,b.x+64*u,y+57*u,.25f*u,{ink.x,ink.y,ink.z,alpha},eventHint());
    }
}

void Game::rocketRiotDrawWorld() {
    if(!rocketRiotEventActive(RIOT_EVENT_ROCKET_RAIN))return;
    static Mesh ring;
    if(!ring.indexCount&&glGenVertexArrays) {
        MeshBuilder b;
        for(int i=0;i<64;i++) {
            const float a=2*PI*i/64,z=a+2*PI/64*.82f;
            const Vec3 p(std::cos(a),0,std::sin(a)),q(std::cos(z),0,std::sin(z));
            b.addQuad(p*.983f,q*.983f,q,p,{0,1,0},{0,0},{1,0},{1,1},{0,1},{1,1,1});
        }
        ring=b.build();
    }
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);
    sceneShader.set1f("uRoughness",.8f);sceneShader.set1f("uSpecular",.02f);
    for(const auto& strike:riotEvents.rain) {
        if(riotEvents.clock>strike.launchAt+.9f)continue;
        const float warned=clampf((strike.launchAt-riotEvents.clock)/1.35f,0,1);
        const Vec3 color=lerp(Vec3(1,.25f,.08f),Vec3(1,.67f,.14f),warned);
        sceneShader.set3f("uBaseColor",color);sceneShader.set1f("uEmissive",.65f);
        sceneShader.setMat4("uModel",Mat4::translation(strike.target+Vec3(0,.055f,0))*Mat4::scaling({rocketRiotBlastRadius(),1,rocketRiotBlastRadius()}));ring.draw();
        sceneShader.setMat4("uModel",Mat4::translation(strike.target+Vec3(0,.060f,0))*Mat4::scaling({.7f+warned*1.7f,1,.7f+warned*1.7f}));ring.draw();
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}
