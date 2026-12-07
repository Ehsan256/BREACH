#pragma once
#include "menu_layout.h"
#include "render.h"

// Shared client-coordinate chrome for the front end. In-match screens keep
// their contextual Back action instead of offering links that leave a match.
inline float menuUiScale(float width,float height) {
    return std::max(.35f,std::min(width/1280.f,height/720.f));
}
inline MenuRect menuSectionRect(float width,float height,int section) {
    const float s=menuUiScale(width,height),start=216*s;
    return {start+section*142*s,12*s,136*s,38*s};
}
static constexpr int MENU_SECTION_COUNT=6;
static const char* const MENU_SECTION_NAMES[MENU_SECTION_COUNT]={"PLAY","MULTIPLAYER","LOADOUTS","OPERATORS","PROFILE","SETTINGS"};
inline int menuSectionForPage(int page) {
    if(page==PG_ARSENAL)return 2;
    if(page==PG_OPERATORS)return 3;
    if(page==PG_PROFILE)return 4;
    if(page==PG_SETTINGS)return 5;
    if(page==PG_NETWORK||page==PG_MULTI||page==PG_LOBBY)return 1;
    return 0;
}
inline void drawMenuSections(HUD& hud,const Font& font,float width,float height,int page,bool inMatch,float mx,float my) {
    const float s=menuUiScale(width,height);
    const Vec4 ink(.94f,.95f,.93f,1),dim(.61f,.66f,.65f,1),accent(.95f,.62f,.24f,1);
    hud.rect(0,0,width,62*s,{.014f,.021f,.024f,1});
    hud.rect(32*s,17*s,3*s,24*s,accent);
    hud.text(font,46*s,18*s,.64f*s,ink,"BREACH");
    if(inMatch) {hud.text(font,216*s,23*s,.4f*s,dim,"IN MATCH / ESC TO RETURN");return;}
    for(int i=0;i<MENU_SECTION_COUNT;i++) {
        const auto r=menuSectionRect(width,height,i);
        const bool active=menuSectionForPage(page)==i,hover=r.contains(mx,my);
        if(active||hover)hud.rect(r.x,r.y,r.w,r.h,active?Vec4(.14f,.13f,.10f,1):Vec4(.06f,.08f,.085f,1));
        hud.centered(font,r.x+r.w*.5f,r.y+11*s,.42f*s,active?ink:dim,MENU_SECTION_NAMES[i]);
        if(active)hud.rect(r.x,r.y+r.h-2*s,r.w,2*s,accent);
    }
}
