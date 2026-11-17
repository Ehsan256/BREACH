// Explicit renderer fixture. Ordinary play never enters this path.
#include "game.h"
#include "viewhand.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <string>
int runOperatorHandsAssetTests();

void operatorHandsNativeProbe(Game& g,float dt) {
    const char* requested=std::getenv("MW4_OPERATOR_HANDS_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty())return;
    static bool initialized=false,reported=false,cacheValid=true;
    static bool motionSeen=false,motionComplete=false;static int motionFrames=0;
    const std::string scene=requested;
    const bool motion=scene=="motion-empty"||scene=="motion-tactical";
    if(dt<0) {
        if(!motion||!initialized)return;
        const auto& w=g.weapons[g.curWeapon];
        if(w.reloading) {
            motionSeen=true;
            if(g.frameNo%3==0) {
                std::string base=g.shotPath;const auto dot=base.find_last_of('.');if(dot!=std::string::npos)base.resize(dot);
                char suffix[40];std::snprintf(suffix,sizeof suffix,"-f%04d.bmp",motionFrames++);
                g.saveScreenshot((base+suffix).c_str());
                logLine("[operatorhandsmotion] frame=%d phase=%d t=%.6f total=%.6f",g.frameNo,w.rl.phase,w.rl.t,w.rl.total);
            }
        } else if(motionSeen&&!motionComplete) {
            motionComplete=true;g.shotFrame=g.frameNo+12;
            logLine("[operatorhandsmotion] complete frames=%d mag=%d reserve=%d",motionFrames,w.mag,w.reserve);
        }
        return;
    }
    const char* selected=std::getenv("MW4_OPERATOR_HANDS_WEAPON");
    const char* identity=std::getenv("MW4_OPERATOR_HANDS_SKIN");
    const int weapon=clampInt(selected?std::atoi(selected):0,0,WEAPON_COUNT-1);
    const int skin=clampInt(identity?std::atoi(identity):0,0,4);
    if(!initialized) {
        initialized=true;g.curWeapon=g.lastWeapon=weapon;g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();
        g_set.autoReload=false;g_set.adsToggle=false;g_set.skin=skin;
        prog::g_profReadOnly=true;prog::g_prof.camo[weapon]=0;
        // Ordinary relay challenger rules allow the complete weapon registry;
        // operator selection remains the same production path as normal play.
        g.pvpm.active=true;g.pvpm.mode=PVP_JUGGERNAUT;g.pvpm.over=false;
        g.pvpm.juggernautId=skin==4?g.pvpLocalId():0;
        auto& w=g.weapons[weapon];w=WeaponState();
        w.mag=WEAPONS[weapon].magSize;w.reserve=std::max(30,w.mag*3);
        w.armoryConfigured=true;w.configuration.weapon=weapon;
        if(scene.rfind("reload",0)==0||scene=="motion-empty")w.mag=0;
        if(scene=="tactical"||scene=="motion-tactical")w.mag=std::max(1,w.mag/2);
        g.deployFade=0;g.vmKick=g.vmFlash=g.bloom=0;
        if(scene=="cache")cacheValid=runOperatorHandsAssetTests()==0;
        logLine("[operatorhandsnative] initialized scene=%s weapon=%d skin=%d",requested,weapon,skin);
    }
    if(scene=="ads")g.mouseDown[1]=true;
    if(scene=="run"){g.player.sprinting=true;g.player.vel={0,0,-7.9f};}
    if(motion&&g.frameNo==12)g.inputKey(g_set.key[ACT_RELOAD],true,false);
    if(motion&&g.frameNo==13)g.inputKey(g_set.key[ACT_RELOAD],false,false);
    if(!reported&&g.frameNo>=g.shotFrame-1) {
        reported=true;const auto& w=g.weapons[weapon];
        const bool good=cacheValid&&g.curWeapon==weapon&&g.state==ST_PLAY&&g.viewHandSkin()==skin&&
            (!motion||(motionSeen&&motionComplete&&motionFrames>20&&!w.reloading&&w.mag==weaponMagSize(w,weapon)))&&
            viewHandSelected()==skin&&viewHandAssetsReady(skin)&&
            (scene!="ads"||(g.aiming&&g.adsT>.99f))&&
            (scene!="run"||g.vm.sprint>.90f)&&
            ((scene.rfind("reload",0)!=0&&scene!="tactical")||w.reloading);
        logLine("[operatorhandsnative] %s scene=%s weapon=%d skin=%d mag=%d reload=%d phase=%d ads=%.3f sprint=%.3f",
            good?"PASS":"FAIL",requested,weapon,skin,w.mag,w.reloading?1:0,w.rl.phase,g.adsT,g.vm.sprint);
    }
}
