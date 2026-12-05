#include "game.h"
#include "armory_ui.h"
#include "armory_preview.h"
#include "menu_layout.h"
#include <cstdio>
#include <cstdlib>

namespace armory {
namespace {
const char* categories[] = {"ASSAULT RIFLES", "SMGS", "SHOTGUNS", "SNIPERS", "LMGS", "SECONDARIES", "MELEE", "TACTICAL"};
const char* filters[] = {"ALL", "OWNED", "LOCKED"};
const Vec4 ink(.95f,.94f,.89f,1), dim(.65f,.72f,.69f,1), amber(.95f,.62f,.24f,1);
const Vec4 green(.49f,.86f,.59f,1), red(.98f,.56f,.46f,1), panel(.045f,.064f,.060f,1);

int uiCategory(const WeaponMeta& w) {
    switch (w.category) {
        case ASSAULT_RIFLE: return UI_AR;
        case SMG: return UI_SMG;
        case SHOTGUN: return UI_SHOTGUN;
        case SNIPER: return UI_SNIPER;
        case LMG: return UI_LMG;
        case PISTOL: return UI_SECONDARY;
        case MELEE: return UI_MELEE;
        default: return UI_TACTICAL;
    }
}
const Loadout& selectedLoadout(const UiState& u, const Inventory& i) {
    static const Loadout fallback;
    return u.loadout >= 0 && u.loadout < (int)i.loadouts.size() ? i.loadouts[u.loadout] : fallback;
}
std::string restriction(int w, int op) {
    const auto* m = weaponMeta(w);
    if (!m) return "UNKNOWN WEAPON";
    if (m->collection == WORLD_WAR_II) return "WWII FACTION ARSENAL ONLY";
    if (m->collection == EVOLUTION_COLLECTION) return "EVOLUTION RACE ONLY";
    if (m->collection == SIGNATURE && m->operatorId != op) return std::string("REQUIRES ") + skinName(m->operatorId);
    return "";
}
std::string partName(int id) {
    const auto* d = attachmentDef(id);
    return d ? d->name : "STOCK";
}
std::vector<int> options(const UiState& u) {
    std::vector<int> out;
    if (u.tab == 0) {
        out.push_back(0);
        for (const auto& a : attachmentDefs()) if (compatible(u.weapon,u.slot,a.id)) out.push_back(a.id);
    } else if (u.cosmeticKind == 0) {
        for (int i=0; i<prog::CAMO_COUNT; ++i) out.push_back(i);
    } else {
        for (int i=-1; i<prog::CHARM_COUNT; ++i) out.push_back(i);
    }
    return out;
}
bool candidateOwned(const UiState& u, const Inventory& inv) {
    if (u.tab == 0) return compatible(u.weapon,u.slot,u.candidate) && ownsAttachment(inv,u.weapon,u.candidate);
    return u.cosmeticKind == 0 ? ownsSkin(inv,u.weapon,u.candidate) : ownsCharm(inv,u.candidate);
}
std::string optionName(const UiState& u, int id) {
    return u.tab == 0 ? partName(id) : u.cosmeticKind == 0 ? prog::camoName(id) : id < 0 ? "NO CHARM" : prog::charmName(id);
}
std::string requirement(const UiState& u, const prog::Profile& p, int id) {
    UiState candidate = u; candidate.candidate = id;
    bool owned = candidateOwned(candidate,p.inventory);
    if (owned) return "OWNED";
    if (u.tab == 0) {
        const auto* a = attachmentDef(id);
        return a ? std::to_string(a->xp) + " WEAPON XP" : "STOCK";
    }
    if (u.cosmeticKind == 1) return "PLAYER LEVEL " + std::to_string(prog::charmLevel(id));
    return id >= 10 ? "PLAYER LEVEL " + std::to_string(prog::camoLevelNeeded(id)) : std::to_string(prog::camoXpNeeded(id)) + " WEAPON XP";
}
int optionCapacity(const UiLayout& l) { return std::max(1,(int)((l.options.h-40*l.scale)/(48*l.scale)))*2; }
int focusIndex(const UiState& u, const std::vector<UiControl>& controls) {
    for (int i=0; i<(int)controls.size(); ++i) if (controls[i].action==u.focusAction && controls[i].value==u.focusValue) return i;
    return controls.empty() ? -1 : 0;
}
void focus(UiState& u, const UiControl& c) { u.focusAction=c.action; u.focusValue=c.value; }
void setCandidate(UiState& u) {
    u.candidate = u.tab == 0 ? u.draft.attachments[u.slot] : u.cosmeticKind == 0 ? u.draft.skin : u.draft.charm;
    u.optionPage=0;
}
void browse(UiState& u, const prog::Profile& p, int w) {
    u.weapon=w; u.equipment=-1; u.draft=WeaponConfig(); u.draft.weapon=w;
    const auto& l=selectedLoadout(u,p.inventory);
    bool found=false;
    for (int k=0; k<2; ++k) if (l.build[k].weapon==w) { u.draft=l.build[k]; found=true; break; }
    if (!found) { u.draft.skin=p.camo[w]; u.draft.charm=p.charm; normalize(u.draft,&p.inventory,OWNED); }
    u.draftChanged=false; setCandidate(u);
}
bool sameBuild(const WeaponConfig& a,const WeaponConfig& b) {
    return a.weapon==b.weapon&&a.attachments==b.attachments&&a.skin==b.skin&&a.charm==b.charm&&a.stickers==b.stickers;
}
void showNotice(UiState& u, const std::string& text) { u.notice=text; u.noticeT=6; }
bool save(UiState& u, const char* text) {
    prog::g_profDirty=true;
    if (prog::g_profReadOnly || prog::g_prof.storageReadOnly) {
        u.saveFailed=true;
        showNotice(u,"PROFILE IS READ-ONLY - CHANGES ARE NOT SAVED");
        return false;
    }
    if (!prog::saveTo(prog::g_prof,prog::profilePath())) {
        u.saveFailed=true;
        showNotice(u,"SAVE FAILED - CHECK PROFILE FOLDER, THEN RETRY SAVE");
        return false;
    }
    prog::g_profDirty=false; u.saveFailed=false;
    showNotice(u,text);
    return true;
}
// Text never shrinks below its role size; long labels ellipsize inside their own rectangle.
void text(HUD& h, const Font& f, float x, float y, float width, float scale, const Vec4& color, std::string value) {
    if (f.measure(value,scale)>width) {
        while (!value.empty() && f.measure(value+"...",scale)>width) value.pop_back();
        value+="...";
    }
    h.text(f,x,y,scale,color,value);
}
void wrapped(HUD& h, const Font& f, UiRect r, float scale, const Vec4& color, const std::string& value) {
    std::string line;
    float y=r.y, lineH=34*scale;
    size_t start=0;
    while (start<value.size() && y+lineH<=r.bottom()+.5f) {
        size_t end=value.find(' ',start); if (end==std::string::npos) end=value.size();
        std::string word=value.substr(start,end-start), next=line.empty()?word:line+" "+word;
        if (!line.empty() && f.measure(next,scale)>r.w) { text(h,f,r.x,y,r.w,scale,color,line); y+=lineH; line=word; }
        else line=next;
        start=end+1;
    }
    if (!line.empty() && y+lineH<=r.bottom()+.5f) text(h,f,r.x,y,r.w,scale,color,line);
}
void border(HUD& h, UiRect r, const Vec4& color) {
    h.rect(r.x,r.y,r.w,1,color); h.rect(r.x,r.bottom()-1,r.w,1,color);
    h.rect(r.x,r.y,1,r.h,color); h.rect(r.right()-1,r.y,1,r.h,color);
}
}

std::vector<int> uiWeaponList(const UiState& u, const Inventory& inv) {
    std::vector<int> out;
    for (const auto& w : weaponDefs()) {
        if (isRemovedWeapon(w.weapon)) continue;
        std::string name=weaponName(w.weapon);
        if(!u.search.empty()&&name.find(u.search)==std::string::npos)continue;
        bool owned=ownsWeapon(inv,w.weapon);
        if (u.category!=UI_ALL && uiCategory(w)!=u.category) continue;
        if ((u.filter==FILTER_OWNED && !owned) || (u.filter==FILTER_LOCKED && owned)) continue;
        out.push_back(w.weapon);
    }
    return out;
}
WeaponConfig uiPreviewConfig(const UiState& u) {
    WeaponConfig c=u.draft;
    if (u.screen!=GUNSMITH) return c;
    if (u.tab==0 && compatible(c.weapon,u.slot,u.candidate)) c.attachments[u.slot]=u.candidate;
    else if (u.tab==1 && u.cosmeticKind==0) c.skin=u.candidate;
    else if (u.tab==1 && u.cosmeticKind==1) c.charm=u.candidate;
    return c;
}
std::vector<UiControl> uiControls(const UiState& u, const prog::Profile& p, const UiLayout& l, int op) {
    std::vector<UiControl> c;
    const float s=l.scale,g=l.gap;
    const auto& inv=p.inventory;const auto& load=selectedLoadout(u,inv);
    auto add=[&](UiRect r,int action,int value,const std::string& label,bool selected=false,bool enabled=true,const std::string& detail="") {
        c.push_back({r,action,value,label,detail,enabled,selected});
    };
    if(u.renaming) {
        const std::string keys="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -";float w=(l.modal.w-48*s)/10;
        for(int i=0;i<int(keys.size());i++)add({l.modal.x+24*s+(i%10)*w,l.modal.y+130*s+(i/10)*43*s,w-5*s,37*s},A_NAME_KEY,keys[i],keys[i]==' '?"SPACE":std::string(1,keys[i]));
        add({l.modal.x+24*s,l.modal.bottom()-82*s,150*s,30*s},A_NAME_BACKSPACE,0,"BACKSPACE");
        add({l.modal.right()-274*s,l.modal.bottom()-48*s,116*s,32*s},A_CANCEL,0,"CANCEL");
        add({l.modal.right()-146*s,l.modal.bottom()-48*s,122*s,32*s},A_NAME_SAVE,0,"SAVE NAME",false,!u.nameDraft.empty());return c;
    }
    if(u.confirm!=A_NONE) {
        add({l.modal.x+24*s,l.modal.y+170*s,260*s,38*s},A_CANCEL,0,u.confirm==A_DISCARD?"KEEP EDITING":"CANCEL");
        add({l.modal.x+300*s,l.modal.y+170*s,276*s,38*s},A_CONFIRM,0,u.confirm==A_DISCARD?"DISCARD CHANGES":u.confirm==A_DELETE?"DELETE LOADOUT":"RESET LOADOUT");return c;
    }
    add({l.header.right()-120*s,l.header.y,120*s,34*s},A_BACK,0,"BACK");
    if(u.saveFailed)add({l.header.right()-268*s,l.header.y,136*s,34*s},A_SAVE_RETRY,0,"RETRY SAVE");
    const float x=l.rail.x,top=l.rail.y,full=l.header.w;
    if(u.screen==LOADOUT_OVERVIEW||u.screen==LOADOUT_MANAGE) {
        if(u.screen==LOADOUT_OVERVIEW) {
            const float cw=(full-g)*.5f;
            for(int slot=0;slot<2;slot++) {
                const float cx=x+slot*(cw+g);
                add({cx,top,cw,138*s},slot?A_CHANGE_SECONDARY:A_CHANGE_PRIMARY,slot,slot?"SECONDARY":"PRIMARY",false,true,weaponName(load.build[slot].weapon));
                add({cx,top+144*s,cw,36*s},slot?A_EDIT_SECONDARY:A_EDIT_PRIMARY,slot,"CUSTOMIZE WEAPON");
            }
            const float ew=(full-2*g)/3,ey=top+196*s;
            add({x,ey,ew,70*s},A_BROWSE_GEAR,0,"TACTICAL",false,true,grenadeName(load.grenade));
            add({x+ew+g,ey,ew,70*s},A_BROWSE_MELEE,0,"MELEE",false,true,load.melee?"KATANA":"COMBAT KNIFE");
            const auto* perk=prog::progPerk(load.perk);
            add({x+2*(ew+g),ey,ew,70*s},A_PERK,0,"PERK / CLICK TO CHANGE",false,true,perk?perk->name:"NONE");
            add({x,ey+86*s,240*s,38*s},A_MANAGE,0,"MANAGE SAVED LOADOUTS");
            add({x+full-280*s,ey+86*s,280*s,38*s},A_ACTIVATE,0,inv.active==u.loadout?"ACTIVE FOR NEXT SPAWN":"USE THIS LOADOUT",inv.active==u.loadout);
        } else {
            const int actions[]={A_CREATE,A_RENAME,A_DUPLICATE,A_DELETE,A_RESET,A_LEGACY};
            const char* labels[]={"CREATE LOADOUT","RENAME","DUPLICATE","DELETE LOADOUT","RESET TO DEFAULT","USE LEGACY START WEAPON"};
            for(int i=0;i<6;i++)add({x,top+i*46*s,280*s,38*s},actions[i],0,labels[i],false,(i!=0&&i!=2)||inv.loadouts.size()<MAX_LOADOUTS);
            add({x+304*s,top,280*s,38*s},A_OVERVIEW,0,"BACK TO MY LOADOUT");
            for(int slot=0;slot<10;slot++)add({x+304*s+(slot%5)*108*s,top+120*s+(slot/5)*60*s,100*s,52*s},A_WEAPON_KEY,slot,
                std::string("KEY ")+(slot<9?char('1'+slot):'0'),p.weaponKeys[slot]==u.weapon,eligible(u.weapon,op),weaponName(p.weaponKeys[slot]));
        }
        const float bw=(l.loadouts.w-88*s-(l.loadoutColumns-1)*g)/l.loadoutColumns;
        add({l.loadouts.x,l.loadouts.y+20*s,32*s,54*s},A_LOADOUT_PAGE,-1,"<",false,u.loadoutPage>0);
        for(int j=0;j<l.loadoutColumns;j++) {
            const int id=u.loadoutPage*l.loadoutColumns+j;if(id>=int(inv.loadouts.size()))break;
            add({l.loadouts.x+44*s+j*(bw+g),l.loadouts.y+20*s,bw,64*s},A_LOADOUT,id,inv.loadouts[id].name,u.loadout==id,true,inv.active==id?"ACTIVE / NEXT SPAWN":"CLICK TO VIEW");
        }
        add({l.loadouts.right()-32*s,l.loadouts.y+20*s,32*s,54*s},A_LOADOUT_PAGE,1,">",false,(u.loadoutPage+1)*l.loadoutColumns<int(inv.loadouts.size()));return c;
    }
    if(u.screen==COLLECTION) {
        add({l.rail.x,l.rail.y,l.rail.w,34*s},A_CATEGORY,UI_ALL,"ALL WEAPONS",u.category==UI_ALL);
        for(int i=0;i<8;i++)add({l.rail.x,l.rail.y+(i+1)*39*s,l.rail.w,34*s},A_CATEGORY,i,categories[i],u.category==i);
        const float sw=l.content.w*.46f,fw=(l.content.w-sw-2*g)/3;
        add({l.content.x,l.content.y,sw-g,32*s},A_SEARCH,0,u.search.empty()?"/ SEARCH":u.search+(u.searching?"_":""),u.searching);
        for(int i=0;i<3;i++)add({l.content.x+sw+i*(fw+g),l.content.y,fw,32*s},A_FILTER,i,filters[i],u.filter==i);
        std::vector<std::pair<int,int>> entries;
        for(int w:uiWeaponList(u,inv))entries.push_back({A_WEAPON,w});
        if(u.filter!=FILTER_LOCKED&&u.search.empty()) {
            if(u.category==UI_ALL||u.category==UI_MELEE)entries.push_back({A_KNIFE,0});
            if(u.category==UI_ALL||u.category==UI_TACTICAL)for(const auto& item:equipmentDefs())if(item.loadoutAllowed)entries.push_back({A_EQUIPMENT,item.id});
        }
        const int cap=l.cardCapacity(),page=std::min(u.cardPage,uiPageCount(int(entries.size()),cap)-1);
        const float cw=(l.content.w-(l.cardColumns-1)*g)/l.cardColumns,ch=(l.content.h-88*s-(l.cardRows-1)*g)/l.cardRows;
        for(int j=0;j<cap&&page*cap+j<int(entries.size());j++) {
            const auto item=entries[page*cap+j];const bool selected=item.first==A_WEAPON?u.equipment==-1&&u.weapon==item.second:u.equipment==(item.first==A_KNIFE?-2:item.second);
            add({l.content.x+(j%l.cardColumns)*(cw+g),l.content.y+44*s+(j/l.cardColumns)*(ch+g),cw,ch},item.first,item.second,item.first==A_WEAPON?weaponName(item.second):item.first==A_KNIFE?"COMBAT KNIFE":grenadeName(item.second),selected);
        }
        add({l.content.x,l.content.bottom()-32*s,86*s,30*s},A_CARD_PAGE,-1,"< PREV",false,page>0);
        add({l.content.right()-86*s,l.content.bottom()-32*s,86*s,30*s},A_CARD_PAGE,1,"NEXT >",false,page+1<uiPageCount(int(entries.size()),cap));
        const bool available=u.equipment!=-1||(ownsWeapon(inv,u.weapon)&&restriction(u.weapon,op).empty());
        if(u.equipment==-1&&weaponMeta(u.weapon)&&weaponMeta(u.weapon)->category!=MELEE)
            add({l.details.x+12*s,l.details.bottom()-88*s,l.details.w-24*s,34*s},A_OPEN,0,"CUSTOMIZE",false,available);
        add({l.details.x+12*s,l.details.bottom()-46*s,l.details.w-24*s,34*s},u.editSlot?A_SECONDARY:A_PRIMARY,u.editSlot,
            u.equipment!=-1||u.weapon==W_KATANA?"EQUIP TO LOADOUT":u.editSlot?"EQUIP SECONDARY":"EQUIP PRIMARY",false,available);
    } else {
        if(u.tab==0)for(int i=0;i<SLOT_COUNT;i++)add({l.rail.x,l.rail.y+i*48*s,l.rail.w,42*s},A_SLOT,i,slotName(i),u.slot==i,slotSupported(u.weapon,i),slotSupported(u.weapon,i)?partName(u.draft.attachments[i]):"FIXED / NOT AVAILABLE");
        else {
            add({l.rail.x,l.rail.y,l.rail.w,44*s},A_COSMETIC_KIND,0,"WEAPON SKINS",u.cosmeticKind==0);
            add({l.rail.x,l.rail.y+54*s,l.rail.w,44*s},A_COSMETIC_KIND,1,"CHARMS",u.cosmeticKind==1);
        }
        const float tw=(l.content.w-g)*.5f;
        add({l.content.x,l.content.y,tw,34*s},A_TAB,0,"ATTACHMENTS",u.tab==0);
        add({l.content.x+tw+g,l.content.y,tw,34*s},A_TAB,1,"APPEARANCE",u.tab==1);
        const float y=l.preview.bottom()+8*s;
        add({l.content.right()-144*s,y,30*s,30*s},A_ZOOM,-1,"-");
        add({l.content.right()-108*s,y,30*s,30*s},A_ZOOM,1,"+");
        add({l.content.right()-72*s,y,72*s,30*s},A_ORBIT_RESET,0,"RESET");
        const auto choices=options(u);const int cap=optionCapacity(l),page=std::min(u.optionPage,uiPageCount(int(choices.size()),cap)-1);
        const float cw=(l.options.w-g)*.5f;
        for(int j=0;j<cap&&page*cap+j<int(choices.size());j++) {
            const int id=choices[page*cap+j];
            UiState candidate=u;candidate.candidate=id;
            const int installed=u.tab==0?load.build[u.editSlot].attachments[u.slot]:u.cosmeticKind==0?load.build[u.editSlot].skin:load.build[u.editSlot].charm;
            const std::string detail=installed==id?"SAVED IN LOADOUT":candidateOwned(candidate,inv)?"CLICK TO SELECT":requirement(u,p,id);
            add({l.options.x+(j%2)*(cw+g),l.options.y+(j/2)*48*s,cw,42*s},A_CANDIDATE,id,optionName(u,id),u.candidate==id,true,detail);
        }
        add({l.content.x,l.content.bottom()-32*s,86*s,30*s},A_OPTION_PAGE,-1,"< PREV",false,page>0);
        add({l.content.right()-86*s,l.content.bottom()-32*s,86*s,30*s},A_OPTION_PAGE,1,"NEXT >",false,page+1<uiPageCount(int(choices.size()),cap));
        add({l.details.x+12*s,l.details.bottom()-46*s,l.details.w-24*s,34*s},A_SAVE_BUILD,0,u.draftChanged?"SAVE CHANGES":"NO UNSAVED CHANGES",false,u.draftChanged&&candidateOwned(u,inv)&&eligible(u.weapon,op));
    }
    return c;
}
} // namespace armory

bool Game::deathLoadoutAllowed() const {
    return !infectionOn()&&!christmasOn()&&!pvpEvolutionOn()&&!worldWarOn()&&!huntOn()&&!rocketArenaOn()&&!juggernautOn()&&
        gameMode!=MODE_EXTRACTION&&!(pvpOn()&&pvpm.mode==PVP_KNIVES);
}
bool Game::armoryVisible() const { return (state==ST_DEAD&&deathLoadoutOpen) || (state==ST_MENU && mu.page==4) || (state==ST_PAUSE && mu.pausePage==2); }

void Game::armoryOpen(int returnPage) {
    using namespace armory;
    bool failed=armoryUi.saveFailed;
    armoryUi=UiState();
    auto& u=armoryUi;
    u.initialized=true; u.returnPage=returnPage;
    if (failed && prog::g_profDirty) { u.saveFailed=true; showNotice(u,"CHANGES NOT SAVED - RETRY SAVE"); }
    u.loadout=std::max(0,prog::g_prof.inventory.active);
    u.loadout=std::min(u.loadout,std::max(0,(int)prog::g_prof.inventory.loadouts.size()-1));
    const auto& l=selectedLoadout(u,prog::g_prof.inventory);
    browse(u,prog::g_prof,l.build[0].weapon);
    UiLayout layout=uiLayout((float)width,(float)height);
    u.loadoutPage=u.loadout/layout.loadoutColumns;
    u.cardPage=u.weapon/layout.cardCapacity();
    u.focusAction=A_CHANGE_PRIMARY;u.focusValue=0;
    deathLoadoutOpen=state==ST_DEAD;
    if(deathLoadoutOpen) { captureMouse(false); prt.kc.skip(); if(auto* local=pvpm.find(pvpLocalId()))local->respawnRequested=false; }
    else if (state==ST_PAUSE) { mu.pausePage=2; mu.confirm=0; }
    else menuGo(4);
    clearGameplayInput();
}
void Game::armoryFocusLost() { armoryUi.cancelTransient(); }

void Game::armoryBack() {
    using namespace armory;
    auto& u=armoryUi;
    if(u.searching) { u.searching=false;clearGameplayInput();return; }
    if (u.renaming || u.confirm!=A_NONE) { u.cancelTransient(); clearGameplayInput(); return; }
    if(u.draftChanged&&u.screen==GUNSMITH) {
        u.confirm=A_DISCARD;u.focusAction=A_CANCEL;u.focusValue=0;clearGameplayInput();return;
    }
    if(u.screen!=LOADOUT_OVERVIEW) {
        u.screen=LOADOUT_OVERVIEW;u.search.clear();u.searching=false;u.dragging=false;
        browse(u,prog::g_prof,selectedLoadout(u,prog::g_prof.inventory).build[u.editSlot].weapon);
        u.focusAction=u.editSlot?A_CHANGE_SECONDARY:A_CHANGE_PRIMARY;u.focusValue=u.editSlot;
        clearGameplayInput();return;
    }
    u.cancelTransient(); u.initialized=false;
    if(state==ST_DEAD) { deathLoadoutOpen=false; }
    else if (state==ST_PAUSE) { mu.pausePage=0; mu.row=0; mu.selY=-1; std::vector<MenuRow> choices; menuBuildRows(choices); for(int i=0;i<(int)choices.size();i++)if(choices[i].id==RID_ARSENAL){mu.row=i;break;} }
    else { menuGo(u.returnPage); if (u.returnPage==7) { prt.uiTab=0; prt.uiRow=0; } }
    clearGameplayInput();
}

void Game::arsenalFrame(float dt) {
    using namespace armory;
    if (!armoryUi.initialized) armoryOpen();
    auto& u=armoryUi;
    auto& p=prog::g_prof;
    auto& inv=p.inventory;
    UiLayout l=uiLayout((float)width,(float)height);
    u.loadout=clampInt(u.loadout,0,std::max(0,(int)inv.loadouts.size()-1));
    u.loadoutPage=clampInt(u.loadoutPage,0,uiPageCount((int)inv.loadouts.size(),l.loadoutColumns)-1);
    if (u.noticeT>0) u.noticeT-=dt;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd,&pt)) { mu.mx=(float)pt.x; mu.my=(float)pt.y; }
    bool moved=u.mouseX>=0 && (std::fabs(mu.mx-u.mouseX)>.5f || std::fabs(mu.my-u.mouseY)>.5f);
    u.mouseX=mu.mx; u.mouseY=mu.my;
    if (pressed[VK_ESCAPE]) { armoryBack(); return; }
    auto controls=uiControls(u,p,l,g_set.skin);
    int current=focusIndex(u,controls);
    auto activate=[&](int action,int value) {
        bool mutation=false;
        const char* saved="SAVED - CHANGES APPLY AT NEXT SPAWN";
        auto choose=[&](int w) { browse(u,p,w); };
        switch (action) {
            case A_BACK: armoryBack(); return;
            case A_SEARCH: u.searching=true; break;
            case A_OVERVIEW: u.screen=LOADOUT_OVERVIEW;u.draftChanged=false;break;
            case A_MANAGE: u.screen=LOADOUT_MANAGE;break;
            case A_CHANGE_PRIMARY: case A_CHANGE_SECONDARY:
                u.editSlot=action==A_CHANGE_SECONDARY?1:0;choose(selectedLoadout(u,inv).build[u.editSlot].weapon);
                u.screen=COLLECTION;u.category=UI_ALL;u.filter=FILTER_ALL;u.search.clear();u.cardPage=0;u.focusAction=A_WEAPON;u.focusValue=u.weapon;break;
            case A_BROWSE_GEAR: case A_BROWSE_MELEE:
                u.screen=COLLECTION;u.category=action==A_BROWSE_GEAR?UI_TACTICAL:UI_MELEE;
                u.search.clear();u.cardPage=0;u.equipment=action==A_BROWSE_GEAR?selectedLoadout(u,inv).grenade:-2;break;
            case A_SAVE_BUILD: {
                if(!candidateOwned(u,inv)||!ownsWeapon(inv,u.weapon)||!eligible(u.weapon,g_set.skin))break;
                auto& load=inv.loadouts[u.loadout];
                if(load.build[1-u.editSlot].weapon==u.weapon){showNotice(u,"THIS WEAPON IS ALREADY IN THE OTHER SLOT");break;}
                load.build[u.editSlot]=u.draft;normalize(load.build[u.editSlot],&inv,OWNED);
                u.draft=load.build[u.editSlot];u.draftChanged=false;mutation=true;
                saved="WEAPON SAVED / APPLIES AT NEXT SPAWN";break;
            }
            case A_CATEGORY: u.searching=false;u.category=value; u.cardPage=0; u.screen=COLLECTION; break;
            case A_FILTER: u.filter=value; u.cardPage=0; break;
            case A_WEAPON: u.searching=false;choose(value); break;
            case A_EQUIPMENT: u.equipment=value; break;
            case A_WEAPON_KEY:
                if(!ownsWeapon(inv,u.weapon)||!restriction(u.weapon,g_set.skin).empty())break;
                if(assignWeaponKey(p.weaponKeys,value,u.weapon)) {
                    mutation=true;saved="NUMBER KEY SAVED - APPLIES IMMEDIATELY; OTHER GUNS STAY IN X MENU";
                }
                break;
            case A_KNIFE: u.equipment=-2; break;
            case A_OPEN:
                if (u.equipment!=-1 || !weaponMeta(u.weapon) || weaponMeta(u.weapon)->category==MELEE) break;
                u.screen=GUNSMITH;u.draftChanged=u.weapon!=selectedLoadout(u,inv).build[u.editSlot].weapon;u.tab=0;u.slot=OPTIC;setCandidate(u);u.focusAction=A_SLOT;u.focusValue=0;break;
            case A_SLOT: u.tab=0; u.slot=value; setCandidate(u); break;
            case A_TAB: u.tab=value; setCandidate(u); break;
            case A_COSMETIC_KIND: u.cosmeticKind=value; setCandidate(u); break;
            case A_CANDIDATE:
                u.candidate=value;
                if(candidateOwned(u,inv)) {u.draft=uiPreviewConfig(u);u.draftChanged=!sameBuild(u.draft,selectedLoadout(u,inv).build[u.editSlot]);showNotice(u,u.draftChanged?"SELECTED / CLICK SAVE CHANGES TO KEEP":"ALREADY SAVED IN THIS SLOT");}
                else showNotice(u,"LOCKED PREVIEW / "+requirement(u,p,value));
                break;
            case A_APPLY:
                if (!candidateOwned(u,inv)) { showNotice(u,"LOCKED - "+requirement(u,p,u.candidate)); break; }
                u.draft=uiPreviewConfig(u); u.draftChanged=true;
                showNotice(u,"DRAFT UPDATED - SAVE AS PRIMARY OR SECONDARY TO KEEP"); break;
            case A_PRIMARY: case A_SECONDARY: {
                auto& load=inv.loadouts[u.loadout];
                if (u.equipment==-2) load.melee=0;
                else if (u.equipment>=0) {
                    bool allowed=false;
                    for (const auto& e:equipmentDefs()) if (e.id==u.equipment && e.loadoutAllowed) allowed=true;
                    if (!allowed) break;
                    load.grenade=u.equipment;
                    if(std::find(load.gadgets.begin(),load.gadgets.end(),u.equipment)==load.gadgets.end())load.gadgets[0]=u.equipment;
                    normalizeGadgets(load.gadgets);
                } else {
                    std::string why=restriction(u.weapon,g_set.skin);
                    if (!ownsWeapon(inv,u.weapon)) { showNotice(u,"WEAPON NOT OWNED"); break; }
                    if (!why.empty()) { showNotice(u,why); break; }
                    if (weaponMeta(u.weapon)->category==MELEE) load.melee=1;
                    else {
                        int slot=action==A_PRIMARY?0:1;
                        if (load.build[1-slot].weapon==u.weapon) { showNotice(u,"ALREADY IN THE OTHER SLOT - CHOOSE A DIFFERENT WEAPON FIRST"); break; }
                        load.build[slot]=u.draft;
                        normalize(load.build[slot],&inv,OWNED);
                        u.draft=load.build[slot]; u.draftChanged=false;
                    }
                }
                u.screen=LOADOUT_OVERVIEW;
                saved="LOADOUT UPDATED / USE THIS LOADOUT TO MAKE IT ACTIVE";
                mutation=true; break;
            }
            case A_CARD_PAGE: {
                int n=(int)uiWeaponList(u,inv).size();
                if (u.filter!=FILTER_LOCKED&&u.search.empty()) {
                    if (u.category==UI_ALL || u.category==UI_MELEE) ++n;
                    if (u.category==UI_ALL || u.category==UI_TACTICAL) for (const auto& e:equipmentDefs()) if (e.loadoutAllowed) ++n;
                }
                u.cardPage=clampInt(u.cardPage+value,0,uiPageCount(n,l.cardCapacity())-1); break;
            }
            case A_OPTION_PAGE: u.optionPage=clampInt(u.optionPage+value,0,uiPageCount((int)options(u).size(),optionCapacity(l))-1); break;
            case A_LOADOUT:
                u.loadout=value;choose(selectedLoadout(u,inv).build[0].weapon);u.screen=LOADOUT_OVERVIEW;
                u.category=UI_ALL; u.filter=FILTER_ALL; u.cardPage=u.weapon/l.cardCapacity(); break;
            case A_LOADOUT_PAGE: u.loadoutPage=clampInt(u.loadoutPage+value,0,uiPageCount((int)inv.loadouts.size(),l.loadoutColumns)-1); break;
            case A_CREATE: case A_DUPLICATE: {
                int id=action==A_CREATE?createLoadout(inv):duplicateLoadout(inv,u.loadout);
                if (id<0) { showNotice(u,"LOADOUT STORAGE FULL (12 SLOTS)"); break; }
                u.loadout=id; u.loadoutPage=id/l.loadoutColumns;
                choose(inv.loadouts[id].build[0].weapon); mutation=true; break;
            }
            case A_RENAME: u.nameDraft=selectedLoadout(u,inv).name; u.renaming=true; u.focusAction=A_NAME_SAVE; u.focusValue=0; break;
            case A_NAME_KEY: if (u.nameDraft.size()<prog::NAME_MAX) u.nameDraft+=(char)value; break;
            case A_NAME_BACKSPACE: if (!u.nameDraft.empty()) u.nameDraft.pop_back(); break;
            case A_NAME_SAVE:
                if (u.nameDraft.empty()) { showNotice(u,"ENTER A LOADOUT NAME"); break; }
                renameLoadout(inv,u.loadout,u.nameDraft); u.renaming=false; mutation=true; break;
            case A_DELETE: case A_RESET: u.confirm=action; u.focusAction=A_CANCEL; u.focusValue=0; break;
            case A_CONFIRM:
                if(u.confirm==A_DISCARD) {u.confirm=A_NONE;u.draftChanged=false;armoryBack();return;}
                if (u.confirm==A_DELETE) deleteLoadout(inv,u.loadout);
                else if (u.confirm==A_RESET) { std::string name=inv.loadouts[u.loadout].name; inv.loadouts[u.loadout]=defaultLoadout(u.loadout); inv.loadouts[u.loadout].name=name; }
                else break;
                u.confirm=A_NONE; u.loadout=std::min(u.loadout,(int)inv.loadouts.size()-1);
                u.loadoutPage=u.loadout/l.loadoutColumns; choose(inv.loadouts[u.loadout].build[0].weapon); mutation=true; break;
            case A_CANCEL: u.cancelTransient(); break;
            case A_ACTIVATE: {
                const auto& load=selectedLoadout(u,inv);
                for (const auto& build:load.build) if (!eligible(build.weapon,g_set.skin)) {
                    showNotice(u,std::string(weaponName(build.weapon))+": "+restriction(build.weapon,g_set.skin)); return;
                }
                activateLoadout(inv,u.loadout); mutation=true; saved="LOADOUT ACTIVE - APPLIES AT NEXT SPAWN"; break;
            }
            case A_LEGACY: activateLoadout(inv,-1); mutation=true; saved="LEGACY START ACTIVE - SELECT START WEAPON IN MATCH SETUP"; break;
            case A_EDIT_PRIMARY: case A_EDIT_SECONDARY:
                u.editSlot=action==A_EDIT_PRIMARY?0:1;choose(selectedLoadout(u,inv).build[u.editSlot].weapon);
                u.screen=GUNSMITH;u.tab=0;u.slot=OPTIC;setCandidate(u);u.focusAction=A_SLOT;u.focusValue=OPTIC;break;
            case A_ZOOM: uiOrbit(u,0,0,value*.1f); break;
            case A_ORBIT_RESET: u.yaw=1.15f; u.pitch=-.12f; u.zoom=1; break;
            case A_SAVE_RETRY: save(u,"PROFILE SAVED - CHANGES APPLY AT NEXT SPAWN"); break;
            case A_PERK: {
                auto& v=inv.loadouts[u.loadout].perk;
                int next=(v+1)%(prog::progPerkCount()+1);
                const auto* perk=prog::progPerk(next);
                if (perk && p.level()<perk->minLevel) { showNotice(u,std::string(perk->name)+" REQUIRES LEVEL "+std::to_string(perk->minLevel)); break; }
                v=next; mutation=true; break;
            }
            default: break;
        }
        if (mutation) save(u,saved);
        if (!mute) audio.play(SND_UI_CLICK,.4f);
    };
    if(u.screen==COLLECTION&&!u.renaming&&u.confirm==A_NONE&&pressed[VK_OEM_2]) {
        u.searching=!u.searching;clearGameplayInput();return;
    }
    if(u.searching) {
        bool typed=false;
        for(int k='A';k<='Z';++k)if(pressed[k]&&u.search.size()<28){u.search+=(char)k;typed=true;}
        for(int k='0';k<='9';++k)if(pressed[k]&&u.search.size()<28){u.search+=(char)k;typed=true;}
        if(pressed[VK_OEM_MINUS]&&u.search.size()<28){u.search+='-';typed=true;}
        if(pressed[VK_SPACE]&&u.search.size()<28){u.search+=' ';typed=true;}
        if(pressed[VK_BACK]&&!u.search.empty()){u.search.pop_back();typed=true;}
        if(pressed[VK_DELETE]){u.search.clear();typed=true;}
        if(pressed[VK_RETURN]){u.searching=false;clearGameplayInput();return;}
        if(typed){u.cardPage=0;return;}
    }
    if (u.renaming) {
        for (int k='A';k<='Z';++k) if (pressed[k]) activate(A_NAME_KEY,k);
        for (int k='0';k<='9';++k) if (pressed[k]) activate(A_NAME_KEY,k);
        if (pressed[VK_SPACE]) activate(A_NAME_KEY,' ');
        if (pressed[VK_OEM_MINUS]) activate(A_NAME_KEY,'-');
        if (pressed[VK_BACK]) activate(A_NAME_BACKSPACE,0);
    } else if (u.confirm==A_NONE&&!u.searching&&(u.screen==COLLECTION||u.screen==GUNSMITH)) {
        if (u.screen==GUNSMITH) {
            if (keys['J']) uiOrbit(u,-dt,0); if (keys['L']) uiOrbit(u,dt,0);
            if (keys['I']) uiOrbit(u,0,-dt); if (keys['K']) uiOrbit(u,0,dt);
            if (pressed[VK_OEM_PLUS] || pressed[VK_ADD]) activate(A_ZOOM,1);
            if (pressed[VK_OEM_MINUS] || pressed[VK_SUBTRACT]) activate(A_ZOOM,-1);
            if (pressed['R']) activate(A_ORBIT_RESET,0);
        }
        if (pressed['Q'] || pressed['E']) {
            int dir=pressed['E']?1:-1;
            if (u.screen==COLLECTION) activate(A_CATEGORY,((u.category+1+dir+9)%9)-1);
            else activate(A_TAB,1-u.tab);
        }
        if (pressed[VK_PRIOR] || pressed[VK_NEXT]) activate(u.screen==COLLECTION?A_CARD_PAGE:A_OPTION_PAGE,pressed[VK_NEXT]?1:-1);
        if (pressed['F']&&u.screen==COLLECTION) activate(A_OPEN,0);
        if (pressed[VK_BACK]) { armoryBack(); return; }
        if (u.wheel) {
            if (u.screen==GUNSMITH && l.preview.contains(mu.mx,mu.my)) uiOrbit(u,0,0,u.wheel*.08f);
            else if (l.loadouts.contains(mu.mx,mu.my)) activate(A_LOADOUT_PAGE,u.wheel>0?-1:1);
            else activate(u.screen==COLLECTION?A_CARD_PAGE:A_OPTION_PAGE,u.wheel>0?-1:1);
            u.wheel=0;
        }
        if (u.dragging) {
            if (!keys[VK_LBUTTON]) u.dragging=false;
            else { uiOrbit(u,(mu.mx-u.dragX)*.009f,(mu.my-u.dragY)*.009f); u.dragX=mu.mx; u.dragY=mu.my; }
        }
        if (u.screen==GUNSMITH && pressed[VK_LBUTTON] && l.preview.contains(mu.mx,mu.my)) {
            u.dragging=true; u.dragX=mu.mx; u.dragY=mu.my;
        }
    }
    if((u.screen==LOADOUT_OVERVIEW||u.screen==LOADOUT_MANAGE)&&u.wheel&&!u.renaming&&u.confirm==A_NONE) {
        activate(A_LOADOUT_PAGE,u.wheel>0?-1:1);u.wheel=0;
    }
    // Shortcuts can change pages or open an editor before this frame's directional input.
    controls=uiControls(u,p,l,g_set.skin);
    current=focusIndex(u,controls);
    int dx=pressed[VK_RIGHT]?1:pressed[VK_LEFT]?-1:0, dy=pressed[VK_DOWN]?1:pressed[VK_UP]?-1:0;
    if (dx || dy) {
        current=uiNavigate(controls,current,dx,dy);
        if (current>=0) {
            focus(u,controls[current]);
            // Moving focus never changes the selected weapon, skin or attachment.
        }
    }
    if (pressed[VK_TAB] && !controls.empty()) { current=(current+(keys[VK_SHIFT]?-1:1)+(int)controls.size())%(int)controls.size(); focus(u,controls[current]); }
    if ((pressed[VK_RETURN]||(!u.searching&&!u.renaming&&pressed[VK_SPACE])) && current>=0) {
        const auto& control=controls[current];
        if (control.enabled) activate(control.action,control.value);
        else showNotice(u,control.action==A_APPLY?"LOCKED - "+requirement(u,p,u.candidate):"UNAVAILABLE - CHECK WEAPON RESTRICTIONS");
        return;
    }
    if (!u.dragging) for (const auto& control:controls) if (control.action!=A_NONE&&control.rect.contains(mu.mx,mu.my)) {
        // Hover is drawn independently; only this click selects a candidate.
        if (clicked || pressed[VK_LBUTTON]) {
            focus(u,control);
            if (control.enabled) activate(control.action,control.value);
            else showNotice(u,control.action==A_APPLY?"LOCKED - "+requirement(u,p,u.candidate):"UNAVAILABLE - CHECK WEAPON RESTRICTIONS");
        }
        break;
    }
}


void Game::arsenalDraw() {
    using namespace armory;
    auto& u=armoryUi;const auto& p=prog::g_prof;const auto& inv=p.inventory;
    const auto& load=selectedLoadout(u,inv);const UiLayout l=uiLayout(float(width),float(height));
    const float s=l.scale;const bool overview=u.screen==LOADOUT_OVERVIEW,manage=u.screen==LOADOUT_MANAGE;
    bakeWeaponIcons();
    hud.rect(0,0,float(width),float(height),Vec4(.018f,.026f,.030f,deathLoadoutOpen?.96f:1.f));
    menuNavigationDraw();
    const char* heading=overview?"MY LOADOUT":manage?"MANAGE LOADOUTS":u.screen==COLLECTION?"CHOOSE YOUR WEAPON":"CUSTOMIZE WEAPON";
    text(hud,fontBig,l.header.x,l.header.y,l.header.w-300*s,.52f*s,ink,heading);
    std::string path=load.name;
    if(u.screen==GUNSMITH||u.screen==COLLECTION)path+=" / "+std::string(u.editSlot?"SECONDARY":"PRIMARY")+" / "+weaponName(u.weapon);
    else path+=inv.active==u.loadout?" / ACTIVE FOR NEXT SPAWN":" / SAVED KIT / USE THIS LOADOUT TO ACTIVATE";
    if(deathLoadoutOpen)path+=" / BACK THEN SPACE TO DEPLOY";
    text(hud,fontSmall,l.header.x,l.header.y+44*s,l.header.w,.42f*s,dim,path);
    hud.rect(l.header.x,l.header.bottom(),l.header.w,1,Vec4(.17f,.22f,.23f,1));
    auto icon=[&](int weapon,UiRect r,float alpha=1.f) {
        if(!texWeaponIcon||weapon<0||weapon>=WEAPON_COUNT)return;
        const float ih=std::min(r.h,r.w*.5f),iw=ih*2;
        hud.setTextureRGBA(texWeaponIcon);
        hud.rectTex(r.x+(r.w-iw)*.5f,r.y+(r.h-ih)*.5f,iw,ih,weaponIconUV[weapon][0],weaponIconUV[weapon][1],weaponIconUV[weapon][2],weaponIconUV[weapon][3],Vec4(1,1,1,alpha));
        hud.setTexture(hud.whiteTex);
    };
    if(!u.renaming&&u.confirm==A_NONE) {
        if(overview||manage) {
            text(hud,fontSmall,l.loadouts.x,l.loadouts.y-5*s,l.loadouts.w,.36f*s,dim,"SAVED LOADOUTS / CLICK A KIT TO VIEW IT");
            if(manage) {
                const float x=l.rail.x+304*s,y=l.rail.y+64*s;
                text(hud,fontSmall,x,y,l.header.w-320*s,.46f*s,ink,"ADVANCED / NUMBER-KEY SHORTCUTS");
                text(hud,fontSmall,x,y+24*s,l.header.w-320*s,.36f*s,dim,"ASSIGN "+std::string(weaponName(u.weapon))+" TO A QUICK KEY");
                wrapped(hud,fontSmall,{x,y+198*s,l.header.w-330*s,70*s},.42f*s,dim,"Saved loadouts keep their own weapons. Quick keys only change selection shortcuts; they do not refill ammo or edit a deployed build.");
            }
        } else {
            hud.rect(l.details.x,l.details.y,l.details.w,l.details.h,panel);
            const float x=l.details.x+14*s,w=l.details.w-28*s;float y=l.details.y+14*s;
            const std::string title=u.equipment==-2?"COMBAT KNIFE":u.equipment>=0?grenadeName(u.equipment):weaponName(u.weapon);
            text(hud,fontSmall,x,y,w,.57f*s,ink,title);y+=27*s;
            const std::string why=u.equipment==-1?restriction(u.weapon,g_set.skin):"";
            text(hud,fontSmall,x,y,w,.36f*s,why.empty()?green:amber,why.empty()?(u.equipment!=-1||ownsWeapon(inv,u.weapon)?"AVAILABLE FOR YOUR LOADOUT":"WEAPON NOT OWNED"):why);y+=26*s;
            if(u.equipment==-1) {
                const auto config=u.screen==GUNSMITH?uiPreviewConfig(u):u.draft;
                const auto next=resolve(config),base=resolve(load.build[u.editSlot]);
                if(u.screen==COLLECTION){icon(u.weapon,{x,y,w,80*s});y+=90*s;}
                text(hud,fontSmall,x,y,w,.35f*s,dim,u.screen==GUNSMITH?"COMPARED WITH YOUR SAVED BUILD":"WEAPON PERFORMANCE");y+=25*s;
                auto stat=[&](const char* name,float value,float previous,const char* unit,int decimals,bool higher) {
                    char b[96];snprintf(b,sizeof b,"%.*f%s",decimals,value,unit);
                    text(hud,fontSmall,x,y,w*.47f,.37f*s,dim,name);
                    text(hud,fontSmall,x+w*.48f,y,w*.52f,.41f*s,ink,b);y+=20*s;
                    if(u.screen==GUNSMITH&&std::fabs(value-previous)>.001f) {
                        const float delta=value-previous;snprintf(b,sizeof b,"%+.*f%s",decimals,delta,unit);
                        text(hud,fontSmall,x+w*.48f,y,w*.52f,.32f*s,(delta>0)==higher?green:red,b);y+=16*s;
                    }
                    y+=7*s;
                };
                stat("DAMAGE",next.damage,base.damage,"",1,true);
                stat("FIRE RATE",next.rpm,base.rpm," RPM",0,true);
                stat("MAGAZINE",float(next.magazine),float(base.magazine)," RDS",0,true);
                stat("TIME TO AIM",next.ads*1000,base.ads*1000," MS",0,false);
                stat("RECOIL",next.recoil,base.recoil," X",2,false);
                if(u.screen==GUNSMITH) {
                    std::string description;
                    if(u.tab==0){const auto* part=attachmentDef(u.candidate);description=part?part->description:"Original factory part. No attachment modifiers.";}
                    else description=u.cosmeticKind==0?"Appearance only. Weapon skins do not change damage or handling.":"Appearance only. Charms do not change weapon performance.";
                    const float limit=l.details.bottom()-108*s;
                    if(y+55*s<limit) {text(hud,fontSmall,x,y,w,.30f*s,dim,"LOWER AIM TIME / RECOIL IS BETTER");y+=20*s;}
                    if(y+36*s<limit)wrapped(hud,fontSmall,{x,y,w,limit-y},.35f*s,dim,description);
                    text(hud,fontSmall,x,l.details.bottom()-88*s,w,.35f*s,u.draftChanged?amber:dim,
                         candidateOwned(u,inv)?u.draftChanged?"UNSAVED CHANGES":"BUILD IS SAVED":"LOCKED PREVIEW / NOT EQUIPPED");
                }
            } else {
                wrapped(hud,fontSmall,{x,y,w,140*s},.43f*s,dim,"Click Equip to save this item to the selected loadout. Your current life and supplies remain unchanged.");
            }
            if(u.screen==GUNSMITH) {
                hud.rect(l.preview.x,l.preview.y,l.preview.w,l.preview.h,Vec4(.05f,.07f,.075f,1));
                hud.flush();
                const auto config=uiPreviewConfig(u);
                const GLuint preview=armoryPreviewTexture(*this,config,u.yaw,u.pitch,u.zoom,int(l.preview.w),int(l.preview.h));
                if(preview){hud.setTextureRGBA(preview);hud.rectTex(l.preview.x,l.preview.y,l.preview.w,l.preview.h,0,1,1,0,Vec4(1,1,1,1));hud.setTexture(hud.whiteTex);}
                else icon(u.weapon,l.preview);
                text(hud,fontSmall,l.preview.x,l.preview.bottom()+15*s,l.preview.w-160*s,.32f*s,dim,"DRAG TO ROTATE / WHEEL TO ZOOM");
                const std::string label=u.tab==0?slotName(u.slot):u.cosmeticKind==0?"WEAPON SKINS":"CHARMS";
                text(hud,fontSmall,l.preview.x+10*s,l.preview.y+9*s,l.preview.w-20*s,.36f*s,dim,label);
            } else {
                const auto weapons=uiWeaponList(u,inv);
                if(weapons.empty()&&!u.search.empty())wrapped(hud,fontSmall,{l.content.x+16*s,l.content.y+70*s,l.content.w-32*s,120*s},.48f*s,dim,"No matching weapons. Clear the search or choose another category.");
                text(hud,fontSmall,l.content.x+98*s,l.content.bottom()-25*s,l.content.w-196*s,.34f*s,dim,std::to_string(weapons.size())+" WEAPONS / PAGE "+std::to_string(u.cardPage+1));
            }
        }
    } else {
        hud.rect(0,62*s,float(width),float(height)-62*s,Vec4(0,0,0,.62f));
        hud.rect(l.modal.x,l.modal.y,l.modal.w,l.modal.h,panel);border(hud,l.modal,amber);
        const std::string title=u.renaming?"RENAME LOADOUT":u.confirm==A_DISCARD?"DISCARD UNSAVED CHANGES?":u.confirm==A_DELETE?"DELETE LOADOUT?":"RESET LOADOUT?";
        text(hud,fontBig,l.modal.x+24*s,l.modal.y+18*s,l.modal.w-48*s,.39f*s,ink,title);
        if(u.renaming) {
            hud.rect(l.modal.x+24*s,l.modal.y+77*s,l.modal.w-48*s,38*s,Vec4(.025f,.04f,.035f,1));
            text(hud,fontSmall,l.modal.x+36*s,l.modal.y+84*s,l.modal.w-72*s,.62f*s,ink,u.nameDraft+"_");
            text(hud,fontSmall,l.modal.x+24*s,l.modal.bottom()-108*s,l.modal.w-48*s,.36f*s,dim,"TYPE A NAME OR CLICK THE KEYS BELOW");
        } else wrapped(hud,fontSmall,{l.modal.x+24*s,l.modal.y+80*s,l.modal.w-48*s,70*s},.48f*s,dim,
            u.confirm==A_DISCARD?"Your saved weapon will stay unchanged. Keep editing to return to the Save Changes button.":u.confirm==A_DELETE?"Remove "+load.name+"? The last loadout resets to a default kit instead.":"Restore the default equipment in "+load.name+"?");
    }
    const auto controls=uiControls(u,p,l,g_set.skin);const int current=focusIndex(u,controls);
    for(int index=0;index<int(controls.size());index++) {
        const auto& c=controls[index];const auto& r=c.rect;
        const bool hover=c.action!=A_NONE&&r.contains(mu.mx,mu.my),focused=index==current;
        const bool primary=c.action==A_SAVE_BUILD||(c.action==A_ACTIVATE&&!c.selected);
        const bool weaponCard=c.action==A_WEAPON||c.action==A_KNIFE||c.action==A_EQUIPMENT;
        hud.rect(r.x,r.y,r.w,r.h,primary&&c.enabled?Vec4(.25f,.19f,.11f,1):c.selected?Vec4(.16f,.15f,.11f,1):hover?Vec4(.10f,.13f,.14f,1):Vec4(.055f,.075f,.08f,1));
        if(c.selected)hud.rect(r.x,r.y,3*s,r.h,amber);
        if(focused)border(hud,r,Vec4(.48f,.56f,.57f,1));else if(hover)border(hud,r,Vec4(.24f,.32f,.33f,1));
        const Vec4 color=c.enabled?ink:dim;
        if(c.action==A_CHANGE_PRIMARY||c.action==A_CHANGE_SECONDARY) {
            const int slot=c.value;
            text(hud,fontSmall,r.x+18*s,r.y+13*s,r.w-36*s,.38f*s,dim,c.label);
            text(hud,fontSmall,r.x+18*s,r.y+38*s,r.w-36*s,.62f*s,ink,c.detail);
            icon(load.build[slot].weapon,{r.x+r.w*.42f,r.y+57*s,r.w*.54f,72*s});
            text(hud,fontSmall,r.x+18*s,r.bottom()-27*s,r.w*.42f,.34f*s,amber,"CLICK TO CHANGE WEAPON");
        } else if(weaponCard) {
            text(hud,fontSmall,r.x+10*s,r.y+8*s,r.w-20*s,.43f*s,color,c.label);
            if(c.action==A_WEAPON) {
                icon(c.value,{r.x+7*s,r.y+29*s,r.w-14*s,std::max(20*s,r.h-54*s)});
                const std::string status=load.build[u.editSlot].weapon==c.value?"IN THIS SLOT":!restriction(c.value,g_set.skin).empty()?"MODE / OPERATOR RESTRICTION":ownsWeapon(inv,c.value)?"AVAILABLE":"LOCKED";
                text(hud,fontSmall,r.x+10*s,r.bottom()-19*s,r.w-20*s,.30f*s,dim,status);
            } else text(hud,fontSmall,r.x+10*s,r.y+41*s,r.w-20*s,.32f*s,green,"LOADOUT EQUIPMENT");
        } else if(c.action==A_LOADOUT) {
            const auto& kit=inv.loadouts[c.value];
            text(hud,fontSmall,r.x+10*s,r.y+6*s,r.w-20*s,.43f*s,color,c.label);
            text(hud,fontSmall,r.x+10*s,r.y+25*s,r.w-20*s,.33f*s,dim,std::string(weaponName(kit.build[0].weapon))+" / "+weaponName(kit.build[1].weapon));
            text(hud,fontSmall,r.x+10*s,r.y+43*s,r.w-20*s,.31f*s,c.value==inv.active?green:dim,c.detail);
        } else {
            const float ty=r.y+(c.detail.empty()?(r.h-13*s)*.5f:7*s);
            text(hud,fontSmall,r.x+10*s,ty,r.w-20*s,c.action==A_CANDIDATE?.40f*s:.39f*s,color,c.label);
            if(!c.detail.empty())text(hud,fontSmall,r.x+10*s,r.y+26*s,r.w-20*s,.32f*s,dim,c.detail);
        }
    }
    if(u.noticeT>0||u.saveFailed) {
        hud.rect(l.help.x,l.help.y-25*s,l.help.w,22*s,panel);
        text(hud,fontSmall,l.help.x+10*s,l.help.y-21*s,l.help.w-20*s,.36f*s,u.saveFailed?red:amber,u.notice);
    }
    text(hud,fontSmall,l.help.x,l.help.y,l.help.w,.35f*s,dim,
         u.screen==GUNSMITH?"CLICK AN ITEM TO SELECT / SAVE CHANGES TO KEEP / ESC BACK":"CLICK TO SELECT / ENTER TO CONFIRM / ESC BACK");
}
