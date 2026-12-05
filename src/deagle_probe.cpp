// Opt-in native-renderer fixtures. No effect outside explicit demo captures.
#include "game.h"
#include <cstdlib>
#include <string>

void deagleNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_DEAGLE_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty())return;
    static bool initialized=false,reported=false;
    const std::string scene=requested;
    if(!initialized) {
        initialized=true;g.curWeapon=g.lastWeapon=W_DEAGLE;g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();
        g_set.autoReload=false;prog::g_profReadOnly=true;prog::g_prof.camo[9]=0;
        auto& w=g.weapons[W_DEAGLE];w=WeaponState();w.mag=7;w.reserve=21;
        w.armoryConfigured=true;w.configuration.weapon=W_DEAGLE;
        if(scene=="empty"||scene.rfind("reload-",0)==0)w.mag=0;
        if(scene=="red-dot"){w.armoryConfigured=false;w.optic=OPT_REDDOT;}
        g.deployFade=0;g.vmKick=g.vmFlash=g.bloom=0;
        logLine("[deaglenative] initialized %s",requested);
    }
    if(scene=="fire"&&g.frameNo==g.shotFrame-3)g.tryFire();
    if(!reported&&g.frameNo>=g.shotFrame-1) {
        reported=true;const auto& w=g.weapons[W_DEAGLE];
        const bool good=g.curWeapon==W_DEAGLE&&g.state==ST_PLAY&&
            (scene!="fire"||(g.hfx.stats.shotsFired==1&&w.mag==6))&&
            (scene!="empty"||(w.mag==0&&g.vm.slideBack>.05f))&&
            (scene.rfind("reload-",0)!=0||w.reloading);
        logLine("[deaglenative] %s scene=%s weapon=%d mag=%d shots=%d slide=%.4f reload=%d phase=%d ads=%.2f",
            good?"PASS":"FAIL",requested,g.curWeapon,w.mag,g.hfx.stats.shotsFired,g.vm.slideBack,w.reloading?1:0,w.rl.phase,g.adsT);
    }
}
