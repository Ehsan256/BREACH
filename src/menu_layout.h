#pragma once
#include <algorithm>

enum RowId {
    RID_NONE = 0,
    RID_PLAY, RID_SETTINGS, RID_QUIT, RID_ARSENAL,
    RID_MODE, RID_MAP, RID_WEAPON, RID_DIFF, RID_HOSTILES, RID_DEPLOY, RID_BACK,
    RID_LANMODE, RID_PERK, RID_LOBBYNAME, RID_BOTS,
    RID_SENS, RID_INVERT, RID_RESETKEYS,
    RID_MASTER, RID_SFX, RID_MUSIC, RID_VOICE,
    RID_QUALITY, RID_AUTOSCALE, RID_FOV, RID_VMFOV, RID_FPS,
    RID_CHSTYLE, RID_CHCOLOR, RID_CHSIZE, RID_DMGNUM, RID_AUTORELOAD, RID_AUTOUPGRADE, RID_SKIN,
    RID_RESUME, RID_RESTART, RID_TOMENU, RID_QUITDESK,
    RID_RAWINPUT, RID_SCOPESENS, RID_ADSTOG, RID_CROUCHTOG, RID_SPRINTTOG, RID_FX,
    RID_HUDSCALE, RID_HUDOPAC, RID_RSCALE, RID_PRESET, RID_VMPRESET, RID_VMOFFX, RID_VMOFFY, RID_VMOFFZ,
    RID_CONFIRM_YES, RID_CONFIRM_NO, RID_TEAM,
    RID_HOST, RID_JOIN, RID_HUNTCLASS, RID_MATCHSET,
    RID_CHECKPOINT_SAVE, RID_CHECKPOINT_LOAD, RID_TRANSFER_HOST,
    RID_DISPLAYMODE, RID_INFECTION_CLASS, RID_ALLWEAPONS,
    RID_AUTOTAC, RID_REDUCEMOTION, RID_SCOREBOARD,
    RID_CAMPAIGN, RID_SURVIVAL, RID_ZOMBIE, RID_DIRECTIP,
    RID_PADSENS, RID_PADDEAD, RID_PADTRIG, RID_PADCURVE, RID_PADVIBE, RID_PADINVERT,
    RID_HUDPRESET, RID_HUDMINIMAP, RID_MINISHAPE, RID_MINIROTATE, RID_HUDCOMPASS, RID_HUDFEED, RID_HUDNAMES, RID_HUDHITS, RID_HUDSTREAKS,
    RID_TEXTSIZE, RID_COLORBLIND, RID_TRAINING, RID_SINGLE_END,
    RID_KEY0 = 100, RID_MODE0 = 200, RID_MAP0 = 300,
    RID_GUIDE0 = 600,   // INFECTION GUIDE entries (infection_guide.h)
    // 500 + PvpMode: competitive mode cards
    RID_OPERATOR0 = 800, RID_PADBTN0 = 840,
    // screen-only controls (menu_screens.cpp)
    RID_NAV0 = 900, RID_SECTION0 = 920, RID_SCREEN0 = 940
};

static_assert(RID_SINGLE_END <= RID_KEY0, "row ids run into the key bindings");
enum { PG_MAIN=0, PG_PLAY=1, PG_MULTI=2, PG_SETTINGS=3, PG_ARSENAL=4, PG_LOBBY=5,
       PG_MODES=6, PG_PROFILE=7, PG_NETWORK=8, PG_MAPS=9, PG_OPERATORS=11, MENU_PAGE_COUNT=12 };   // 10 is unused: the numbers are fixed for MW4_MENUPAGE
inline int menuPageFrom(int page) { page=std::max(0,std::min(page,MENU_PAGE_COUNT-1)); return page==10?PG_MAIN:page; }   // a number from outside to a page that exists
enum { KIND_BUTTON=0, KIND_CHOICE=1, KIND_SLIDER=2, KIND_TOGGLE=3, KIND_KEY=4, KIND_TEXT=5 };
enum { TAB_CONTROLS=0, TAB_MOUSE, TAB_AUDIO, TAB_VIDEO, TAB_GAMEPLAY, TAB_HUD, TAB_ACCESS, TAB_WEAPONVIEW, TAB_INFECTION, MENU_TAB_COUNT };
static const char* const MENU_TABS[MENU_TAB_COUNT]={"CONTROLS","MOUSE & CONTROLLER","AUDIO","VIDEO","GAMEPLAY","HUD","ACCESSIBILITY","WEAPON VIEW","INFECTION GUIDE"};

// Physical client coordinates shared by rendering, input and the layout tests.
struct MenuRect {
    float x=0, y=0, w=0, h=0;
    bool contains(float mx,float my) const { return w>0 && h>0 && mx>=x && mx<x+w && my>=y && my<y+h; }
};
// The pause list (rows stacked on the left, help on the right).
struct MenuLayout {
    float ui, px, py, pw, rh, helpX, helpW;
    MenuRect row(int i) const { return {px,py+i*rh,pw,rh-6*ui}; }
};
inline MenuLayout menuLayout(float W,float H,int count) {
    MenuLayout l{};
    l.ui=std::max(.35f,std::min(W/1280.f,H/720.f));
    const float s=l.ui, margin=48*s;
    l.px=margin; l.pw=(W-2*margin)*.41f;
    l.helpX=l.px+l.pw+36*s; l.helpW=W-margin-l.helpX;
    l.py=190*s;
    l.rh=std::min(54*s,(H-300*s)/std::max(1,count));
    return l;
}
