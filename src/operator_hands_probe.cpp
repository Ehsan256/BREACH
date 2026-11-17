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
        if(w.reloading)motionSeen=true;
        else if(motionSeen&&!motionComplete) {
            motionComplete=true;g.shotFrame=g.frameNo+12;
            logLine("[operatorhandsmotion] complete frames=%d mag=%d reserve=%d",motionFrames,w.mag,w.reserve);
        }
        const char* requestedStride=std::getenv("MW4_OPERATOR_HANDS_STRIDE");
        const int stride=clampInt(requestedStride?std::atoi(requestedStride):2,1,6);
        // Keep the approach and return frames so a contact pop at either end
        // cannot disappear from a reload-only sequence.
        if(g.frameNo>=9&&g.frameNo%stride==0&&(!motionComplete||g.frameNo<=g.shotFrame+5)) {
            std::string base=g.shotPath;const auto extension=base.find_last_of('.');if(extension!=std::string::npos)base.resize(extension);
            char suffix[40];std::snprintf(suffix,sizeof suffix,"-f%04d.bmp",motionFrames++);
            g.saveScreenshot((base+suffix).c_str());
            logLine("[operatorhandsmotion] frame=%d phase=%d t=%.6f total=%.6f reload=%d simulationTime=%.6f dt=%.6f",g.frameNo,w.rl.phase,w.rl.t,w.rl.total,int(w.reloading),g.gameTime,g.frameTime);
            for(int side=0;side<2;++side) {
                const auto& arm=g.vm.handling.arms[side];const auto& hand=g.vm.handling.hands[side].glove;
                const float wristAngle=rad2deg(std::acos(clampf(dot(normalize(arm.wrist-arm.elbow),normalize(hand.transformDir({0,1,0}))),-1,1)));
                logLine("[operatorhandsmotionarm] frame=%d side=%d wristAngle=%.4f shoulder=(%.5f,%.5f,%.5f) elbow=(%.5f,%.5f,%.5f) wrist=(%.5f,%.5f,%.5f)",g.frameNo,side,wristAngle,arm.shoulder.x,arm.shoulder.y,arm.shoulder.z,arm.elbow.x,arm.elbow.y,arm.elbow.z,arm.wrist.x,arm.wrist.y,arm.wrist.z);
            }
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
        const char* requestedStride=std::getenv("MW4_OPERATOR_HANDS_STRIDE");
        const int stride=clampInt(requestedStride?std::atoi(requestedStride):2,1,6);
        const int minimumFrames=std::max(4,int(std::ceil(1.05f/(std::max(.001f,g.frameTime)*stride))));
        const bool good=cacheValid&&g.curWeapon==weapon&&g.state==ST_PLAY&&g.viewHandSkin()==skin&&
            (!motion||(motionSeen&&motionComplete&&motionFrames>=minimumFrames&&!w.reloading&&w.mag==weaponMagSize(w,weapon)))&&
            viewHandSelected()==skin&&viewHandAssetsReady(skin)&&
            (scene!="ads"||(g.aiming&&g.adsT>.99f))&&
            (scene!="run"||g.vm.sprint>.90f)&&
            ((scene.rfind("reload",0)!=0&&scene!="tactical")||w.reloading);
        logLine("[operatorhandsnative] %s scene=%s weapon=%d skin=%d mag=%d reload=%d phase=%d ads=%.3f sprint=%.3f",
            good?"PASS":"FAIL",requested,weapon,skin,w.mag,w.reloading?1:0,w.rl.phase,g.adsT,g.vm.sprint);
        for(int side=0;side<2;++side) {
            const auto& arm=g.vm.handling.arms[side];const auto& hand=g.vm.handling.hands[side].glove;
            const float wristAngle=rad2deg(std::acos(clampf(dot(normalize(arm.wrist-arm.elbow),normalize(hand.transformDir({0,1,0}))),-1,1)));
            logLine("[operatorhandsnativearm] side=%d wristAngle=%.4f upper=%.6f forearm=%.6f reachError=%.6f elbow=(%.5f,%.5f,%.5f)",side,wristAngle,length(arm.elbow-arm.shoulder),length(arm.wrist-arm.elbow),arm.reachError,arm.elbow.x,arm.elbow.y,arm.elbow.z);
        }
    }
}
