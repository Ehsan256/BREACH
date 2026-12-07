#include "game.h"
#include "menu_layout.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include "pad.h"
#include <algorithm>
#include <sstream>
#include <map>

// One resolver supplies both card artwork and the highlighted preview. These
// are representative authored battlefields, not a change to the match map.
int menuArtworkMap(int row,int current) {
    if(row>=RID_MAP0&&row<RID_MAP0+mapDefCount())return row-RID_MAP0;
    if(row==RID_CASTEL||row==500+PVP_CASTEL)return woodenPalaceMapId();
    if(row==RID_TRAIN||row==500+PVP_TRAIN)return trainMapId();
    if(row==RID_WW2||row==500+PVP_WW2)return worldWarMapId();
    if(row==RID_HUNT||row==500+PVP_HUNT)return huntDefaultMap();
    if(row==RID_JUGGERNAUT||row==500+PVP_JUGGERNAUT)return menuJuggernautMap();
    if (row == 500 + PVP_INFECTION) return MAP_NIGHT;
    if(row==500+PVP_CHRISTMAS)return christmasMapId();
    if(row==500+PVP_KNOCKOUT)return knockoutMapId();
    if(row==RID_ROCKET_RIOT||row==500+PVP_ROCKET_RIOT)return rocketRiotMapId();
    if(row==RID_EXTRACTION||row==RID_MODE0+MODE_EXTRACTION){extern int extractionMapId();return extractionMapId();}
    if(row==RID_MODE0+MODE_SURVIVAL)return 0;
    if(row==RID_MODE0+MODE_PRACTICE)return 2;
    if(row==RID_MODE0+MODE_ZOMBIE)return 3;
    if(row>=500&&row<500+PVP_COUNT) {
        static const char* keys[PVP_COUNT]={"shoothouse","rust","foundry","sirocco","shipment","raid","nuketown","","","","","highrise","shipment","rocket_riot"};
        if(const auto* map=mapDefByKey(keys[row-500]))return map->id;
    }
    return current;
}

namespace {
const Vec4 INK(.95f,.94f,.89f,1), DIM(.68f,.74f,.71f,1), ACCENT(.95f,.62f,.24f,1);
const Vec4 PANEL(.025f,.038f,.035f,.97f), LINE(.19f,.24f,.21f,1);
// Small, immutable battlefield captures are loaded once. Browsing never builds
// a level or changes the selected match. The plain panel remains the fallback.
const Texture& menuMapArt(int map) {
    static std::map<int,Texture> cache;
    auto found=cache.find(map);
    if(found!=cache.end())return found->second;
    std::string path="assets/ui/maps/"+std::to_string(map)+".png";
    Texture tex=loadTextureFile(path.c_str(),false,true);
    if(!tex.id)tex=loadTextureFile(("../"+path).c_str(),false,true);
    return cache.emplace(map,tex).first->second;
}
void menuArt(HUD& hud,int map,float x,float y,float w,float h,float alpha=1) {
    const auto& tex=menuMapArt(map);
    hud.rect(x,y,w,h,Vec4(.09f,.12f,.11f,alpha));
    if(!tex.id)return;
    float ar=(float)tex.w/std::max(1,tex.h), box=w/std::max(1.f,h);
    float u=(1-std::min(1.f,box/ar))*.5f,v=(1-std::min(1.f,ar/box))*.5f;
    hud.setTextureRGBA(tex.id);
    hud.rectTex(x,y,w,h,u,v,1-u,1-v,Vec4(1,1,1,alpha));
    hud.setTexture(hud.whiteTex);
}
}
// Map art for the loading card and the post-match vote.
void drawMapArt(HUD& hud,int map,float x,float y,float w,float h,float alpha) { menuArt(hud,map,x,y,w,h,alpha); }
namespace {
// Small objective emblems are drawn natively over the renderer-captured scene.
// They remain crisp at both card and preview sizes, with no new raster assets.
void modeObjective(HUD& hud,int row,float x,float y,float size) {
    int mode=row>=500&&row<500+PVP_COUNT?row-500:-1;
    if(row==RID_JUGGERNAUT)mode=PVP_JUGGERNAUT;
    if(row==RID_ROCKET_RIOT)mode=PVP_ROCKET_RIOT;
    if(mode<0&&!(row>=RID_MODE0&&row<RID_MODE0+MODE_COUNT))return;
    const Vec4 ink(.95f,.94f,.89f,1),shadow(.015f,.024f,.02f,.87f),amber(.95f,.62f,.24f,1);
    hud.rect(x,y,size,size,shadow);
    const float u=size/48.f;
    auto line=[&](float a,float b,float c,float d){hud.line(x+a*u,y+b*u,x+c*u,y+d*u,2*u,ink);};
    auto rect=[&](float a,float b,float w,float h){hud.rect(x+a*u,y+b*u,w*u,h*u,ink);};
    auto diamond=[&](float a,float b,float r){line(a,b-r,a+r,b);line(a+r,b,a,b+r);line(a,b+r,a-r,b);line(a-r,b,a,b-r);};
    if(mode==PVP_TDM) {for(int i=0;i<2;i++){rect(9+i*21,11,8,8);rect(7+i*21,23,12,14);}line(22,14,26,34);}
    else if(mode==PVP_FFA) {diamond(24,24,15);rect(20,15,8,8);rect(18,26,12,9);}
    else if(mode==PVP_DOM) {diamond(12,24,7);diamond(24,24,7);diamond(36,24,7);}
    else if(mode==PVP_SND) {rect(15,18,20,19);line(22,18,22,12);line(22,12,30,9);line(30,9,35,12);hud.rect(x+23*u,y+24*u,4*u,7*u,amber);}
    else if(mode==PVP_KC) {line(12,12,25,12);line(25,12,29,17);line(29,17,29,33);line(29,33,12,33);line(12,33,12,12);rect(15,16,3,3);line(23,27,29,33);line(29,33,38,21);}
    else if (mode == PVP_INFECTION) { line(7,36,15,12); line(19,40,27,8); line(31,36,40,11); }
    else if(mode==PVP_CHRISTMAS){diamond(24,17,11);line(24,3,24,44);line(6,18,42,30);line(6,30,42,18);rect(12,36,24,6);}
    else if(mode==PVP_KNOCKOUT) {diamond(24,24,13);rect(4,15,6,18);rect(38,15,6,18);line(16,24,32,24);line(24,16,24,32);}
    else if(mode==PVP_ROCKET_RIOT) {diamond(24,24,18);rect(20,13,8,20);line(20,13,24,7);line(24,7,28,13);line(20,31,16,38);line(28,31,32,38);line(24,35,24,42);}else if(mode==PVP_HP) {diamond(24,24,15);diamond(24,24,8);rect(21,21,6,6);}
    else if(mode==PVP_EVOLUTION) {for(int i=0;i<3;i++){line(12,31-i*8,24,23-i*8);line(24,23-i*8,36,31-i*8);}}
    else if(mode==PVP_WW2) {line(10,12,38,36);line(38,12,10,36);rect(9,8,6,11);rect(33,8,6,11);}
    else if(mode==PVP_CASTEL) {rect(10,20,28,18);rect(10,10,6,12);rect(21,13,6,9);rect(32,10,6,12);hud.rect(x+20*u,y+28*u,8*u,10*u,shadow);}
    else if(mode==PVP_HUNT) {diamond(24,24,13);line(24,7,24,17);line(24,31,24,41);line(7,24,17,24);line(31,24,41,24);}
    else if(mode==PVP_TRAIN) {rect(13,10,22,25);hud.rect(x+17*u,y+14*u,14*u,9*u,shadow);line(18,35,11,41);line(30,35,37,41);rect(17,28,4,3);rect(27,28,4,3);}
    else if(mode==PVP_KNIVES) {line(12,10,34,34);line(36,10,14,34);line(9,29,20,39);line(28,39,39,29);}
    else if(mode==PVP_JUGGERNAUT) {
        line(11,13,24,8);line(24,8,37,13);line(37,13,35,30);line(35,30,24,40);line(24,40,13,30);line(13,30,11,13);
        rect(17,16,14,6);hud.rect(x+19*u,y+18*u,10*u,2*u,amber);
        line(18,27,24,31);line(24,31,30,27);
    }
    else if(row==RID_MODE0+MODE_PRACTICE) {diamond(24,24,16);diamond(24,24,9);rect(22,22,4,4);}
    else if(row==RID_MODE0+MODE_ZOMBIE) {rect(12,12,24,19);rect(17,31,14,6);hud.rect(x+16*u,y+18*u,5*u,6*u,shadow);hud.rect(x+27*u,y+18*u,5*u,6*u,shadow);}
    else if(row==RID_MODE0+MODE_EXTRACTION) {line(12,10,12,38);line(12,38,29,38);line(27,17,37,24);line(37,24,27,31);line(17,24,37,24);}
    else {for(int i=0;i<3;i++){line(10,16+i*8,19,12+i*8);line(19,12+i*8,29,19+i*8);line(29,19+i*8,38,14+i*8);}}
}
std::string shortened(const Font& font,std::string text,float scale,float width) {
    if(font.measure(text,scale)<=width)return text;
    while(!text.empty() && font.measure(text+"...",scale)>width)text.pop_back();
    return text+"...";
}
const char* modeHelp(int mode) {
    switch(mode) {
        case MODE_SURVIVAL:return "Hold out against escalating enemy waves. Recover supplies and complete optional field contracts between firefights.";
        case MODE_DEATHMATCH:return "Fight for the score limit. Competitive maps offer team and objective modes, with up to seven offline bots.";
        case MODE_PRACTICE:return "Learn the weapons at your own pace. Unlimited reserve ammo, configurable targets and accuracy feedback help you find your aim.";
        case MODE_ZOMBIE:return "Survive increasingly dangerous rounds, special infected and bosses. Earn supplies, buy upgrades and keep an escape route open.";
        default:return "Explore Blackwater Quarantine, complete objectives and reach helicopter extraction. A seven-sector horror campaign for solo or LAN co-op.";
    }
}
}

std::string Game::menuHelp(int id) const {
    if(id==RID_JUGGERNAUT||id==500+PVP_JUGGERNAUT)return "Five-minute relay. Survive as the armored Juggernaut for +1 point each second. Defeat the Juggernaut for +25 and take the armor. Challengers cooperate until the role changes. Highest personal score wins. Any weapon and every gadget are allowed; respawn after two seconds.";
    if(id==500+PVP_CHRISTMAS)return "A 900-metre frozen valley. Every player takes one turn as a flying nightmare Santa. Cookies run between shelters, throw snowballs to frost Santa\'s vision and reach the warm Christmas house. Escapes +100, shelters +10, Santa eliminations +10. Death sends cookies to the start.";
    if(id==500+PVP_KNOCKOUT)return "Red versus blue in a floodlit stadium. Blast the ball into the enemy goal for five points; enemy kills add one. Five minutes, two-second respawns, bigger rocket jumps, unlimited RPG reserve and ten shared chaos events. Ties enter sudden-death overtime.";
    if(id==RID_ROCKET_RIOT||id==500+PVP_ROCKET_RIOT)return "RPG-7 rockets, fast reloads and unlimited reserve. Most kills after five minutes wins; tied leaders enter sudden death. Shared arena events bring blackout, rocket rain and changing movement rules. Reduced self-damage enables rocket jumps, and blasts destroy wooden cover.";
    if(id>=500&&id<500+PVP_COUNT)return PVP_MODE_DESC[id-500];
    if(id>=RID_MODE0 && id<RID_MODE0+MODE_COUNT)return modeHelp(id-RID_MODE0);
    if(id>=RID_MAP0 && id<RID_MAP0+mapDefCount()) {
        const auto& d=mapDef(id-RID_MAP0);
        return d.meta.blurb && *d.meta.blurb?d.meta.blurb:"Select this battlefield for your match.";
    }
    if(id>=RID_KEY0 && id<RID_KEY0+ACT_COUNT)return mu.capturing?
        "Press a key or mouse button. Escape cancels. If that key is already assigned, press it again to confirm a swap.":
        "Select to rebind this action, then press a key or mouse button. Existing assignments are checked before a swap.";
    switch(id) {
        case RID_PLAY:return "Choose how you want to play. Survival, Deathmatch, Practice, Zombie and Extraction each have their own match setup.";
        case RID_MULTI:return "Play together over LAN. Create a match for your friends, or browse available lobbies and join by address.";
        case RID_EXTRACTION:return modeHelp(MODE_EXTRACTION);
        case RID_WW2:return "Allies versus Axis on Saint-Martin 1944. Choose a faction and host or join a match with six period weapons.";
        case RID_TRAIN:return "Red: hold F at the locomotive to arm the dead end, then defend for ten minutes. Blue: reach the controls and hold F to brake. Each quarter locks in. Roofs and side catwalks offer flanks.";
        case RID_CASTEL:return "Wooden Palace: steal the enemy fourth-floor flag and return it to your fourth floor. Death returns their flag. Your team always spawns inside its own castle.";
        case RID_HUNT:return "LAN Hunt for 2 to 8 players. Escapers use X to hide as 24 local props. Hold RMB and move the mouse to rotate; release to lock the angle. Return to human to fight. The Hunter gets six E area scans per match. Prepare, survive and extract. One revive, no respawns.";
        case RID_HUNTCLASS:return "Choose a Survivor kit. While human, F1-F6 can change it once during preparation before spending equipment. Return to human to use weapons, equipment or revive; Medics revive faster and carry limited healing.";
        case RID_ARSENAL:return "Choose or edit a class. Within a few seconds of spawning, before you fire, use equipment or take damage, it applies at once; otherwise at your next spawn.";
        case RID_SCOREBOARD:return "Scores, kills and pings for this match.";
        case RID_PROFILE:return "Your progression, statistics, challenges and identity cosmetics. Loadout customization is in the Armory.";
        case RID_SETTINGS:return "Make the game comfortable to play. Find aiming, key bindings, sound, performance and HUD options in dedicated sections.";
        case RID_QUIT:case RID_QUITDESK:return "Close BREACH and return to the desktop.";
        case RID_HOST:return "Create a discoverable LAN lobby. Choose the mode, battlefield and rules, then start when your friends are ready.";
        case RID_JOIN:return "Find your friend's lobby on the local network. You can also enter a host IP address and port to connect directly.";
        case RID_MODE:return "Enter or click to browse every mode and its rules. Left and right cycle modes without leaving setup.";
        case RID_MAP:return gameMode==MODE_EXTRACTION?"Blackwater Quarantine is the campaign's fixed battlefield.":
            gameMode==MODE_DEATHMATCH && pvpSel==PVP_HUNT?"Choose a Hunt scenario with local prop disguises, safe hiding positions, finite supplies and extraction routes.":
            gameMode==MODE_DEATHMATCH && pvpSel==PVP_CASTEL?"Breach wooden cover and castle walls. Destroy roofs to expose the fourth floor to air support.":
            gameMode==MODE_DEATHMATCH && pvpSel==PVP_WW2?"Choose Saint-Martin 1944 or Wooden Palace for World War 2.":
            "Enter or click to browse the map list. Left and right cycle maps. Your current selection is marked in the browser.";
        case RID_WEAPON:return "Choose your starting weapon. To customize attachments and save a loadout, open Armory from the main menu.";
        case RID_ALLWEAPONS:return "On: practise with every weapon on the number keys and X menu. Off: carry only your loadout, as in a match.";
        case RID_DIFF:return "Recruit is the gentlest starting point. Regular, Veteran and Elite increase hostile toughness, speed and damage.";
        case RID_HOSTILES:return gameMode==MODE_EXTRACTION?"Campaign threats are part of the operation and cannot be disabled.":"Turn hostile forces off for an empty battlefield. Practice still provides training targets.";
        case RID_ROLE:return "Host creates a LAN match. Join opens the lobby browser.";
        case RID_ADDR:return "Type the host's IP address, or leave it empty to browse nearby lobbies. Use the Connect button when ready.";
        case RID_LANMODE:return gameMode==MODE_EXTRACTION?"Extraction is a cooperative campaign.":"Co-op puts everyone against enemy waves. PvP puts players on opposing sides, using the selected competitive rules.";
        case RID_PVPMODE:return PVP_MODE_DESC[clampInt(pvpSel,0,PVP_COUNT-1)];
        case RID_BOTS:return "Choose AI opponents for the match. The host controls the bot roster, teams and skill. Hunt requires human players.";
        case RID_INFECTION_RESPAWNS:return "How many times each zombie can respawn in a round, from 0 to 20. Only the host can change it.";
        case RID_MATCHSET:return net.active()&&!net.isHost()?"View the host's shared match rules and player roster. Only the host can apply changes.":"Configure match rules, player capacity and bot teams or skill. Apply changes when ready.";
        case RID_TEAM:return "Choose your side before deployment. Friends can choose the same team. Individual modes do not use teams.";
        case RID_LOBBYNAME:return "The name friends see in the lobby browser. Type to edit; use Backspace to delete. Enter finishes editing without starting the match.";
        case RID_DEPLOY:return netChoice==2?"Connect to the selected host. Escape cancels while connecting.":"Start with the mode, battlefield and loadout shown here. F5 also starts the match from this screen.";
        case RID_SENS:return "Mouse-look speed. Aimed sensitivity below multiplies this value while aiming down sights.";
        case RID_SCOPESENS:return "Sensitivity multiplier while aiming. Lower values make precise adjustments easier without slowing ordinary mouse look.";
        case RID_RAWINPUT:return "Read mouse movement directly, bypassing Windows pointer acceleration.";
        case RID_INVERT:return "When enabled, moving the mouse forward looks down.";
        case RID_ADSTOG:return "Hold requires keeping the aim button pressed. Toggle switches aiming on or off with each press.";
        case RID_CROUCHTOG:return "Hold to crouch, or press once to crouch and again to stand.";
        case RID_SPRINTTOG:return "Hold to sprint, or press once to toggle sprinting.";
        case RID_AUTOTAC:return "Off: double tap sprint for tactical sprint. On: every sprint starts tactical.";
        case RID_RESETKEYS:return "Restore the default keyboard and mouse bindings.";
        case RID_MASTER:return "Overall game volume. The other channels keep their relative levels.";
        case RID_SFX:return "Gunfire, footsteps, impacts and interface sounds.";
        case RID_MUSIC:return "Background music and environmental ambience.";
        case RID_VOICE:return "Character and enemy voices.";
        case RID_DISPLAYMODE:return "Switch between a resizable window and fullscreen. F11 or Alt+Enter also switches modes.";
        case RID_PRESET:return "Very Low uses simpler textures and effects for older PCs. Low, Medium, High and Ultra increase visual detail. Individual changes may show as Custom.";
        case RID_QUALITY:return "Very Low reduces texture detail and effects for older PCs. Higher quality improves shadows, materials and post effects.";
        case RID_AUTOSCALE:return "Automatically lower internal rendering resolution when the frame rate drops. Menu text stays at native resolution.";
        case RID_RSCALE:return "Internal scene resolution. Lower values improve performance; higher values give a sharper image.";
        case RID_FOV:return "How much of the world you see without aiming. Higher values show more peripheral space. Aimed zoom remains independent.";
        case RID_FPS:return "Display the frame rate and frame time during play.";
        case RID_VMFOV:return "Field of view for your weapon and hands. A lower value brings them closer without changing the world view.";
        case RID_VMPRESET:return "Classic, Wide or Close weapon framing. Selecting a preset resets the weapon offsets and viewmodel field of view.";
        case RID_VMOFFX:return "Move the first-person weapon left or right.";
        case RID_VMOFFY:return "Move the first-person weapon up or down.";
        case RID_VMOFFZ:return "Move the first-person weapon toward or away from the camera.";
        case RID_CHSTYLE:return "Choose your hip-fire crosshair shape. See the preview below.";
        case RID_CHCOLOR:return "Choose a crosshair color that stands out against the battlefield.";
        case RID_CHSIZE:return "Adjust crosshair size. The preview reflects your current choice.";
        case RID_DMGNUM:return "Show damage values when you hit an enemy.";
        case RID_REDUCEMOTION:return "Stop menu pages sliding and fading, and move the focus highlight instantly.";
        case RID_AUTORELOAD:return "Begin reloading automatically when the magazine is empty.";
        case RID_AUTOUPGRADE:return "In wave modes, automatically upgrade the weapon you hold when you have enough points.";
        case RID_SKIN:return gameMode==MODE_EXTRACTION && state!=ST_MENU?"Choose your operator before starting an Extraction operation.":"Choose Ghost, Captain Price, Soap or Farah. Each has a signature weapon; other players see your selected operator.";
        case RID_FX:return "Reduce camera bob, shake and field-of-view kicks. Set to zero for minimal camera effects.";
        case RID_HUDSCALE:return "Resize the in-game HUD. Menu layout and mouse targets remain independent of this setting.";
        case RID_HUDOPAC:return "Adjust in-game HUD transparency. Menus stay readable.";
        case RID_RESUME:return net.active()?"Return to the match. The network session continues while this menu is open.":"Return to your current match.";
        case RID_RESTART:return net.active()?"Restart is unavailable during a LAN match.":"Start this match again with the current setup. You will be asked before restarting.";
        case RID_TOMENU:return "Leave the current match and return to the main menu.";
        case RID_CONFIRM_YES:return "End the current match and carry out the selected action.";
        case RID_CONFIRM_NO:return "Keep the current match and return to the pause menu.";
        case RID_BACK:return "Return to the previous screen. Settings are saved automatically.";
        default:return "Select an option to see what it does.";
    }
}

void Game::menuDrawPage(bool pauseCtx) {
    const float W=(float)width,H=(float)height;
    const bool settingsView=!mu.confirm && (pauseCtx?mu.pausePage==1:mu.page==PG_SETTINGS);
    const bool setup=!pauseCtx && (mu.page==PG_PLAY || mu.page==PG_MULTI);
    const int style=settingsView?2:setup?1:(mu.page==PG_MAPS||mu.page==PG_MODES)&&!pauseCtx?3:0;
    std::vector<MenuRow> rows; menuBuildRows(rows);
    const int n=(int)rows.size();
    const bool back=n && rows.back().id==RID_BACK;
    MenuLayout l=menuLayout(style,W,H,n,back,setup,mu.scroll);
    l.first=menuVisibleScroll(l,mu.row);
    const float s=l.ui;
    const bool home=!pauseCtx && mu.page==PG_MAIN;
    const Vec4 dark(.025f,.033f,.030f,1);
    hud.rect(0,0,W,H,Vec4(.013f,.022f,.019f,settingsView?.95f:pauseCtx?.88f:.82f));
    hud.rect(0,0,l.px+l.pw+18*s,H,Vec4(.019f,.028f,.026f,.96f));

    const char* title=home?"BREACH":mu.confirm?"LEAVE THIS MATCH?":settingsView?"SETTINGS":pauseCtx?"PAUSED":
        mu.page==PG_MODES?"CHOOSE YOUR MODE":mu.page==PG_NETWORK?"MULTIPLAYER":
        mu.page==PG_MAPS?"CHOOSE YOUR MAP":mu.page==PG_MULTI?"MATCH LOBBY":"MATCH SETUP";
    if(mu.confirm==RID_RESTART)title="RESTART THIS MATCH?";
    if(mu.confirm==RID_QUITDESK)title="QUIT TO DESKTOP?";
    float heading=(home?.92f:.62f)*s;
    heading=std::min(heading,(l.pw+28*s)/std::max(1.f,fontBig.measure(title,1)));
    hud.text(fontBig,l.px,82*s,heading,INK,title);
    const char* subtitle=home?"CHOOSE YOUR NEXT OPERATION":settingsView?(mu.tab==0?"Mouse and aiming first. Scroll down for key bindings.":"Changes save automatically."):
        mu.confirm?"Your current match will end.":pauseCtx?(net.active()?"The LAN match is still running.":"Take a moment. Resume when you're ready."):
        mu.page==PG_MODES?"Pick an experience. Fine-tune it on the next screen.":
        mu.page==PG_NETWORK?"Create a lobby or find your friends.":mu.page==PG_MAPS?"Browse battlefields. Select one to return to setup.":
        "Choose your rules and equipment, then deploy.";
    hud.text(fontSmall,l.px,(home?154:140)*s,.48f*s,DIM,shortened(fontSmall,subtitle,.48f*s,l.pw));

    if(settingsView) {
        const float tw=l.pw/MENU_TAB_COUNT;
        for(int t=0;t<MENU_TAB_COUNT;t++) {
            const bool on=t==mu.tab;
            const float x=l.px+t*tw;
            hud.rect(x,l.tabY,tw-2*s,l.tabH,on?Vec4(.18f,.16f,.10f,1):PANEL);
            if(on)hud.rect(x,l.tabY+l.tabH-2*s,tw-2*s,2*s,ACCENT);
            hud.centered(fontSmall,x+(tw-2*s)*.5f,l.tabY+11*s,.46f*s,on?INK:DIM,MENU_TABS[t]);
        }
        if(mu.row==-1)hud.rect(l.px,l.tabY-3*s,l.pw,s,INK);
    }

    for(int i=0;i<n;i++) {
        const auto& r=rows[i]; const auto box=l.row(i,n);
        if(box.h<=0)continue;
        const bool hovered=box.contains(mu.mx,mu.my);
        const bool focused=mu.row==i, selected=focused && r.enabled, primary=r.id==RID_DEPLOY || r.id==RID_RESUME;
        Vec4 text=r.enabled?INK:Vec4(.48f,.53f,.50f,1);
        if(primary)text=dark;
        hud.rect(box.x,box.y,box.w,box.h,primary?ACCENT:selected?Vec4(.13f,.15f,.15f,1):hovered?Vec4(.075f,.095f,.095f,1):PANEL);
        if(!selected && !primary && r.id!=RID_BACK)hud.rect(box.x,box.y+box.h-s,box.w,s,LINE);
        if(selected) {
            hud.rect(box.x,box.y,3*s,box.h,ACCENT);
        }
        if(focused && !r.enabled)hud.rect(box.x,box.y,3*s,box.h,DIM);
        const float ty=box.y+(box.h-30*.54f*s)*.5f-2*s;
        if(r.id==RID_BACK) {
            hud.centered(fontSmall,box.x+box.w*.5f,ty,.52f*s,text,"<  BACK"); continue;
        }
        if(r.id==RID_DEPLOY) {
            const char* action=netChoice==2?(net.status()==NET_READY?"WAITING FOR HOST":"CONNECT"):"START MATCH";
            hud.text(fontSmall,box.x+16*s,box.y+11*s,.68f*s,text,action);
            hud.text(fontSmall,box.x+box.w-60*s,box.y+16*s,.45f*s,primary?dark:DIM,"F5"); continue;
        }
        if(style==3) {
            const int artMap=menuArtworkMap(r.id,mapIndex);
            const float imageH=box.h-32*s;
            menuArt(hud,artMap,box.x+3*s,box.y+3*s,box.w-6*s,imageH);
            modeObjective(hud,r.id,box.x+box.w-44*s,box.y+9*s,32*s);
            if(selected)hud.rect(box.x,box.y,box.w,3*s,ACCENT);
            hud.text(fontSmall,box.x+10*s,box.y+imageH+9*s,.47f*s,text,shortened(fontSmall,r.label,.47f*s,box.w-29*s));
            if(focused)hud.text(fontSmall,box.x+box.w-18*s,box.y+imageH+9*s,.47f*s,text,">");
            continue;
        }
        if(style==0) {
            hud.text(fontSmall,box.x+16*s,box.y+(r.value.empty()?14:4)*s,.67f*s,text,shortened(fontSmall,r.label,.67f*s,box.w-48*s));
            if(!r.value.empty())hud.text(fontSmall,box.x+16*s,box.y+31*s,.43f*s,primary?dark:DIM,shortened(fontSmall,r.value,.43f*s,box.w-48*s));
            if(selected)hud.text(fontSmall,box.x+box.w-25*s,box.y+14*s,.60f*s,text,">");
            continue;
        }
        const float labelW=(r.kind==KIND_BUTTON && r.value.empty())?box.w-32*s:l.pw*.43f;
        hud.text(fontSmall,box.x+12*s,ty,.52f*s,text,shortened(fontSmall,r.label,.52f*s,labelW));
        const Vec4 valueColor=r.enabled?INK:DIM;
        if(r.kind==KIND_SLIDER) {
            const float y=box.y+box.h*.5f, tw=l.trackX1-l.trackX0;
            hud.rect(l.trackX0,y-2*s,tw,4*s,LINE);
            hud.rect(l.trackX0,y-2*s,tw*clampf(r.frac,0,1),4*s,ACCENT);
            hud.rect(l.trackX0+tw*clampf(r.frac,0,1)-4*s,y-8*s,8*s,16*s,valueColor);
            hud.text(fontSmall,l.trackX1+16*s,ty,.51f*s,valueColor,r.value);
        } else {
            const float valueW=l.pw*.45f-44*s;
            const std::string value=shortened(fontSmall,r.value,.52f*s,valueW);
            hud.centered(fontSmall,l.valX,ty,.52f*s,valueColor,value);
            if(r.kind==KIND_CHOICE && r.enabled) {
                hud.text(fontSmall,box.x+l.pw*.48f,ty,.52f*s,valueColor,"<");
                hud.text(fontSmall,box.x+box.w-24*s,ty,.52f*s,valueColor,">");
            } else if(r.kind==KIND_TOGGLE) {
                hud.rect(box.x+box.w-23*s,box.y+box.h*.5f-4*s,8*s,8*s,selected?dark:r.value=="ON"?ACCENT:DIM);
            }
        }
    }
    if(l.body>l.capacity) {
        const float trackH=(l.capacity/l.columns)*l.rh, thumbH=trackH*l.capacity/l.body;
        const float thumbY=l.py+(trackH-thumbH)*l.first/(l.body-l.capacity);
        hud.rect(l.px+l.pw+8*s,l.py,5*s,trackH,LINE);
        hud.rect(l.px+l.pw+8*s,thumbY,5*s,thumbH,ACCENT);
        const std::string range=std::to_string(l.first+1)+"-"+std::to_string(std::min(l.body,l.first+l.capacity))+" / "+std::to_string(l.body);
        hud.text(fontSmall,l.px,l.py+trackH+8*s,.42f*s,DIM,range+"   Scroll for more");
    }

    const MenuRow* selected=mu.row>=0 && mu.row<n?&rows[mu.row]:nullptr;
    const int id=selected?selected->id:RID_NONE;
    const float hx=l.helpX, hw=l.helpW;
    float hy=l.py+8*s;
    auto wrap=[&](const std::string& text,float scale,Vec4 color,float gap) {
        std::istringstream input(text); std::string word,line;
        while(input>>word) {
            const std::string next=line.empty()?word:line+" "+word;
            if(!line.empty() && fontSmall.measure(next,scale)>hw-32*s) {
                if(hy+gap>H-116*s)return;
                hud.text(fontSmall,hx+16*s,hy,scale,color,line); hy+=gap; line=word;
            } else line=next;
        }
        if(!line.empty() && hy+gap<=H-116*s) { hud.text(fontSmall,hx+16*s,hy,scale,color,shortened(fontSmall,line,scale,hw-32*s)); hy+=gap; }
    };
    hud.rect(hx,l.py,hw,H-l.py-120*s,Vec4(.019f,.028f,.026f,.88f));
    if(!settingsView&&!pauseCtx&&!mu.confirm) {
        const int preview=menuArtworkMap(id,mapIndex);
        const float imageH=(setup?112.f:188.f)*s;
        menuArt(hud,preview,hx+12*s,l.py+12*s,hw-24*s,imageH);
        modeObjective(hud,id,hx+hw-68*s,l.py+24*s,44*s);
        hud.rect(hx+12*s,l.py+12*s+imageH-3*s,hw-24*s,3*s,ACCENT);
        hy=l.py+imageH+30*s;
        if(setup) {
            wrap(mapDisplayName(mapIndex),.68f*s,INK,28*s);
            const std::string mode=gameMode==MODE_DEATHMATCH?PVP_MODE_NAMES[clampInt(pvpSel,0,PVP_COUNT-1)]:MODE_NAMES[(int)gameMode];
            wrap(mode,.47f*s,ACCENT,24*s);
            hy+=14*s;
        }
    }
    std::string helpTitle=selected?selected->label:settingsView?MENU_TABS[mu.tab]:"READY WHEN YOU ARE";
    if(id==RID_DEPLOY)helpTitle="READY TO DEPLOY";
    if(id==RID_BACK)helpTitle="BACK";
    if(!setup) { wrap(helpTitle,.74f*s,INK,30*s); hy+=14*s; }
    wrap(menuHelp(id),setup?.44f*s:.48f*s,DIM,setup?20*s:22*s);
    if(selected && !selected->enabled && selected->value.empty()) { hy+=12*s; wrap("Unavailable with the current match rules.",.48f*s,ACCENT,22*s); }
    if(selected && !selected->value.empty() && style!=0 && !setup) {
        hy+=14*s; wrap(selected->value,.52f*s,ACCENT,24*s);
    }
    if(settingsView && mu.tab==5 && hy+126*s<H-140*s) {
        hy+=16*s;
        hud.rect(hx+16*s,hy,hw-32*s,100*s,Vec4(.07f,.10f,.085f,1));
        drawCrosshair(hx+hw*.5f,hy+50*s,6*s,9*s,1,.9f);
        hy+=108*s;
        wrap("Live crosshair preview",.44f*s,DIM,22*s);
    } else if(setup && mu.page==PG_MULTI) {
        hy=std::max(hy+16*s,H-250*s);
        hud.rect(hx+16*s,hy,hw-32*s,s,LINE);hy+=14*s;
        wrap(net.isHost()?"PLAYERS  /  YOU ARE HOST":net.active()?"PLAYERS  /  WAITING FOR HOST":"PLAYERS",.43f*s,ACCENT,22*s);
        int shown=0; const float rosterY=hy, cellW=(hw-32*s)*.5f;
        for(const auto& player:net.players()) {
            const float rowY=rosterY+(shown/2)*22*s;
            if(rowY>H-130*s)break;
            const std::string name=player.name+(player.local?" (YOU)":"");
            hud.text(fontSmall,hx+16*s+(shown%2)*cellW,rowY,.40f*s,INK,shortened(fontSmall,name,.40f*s,cellW-8*s));
            ++shown;
        }
        hy=rosterY+((shown+1)/2)*22*s;
        if(!shown)wrap(playerName+"  (YOU)",.49f*s,INK,23*s);
        if(hy<H-130*s && gameMode==MODE_DEATHMATCH && pvpSel!=PVP_HUNT)wrap("AI BOTS: "+std::to_string(pvpBotCount),.40f*s,DIM,22*s);
    } else if(!settingsView && !mu.confirm && hy+146*s<H-130*s) {
        hy=std::max(hy+32*s,H-306*s);
        hud.rect(hx+16*s,hy,hw-32*s,s,LINE); hy+=18*s;
        wrap("CURRENT SETUP",.42f*s,DIM,24*s);
        wrap(mapDisplayName(mapIndex),.58f*s,INK,25*s);
        wrap(MODE_NAMES[(int)gameMode],.47f*s,DIM,23*s);
        if(const auto* loadout=armory::activeLoadout(prog::g_prof.inventory))wrap("Loadout: "+loadout->name,.47f*s,DIM,23*s);
        else wrap(startWeapon>=0?std::string("Weapon: ")+WEAPONS[startWeapon].name:"Weapon: Random",.47f*s,DIM,23*s);
        if(setup && mu.page==PG_MULTI)wrap(net.isHost()?"LAN lobby open  /  "+std::to_string(net.peerCount())+" players":"Lobby not open",.47f*s,ACCENT,23*s);
    }

    if(menuNoticeT>0 && !menuNotice.empty()) {
        hud.rect(l.px,H-76*s,W-2*l.px,28*s,PANEL);
        hud.text(fontSmall,l.px+10*s,H-72*s,.46f*s,ACCENT,shortened(fontSmall,menuNotice,.46f*s,W-2*l.px-20*s));
    }
    hud.rect(l.px,H-42*s,W-2*l.px,s,LINE);
    std::string footer=padAvailable()?"D-PAD  Navigate    A  Select":"CLICK  Select    ARROWS  Navigate    ENTER  Confirm";
    if(!home)footer+=pauseCtx && !settingsView && !mu.confirm?(padAvailable()?"    B  Resume":"    ESC  Resume"):
        (padAvailable()?"    B  Back":"    ESC  Back");
    if(settingsView)footer+=padAvailable()?"    LB / RB  Section":"    Q / E  Section    WHEEL  Scroll";
    else if(setup)footer+="    LEFT / RIGHT  Adjust    F5  Deploy";
    else if(mu.page==PG_MAPS)footer+="    WHEEL / PAGE UP / DOWN  Browse";
    if(settingsView && mu.tab==2)footer+="    F11 / ALT+ENTER  Fullscreen";
    hud.text(fontSmall,l.px,H-28*s,.43f*s,DIM,shortened(fontSmall,footer,.43f*s,W-2*l.px));
}
