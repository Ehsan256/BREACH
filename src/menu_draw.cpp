#include "game.h"
#include "menu_layout.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include "pad.h"
#include "menu_internal.h"
#include "menu_navigation.h"
#include "hud_layout.h"
#include "host_config.h"
#include <algorithm>
#include <sstream>
#include <cstring>
#include <map>

// One resolver supplies both card artwork and the highlighted preview. These
// are representative authored battlefields, not a change to the match map.
int menuArtworkMap(int row,int current) {
    if(row>=RID_MAP0&&row<RID_MAP0+mapDefCount())return row-RID_MAP0;
    if(row>=RID_QMAP0&&row<RID_QMAP0+mapDefCount())return row-RID_QMAP0;
    if(row>=RID_QMODE0&&row<RID_QMODE0+PVP_COUNT)row=500+(row-RID_QMODE0);
    if(row==500+PVP_CASTEL)return woodenPalaceMapId();
    if(row==500+PVP_DEATH_RACE)return deathRaceMapId();
    if(row==500+PVP_TRAIN)return trainMapId();
    if(row==500+PVP_WW2)return worldWarMapId();
    if(row==500+PVP_HUNT)return huntDefaultMap();
    if(row==500+PVP_JUGGERNAUT)return menuJuggernautMap();
    if(row==500+PVP_INFECTION)return MAP_NIGHT;
    if(row==500+PVP_CHRISTMAS)return christmasMapId();
    if(row==500+PVP_KNOCKOUT)return knockoutMapId();
    if(row==500+PVP_ROCKET_RIOT)return rocketRiotMapId();
    if(row==500+PVP_HVT)return trainMapId();
    if(row==500+PVP_SKYFALL)return skyfallMapId();
    if(row==500+PVP_CONVOY)return convoyMapId();
    if(row==500+PVP_DERBY)return knockoutMapId();
    if(row==500+PVP_PROP)return huntDefaultMap();
    if(row==RID_CAMPAIGN||row==RID_MODE0+MODE_EXTRACTION){extern int extractionMapId();return extractionMapId();}
    if(row==RID_MODE0+MODE_SURVIVAL||row==RID_SURVIVAL)return 0;
    if(row==RID_MODE0+MODE_PRACTICE||row==RID_TRAINING)return 2;
    if(row==RID_MODE0+MODE_ZOMBIE||row==RID_ZOMBIE)return 3;
    if(row>=500&&row<500+PVP_COUNT) {
        static const char* const keys[PVP_COUNT]={"shoothouse","rust","foundry","sirocco","shipment","raid","nuketown","","","","","highrise","shipment","rocket_riot","","","","","","skyfall","","knockout","shipment","nuketown","nuketown","foundry"};
        static_assert(sizeof(keys)/sizeof(keys[0])==PVP_COUNT,"mode artwork table must cover every PvP mode");
        if(const auto* map=mapDefByKey(keys[row-500]))return map->id;
    }
    return current;
}

namespace {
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
}
void menuArt(HUD& hud,int map,float x,float y,float w,float h,float alpha) {
    const auto& tex=menuMapArt(map);
    hud.rect(x,y,w,h,Vec4(.09f,.12f,.11f,alpha));
    if(!tex.id)return;
    float ar=(float)tex.w/std::max(1,tex.h), box=w/std::max(1.f,h);
    float u=(1-std::min(1.f,box/ar))*.5f,v=(1-std::min(1.f,ar/box))*.5f;
    hud.setTextureRGBA(tex.id);
    hud.rectTex(x,y,w,h,u,v,1-u,1-v,Vec4(1,1,1,alpha));
    hud.setTexture(hud.whiteTex);
}
// Map art for the loading card and the post-match vote.
void drawMapArt(HUD& hud,int map,float x,float y,float w,float h,float alpha) { menuArt(hud,map,x,y,w,h,alpha); }
// Small objective emblems are drawn natively over the renderer-captured scene.
// They remain crisp at both card and preview sizes, with no new raster assets.
void modeObjective(HUD& hud,int row,float x,float y,float size) {
    int mode=row>=500&&row<500+PVP_COUNT?row-500:-1;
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
namespace {
const char* modeHelp(int mode) {
    switch(mode) {
        case MODE_SURVIVAL:return "Hold out against escalating enemy waves. Recover supplies and complete optional field contracts between firefights.";
        case MODE_DEATHMATCH:return "Fight for the score limit. Competitive maps offer team and objective modes, with up to seven offline bots.";
        case MODE_PRACTICE:return "Learn the weapons at your own pace. Unlimited reserve ammo, configurable targets and accuracy feedback help you find your aim.";
        case MODE_ZOMBIE:return "Survive increasingly dangerous rounds, special infected and bosses. Earn supplies, buy upgrades and keep an escape route open.";
        case MODE_GAUNTLET:return "Boss rush: seven waves, two minutes each, with support enemies flooding in and a second boss from wave four. Clear every wave to win; let a wave timer expire and the run fails. Solo or LAN co-op with your normal loadout - no bots, the bosses are the opposition.";
        default:return "Explore Blackwater Quarantine, complete objectives and reach helicopter extraction. A seven-sector horror campaign for solo or LAN co-op.";
    }
}
}

std::string Game::menuHelp(int id) const {
    if(id==500+PVP_JUGGERNAUT)return "Five-minute relay. Survive as the armored Juggernaut for +1 point each second. Defeat the Juggernaut for +25 and take the armor. Challengers cooperate until the role changes. Highest personal score wins. Any weapon and every gadget are allowed; respawn after two seconds. Bots can fill the relay offline and Quick Play can pick it.";
    if(id==500+PVP_HVT)return "Escort the payload: attackers standing near it push it forward (about 25 seconds uncontested), defenders near it roll it back, and both teams present freezes it. Attackers win by delivering it; defenders win by running out the eight-minute clock. 2-8 players, best with people on LAN - Quick Play never picks it and bots do not play the objective. Normal loadouts.";
    if(id==500+PVP_DEATH_RACE)return "2-4 players, no bots and not in Quick Play: two combat cars race the Christmas circuit and the first crew to finish wins. Take gold turnouts to outrun trains, bump rivals to pass Hot Potato, and spend your two rockets per lap wisely. Gunner or solo driver hooks with "+keyName(g_set.key[ACT_GRIP])+". Both seats can drop oil ("+keyName(g_set.key[ACT_VEHICLE_OIL])+"), pulse ("+keyName(g_set.key[ACT_GRENADE])+"), guard ("+keyName(g_set.key[ACT_GRENADE_TYPE])+") and swap ("+keyName(g_set.key[ACT_VEHICLE_SWAP])+"); "+keyName(g_set.key[ACT_KNIFE])+" toggles the chase camera, hold "+keyName(g_set.key[ACT_PING])+" to look back. Wrecks grant free Nitro; the final lap doubles recharge speed.";
    if(id==500+PVP_CHRISTMAS)return "A 900-metre frozen valley. Every player takes one turn as a flying nightmare Santa. Cookies run between shelters, throw snowballs to frost Santa\'s vision and reach the warm Christmas house. Escapes +100, shelters +10, Santa eliminations +10; most points wins. Death sends cookies to the start. Bots can fill empty slots and Quick Play can pick it.";
    if(id==500+PVP_KNOCKOUT)return "Red versus blue in a floodlit stadium. Blast the ball into the enemy goal for five points; enemy kills add one and the most points wins. Five minutes, two-second respawns, bigger rocket jumps, unlimited RPG reserve and ten shared chaos events. Ties enter sudden-death overtime. Bots can fill both teams offline and Quick Play can pick it.";
    if(id==500+PVP_ROCKET_RIOT)return "RPG-7 rockets, fast reloads and unlimited reserve. Most kills after five minutes wins; tied leaders enter sudden death. Shared arena events bring blackout, rocket rain and changing movement rules. Reduced self-damage enables rocket jumps, and blasts destroy wooden cover. Bots fill the arena offline and Quick Play can pick it.";
    if(id==500+PVP_INFECTION)return "2-8 players in a LAN lobby. After a ten-second preparation one Patient Zero turns: the infected win by converting every human, humans win by surviving the 3-5 minute timer or exhausting the horde's respawns (the host sets 0-20). Late joiners turn infected; the Last Survivor gets bonus health and speed. Infected: tap fire to claw, hold to lunge, G for your form ability, right-click to listen. Pick your infected form in setup before you turn. Bots fill the lobby by default and Quick Play can pick it.";
    if(id==500+PVP_EVOLUTION)return "Free-for-all gun ladder, against bots or on LAN. Kill with the assigned gun to advance through two shuffled rotations (the host picks 20, 30 or 40 guns each), then the katana: the final katana kill wins, with no timer. Death keeps your stage and the HUD shows your current and next gun. The leader is marked by a bounty pulse and finalists carry a KATANA marker. Loadouts, perks and streaks are off; the assigned gun cannot be swapped.";
    if(id==500+PVP_TDM)return "Two teams, one scoreboard: the first team to 75 kills wins, or the higher score when the ten-minute clock runs out. Respawn with Space after the cooldown and keep your editable loadout all match. Up to seven offline bots can fill both teams, LAN lobbies mix people and bots, and Quick Play can pick it. Callouts and the squad ping keep pushes together.";
    if(id==500+PVP_FFA)return "Every player for themselves: the first to 30 kills wins, or the highest score after ten minutes. No teams, no friendly cover - spawn, hunt, and watch every doorway. Your editable loadout stays yours, respawns are quick, and up to seven offline bots make a full lobby solo. Quick Play can pick it; on LAN it is pure bragging rights.";
    if(id==500+PVP_DOM)return "Hold points A, B and C: every point your team owns ticks your score upward, and the first team to 200 wins (ten-minute clock as backstop). Standing in a point captures it, so split up to take two and rotate to defend. Editable loadouts, up to seven offline bots, LAN teams, and Quick Play can pick it. Two points held beats one point farmed.";
    if(id==500+PVP_KC)return "Kills drop dog tags: collect enemy tags to score, grab your own team's tags to deny the enemy, and the first team to 65 confirmed kills wins inside ten minutes. A kill nobody confirms scores nothing, so push with a teammate and bait tags in the open. Editable loadouts, up to seven offline bots, LAN teams, and Quick Play can pick it.";
    if(id==500+PVP_HP)return "One rotating hardpoint: your team scores only while it alone stands inside the zone, and the first to 250 points wins inside ten minutes. When the zone moves, the whole fight moves with it - set up early or break their hold with grenades. Editable loadouts, up to seven offline bots, LAN teams, and Quick Play can pick it.";
    if(id==500+PVP_WW2)return "Allies versus Axis on Saint-Martin 1944 or Wooden Palace, with period faction arsenals on keys 1, 2 and 3 instead of your modern loadout. First team to 75 kills wins inside ten minutes. Uniforms mark your side, so check targets before firing. Up to seven offline bots, LAN teams, and Quick Play can pick it.";
    if(id==500+PVP_HUNT)return "2-8 humans, no bots and not in Quick Play: one Hunter with 2,000 health and six area scans (E) hunts Survivors who disguise as 24 kinds of scenery props (X to transform, hold RMB to rotate). Ten minutes: prepare, hide, escalation, extraction. Survivors win by killing the Hunter or extracting; the Hunter wins by eliminating everyone or stopping the extraction. Survivor classes use F1-F6 in preparation; the Hunter role rotates between rematches.";
    if(id==500+PVP_KNIVES)return "Throwing knives only, one hit kills: the first player to 20 kills wins inside eight minutes. Blades stick in walls and floors - walk over them to recover your ammunition, and never throw your last knife from the open. No firearms, no loadout choices, just aim and movement. Up to seven offline bots, LAN free-for-all, and Quick Play can pick it.";
    if(id==500+PVP_SKYFALL)return "Free-for-all ring-out on a railless platform over the fog. Flint-Knock and dropkick only - the gun barely scratches, the shove is the weapon. Knock rivals off the edge: first to 6 ring-outs wins inside four minutes, falling on your own costs a point. The platform shrinks in stages (amber ring, red warning) - outside the ring the deck is gone. Respawn protection gives you a breath back on the deck. Bots fill the platform. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_PROP)return "Hide and seek with teeth: props get 30 seconds to disguise as scenery (X to transform, changes are free while hiding, then exactly one change in the hunt, plus one decoy copy on Y), then armed Hunters (two in 6+ player lobbies) have three minutes to find everyone. Props are unarmed and taunt every 20 seconds, giving themselves away for a moment; wrong shots cost each Hunter health. Survive the clock and the props win. Bots fill both sides. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_DERBY)return "N-car free-for-all demolition derby in the Knockout stadium: 4-8 combat cars, no track, no laps, everyone for themselves. Ram, shoot and rocket rival cars - first driver to 3 credited destructions wins inside four minutes. Two launchers per car, refilled when you wreck; nitro pads sit in the corners and weapons unlock two seconds in. Bots fill the grid to four cars. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_LOOT)return "Free-for-all loot heist: gold loot spawns at rotating points, carry up to three (each one slows you), then hold the green extraction zone for four seconds to bank it. Death drops everything, a melee bash snatches one piece from a carrier, and carriers are revealed every ten seconds. First to bank 6 wins inside six minutes. Normal loadouts and bots included. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_EVOLVE)return "Claw your way up the form ladder: Runner, Harpy, Knightmare, Screamer, Ironhide. A claw kill evolves you, a dropkick kill demotes the victim, and dying on your own demotes you. Reach the final form and land one more kill to win; otherwise the highest form takes it at six minutes. No guns - claws, the dropkick, and one ability per form on G: Runner dash, Harpy leap, Knightmare lunge, Screamer scream, Ironhide slam. Bots climb the ladder too. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_BLACKBOX)return "Free-for-all case hunt: one black box sits at mid-map and whoever carries it scores 1 point per second - first to 50 inside six minutes wins. The carrier is permanently marked with a beacon, slowed, and pistol-only (the case rides in the off hand, so no rifles while you hold it). Death drops the case where you fell; left alone for 20 seconds it returns to mid. Normal loadouts otherwise, bots hunt the marker. Not in Quick Play yet (experimental); the host can disable the mode in Host Config.";
    if(id==500+PVP_CONVOY)return "Escort versus infected ambush: the escort team defends a moving truck with guns and two escort cars, keeping it rolling through three checkpoints to the finish. The ambushers are not generic zombies - they play real Infection classes (Runner, Harpy, Ceiling Stalker, Screamer, Teleporter, Shape Shifter, Knightmare, Bileweaver, Ironhide, Mind Controller) with claws and class speed/health, clawing the truck and cars or stopping it by contesting. Escort respawns in 8-second waves, infected in 12-second waves; deliver the truck to win, destroy it or run out the ten-minute clock to stop it. It plays on its dedicated map, Ambush Pass: a 1.1 km authored route (about half a Death Race lap) through seven ambush zones and two checkpoints, roughly six minutes rolling and seven to eight contested. Bots fill both sides. Not in Quick Play yet; the host can disable it in Host Config.";
    if(id>=500&&id<500+PVP_COUNT)return PVP_MODE_DESC[id-500];
    if(id>=RID_MODE0 && id<RID_MODE0+MODE_COUNT)return modeHelp(id-RID_MODE0);
    if(id>=RID_MAP0 && id<RID_MAP0+mapDefCount()) {
        const auto& d=mapDef(id-RID_MAP0);
        return d.meta.blurb && *d.meta.blurb?d.meta.blurb:"Select this battlefield for your match.";
    }
    if(id>=RID_KEY0 && id<RID_KEY0+ACT_COUNT)return mu.capturing?
        "Press a key or mouse button. Escape cancels. If that key is already assigned, press it again to confirm a swap.":
        "Select to rebind this action, then press a key or mouse button. Existing assignments are checked before a swap.";
    if(id>=RID_QMODE0&&id<RID_QMODE0+PVP_COUNT)return std::string("Ticked modes can be picked by Quick Play. ")+menuHelp(500+(id-RID_QMODE0));
    if(id>=RID_HOSTCFG0&&id<RID_HOSTCFG0+hostcfg::toggleCount()){
        const auto& def=hostcfg::toggles()[id-RID_HOSTCFG0];
        std::string help=def.help;
        // Overrides where the registry text predates the curated-chaos /
        // grapple-key fixes (host_config.cpp is the registry, this is display).
        if(!strcmp(def.key,"chaos_playlist"))help="Quick Play and chaos rematches roll 1-2 curated mutators (never No HUD / Big Head, no incompatible pairs). The roll is shown on the HUD all match. Default OFF.";
        if(!strcmp(def.key,"grapple_all"))help="Stamina-gated grappling hook for everyone on the grip key ("+keyName(g_set.key[ACT_GRIP])+"). While enabled it replaces the foregrip toggle on that key. Sealed in Skyfall and while carrying an objective. Default OFF.";
        if(!strcmp(def.key,"emotes"))help="Replicated emote poses + sounds, anti-spam cooldown (hold "+keyName(g_set.key[ACT_EMOTE])+"). Sealed in cars and disguise modes. Default OFF.";
        if(!strcmp(def.key,"map_editor"))help="Custom Skyfall/Derby crate+ramp layouts, host-shared on LAN ("+keyName(g_set.key[ACT_EDITOR])+"). Saved layouts auto-load when the editor opens. Default OFF.";
        if(!strcmp(def.key,"photo_mode"))help="Free camera + hidden HUD ("+keyName(g_set.key[ACT_PHOTO])+"); click for a shutter photo saved to photos/. Freeze is offline/host only; your body stays pinned where it stood.";
        return help+" Host-only; clients see the host value.";
    }
    if(id>=RID_MUT0&&id<RID_MUT0+mutators::COUNT){
        const int bit=id-RID_MUT0;
        std::string help=mutators::defs()[bit].help;
        const char* why=mutators::blockedReason(pvpSel,bit,matchApplied.mutatorMask);
        if(why[0])help+=std::string(" Blocked here: ")+why+".";
        else if(!matchApplied.mutatorsEnabled)help+=" Mutators master switch is OFF.";
        return help;
    }
    if(id==RID_CHAOSROLL)return "Roll 1-2 curated mutators for this mode now (same pool as the Chaos Playlist: no No HUD / Big Head, no incompatible pairs). The roll shows here, in the feed, and on the HUD all match.";
    if(id==RID_QCHAOS)return "Chaos Playlist: each Quick Play match rolls 1-2 curated mutators (never No HUD / Big Head, no incompatible pairs) and shows the roll on the HUD. Default OFF.";
    if(id>=RID_QMAP0&&id<RID_QMAP0+mapDefCount())return "Ticked maps can be picked by Quick Play. With no map ticked, any suitable map is used.";
    if(id>=RID_OPERATOR0&&id<RID_OPERATOR0+SKIN_COUNT)return "Appearance and signature weapon. Other players see your operator. Click to preview, click again or press Enter to equip.";
    if(id>=RID_PADBTN0&&id<RID_PADBTN0+MENU_PAD_SLOTS)return "Choose the controller button for this action. A button already in use is swapped.";
    if(id>=RID_SHELF0&&id<RID_SHELF0+11)return "A favourite or recent match. Enter loads it into match setup with DEPLOY focused - nothing starts until you deploy. Left and right star or unstar it.";
    if(id>=RID_REJOIN0&&id<RID_REJOIN0+3)return "Rejoin a LAN host you successfully joined before. Locked hosts ask for the password again - it is never stored. The address is also filled into Direct IP.";
    switch(id) {
        case RID_QUICK:return "One press to a match against bots, using the modes and maps you tick.";
        case RID_PLAY:return "Pick any mode, then fine-tune map, rules and bots before deploying.";
        case RID_CAMPAIGN:return modeHelp(MODE_EXTRACTION);
        case RID_SURVIVAL:return modeHelp(MODE_SURVIVAL);
        case RID_ZOMBIE:return modeHelp(MODE_ZOMBIE);
        case RID_TRAINING:return "Learn the controls step by step on the training grounds, with prompts for your keyboard or controller.";
        case RID_QSTART:return "Pick one ticked mode and a suitable map, add bots and deploy.";
        case RID_QBOTS:return "How many bots join a Quick Play match.";
        case RID_DIRECTIP:return "Type the host's address, as shown on their lobby screen, and connect.";
        case RID_PADSENS:return "Right stick turning speed.";
        case RID_PADDEAD:return "Stick movement ignored around the centre. Raise it if the view drifts.";
        case RID_PADTRIG:return "How far a trigger is pulled before it counts.";
        case RID_PADCURVE:return "1.0 is linear. Higher values are finer near the centre.";
        case RID_PADVIBE:return "Rumble on hits and fire.";
        case RID_PADINVERT:return "Pushing the right stick forward looks down.";
        case RID_HUDPRESET:return "Default shows everything, Minimal keeps the essentials, Hardcore turns the HUD elements off.";
        case RID_HUDMINIMAP:return "Show the minimap.";
        case RID_MINISHAPE:return "Square or round minimap.";
        case RID_MINIROTATE:return "Rotate the minimap with your view, or keep north up.";
        case RID_HUDCOMPASS:return "Show the compass tape.";
        case RID_HUDFEED:return "Show who eliminated whom.";
        case RID_HUDNAMES:return "Show names above teammates.";
        case RID_HUDHITS:return "Show a marker when your shot hits.";
        case RID_HUDSTREAKS:return "Show your scorestreak progress.";
        case RID_TEXTSIZE:return "Size of in-game HUD text.";
        case RID_COLORBLIND:return "Change team, enemy and objective colours for colour vision differences.";
        case RID_ARSENAL:return "Choose or edit a class. Within a few seconds of spawning, before you fire, use equipment or take damage, it applies at once; otherwise at your next spawn.";
        case RID_HUNTCLASS:return "Choose a Survivor kit. While human, F1-F6 can change it once during preparation before spending equipment. Return to human to use weapons, equipment or revive; Medics revive faster and carry limited healing.";
        case RID_SCOREBOARD:return "Scores, kills and pings for this match.";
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
        case RID_WEAPON:return "Choose your starting weapon. To customize attachments and save a loadout, open Loadouts from the top bar.";
        case RID_ALLWEAPONS:return "On: practise with every weapon on the number keys and X menu. Off: carry only your loadout, as in a match.";
        case RID_DIFF:return "Recruit is the gentlest starting point. Regular, Veteran and Elite increase hostile toughness, speed and damage.";
        case RID_HOSTILES:return gameMode==MODE_EXTRACTION?"Campaign threats are part of the operation and cannot be disabled.":"Turn hostile forces off for an empty battlefield. Practice still provides training targets.";
        case RID_LANMODE:return gameMode==MODE_EXTRACTION?"Extraction is a cooperative campaign.":"Co-op puts everyone against enemy waves. PvP puts players on opposing sides, using the selected competitive rules.";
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

void Game::menuDrawPage(bool) {
    const float W=(float)width,H=(float)height;
    const Vec4 INK(.95f,.94f,.89f,1),DIM(.68f,.74f,.71f,1),ACCENT(.95f,.62f,.24f,1),PANEL(.025f,.038f,.035f,.97f),LINE(.19f,.24f,.21f,1);
    std::vector<MenuRow> rows; menuBuildRows(rows);
    const int n=(int)rows.size();
    const MenuLayout l=menuLayout(W,H,n);
    const float s=l.ui;
    hud.rect(0,0,W,H,Vec4(.013f,.022f,.019f,.88f));
    hud.rect(0,0,l.px+l.pw+18*s,H,Vec4(.019f,.028f,.026f,.96f));
    drawMenuSections(hud,fontSmall,W,H,PG_MAIN,true,mu.mx,mu.my);
    auto text=[&](const Font& font,float x,float y,float scale,const Vec4& color,const std::string& value,float maximum) {
        hud.text(font,x,y,hudFit(scale,font.measure(value,scale),maximum),color,value);
    };
    const char* title=mu.confirm==RID_RESTART?"RESTART THIS MATCH?":mu.confirm==RID_QUITDESK?"QUIT TO DESKTOP?":mu.confirm?"LEAVE THIS MATCH?":"PAUSED";
    text(fontBig,l.px,82*s,.62f*s,INK,title,l.pw);
    text(fontSmall,l.px,140*s,.48f*s,DIM,mu.confirm?"Your current match will end.":net.active()?"The LAN match is still running.":"Take a moment. Resume when you're ready.",l.pw);
    for(int i=0;i<n;i++) {
        const auto& r=rows[i]; const auto box=l.row(i);
        const bool selected=mu.row==i, primary=r.id==RID_RESUME;
        const Vec4 color=primary?Vec4(.025f,.033f,.030f,1):r.enabled?INK:Vec4(.48f,.53f,.50f,1);
        hud.rect(box.x,box.y,box.w,box.h,primary?ACCENT:selected?Vec4(.13f,.15f,.15f,1):box.contains(mu.mx,mu.my)?Vec4(.075f,.095f,.095f,1):PANEL);
        if(selected)hud.rect(box.x,box.y,4*s,box.h,primary?INK:r.enabled?ACCENT:DIM);
        text(fontSmall,box.x+16*s,box.y+(r.value.empty()?box.h*.28f:box.h*.06f),(r.value.empty()?.62f:.54f)*s,color,r.label,box.w-32*s);
        if(!r.value.empty())text(fontSmall,box.x+16*s,box.y+box.h*.58f,.40f*s,primary?color:DIM,r.value,box.w-32*s);
    }
    if(mu.row>=0&&mu.row<n) {
        std::istringstream input(menuHelp(rows[mu.row].id)); std::string word,line; float y=l.py+16*s;
        hud.rect(l.helpX,l.py,l.helpW,H-l.py-110*s,Vec4(.019f,.028f,.026f,.88f));
        while(input>>word) {
            const std::string next=line.empty()?word:line+" "+word;
            if(!line.empty()&&fontSmall.measure(next,.48f*s)>l.helpW-32*s) { hud.text(fontSmall,l.helpX+16*s,y,.48f*s,DIM,line); y+=22*s; line=word; }
            else line=next;
        }
        if(!line.empty())hud.text(fontSmall,l.helpX+16*s,y,.48f*s,DIM,line);
    }
    if(menuNoticeT>0&&!menuNotice.empty())text(fontSmall,l.px,H-76*s,.46f*s,ACCENT,menuNotice,W-2*l.px);
    hud.rect(l.px,H-42*s,W-2*l.px,s,LINE);
    text(fontSmall,l.px,H-28*s,.43f*s,DIM,padAvailable()?"D-PAD  Navigate    A  Select    B  Resume":"CLICK  Select    ARROWS  Navigate    ENTER  Confirm    ESC  Resume",W-2*l.px);
}
