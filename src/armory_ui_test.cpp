#include "armory_ui.h"
#include <cstdio>
#include <memory>
#include <set>
#ifndef ARMORY_UI_STANDALONE
#include "game.h"
#endif

namespace {
bool overlaps(const armory::UiRect& a,const armory::UiRect& b) {
    return a.x<b.right()-.01f && b.x<a.right()-.01f && a.y<b.bottom()-.01f && b.y<a.bottom()-.01f;
}
}
#ifndef ARMORY_UI_STANDALONE
struct ArmoryUiAccess {
    static int actions() {
        using namespace armory;
        auto savedProfile=prog::g_prof;
        bool savedDirty=prog::g_profDirty, savedReadOnly=prog::g_profReadOnly;
        int savedOperator=g_set.skin;
        prog::g_prof=prog::Profile(); prog::g_profReadOnly=true; g_set.skin=0;
        std::unique_ptr<Game> ptr(new Game());
        Game& g=*ptr; g.mute=true;g.state=ST_MENU;g.width=1280;g.height=720;
        int failed=0;
        auto check=[&](bool ok,const char* name) { if (!ok) { ++failed;logLine("[armory-ui-test] FAIL %s",name); } };
        auto action=[&](int a,int value=0) {
            g.clearGameplayInput();g.armoryUi.focusAction=a;g.armoryUi.focusValue=value;
            g.pressed[VK_RETURN]=true;g.arsenalFrame(.016f);
        };
        g.curWeapon=W_M24;g.weapons[W_M24].mag=2;g.weapons[W_M24].reserve=9;
        g.armoryOpen();
        std::string before=prog::serialize(prog::g_prof);
        action(A_WEAPON,W_M134); action(A_OPEN);
        check(before==prog::serialize(prog::g_prof)&&g.curWeapon==W_M24&&g.weapons[W_M24].mag==2&&g.weapons[W_M24].reserve==9,"browsing and opening Gunsmith preserve account and live ammunition");
        action(A_SLOT,BARREL); action(A_CANDIDATE,LONG_BARREL); action(A_APPLY);
        check(g.armoryUi.draft.attachments[BARREL]==0,"locked attachment cannot change the draft");
        grantAttachment(prog::g_prof.inventory,W_M134,LONG_BARREL);
        action(A_APPLY);
        check(g.armoryUi.draft.attachments[BARREL]==LONG_BARREL,"owned candidate enters draft");
        g.inputKey(VK_ESCAPE,true,false);
        check(g.armoryVisible()&&g.armoryUi.screen==COLLECTION&&g.armoryUi.draft.attachments[BARREL]==0,"Escape cancels an unsaved build before leaving Armory");
        action(A_PRIMARY);
        check(prog::g_prof.inventory.loadouts[0].build[0].weapon==W_M134&&prog::g_prof.inventory.active==0,"saving a build activates the matching loadout for deployment");
        check(g.armoryUi.saveFailed&&prog::g_profDirty,"read-only save exposes failure and retains dirty state");
        // RPG is on a later collection page; navigate to its visible category
        // before using the same focused controls a player can actually reach.
        action(A_CATEGORY,UI_TACTICAL);action(A_WEAPON,W_RPG);action(A_WEAPON_KEY,1);
        check(prog::g_prof.weaponKeys[1]==W_RPG&&prog::g_prof.weaponKeys[9]==W_M134,
            "Armory number-key action swaps RPG onto the requested digit");
        action(A_ACTIVATE);
        check(prog::g_prof.inventory.active==0&&g.curWeapon==W_M24&&g.weapons[W_M24].mag==2,"activation changes next spawn only");
        action(A_RENAME);g.armoryUi.nameDraft="CANCEL ME";g.inputKey(VK_ESCAPE,true,false);
        check(prog::g_prof.inventory.loadouts[0].name=="LOADOUT 1"&&!g.armoryUi.renaming,"Escape cancels rename without committing");
        action(A_RENAME);g.armoryUi.nameDraft="ALPHA";action(A_NAME_SAVE);
        check(prog::g_prof.inventory.loadouts[0].name=="ALPHA","rename commits only on Save Name");
        action(A_DUPLICATE);
        check(prog::g_prof.inventory.loadouts.size()==4&&g.armoryUi.loadout==3&&prog::g_prof.inventory.loadouts[3].name=="ALPHA","duplicate copies the selected loadout into vector storage");
        action(A_DELETE);action(A_CANCEL);
        check(prog::g_prof.inventory.loadouts.size()==4,"cancel delete keeps saved loadouts");
        action(A_DELETE);action(A_CONFIRM);
        check(prog::g_prof.inventory.loadouts.size()==3,"confirmed delete removes one slot");
        action(A_CREATE);
        check(prog::g_prof.inventory.loadouts.size()==4,"create adds a loadout");
        action(A_RENAME);g.armoryUi.nameDraft="FOCUS LOSS";g.armoryUi.dragging=true;g.armoryFocusLost();
        check(!g.armoryUi.renaming&&!g.armoryUi.dragging&&prog::g_prof.inventory.loadouts.back().name=="LOADOUT 4","focus loss cancels edit and dragging");
        g.state=ST_PAUSE;g.armoryOpen();
        action(A_EDIT_PRIMARY);g.inputKey(VK_ESCAPE,true,false);
        check(g.state==ST_PAUSE&&g.mu.pausePage==2&&g.armoryUi.screen==COLLECTION,"pause Escape first returns to collection");
        g.keys['W']=true;g.mouseDown[0]=true;g.wheelQueue=2;g.inputKey(VK_ESCAPE,true,false);
        check(g.state==ST_PAUSE&&g.mu.pausePage==0&&!g.keys['W']&&!g.mouseDown[0]&&g.wheelQueue==0,"closing Armory returns to pause and clears gameplay input");
        g.inputKey(VK_ESCAPE,true,false);
        check(g.state==ST_PLAY,"controller-style Escape resumes from pause root");
        prog::g_prof=savedProfile;prog::g_profDirty=savedDirty;prog::g_profReadOnly=savedReadOnly;g_set.skin=savedOperator;
        logLine("[armory-ui-test] action flow %d failures",failed);
        return failed;
    }
};
#endif
int runArmoryUiTests() {
    using namespace armory;
    int failures=0, checks=0;
    auto check=[&](bool ok,const char* name) {
        ++checks;
        if (!ok) {
            ++failures;
#ifdef ARMORY_UI_STANDALONE
            std::printf("[armory-ui-test] FAIL %s\n",name);
#else
            logLine("[armory-ui-test] FAIL %s",name);
#endif
        }
    };
    const float sizes[][2]={{1280,720},{1920,1080},{1024,768},{1600,900}};
    for (const auto& size:sizes) {
        UiLayout l=uiLayout(size[0],size[1]);
        check(!overlaps(l.rail,l.content)&&!overlaps(l.content,l.details),"columns stay separate at supported aspect ratios");
        check(l.content.bottom()<l.loadouts.y && l.loadouts.bottom()<l.tools.y && l.tools.bottom()<l.help.y,"bottom loadouts and actions never cover browser");
        check(l.options.bottom()<=l.content.bottom()+.1f && !overlaps(l.preview,l.options),"preview and options have separate bounds");
        check(l.cardCapacity()>=4 && l.preview.w>250 && l.preview.h>150,"cards and preview retain useful dimensions");
        UiRect r{10,20,100,30};
        check(r.contains(10,20)&&!r.contains(110,25)&&!r.contains(20,50),"shared hit rectangles have unambiguous edges");
#ifndef ARMORY_UI_STANDALONE
        prog::Profile p;
        for (int screen=0;screen<2;++screen) for (int tab=0;tab<2;++tab) for (int modal=0;modal<3;++modal) {
            UiState u; u.screen=screen; u.tab=tab; u.renaming=modal==1; u.confirm=modal==2?A_DELETE:A_NONE;
            auto controls=uiControls(u,p,l,0);
            bool bounds=true, distinct=true, unique=true;
            std::set<std::pair<int,int>> identities;
            for (int i=0;i<(int)controls.size();++i) {
                const auto& c=controls[i];
                bounds &= c.rect.x>=0 && c.rect.y>=0 && c.rect.right()<=size[0]+.1f && c.rect.bottom()<=size[1]+.1f && c.rect.w>0 && c.rect.h>0;
                unique &= identities.insert({c.action,c.value}).second;
                for (int j=0;j<i;++j) distinct &= !overlaps(c.rect,controls[j].rect);
            }
            check(bounds,"all actions fit client bounds");
            check(distinct,"all click targets are disjoint, including modal and option paging");
            check(unique,"focus identifies exactly one visible action");
        }
#endif
    }
    std::vector<UiControl> grid={{{0,0,90,40},A_FILTER,0,"ALL",""},{{100,0,90,40},A_FILTER,1,"OWNED",""},{{0,50,90,40},A_WEAPON,0,"M4",""},{{100,50,90,40},A_WEAPON,1,"M9",""}};
    check(uiNavigate(grid,0,1,0)==1 && uiNavigate(grid,0,0,1)==2,"controller follows visible row and column");
    check(uiNavigate(grid,3,-1,0)==2 && uiNavigate(grid,3,0,-1)==1,"controller can reverse every grid direction");
    check(uiNavigate({},0,1,0)==-1,"empty collection navigation is safe");
    UiState orbit;
    uiOrbit(orbit,100,100,100);
    check(std::isfinite(orbit.yaw)&&std::fabs(orbit.yaw)<=3.142f&&orbit.pitch==1.15f&&orbit.zoom==1.65f,"orbit is bounded without touching gameplay camera");
    uiOrbit(orbit,-100,-100,-100);
    check(orbit.pitch==-1.15f&&orbit.zoom==.65f,"orbit and zoom lower bounds");
    orbit.dragging=true; orbit.renaming=true; orbit.nameDraft="DRAFT"; orbit.wheel=2; orbit.confirm=A_DELETE;
    orbit.cancelTransient();
    check(!orbit.dragging&&!orbit.renaming&&orbit.wheel==0&&orbit.nameDraft.empty()&&orbit.confirm==A_NONE,"focus loss cancels drag, edit and pending action");
#ifndef ARMORY_UI_STANDALONE
    prog::Profile p;
    UiState u;
    check(uiWeaponList(u,p.inventory).size()==WEAPON_COUNT,"all registered weapons remain visible with mode restrictions");
    u.filter=FILTER_LOCKED;
    check(uiWeaponList(u,p.inventory).empty(),"default ownership does not invent weapon locks");
    u.filter=FILTER_ALL;
    std::set<int> catalog;
    for (int category=UI_AR;category<=UI_TACTICAL;++category) {
        u.category=category;
        auto list=uiWeaponList(u,p.inventory);
        check(!list.empty(),"every named category is populated");
        catalog.insert(list.begin(),list.end());
    }
    check(catalog.size()==WEAPON_COUNT,"category mapping includes legacy, WWII and Evolution entries");
    for (int w:{10,11,14,19}) {
        u.weapon=w;u.draft.weapon=w;
        auto controls=uiControls(u,p,uiLayout(1280,720),2);
        bool blocked=true;
        for (const auto& c:controls) if (c.action==A_PRIMARY||c.action==A_SECONDARY) blocked &= !c.enabled;
        check(blocked,"operator and WWII restrictions disable equip independently of ownership");
    }
    u=UiState();u.screen=GUNSMITH;u.slot=BARREL;u.candidate=LONG_BARREL;
    auto before=prog::serialize(p);
    auto candidate=uiPreviewConfig(u);
    check(candidate.attachments[BARREL]==LONG_BARREL && u.draft.attachments[BARREL]==0,"candidate preview does not mutate the draft");
    check(resolve(candidate).range>resolve(u.draft).range && resolve(candidate).ads>resolve(u.draft).ads,"comparison uses real range and ADS tradeoffs");
    auto controls=uiControls(u,p,uiLayout(1280,720),0);
    bool locked=false;
    for (const auto& c:controls) if (c.action==A_APPLY) locked=!c.enabled;
    check(locked,"locked candidate is inspectable but cannot be applied");
    check(before==prog::serialize(p),"layout, browsing, previews and comparisons never mutate profile");
    u.tab=1;u.cosmeticKind=0;u.candidate=10;
    auto skin=uiPreviewConfig(u);
    check(skin.skin==10 && resolve(skin).damage==resolve(u.draft).damage,"cosmetic preview remains statistically independent");
    failures+=ArmoryUiAccess::actions();
#endif
#ifdef ARMORY_UI_STANDALONE
    std::printf("[armory-ui-test] %d checks, %d failures\n",checks,failures);
#else
    logLine("[armory-ui-test] %d checks, %d failures",checks,failures);
#endif
    return failures;
}
#ifdef ARMORY_UI_STANDALONE
int main() { return runArmoryUiTests()?1:0; }
#endif
