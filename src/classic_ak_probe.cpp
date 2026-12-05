// Explicit native capture scenarios; ordinary play never enters this fixture.
#include "game.h"
#include "classic_ak.h"
#include <cstdlib>
#include <string>

void classicAkNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_CLASSIC_AK_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty())return;
    static bool initialized=false,reported=false;
    const std::string scene=requested;
    if(!initialized) {
        initialized=true;g.curWeapon=g.lastWeapon=W_AK;g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();
        g_set.autoReload=false;g_set.adsToggle=false;prog::g_profReadOnly=true;prog::g_prof.camo[8]=0;
        auto& w=g.weapons[W_AK];w=WeaponState();w.mag=30;w.reserve=90;
        w.armoryConfigured=true;w.configuration.weapon=W_AK;
        if(scene.rfind("reload-",0)==0)w.mag=0;
        if(scene=="tactical")w.mag=12;
        if(scene=="red-dot"){w.armoryConfigured=false;w.optic=OPT_REDDOT;}
        if(scene=="suppressor"){w.armoryConfigured=false;w.suppressor=true;}
        g.deployFade=0;g.vmKick=g.vmFlash=g.bloom=0;
        logLine("[classicaknative] initialized scene=%s imported=%d",requested,classicAkAvailable()?1:0);
    }
    // Drive the same held-right-button state as normal mouse input.
    if(scene=="ads"||scene=="red-dot"||scene=="suppressor")g.mouseDown[1]=true;
    if(scene=="fire"&&g.frameNo==g.shotFrame-3)g.tryFire();
    if(!reported&&g.frameNo>=g.shotFrame-1) {
        reported=true;const auto& w=g.weapons[W_AK];
        const bool imported=classicAkAvailable();
        const bool good=g.curWeapon==W_AK&&g.state==ST_PLAY&&(scene=="fallback"?!imported:imported)&&
            (scene!="fire"||(g.hfx.stats.shotsFired==1&&w.mag==29))&&
            ((scene!="ads"&&scene!="red-dot"&&scene!="suppressor")||(g.aiming&&g.adsT>.99f))&&
            ((scene.rfind("reload-",0)!=0&&scene!="tactical")||w.reloading);
        logLine("[classicaknative] %s scene=%s imported=%d weapon=%d mag=%d shots=%d slide=%.4f reload=%d phase=%d ads=%.3f",
            good?"PASS":"FAIL",requested,imported?1:0,g.curWeapon,w.mag,g.hfx.stats.shotsFired,g.vm.slideBack,w.reloading?1:0,w.rl.phase,g.adsT);
    }
}
