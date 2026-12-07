#pragma once
#include <algorithm>

enum RowId {
    RID_NONE = 0,
    RID_PLAY, RID_MULTI, RID_SETTINGS, RID_QUIT, RID_ARSENAL,
    RID_MODE, RID_MAP, RID_WEAPON, RID_DIFF, RID_HOSTILES, RID_DEPLOY, RID_BACK,
    RID_ROLE, RID_ADDR, RID_LANMODE, RID_PVPMODE, RID_PERK, RID_LOBBYNAME, RID_BOTS,
    RID_SENS, RID_INVERT, RID_RESETKEYS,
    RID_MASTER, RID_SFX, RID_MUSIC, RID_VOICE,
    RID_QUALITY, RID_AUTOSCALE, RID_FOV, RID_VMFOV, RID_FPS,
    RID_CHSTYLE, RID_CHCOLOR, RID_CHSIZE, RID_DMGNUM, RID_AUTORELOAD, RID_AUTOUPGRADE, RID_SKIN,
    RID_RESUME, RID_RESTART, RID_TOMENU, RID_QUITDESK,
    RID_RAWINPUT, RID_SCOPESENS, RID_ADSTOG, RID_CROUCHTOG, RID_SPRINTTOG, RID_FX,
    RID_HUDSCALE, RID_HUDOPAC, RID_RSCALE, RID_PRESET, RID_VMPRESET, RID_VMOFFX, RID_VMOFFY, RID_VMOFFZ,
    RID_CONFIRM_YES, RID_CONFIRM_NO, RID_EXTRACTION, RID_TEAM, RID_WW2, RID_PROFILE,
    RID_HOST, RID_JOIN, RID_CASTEL, RID_HUNT, RID_HUNTCLASS, RID_TRAIN, RID_MATCHSET,
    RID_CHECKPOINT_SAVE, RID_CHECKPOINT_LOAD, RID_TRANSFER_HOST, RID_EVO_CHAOS,
    RID_DISPLAYMODE, RID_JUGGERNAUT, RID_ROCKET_RIOT, RID_EVO_RECON, RID_INFECTION_CLASS, RID_CHRISTMAS_STAGES, RID_INFECTION_RESPAWNS, RID_ALLWEAPONS,
    RID_AUTOTAC, RID_REDUCEMOTION, RID_SCOREBOARD, RID_MINIMAP,
    RID_KEY0 = 100, RID_MODE0 = 200, RID_MAP0 = 300
};

int menuJuggernautMap();
enum { PG_MAIN=0, PG_PLAY=1, PG_MULTI=2, PG_SETTINGS=3, PG_ARSENAL=4, PG_LOBBY=5,
       PG_MODES=6, PG_PROFILE=7, PG_NETWORK=8, PG_MAPS=9, MENU_PAGE_COUNT=10 };
enum { KIND_BUTTON=0, KIND_CHOICE=1, KIND_SLIDER=2, KIND_TOGGLE=3, KIND_KEY=4, KIND_TEXT=5 };
static constexpr int MENU_TAB_COUNT=6;
static const char* const MENU_TABS[MENU_TAB_COUNT]={"CONTROLS","AUDIO","VIDEO","GAMEPLAY","WEAPON VIEW","HUD"};

// Physical client coordinates shared by rendering, input and the layout tests.
struct MenuRect {
    float x=0, y=0, w=0, h=0;
    bool contains(float mx,float my) const { return w>0 && h>0 && mx>=x && mx<x+w && my>=y && my<y+h; }
};
struct MenuLayout {
    float ui, px, py, pw, rh, tabY, tabH, valX, trackX0, trackX1;
    float helpX, helpW, bottom;
    int capacity, body, first, columns=1;
    bool hasBack, hasDeploy;
    MenuRect back, deploy;
    MenuRect row(int i,int count) const {
        if(hasBack && i==count-1)return back;
        if(hasDeploy && i==count-2)return deploy;
        if(i<first || i>=first+capacity)return {};
        const float gap=10*ui, cw=(pw-gap*(columns-1))/columns;
        return {px+((i-first)%columns)*(cw+gap),py+((i-first)/columns)*rh,cw,rh-6*ui};
    }
};
inline MenuLayout menuLayout(int style,float W,float H,int count,bool back,bool deploy,int scroll) {
    MenuLayout l{};
    l.ui=std::max(.35f,std::min(W/1280.f,H/720.f));
    const float s=l.ui, margin=48*s, gap=36*s;
    const float total=W-2*margin;
    l.px=margin; l.pw=total*(style==0?.41f:style==2?.66f:style==3?.72f:.56f);
    l.helpX=l.px+l.pw+gap; l.helpW=W-margin-l.helpX;
    l.py=(style==2?226.f:190.f)*s;
    l.rh=(style==0?54.f:style==3?96.f:40.f)*s;
    l.columns=style==3?3:1;
    l.bottom=H-(deploy?160.f:120.f)*s;
    l.tabY=164*s; l.tabH=42*s;
    l.valX=l.px+l.pw*.73f;
    l.trackX0=l.px+l.pw*.48f; l.trackX1=l.px+l.pw*.79f;
    l.hasBack=back; l.hasDeploy=deploy;
    l.back={W-margin-144*s,82*s,144*s,40*s};
    l.deploy={l.px,H-136*s,l.pw,48*s};
    l.body=std::max(0,count-(back?1:0)-(deploy?1:0));
    l.capacity=std::max(1,(int)((l.bottom-l.py-30*s)/l.rh))*l.columns;
    l.first=std::max(0,std::min(scroll,std::max(0,l.body-l.capacity)));
    return l;
}
inline int menuVisibleScroll(const MenuLayout& l,int selected) {
    if(selected<0 || selected>=l.body)return l.first;
    const int columns=std::max(1,l.columns);
    int first=selected<l.first?selected:selected>=l.first+l.capacity?selected-l.capacity+columns:l.first;
    return (first/columns)*columns;
}
