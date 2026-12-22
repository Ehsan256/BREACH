// Headless settings / key binding / input routing test.   Breach.exe --settingstest   (results in mw4.log, exit code = failures)
#include "game.h"
#include "models.h"
#include "level_kit.h"
#include "gfx_perf.h"
#include "menu_layout.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

static int s_pass = 0, s_fail = 0;
static void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[settingstest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

int Game::runSettingsTests() {
    s_pass = s_fail = 0;
    logLine("[settingstest] ---- begin ----");
    char buf[160];
    std::string tmp = settingsPath() + ".test";
    const Settings saved = g_set;

    // ---- file round trip
    g_set = Settings();
    g_set.sens = 1.75f; g_set.invertY = true; g_set.fov = 95; g_set.master = 0.5f; g_set.sfx = 0.25f; g_set.music = 0.75f; g_set.voice = 0.1f;
    g_set.quality = 1; g_set.autoScale = false; g_set.showFps = true; g_set.chStyle = 3; g_set.chColor = 4; g_set.chSize = 1.5f;
    g_set.showDamageNumbers = false; g_set.autoReload = false; g_set.key[ACT_FORWARD] = 'E'; settingsBindKey(ACT_RELOAD,'L',true); g_set.key[ACT_FIRE] = VK_MBUTTON;
    g_set.key[ACT_PING] = VK_OEM_3; // Mouse 3 belongs to FIRE in this fixture; P belongs to companion orders.
    g_set.key[ACT_WEAPON_MENU] = VK_OEM_2; g_set.key[ACT_OPTIC] = 'O'; g_set.key[ACT_VEHICLE_OIL] = VK_OEM_1; g_set.primary = W_MP7; g_set.skin = 3; g_set.infectedClass = 2;
    g_set.vmPreset = 2; g_set.vmOffX = 0.05f; g_set.vmOffY = -0.04f; g_set.vmOffZ = 0.12f; g_set.vmFov = 71.0f;
    bool wrote = settingsSaveTo(tmp);
    Settings want = g_set;
    g_set = Settings();
    settingsLoadFrom(tmp);
    bool same = std::fabs(g_set.sens - want.sens) < 1e-3f && g_set.invertY == want.invertY && std::fabs(g_set.fov - want.fov) < 0.05f &&
                std::fabs(g_set.master - want.master) < 1e-3f && std::fabs(g_set.sfx - want.sfx) < 1e-3f && std::fabs(g_set.music - want.music) < 1e-3f &&
                std::fabs(g_set.voice - want.voice) < 1e-3f && g_set.quality == want.quality && g_set.autoScale == want.autoScale &&
                g_set.showFps == want.showFps && g_set.chStyle == want.chStyle && g_set.chColor == want.chColor && std::fabs(g_set.chSize - want.chSize) < 0.01f &&
                g_set.showDamageNumbers == want.showDamageNumbers && g_set.autoReload == want.autoReload && g_set.skin == want.skin && g_set.infectedClass == want.infectedClass &&
                g_set.vmPreset == want.vmPreset && std::fabs(g_set.vmOffX - want.vmOffX) < 1e-3f && std::fabs(g_set.vmOffY - want.vmOffY) < 1e-3f &&
                std::fabs(g_set.vmOffZ - want.vmOffZ) < 1e-3f && std::fabs(g_set.vmFov - want.vmFov) < 0.05f;
    bool keysSame = true;
    for (int a = 0; a < ACT_COUNT; a++) keysSame = keysSame && g_set.key[a] == want.key[a];
    snprintf(buf, sizeof buf, "wrote %d same %d keys %d", wrote, same, keysSame);
    report("save then load keeps every value", wrote && same && keysSame, buf);

    // ---- hostile / hand-edited file: clamped values, reserved + duplicate keys fall back, garbage ignored
    {
        FILE* f = fopen(tmp.c_str(), "wb");
        fputs("character_skin=999\nsensitivity=99\nfov=5\nvolume_master=-3\nquality=9\ncrosshair_style=77\nkey_jump=27\nkey_forward=65\nkey_left=65\nnonsense\n=\nkey_aim=abc\n# comment\n", f);
        fclose(f);
        settingsLoadFrom(tmp);
        snprintf(buf, sizeof buf, "sens %.2f fov %.0f master %.2f q %d style %d jump %d fwd %d left %d", g_set.sens, g_set.fov, g_set.master, g_set.quality, g_set.chStyle, g_set.key[ACT_JUMP], g_set.key[ACT_FORWARD], g_set.key[ACT_LEFT]);
        report("bad values are clamped, reserved / duplicate keys fall back to the defaults",
               g_set.skin == SKIN_COUNT-1 && g_set.sens <= 3.0f && g_set.fov >= 60.0f && g_set.master == 0.0f && g_set.quality == 3 && g_set.chStyle == 4 &&
               g_set.key[ACT_JUMP] == ' ' && g_set.key[ACT_FORWARD] == 'W' && g_set.key[ACT_LEFT] == 'A',
               buf);
    }
    {   // viewmodel presets: out-of-range values clamp, selecting a preset sets the FOV and clears the offsets
        FILE* f = fopen(tmp.c_str(), "wb");
        fputs("viewmodel_preset=9\nviewmodel_x=5\nviewmodel_y=-5\nviewmodel_z=0.5\n", f);
        fclose(f);
        settingsLoadFrom(tmp);
        bool clampOk = g_set.vmPreset == VMPRESET_COUNT - 1 && g_set.vmOffX == 0.15f && g_set.vmOffY == -0.15f && g_set.vmOffZ == 0.20f;
        settingsSetVmPreset(1);
        bool selOk = g_set.vmPreset == 1 && g_set.vmFov == vmPresetDef(1).fov && g_set.vmOffX == 0.0f && g_set.vmOffZ == 0.0f;
        Settings dd;
        bool defOk = dd.vmPreset == 0 && dd.vmOffX == 0.0f && dd.vmFov == vmPresetDef(0).fov;
        snprintf(buf, sizeof buf, "clamp %d select %d default %d", clampOk, selOk, defOk);
        report("viewmodel preset + X/Y/Z offsets: clamped on load, preset select sets FOV and clears offsets", clampOk && selOk && defOk, buf);
    }
    DeleteFileA(tmp.c_str());
    {
        settingsLoadFrom(tmp);   // missing file = defaults
        Settings d;
        bool ok = std::fabs(g_set.sens - d.sens) < 1e-6f && g_set.fov == d.fov && g_set.autoReload && g_set.showDamageNumbers;
        for (int a = 0; a < ACT_COUNT; a++) ok = ok && g_set.key[a] == d.key[a];
        report("missing file gives the defaults (W A S D, SPACE, CTRL, SHIFT, R, G, V, mouse 1 / 2)", ok);
    }
    {
        auto loadText=[&](const char* contents){FILE* f=fopen(tmp.c_str(),"wb");if(f){fputs(contents,f);fclose(f);}settingsLoadFrom(tmp);};
        auto uniqueKeys=[](){for(int a=0;a<ACT_COUNT;a++)for(int b=0;b<a;b++)if(g_set.key[a]==g_set.key[b])return false;return true;};
        g_set=Settings();clearGameplayInput();
        keys['T']=true;const bool thermalOnly=actDown(ACT_THERMAL)&&!actDown(ACT_VOICE);
        keys['T']=false;keys['K']=true;const bool voiceOnly=!actDown(ACT_THERMAL)&&actDown(ACT_VOICE);clearGameplayInput();
        report("thermal defaults to T and push-to-talk to K as independent actions",thermalOnly&&voiceOnly&&std::string(actionName(ACT_THERMAL))=="THERMAL VISION"&&std::string(actionName(ACT_VOICE))=="PUSH TO TALK");

        loadText("key_reload=84\nkey_knife=75\nkey_forward=69\nkey_back=76\n");
        report("legacy T and K conflicts move only those actions to their free defaults",
               uniqueKeys()&&g_setDirty&&g_set.key[ACT_THERMAL]=='T'&&g_set.key[ACT_VOICE]=='K'&&g_set.key[ACT_RELOAD]=='R'&&g_set.key[ACT_KNIFE]=='V'&&g_set.key[ACT_FORWARD]=='E'&&g_set.key[ACT_BACK]=='L');
        loadText("key_reload=84\nkey_forward=82\nkey_knife=75\nkey_jump=86\nkey_back=80\n");
        const Settings migrated=g_set;
        loadText("key_reload=84\nkey_forward=82\nkey_knife=75\nkey_jump=86\nkey_back=80\n");
        bool deterministic=true;for(int a=0;a<ACT_COUNT;++a)deterministic &= g_set.key[a]==migrated.key[a];
        report("legacy migration finds deterministic free keys when old defaults are occupied",
               deterministic&&uniqueKeys()&&g_set.key[ACT_RELOAD]!='T'&&g_set.key[ACT_KNIFE]!='K'&&g_set.key[ACT_FORWARD]=='R'&&g_set.key[ACT_JUMP]=='V'&&g_set.key[ACT_BACK]=='P'&&g_set.key[ACT_THERMAL]=='T'&&g_set.key[ACT_VOICE]=='K');
        settingsSaveTo(tmp);settingsLoadFrom(tmp);bool migratedSaved=true;
        for(int a=0;a<ACT_COUNT;a++)migratedSaved&=g_set.key[a]==migrated.key[a];
        report("migrated controls save and reload without another reassignment",migratedSaved&&uniqueKeys());

        loadText("key_voice=84\nkey_reload=75\nkey_back=76\n");
        report("a partially upgraded file retains its explicit voice binding and unrelated controls",
               uniqueKeys()&&g_set.key[ACT_VOICE]=='T'&&g_set.key[ACT_THERMAL]=='P'&&g_set.key[ACT_RELOAD]=='K'&&g_set.key[ACT_BACK]=='L');
        loadText("key_thermal=80\nkey_voice=76\nkey_reload=84\nkey_knife=75\n");
        report("explicit thermal and voice keys honor the saved custom layout",
               uniqueKeys()&&g_set.key[ACT_THERMAL]=='P'&&g_set.key[ACT_VOICE]=='L'&&g_set.key[ACT_RELOAD]=='T'&&g_set.key[ACT_KNIFE]=='K');
        loadText("key_thermal=82\nkey_voice=75\n");
        report("explicit duplicate thermal bindings retain ordinary invalid-file fallback",
               uniqueKeys()&&g_set.key[ACT_THERMAL]=='T'&&g_set.key[ACT_VOICE]=='K'&&g_set.key[ACT_RELOAD]=='R');

        loadText("key_fire=4\nkey_back=76\n");
        const int migratedPing=g_set.key[ACT_PING];
        report("legacy Mouse3 combat binding survives adding squad ping",uniqueKeys()&&g_setDirty&&g_set.key[ACT_FIRE]==VK_MBUTTON&&g_set.key[ACT_BACK]=='L'&&migratedPing!=VK_MBUTTON);
        settingsSaveTo(tmp);settingsLoadFrom(tmp);
        report("migrated ping and legacy combat bindings persist together",uniqueKeys()&&g_set.key[ACT_FIRE]==VK_MBUTTON&&g_set.key[ACT_BACK]=='L'&&g_set.key[ACT_PING]==migratedPing);
        loadText("key_back=80\n");
        report("adding companion commands preserves an older P binding and assigns the command a free key",uniqueKeys()&&g_set.key[ACT_BACK]=='P'&&g_set.key[ACT_COOP_COMMAND]!='P');
        g_set=Settings();int conflict=settingsBindKey(ACT_THERMAL,'R',false);
        const bool unchanged=g_set.key[ACT_THERMAL]=='T'&&g_set.key[ACT_RELOAD]=='R';
        int swapped=settingsBindKey(ACT_THERMAL,'R',true);settingsSaveTo(tmp);settingsLoadFrom(tmp);
        report("thermal rebinding warns before swapping and persists without changing voice",
               conflict==ACT_RELOAD&&unchanged&&swapped==ACT_RELOAD&&g_set.key[ACT_THERMAL]=='R'&&g_set.key[ACT_RELOAD]=='T'&&g_set.key[ACT_VOICE]=='K'&&uniqueKeys());
        DeleteFileA(tmp.c_str());g_set=Settings();
    }

    // ---- input routing through the settings
    state = ST_PLAY;
    mouseCaptured = false;
    colliders.clear(); ramps.clear();
    buildCollisionGrid();
    auto resetP = [&]() {
        reviveEnabled = true;
        std::memset(keys, 0, sizeof(keys)); std::memset(pressed, 0, sizeof(pressed));
        mouseDown[0] = mouseDown[1] = mouseDown[2] = false;
        mouseDX = mouseDY = 0;
        resetGame();
        state = ST_PLAY;
        player.pos = Vec3(0, 0, 0);
        vm.dbgReload = -1.0f; vm.dbgFlags = 0; vm.dbgInit = true;
    };
    const float DT = 1.0f / 60.0f;
    auto walk = [&](int vk) {
        resetP();
        keys[vk] = true;
        for (int i = 0; i < 60; i++) updatePlayer(DT);
        keys[vk] = false;
        return std::sqrt(player.pos.x * player.pos.x + player.pos.z * player.pos.z);
    };
    g_set = Settings();
    float dW = walk('W'), dI = walk('I');
    snprintf(buf, sizeof buf, "default: W walks %.2f m, I walks %.2f m", dW, dI);
    report("default binding: W moves, I does not", dW > 2.0f && dI < 0.01f, buf);
    g_set.key[ACT_FORWARD] = 'I';
    dW = walk('W'); dI = walk('I');
    snprintf(buf, sizeof buf, "rebound: W walks %.2f m, I walks %.2f m", dW, dI);
    report("rebound forward=I: I moves, W does not", dI > 2.0f && dW < 0.01f, buf);
    g_set = Settings();
    {   // crouch: CTRL by default, legacy C still works while the binding is the default, but not after rebinding
        resetP(); keys['C'] = true; updatePlayer(DT); bool c1 = player.crouched; keys['C'] = false;
        g_set.key[ACT_CROUCH] = 'X';
        resetP(); keys['C'] = true; updatePlayer(DT); bool c2 = player.crouched; keys['C'] = false;
        keys['X'] = true; updatePlayer(DT); bool c3 = player.crouched; keys['X'] = false;
        report("crouch: legacy C works at default, rebinding to X replaces it", c1 && !c2 && c3);
        g_set = Settings();
    }
    {
        for(bool toggle:{false,true}) {
            g_set.sprintToggle=toggle;
            resetP();
            keys['W']=keys[VK_SHIFT]=keys['C']=true;
            pressed[VK_SHIFT]=pressed['C']=true;
            updatePlayer(DT);
            const bool buffered=player.slideBuffer>0&&player.sprinting&&!player.crouched;
            pressed[VK_SHIFT]=pressed['C']=false;
            if(toggle)keys[VK_SHIFT]=false;
            bool started=false;
            for(int i=0;i<15&&!started;++i) {
                const float previousSpeed=length(Vec3(player.vel.x,0,player.vel.z));
                updatePlayer(DT);
                if(player.slideT>0)started=player.crouched&&length(Vec3(player.vel.x,0,player.vel.z))>previousSpeed;
            }
            for(int i=0;i<60;++i)updatePlayer(DT);
            const bool resumed=player.slideT<=0&&player.sprinting&&!player.crouched;
            report(toggle?"slide input works with sprint toggle and returns to sprint":"simultaneous Shift and C buffers a slide and returns to held sprint",
                   buffered&&started&&resumed);
        }
        g_set=Settings();
    }

    // mouse sensitivity + invert Y
    {
        resetP(); mouseDX = 100; mouseDY = 50; updatePlayer(DT);
        float yaw1 = -player.yaw, pit1 = -player.pitch;
        g_set.sens = 2.0f;
        resetP(); mouseDX = 100; mouseDY = 50; updatePlayer(DT);
        float yaw2 = -player.yaw, pit2 = -player.pitch;
        g_set.invertY = true;
        resetP(); mouseDX = 100; mouseDY = 50; updatePlayer(DT);
        float pit3 = -player.pitch;
        snprintf(buf, sizeof buf, "yaw %.4f -> %.4f, pitch %.4f -> %.4f, inverted %.4f", yaw1, yaw2, pit1, pit2, pit3);
        report("sensitivity 2.0 doubles the turn rate; invert Y flips pitch", std::fabs(yaw2 / yaw1 - 2.0f) < 0.01f && std::fabs(pit2 / pit1 - 2.0f) < 0.01f && std::fabs(pit3 + pit2) < 1e-5f, buf);
        g_set = Settings();
    }

    // fire / aim rebinding (inputKey is what the window procedure calls)
    {
        resetP();
        g_set.key[ACT_FIRE] = 'F';
        inputKey(VK_LBUTTON, true, false);
        bool lmbIgnored = !mouseDown[0] && keys[VK_LBUTTON] && pressed[VK_LBUTTON];
        inputKey(VK_LBUTTON, false, false);
        inputKey('F', true, false);
        bool fireOn = mouseDown[0] && mousePressed[0];
        inputKey('F', true, true);   // key auto-repeat must not create a new press
        mousePressed[0] = false; inputKey('F', true, true);
        bool noRepeatPress = !mousePressed[0];
        inputKey('F', false, false);
        bool fireOff = !mouseDown[0];
        g_set.key[ACT_AIM] = VK_XBUTTON1;
        inputKey(VK_XBUTTON1, true, false);
        bool aimOn = mouseDown[1];
        inputKey(VK_XBUTTON1, false, false);
        report("fire = F, aim = mouse 4: routed to mouseDown[], old buttons no longer fire", lmbIgnored && fireOn && noRepeatPress && fireOff && aimOn && !mouseDown[1]);
        g_set = Settings();
        resetP();
    }

    // Exercise focus/menu transitions on a separate headless game. Keep globals
    // and the user's profile intact; none of these checks needs a window/device.
    {
        const Settings beforeSettings=g_set;const bool beforeDirty=g_setDirty;
        const UpgLevels beforeUpgrades=g_upgLocal;
        const auto beforeProfile=prog::g_prof;const bool beforeProfileDirty=prog::g_profDirty,beforeReadOnly=prog::g_profReadOnly;
        prog::g_profReadOnly=true;prog::g_profDirty=false;g_set=Settings();
        auto fixture=std::make_unique<Game>();Game& t=*fixture;
        t.mute=true;t.gameMode=MODE_PRACTICE;t.resetGame();t.state=ST_PAUSE;t.mouseCaptured=false;
        t.vm.dbgInit=true;t.vm.dbgFlags=0;t.vm.dbgReload=t.vm.dbgAds=-1;
        t.inputKey(VK_LBUTTON,true,false);t.inputKey(VK_RBUTTON,true,false);t.inputKey('W',true,false);
        t.mouseDown[2]=t.mousePressed[2]=true;t.mouseDX=90;t.mouseDY=-40;t.wheelQueue=4;t.clicked=true;
        t.adsLatch=t.sprintLatch=true;t.fireBufT=.2f;queuePush(t.actQueue,QA_GRENADE);
        std::vector<MenuRow> rows;t.menuBuildRows(rows);
        int resume=-1;for(const auto& r:rows)if(r.label=="RESUME")resume=r.id;
        const int magazine=t.weapons[W_M4].mag,frags=t.grenades;
        if(resume>=0)t.menuActivate(resume);
        bool cleared=!t.clicked&&t.wheelQueue==0&&t.mouseDX==0&&t.mouseDY==0&&!t.adsLatch&&!t.sprintLatch&&t.fireBufT==0&&t.actQueue.kind==QA_NONE;
        for(bool key:t.keys)cleared&=!key;for(bool key:t.pressed)cleared&=!key;
        for(int i=0;i<3;i++)cleared&=!t.mouseDown[i]&&!t.mousePressed[i];
        t.updateWeapons(DT);
        report("polish: resuming consumes menu input without firing, switching or throwing",resume>=0&&t.state==ST_PLAY&&t.mouseCaptured&&cleared&&t.curWeapon==W_M4&&t.weapons[W_M4].mag==magazine&&t.grenades==frags);
        t.inputKey(VK_LBUTTON,true,false);t.inputKey('W',true,false);t.wheelQueue=3;t.clicked=true;
        t.handle(WM_ACTIVATE,WA_INACTIVE,0);
        bool focusClear=t.state==ST_PAUSE&&!t.mouseCaptured&&!t.clicked&&t.wheelQueue==0&&!t.mouseDown[0]&&!t.mousePressed[0]&&!t.keys['W']&&!t.pressed['W'];
        report("polish: losing focus clears held and pending gameplay input",focusClear);
        t.state=ST_PLAY;t.captureMouse(true);t.handle(WM_KEYDOWN,VK_ESCAPE,0);
        bool pausedOnce=t.state==ST_PAUSE;
        for(int n=0;n<10;n++)t.handle(WM_KEYDOWN,VK_ESCAPE,LPARAM(0x40000000));
        bool stayedPaused=t.state==ST_PAUSE;
        t.handle(WM_KEYUP,VK_ESCAPE,0);t.handle(WM_KEYDOWN,VK_ESCAPE,0);
        bool resumed=t.state==ST_PLAY;
        bool fullscreenBefore=t.fullscreen;t.handle(WM_KEYDOWN,VK_F11,LPARAM(0x40000000));
        report("polish: held Escape does not toggle repeatedly and F11 repeats are ignored",pausedOnce&&stayedPaused&&resumed&&t.fullscreen==fullscreenBefore);

        t.clearGameplayInput();t.gameMode=MODE_EXTRACTION;t.state=ST_PAUSE;t.mu=MenuUi();t.mu.pausePage=1;t.mu.tab=3;g_set.skin=1;
        t.menuBuildRows(rows);int operatorId=-1;bool disabled=false;
        for(const auto& r:rows)if(r.label=="MULTIPLAYER CHARACTER"){operatorId=r.id;disabled=!r.enabled&&r.value=="LOCKED FOR THIS OPERATION";}
        if(operatorId>=0){t.menuActivate(operatorId);t.menuAdjust(operatorId,1);}
        report("polish: a deployed Blackwater operator cannot invalidate the issued loadout",operatorId>=0&&disabled&&!t.mu.operatorChoosing&&g_set.skin==1);
        t.state=ST_MENU;t.mu.page=3;t.mu.tab=3;t.menuBuildRows(rows);bool selectable=false;
        for(const auto& r:rows)if(r.id==operatorId)selectable=r.enabled;
        if(operatorId>=0){t.menuActivate(operatorId);t.menuAdjust(operatorId,1);}
        report("polish: operator choice remains available before deployment",selectable&&t.mu.operatorChoosing&&g_set.skin==2);

        t.mu=MenuUi();t.resetGame();t.state=ST_PLAY;t.curWeapon=W_M24;t.extractionStart();t.clearGameplayInput();
        t.vm.dbgInit=true;t.vm.dbgFlags=0;t.vm.dbgReload=t.vm.dbgAds=-1;
        auto& life=t.exLife.slots[1];life.health=t.player.health=50;life.kits=1;
        auto scopeIn=[&](){t.aiming=true;t.adsLatch=true;for(int n=0;n<50;n++)t.updateAds(DT);};
        auto scopeOut=[&](){return !t.aiming&&!t.adsLatch&&!t.vm.scoped&&t.adsT<.001f&&t.scopeFade<.001f&&t.currentFov()>g_set.fov-.2f;};
        scopeIn();bool enteredScope=t.vm.scoped&&t.scopeFade>.99f;
        t.keys['H']=true;t.mouseDown[0]=t.mousePressed[0]=true;int rounds=t.weapons[W_M24].mag;
        for(int n=0;n<40;n++)t.updateWeapons(DT);
        report("polish: medical treatment leaves sniper zoom smoothly without firing",enteredScope&&scopeOut()&&t.weapons[W_M24].mag==rounds);
        t.clearGameplayInput();scopeIn();life.recovery=.6f;
        for(int n=0;n<40;n++)t.updateWeapons(DT);
        report("polish: recovery also clears an active scope",scopeOut());
        life.recovery=0;t.clearGameplayInput();scopeIn();
        auto& teammate=t.exLife.slots[2];teammate.present=true;teammate.status=XL_DOWN;teammate.pos=t.player.pos+Vec3(1,0,0);
        t.keys['F']=true;for(int n=0;n<40;n++)t.updateWeapons(DT);
        report("polish: rescuing a teammate releases the scope overlay",scopeOut());
        teammate=ExLifeSlot();t.clearGameplayInput();scopeIn();
        life.status=XL_DOWN;life.health=0;life.bleed=20;life.deadline=t.exLife.clock+20;t.player.health=0;t.state=ST_DEAD;
        for(int n=0;n<40;n++)t.update(DT);
        report("polish: downed update removes scope zoom while retaining the rescue window",scopeOut()&&t.state==ST_DEAD&&life.status==XL_DOWN&&!t.ex.result);
        t.clearGameplayInput();life.status=XL_ACTIVE;life.health=t.player.health=100;life.kits=1;life.recovery=0;t.state=ST_PLAY;t.curWeapon=W_M4;
        t.weapons[W_M4].cooldown=t.weapons[W_M4].switchTimer=0;t.keys['H']=true;t.mouseDown[0]=t.mousePressed[0]=true;
        rounds=t.weapons[W_M4].mag;t.updateWeapons(DT);
        report("polish: holding treatment at full health does not block the trigger",t.weapons[W_M4].mag==rounds-1&&life.kits==1);
        t.clearGameplayInput();t.net.leave();
        g_set=beforeSettings;g_setDirty=beforeDirty;g_upgLocal=beforeUpgrades;
        prog::g_prof=beforeProfile;prog::g_profDirty=beforeProfileDirty;prog::g_profReadOnly=beforeReadOnly;
    }

    // reload key + auto reload toggle
    {
        resetP();
        weapons[W_M4].mag = 10; weapons[W_M4].reserve = 90;
        settingsBindKey(ACT_THROWKNIFE,VK_OEM_4,true); // L is already the throwing-knife default.
        settingsBindKey(ACT_RELOAD,'L',true);
        pressed['R'] = true; updateWeapons(DT); pressed['R'] = false;
        bool rIgnored = !weapons[W_M4].reloading;
        pressed['L'] = true; updateWeapons(DT); pressed['L'] = false;
        bool reboundReloads = weapons[W_M4].reloading;
        report("reload bound to L: R ignored, L reloads", rIgnored && reboundReloads);
        g_set = Settings();

        for (int on = 0; on < 2; on++) {
            resetP();
            g_set.autoReload = on != 0;
            weapons[W_M4].mag = 0; weapons[W_M4].reserve = 90;
            for (int i = 0; i < 90; i++) updateWeapons(DT);   // 1.5 s with an empty magazine
            bool reloaded = weapons[W_M4].reloading || weapons[W_M4].mag > 0;
            report(on ? "auto reload ON: an empty magazine reloads by itself" : "auto reload OFF: an empty magazine stays empty until R", on ? reloaded : !reloaded);
        }
        g_set = Settings();
    }

    // new bindings + the ARSENAL primary weapon
    {
        Settings d;
        report("new bindings default to X (weapon menu), I (inspect), B (optic), N (suppressor), H (grip); primary defaults to -1",
               d.key[ACT_WEAPON_MENU] == 'X' && d.key[ACT_INSPECT] == 'I' && d.key[ACT_OPTIC] == 'B' && d.key[ACT_SUPPRESSOR] == 'N' && d.key[ACT_GRIP] == 'H' && d.primary == -1);
        g_set = Settings();
        g_set.key[ACT_WEAPON_MENU] = VK_OEM_2; g_set.key[ACT_OPTIC] = 'O'; g_set.key[ACT_VEHICLE_OIL] = VK_OEM_1; g_set.primary = W_MP7;
        settingsSaveTo(tmp); g_set = Settings(); settingsLoadFrom(tmp);
        bool rt = g_set.key[ACT_WEAPON_MENU] == VK_OEM_2 && g_set.key[ACT_OPTIC] == 'O' && g_set.primary == W_MP7 && g_set.key[ACT_INSPECT] == 'I';
        FILE* f = fopen(tmp.c_str(), "wb"); fputs("primary_weapon=99\nkey_weapon_menu=27\n", f); fclose(f);
        settingsLoadFrom(tmp);
        report("new bindings and primary weapon persist; primary is clamped, a reserved key falls back to X",
               rt && g_set.primary == MODERN_WEAPON_COUNT - 1 && g_set.key[ACT_WEAPON_MENU] == 'X');
        DeleteFileA(tmp.c_str());
    }

    {
        bool savedMute=mute; mute=true;
        g_set.skin=2; state=ST_MENU; mu.page=3; mu.tab=3;
        std::vector<MenuRow> rows; menuBuildRows(rows);
        auto row=std::find_if(rows.begin(),rows.end(),[](const MenuRow& r){return r.label=="MULTIPLAYER CHARACTER";});
        bool opened=row!=rows.end();
        if(opened) menuActivate(row->id);
        opened=opened && mu.operatorChoosing && mu.operatorChoice==2;
        std::memset(pressed,0,sizeof(pressed)); pressed[VK_RIGHT]=true; menuFrame(DT,false);
        bool moved=mu.operatorChoice==3;
        std::memset(pressed,0,sizeof(pressed)); pressed[VK_ESCAPE]=true; menuFrame(DT,false);
        report("operators: settings picker navigates and cancel keeps the saved choice",opened && moved && !mu.operatorChoosing && g_set.skin==2);
        std::memset(pressed,0,sizeof(pressed)); mute=savedMute;
    }

    {
        Net host, client, late;
        int port = 28600;
        bool bound = false;
        for (; port < 28632; port++) if (host.host(port, true, 0, "HOST")) { bound = true; break; }
        auto pump = [&](int ms) {
            ULONGLONG end = GetTickCount64() + ms;
            do { host.update(0); client.update(0); late.update(0); Sleep(5); } while (GetTickCount64() < end);
        };
        if (bound) {
            host.setLocalSkin(1); client.setLocalSkin(3);
            client.beginJoin(port, "127.0.0.1", "CLIENT"); pump(1700);
            auto matches = [](Net& n, int id, int skin) { auto p=n.findById(id); return p && p->skin==skin; };
            report("operators: saved host and client choices reach both rosters", client.status()==NET_READY && matches(client,host.myId(),1) && matches(host,client.myId(),3));
            late.setLocalSkin(2); late.beginJoin(port,"127.0.0.1","LATE"); pump(1700);
            report("operators: late join receives all existing choices", late.status()==NET_READY && matches(late,host.myId(),1) && matches(late,client.myId(),3) && matches(client,late.myId(),2));
            bool all=true;
            for(int op=0;op<SKIN_COUNT;op++) {
                client.setLocalSkin(op); pump(650);
                all = all && matches(host,client.myId(),op) && matches(late,client.myId(),op) && matches(client,client.myId(),op);
            }
            report("operators: every choice synchronizes during a connected match", all);
            client.leave(); pump(100); client.setLocalSkin(3); client.beginJoin(port,"127.0.0.1","CLIENT"); pump(1700);
            report("operators: reconnect republishes the selected operator",client.status()==NET_READY && matches(host,client.myId(),3) && matches(late,client.myId(),3));
        } else report("operators: test host can bind a local UDP port",false);
        late.leave(); client.leave(); host.leave();
    }

    // =================================================================== plan 3 (C9..C15, G14, G15, I6, I10)
    g_set = Settings();
    {   // new settings persist, are clamped, and a pre-existing cfg without them loads the defaults
        g_set.rawInput = false; g_set.scopeSens = 0.6f; g_set.adsToggle = true; g_set.crouchToggle = true; g_set.sprintToggle = true;
        g_set.fxScale = 0.25f; g_set.hudScale = 1.2f; g_set.hudOpacity = 0.5f; g_set.renderScale = 0.95f;
        settingsSaveTo(tmp); g_set = Settings(); settingsLoadFrom(tmp);
        bool rt = !g_set.rawInput && std::fabs(g_set.scopeSens - 0.6f) < 0.01f && g_set.adsToggle && g_set.crouchToggle && g_set.sprintToggle &&
                  std::fabs(g_set.fxScale - 0.25f) < 0.01f && std::fabs(g_set.hudScale - 1.2f) < 0.01f && std::fabs(g_set.hudOpacity - 0.5f) < 0.01f && std::fabs(g_set.renderScale - 0.95f) < 0.01f;
        FILE* f = fopen(tmp.c_str(), "wb"); fputs("scope_sensitivity=50\ncamera_effects=-4\nhud_scale=9\nhud_opacity=0\nrender_scale=0.1\n", f); fclose(f);
        settingsLoadFrom(tmp);
        bool cl = g_set.scopeSens == 2.0f && g_set.fxScale == 0.0f && g_set.hudScale == 1.3f && std::fabs(g_set.hudOpacity - 0.3f) < 1e-5f && g_set.renderScale == 0.4f;
        f = fopen(tmp.c_str(), "wb"); fputs("sensitivity=1.5\n", f); fclose(f);
        settingsLoadFrom(tmp);
        bool df = g_set.rawInput && !g_set.adsToggle && !g_set.crouchToggle && !g_set.sprintToggle && g_set.fxScale == 1.0f && g_set.hudScale == 1.0f && g_set.renderScale == 1.0f && g_set.scopeSens == 1.0f;
        DeleteFileA(tmp.c_str());
        report("C10/C12/C13/I6/G14: new settings round-trip, clamp, and default when absent", rt && cl && df);
        g_set = Settings();
    }
    {
        // A restart must retain the selected workload at every quality tier,
        // independently of whether the runtime governor is enabled.
        bool roundTrip=true;
        for(int quality=0;quality<4;quality++)for(bool dynamic:{false,true})for(float scale:{.4f,.5f,.7f,1.f}) {
            g_set=Settings();g_set.quality=quality;g_set.autoScale=dynamic;g_set.renderScale=scale;
            const bool savedScale=settingsSaveTo(tmp);
            g_set=Settings();settingsLoadFrom(tmp);
            roundTrip&=savedScale&&std::fabs(g_set.renderScale-scale)<.0001f&&g_set.quality==quality&&g_set.autoScale==dynamic;
        }
        report("resolution scale: 40/50/70/100 percent survive restart at every quality and governor setting",roundTrip);
        bool loaded=true;
        const struct InvalidScale {const char* value;float expected;} invalid[]={
            {"-2",.4f},{"0",.4f},{"0.39",.4f},{"1.2",1.f},{"nan",1.f},{"inf",1.f},{"-inf",1.f},
            {"",1.f},{"bad",1.f},{"0.5oops",1.f},{"1e9999",1.f},{"-1e100",.4f}
        };
        for(const auto& scale:invalid) {
            FILE* f=fopen(tmp.c_str(),"wb");
            if(!f){loaded=false;logLine("[settingstest] render_scale '%s': fixture file could not be opened",scale.value);continue;}
            fprintf(f,"render_scale=%s\nquality=0\nauto_scale=0\n",scale.value);fclose(f);
            settingsLoadFrom(tmp);
            const bool valid=std::isfinite(g_set.renderScale)&&std::fabs(g_set.renderScale-scale.expected)<.0001f&&g_set.quality==0&&!g_set.autoScale;
            if(!valid)logLine("[settingstest] render_scale '%s': got %.4f expected %.4f quality=%d auto_scale=%d",scale.value,g_set.renderScale,scale.expected,g_set.quality,g_set.autoScale?1:0);
            loaded&=valid;
        }
        report("resolution scale: invalid file values clamp safely without changing quality or governor",loaded);
        bool savedFinite=true;
        for(float invalidValue:{-2.f,1.2f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
            g_set=Settings();g_set.renderScale=invalidValue;
            const float expected=std::isfinite(invalidValue)&&invalidValue<.4f?.4f:1.f;
            const bool savedScale=settingsSaveTo(tmp);settingsLoadFrom(tmp);
            savedFinite&=savedScale&&std::isfinite(g_set.renderScale)&&std::fabs(g_set.renderScale-expected)<.0001f;
        }
        report("resolution scale: saved invalid runtime values reload as finite supported settings",savedFinite);
        DeleteFileA(tmp.c_str());g_set=Settings();
    }
    {   // C9: conflict detection never swaps silently
        g_set = Settings();
        int c1 = settingsKeyConflict(ACT_RELOAD, 'W');                 // W = forward
        int b1 = settingsBindKey(ACT_RELOAD, 'W', false);              // warn only
        bool untouched = g_set.key[ACT_RELOAD] == 'R' && g_set.key[ACT_FORWARD] == 'W';
        int b2 = settingsBindKey(ACT_RELOAD, 'W', true);               // confirmed swap
        bool swapped = g_set.key[ACT_RELOAD] == 'W' && g_set.key[ACT_FORWARD] == 'R';
        int b3 = settingsBindKey(ACT_JUMP, VK_OEM_3, false);
        int b4 = settingsBindKey(ACT_JUMP, VK_ESCAPE, true);
        snprintf(buf, sizeof buf, "conflict %d, warn %d, swap %d, free %d, reserved %d", c1, b1, b2, b3, b4);
        report("C9: a used key warns first (no change), swaps only when confirmed; free keys bind, reserved are refused",
               c1 == ACT_FORWARD && b1 == ACT_FORWARD && untouched && b2 == ACT_FORWARD && swapped && b3 == -1 && g_set.key[ACT_JUMP] == VK_OEM_3 && b4 == -2, buf);
        g_set = Settings();
        // through the real menu: first press warns, the same key again confirms (RID_KEY0 = 100 in menu.cpp). The menu saves breach.cfg: back it up and restore.
        std::string cfgBackup;
        { FILE* cf = fopen(settingsPath().c_str(), "rb"); if (cf) { char tb[512]; size_t n; while ((n = fread(tb, 1, sizeof tb, cf)) > 0) cfgBackup.append(tb, n); fclose(cf); } }
        bool savedMute = mute; mute = true;
        state = ST_MENU; mu.page = 3; mu.tab = 0; mu.confirm = 0; mu.capturing = true; mu.capRow = 100 + ACT_RELOAD; mu.pendingVk = 0;
        std::memset(pressed, 0, sizeof(pressed)); pressed['W'] = true; menuFrame(DT, false);
        bool warned = mu.capturing && mu.pendingVk == 'W' && g_set.key[ACT_RELOAD] == 'R' && g_set.key[ACT_FORWARD] == 'W';
        std::memset(pressed, 0, sizeof(pressed)); pressed['W'] = true; menuFrame(DT, false);
        bool done = !mu.capturing && g_set.key[ACT_RELOAD] == 'W' && g_set.key[ACT_FORWARD] == 'R';
        std::memset(pressed, 0, sizeof(pressed)); mute = savedMute;
        if (!cfgBackup.empty()) { FILE* cf = fopen(settingsPath().c_str(), "wb"); if (cf) { fwrite(cfgBackup.data(), 1, cfgBackup.size(), cf); fclose(cf); } }
        else DeleteFileA(settingsPath().c_str());
        report("C9: rebinding menu - first press warns, second press of the same key swaps", warned && done);
        g_set = Settings();
    }
    {   // G15 presets
        g_set = Settings();
        bool ok = true;
        for (int p = 0; p < PRESET_COUNT; p++) { settingsApplyPreset(p); ok = ok && settingsPresetIndex() == p; }
        settingsApplyPreset(0); bool low = g_set.quality == 0 && g_set.autoScale && g_set.renderScale < 0.95f;
        settingsApplyPreset(3); bool ultra = g_set.quality == 3 && !g_set.autoScale && g_set.renderScale == 1.0f;
        g_set.renderScale = 0.55f; bool custom = settingsPresetIndex() == -1;
        report("G15: five presets bundle quality + dynamic resolution + render scale, a hand edit reads as CUSTOM", ok && low && ultra && custom && std::string(presetName(-1)) == "CUSTOM");
        g_set = Settings();
    }
    {
        settingsApplyPreset(4);g_set.fullscreen=true;
        bool basic=graphicsVeryLow()&&g_set.quality==0&&g_set.autoScale&&std::fabs(g_set.renderScale-.65f)<.001f&&std::string(presetName(4))=="VERY LOW";
        bool stored=settingsSaveTo(tmp);g_set=Settings();settingsLoadFrom(tmp);
        bool loaded=graphicsVeryLow()&&g_set.fullscreen;
        report("Very Low and fullscreen survive config round trip with the smaller render-scale preset",basic&&stored&&loaded&&graphicsVeryLow()&&g_set.fullscreen&&settingsPresetIndex()==4);
        settingsApplyPreset(0);
        report("selecting an ordinary preset exits Very Low without changing display mode",!graphicsVeryLow()&&g_set.quality==0&&g_set.fullscreen&&settingsPresetIndex()==0);
        g_set=Settings();g_set.quality=0;g_set.renderScale=.65f;
        report("a custom Low scale is distinct from the Very Low material profile",settingsPresetIndex()==-1&&!graphicsVeryLow());
        g_set=Settings();
    }
    {
        auto owned=std::make_unique<Game>();Game& window=*owned;
        window.hwnd=CreateWindowExA(0,"STATIC","BREACH display regression",WS_OVERLAPPEDWINDOW,80,70,720,480,nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
        bool entered=false,repeatIgnored=false,restored=false,popupRestored=false,maximizedRestored=false;
        if(window.hwnd) {
            RECT before{},after{};GetWindowRect(window.hwnd,&before);
            MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoA(MonitorFromWindow(window.hwnd,MONITOR_DEFAULTTONEAREST),&monitor);
            window.menuAdjust(RID_DISPLAYMODE,1);GetWindowRect(window.hwnd,&after);
            entered=window.fullscreen&&g_set.fullscreen&&EqualRect(&after,&monitor.rcMonitor);
            window.handle(WM_SYSKEYDOWN,VK_RETURN,LPARAM(0x60000000));repeatIgnored=window.fullscreen;
            window.handle(WM_SYSKEYDOWN,VK_RETURN,LPARAM(0x20000000));GetWindowRect(window.hwnd,&after);
            restored=!window.fullscreen&&!g_set.fullscreen&&EqualRect(&before,&after)&&((GetWindowLongPtrA(window.hwnd,GWL_STYLE)&WS_OVERLAPPEDWINDOW)==WS_OVERLAPPEDWINDOW);
            SetWindowLongPtrA(window.hwnd,GWL_STYLE,WS_POPUP|WS_VISIBLE);
            SetWindowPos(window.hwnd,nullptr,monitor.rcMonitor.left,monitor.rcMonitor.top,monitor.rcMonitor.right-monitor.rcMonitor.left,monitor.rcMonitor.bottom-monitor.rcMonitor.top,SWP_FRAMECHANGED|SWP_NOACTIVATE);
            window.fullscreen=true;window.windowedPlacementValid=false;window.windowedStyle=WS_OVERLAPPEDWINDOW;window.windowedRect=before;
            window.toggleFullscreen();GetWindowRect(window.hwnd,&after);
            popupRestored=!window.fullscreen&&EqualRect(&before,&after)&&((GetWindowLongPtrA(window.hwnd,GWL_STYLE)&WS_OVERLAPPEDWINDOW)==WS_OVERLAPPEDWINDOW);
            ShowWindow(window.hwnd,SW_SHOWMAXIMIZED);
            window.toggleFullscreen();window.toggleFullscreen();
            maximizedRestored=IsZoomed(window.hwnd)!=FALSE&&!window.fullscreen;
            DestroyWindow(window.hwnd);window.hwnd=nullptr;
        }
        report("display mode and Alt+Enter enter borderless fullscreen and restore the owned window",entered&&repeatIgnored&&restored);
        report("a borderless startup can restore a real resizable window",popupRestored);
        report("fullscreen round trip preserves a maximized window",maximizedRestored);
        g_set=Settings();
    }
    {   // GFX: first-run GPU detection (GL_RENDERER) -> default preset, preset mapping, frametime ring
        char d[200]; bool ok = gfxPerfSelfTest(d, sizeof d);
        report((std::string("GFX: iGPU / discrete / software GL_RENDERER classification, MEDIUM-0.85 iGPU default, frametime ring (") + d + ")").c_str(), ok);
    }
    {   // C10: aimed sensitivity multiplier
        resetP(); mouseDX = 100; updatePlayer(DT); float y1 = -player.yaw;
        g_set.scopeSens = 0.5f;
        resetP(); mouseDX = 100; updatePlayer(DT); float y2 = -player.yaw;           // not aiming: unchanged
        resetP(); aiming = true; mouseDX = 100; updatePlayer(DT); float y3 = -player.yaw;
        snprintf(buf, sizeof buf, "hip %.4f, hip with 0.5x %.4f, aimed %.4f", y1, y2, y3);
        report("C10: aimed-sensitivity multiplier only applies while aiming", std::fabs(y2 - y1) < 1e-6f && std::fabs(y3 / y1 - 0.5f) < 0.01f, buf);
        g_set = Settings();
    }
    {   // C12: toggle vs hold
        for (int tog = 0; tog < 2; tog++) {
            g_set = Settings(); g_set.adsToggle = tog != 0;
            resetP();
            for (int i = 0; i < 40; i++) updateWeapons(DT);
            mouseDown[1] = true; mousePressed[1] = true; updateWeapons(DT);
            bool on1 = aiming;
            mouseDown[1] = false; mousePressed[1] = false; for (int i = 0; i < 5; i++) updateWeapons(DT);
            bool afterRelease = aiming;
            mouseDown[1] = true; mousePressed[1] = true; updateWeapons(DT);
            mouseDown[1] = false; mousePressed[1] = false; updateWeapons(DT);
            bool afterSecond = aiming;
            report(tog ? "C12: ADS toggle - press holds the aim, second press releases" : "C12: ADS hold - releasing the button ends the aim",
                   tog ? (on1 && afterRelease && !afterSecond) : (on1 && !afterRelease && !afterSecond));
        }
        g_set = Settings(); g_set.crouchToggle = true;
        resetP();
        keys[VK_CONTROL] = true; pressed[VK_CONTROL] = true; updatePlayer(DT); bool c1 = player.crouched;
        keys[VK_CONTROL] = false; pressed[VK_CONTROL] = false; for (int i = 0; i < 20; i++) updatePlayer(DT); bool c2 = player.crouched;
        keys[VK_CONTROL] = true; pressed[VK_CONTROL] = true; updatePlayer(DT); keys[VK_CONTROL] = false; pressed[VK_CONTROL] = false;
        for (int i = 0; i < 20; i++) updatePlayer(DT); bool c3 = player.crouched;
        report("C12: crouch toggle - stays crouched after release, second press stands up", c1 && c2 && !c3);
        g_set = Settings(); g_set.sprintToggle = true;
        resetP();
        keys['W'] = true; keys[VK_SHIFT] = true; pressed[VK_SHIFT] = true; updatePlayer(DT); pressed[VK_SHIFT] = false; keys[VK_SHIFT] = false;
        for (int i = 0; i < 30; i++) updatePlayer(DT);
        bool s1 = player.sprinting;
        keys['W'] = false; for (int i = 0; i < 90; i++) updatePlayer(DT);
        keys['W'] = true; for (int i = 0; i < 10; i++) updatePlayer(DT);
        bool s2 = player.sprinting;
        keys['W'] = false;
        report("C12: sprint toggle - keeps sprinting after the key is released, ends when you stop moving", s1 && !s2);
        g_set = Settings();
    }
    {   // C13: camera effects slider (bob / shake)
        resetP();
        player.shake = 1.0f; player.camBob = 1.0f; player.bobPhase = 0.7f; gameTime = 3.3f;
        g_set.fxScale = 1.0f; Vec3 p1 = cameraPos(); Vec3 f1 = cameraForward(true);
        g_set.fxScale = 0.0f; Vec3 p0 = cameraPos(); Vec3 f0 = cameraForward(true);
        player.shake = 0.0f; player.camBob = 0.0f; Vec3 pn = cameraPos(); Vec3 fn = cameraForward(true);
        bool calm = length(p0 - pn) < 1e-5f && length(f0 - fn) < 1e-6f;
        bool full = length(p1 - pn) > 0.01f && length(f1 - fn) > 1e-4f;
        report("C13: camera effects 0 = no bob, no shake (position and aim); 1 = full", calm && full);
        g_set = Settings();
    }
    {   // C11: Q last weapon, V never switches
        resetP();
        for (int i = 0; i < 10; i++) updateWeapons(DT);
        curWeapon = W_M4; weapons[W_M4].switchTimer = 0; lastWeapon = W_M4;
        switchWeapon(W_M134); weapons[curWeapon].switchTimer = 0; bool a = curWeapon == W_M134 && lastWeapon == W_M4;
        pressed['Q'] = true; updateWeapons(DT); pressed['Q'] = false; weapons[curWeapon].switchTimer = 0; bool b = curWeapon == W_M4 && lastWeapon == W_M134;
        pressed['Q'] = true; updateWeapons(DT); pressed['Q'] = false; weapons[curWeapon].switchTimer = 0; bool c = curWeapon == W_M134;
        lastWeapon = 99; pressed['Q'] = true; updateWeapons(DT); pressed['Q'] = false;      // corrupt index: no crash, falls forward
        bool d = curWeapon >= 0 && curWeapon < WEAPON_COUNT && lastWeapon >= 0 && lastWeapon < WEAPON_COUNT;
        resetP(); for (int i = 0; i < 40; i++) updateWeapons(DT);
        int before = curWeapon; pressed[g_set.key[ACT_KNIFE]] = true; updateWeapons(DT); pressed[g_set.key[ACT_KNIFE]] = false;
        for (int i = 0; i < 60; i++) updateWeapons(DT);
        snprintf(buf, sizeof buf, "a%d b%d c%d d%d cur %d before %d", a, b, c, d, curWeapon, before);
        report("C11: Q swaps to the last weapon and back, a corrupt index is repaired, quick-melee V keeps the weapon", a && b && c && d && curWeapon == before, buf);
        g_set = Settings();
    }
    {   // C6: fall damage numbers against the real stair / roof heights of every map
        float v4 = std::sqrt(2.0f * 20.0f * 4.0f), v52 = std::sqrt(2.0f * 20.0f * 5.2f), v8 = std::sqrt(2.0f * 20.0f * 8.0f), v16 = std::sqrt(2.0f * 20.0f * 16.0f);
        snprintf(buf, sizeof buf, "4.0m %.0f hp, 5.2m %.1f hp, 8m %.1f hp, 16m %.1f hp", fallDamage(v4), fallDamage(v52), fallDamage(v8), fallDamage(v16));
        report("C6: fall damage - floor (4.0 m) is free, 5.2 m ~10 hp, 8 m ~39 hp, only ~16 m kills",
               fallDamage(v4) == 0.0f && std::fabs(fallDamage(v52) - 10.0f) < 3.0f && std::fabs(fallDamage(v8) - 39.0f) < 3.0f && fallDamage(v16) >= 100.0f - 3.0f && fallDamage(v16) < 140.0f, buf);
        float maxRise = 0.0f, maxTop = 0.0f;
        for (int m = 0; m < MAP_COUNT; m++) {
            mapIndex = (MapId)m; buildLevel();
            for (const StairRec& r : g_stairRecs) maxRise = std::max(maxRise, r.foot.y + r.rise);
            for (const AABB& b : colliders) if (b.mx.y < 30.0f && b.mx.x - b.mn.x < 60.0f) maxTop = std::max(maxTop, b.mx.y);
        }
        float fallMax = std::sqrt(2.0f * 20.0f * maxRise), fallTop = std::sqrt(2.0f * 20.0f * maxTop);
        snprintf(buf, sizeof buf, "highest stair landing %.2f m (%.0f hp), highest collider top %.2f m (%.0f hp)", maxRise, fallDamage(fallMax), maxTop, fallDamage(fallTop));
        report("C6: stair landings cost at most a few hp to drop from, and no spot in any map is lethal to fall from",
               maxRise > 2.0f && fallDamage(fallMax) < 30.0f && fallDamage(fallTop) < 100.0f, buf);
        colliders.clear(); ramps.clear(); buildCollisionGrid();
    }
    {   // C2: mantle / vault
        struct Case { const char* name; float h; float thick; float ceilY; int kind; };   // kind 0 climb, 1 vault, 2 walk up, 3 blocked
        const Case cases[] = {
            {"car trunk 1.0 m", 1.0f, 3.0f, 0.0f, 0},
            {"waist-high cover 1.2 m", 1.2f, 3.0f, 0.0f, 0},
            {"thin wall 1.0 m (vault)", 1.0f, 0.2f, 0.0f, 1},
            {"low step 0.4 m (walks, no mantle)", 0.4f, 3.0f, 0.0f, 2},
            {"tall wall 2.3 m (blocked)", 2.3f, 3.0f, 0.0f, 3},
            {"1.0 m under a 1.9 m ceiling (blocked)", 1.0f, 3.0f, 1.9f, 3},
        };
        for (const Case& cs : cases) {
            resetP();
            colliders.clear(); ramps.clear();
            AABB box; box.mn = Vec3(-3, 0, -0.6f - cs.thick); box.mx = Vec3(3, cs.h, -0.6f); colliders.push_back(box);
            if (cs.ceilY > 0.0f) { AABB ce; ce.mn = Vec3(-3, cs.ceilY, -8); ce.mx = Vec3(3, cs.ceilY + 0.3f, 2); colliders.push_back(ce); }
            buildCollisionGrid();
            player.pos = Vec3(0, 0, -0.1f); player.yaw = 0;
            keys['W'] = true; keys[' '] = true; pressed[' '] = true;
            bool sawMantle = false;
            for (int i = 0; i < 100; i++) { updatePlayer(DT); pressed[' '] = false; if (player.mantleT > 0.0f) sawMantle = true; else if (sawMantle) keys['W'] = false; if (cs.kind == 2 && player.onGround && player.pos.z < -2.0f) keys['W'] = false; if (i > 60) keys[' '] = false; }   // one jump per press: stop on the step instead of running off its far end
            keys['W'] = false; keys[' '] = false;
            for (int i = 0; i < 30; i++) updatePlayer(DT);
            bool onTop = std::fabs(player.pos.y - cs.h) < 0.05f && player.pos.z < -0.6f && player.pos.z > -0.6f - cs.thick - 0.01f;
            bool over = player.pos.y < 0.05f && player.pos.z < -0.6f - cs.thick;
            snprintf(buf, sizeof buf, "mantle=%d pos (%.2f, %.2f, %.2f) grounded=%d", sawMantle, player.pos.x, player.pos.y, player.pos.z, player.onGround);
            bool ok = false;
            if (cs.kind == 0) ok = sawMantle && onTop && player.onGround;
            else if (cs.kind == 1) ok = sawMantle && over && player.onGround;
            else if (cs.kind == 2) ok = !sawMantle && std::fabs(player.pos.y - cs.h) < 0.05f && player.onGround;
            else ok = !sawMantle && player.pos.z > -0.6f && player.pos.y < 0.3f;
            report((std::string("C2: ") + cs.name).c_str(), ok, buf);
        }
        colliders.clear(); ramps.clear(); buildCollisionGrid();
        g_set = Settings();
    }
    {   // C15: revive data model + local hold-F logic
        ReviveState s; reviveDown(s);
        bool down = s.downed && s.bleed == REVIVE_BLEED;
        int ev = REV_NONE; float t = 0;
        while (t < 3.9f) { ev = reviveTick(s, DT, true, 1); t += DT; }
        bool notYet = ev == REV_NONE && s.downed;
        reviveTick(s, DT, false, -1);                                   // letting go resets the hold
        bool reset = s.progress == 0.0f;
        t = 0; ev = REV_NONE;
        while (t < 4.3f && ev != REV_REVIVED) { ev = reviveTick(s, DT, true, 1); t += DT; }
        bool revived = ev == REV_REVIVED && !s.downed && t > 3.9f && t < 4.3f;
        ReviveState b; reviveDown(b);
        int bev = REV_NONE; t = 0;
        while (t < REVIVE_BLEED + 1.0f && bev == REV_NONE) { bev = reviveTick(b, DT, false, -1); t += DT; }
        bool bled = bev == REV_BLED_OUT && !b.downed && std::fabs(t - REVIVE_BLEED) < 0.1f;
        ReviveState p; reviveDown(p); float bl0 = p.bleed; reviveTick(p, 1.0f, true, 1); bool paused = p.bleed == bl0;
        report("C15: 4 s hold revives, release resets, bleed-out kills at 30 s, bleed pauses while being revived", down && notYet && reset && revived && bled && paused);
        // local player next to a downed teammate: F revives and does not toggle the flashlight
        resetP();
        for (int i = 0; i < REVIVE_SLOTS; i++) reviveClear(revive[i]);
        revive[3].downed = true; revive[3].bleed = REVIVE_BLEED; revivePos[3] = player.pos + Vec3(1.0f, 0, 0);
        revive[4].downed = true; revive[4].bleed = REVIVE_BLEED; revivePos[4] = player.pos + Vec3(9.0f, 0, 0);       // out of reach
        keys['F'] = true; pressed['F'] = true;
        updateRevive(DT); bool eaten = !pressed['F']; pressed['F'] = false;
        for (int i = 0; i < 260; i++) updateRevive(DT);
        keys['F'] = false;
        bool nearOk = !revive[3].downed, farOk = revive[4].downed && revive[4].progress == 0.0f && revive[4].bleed < REVIVE_BLEED;
        for (int i = 0; i < REVIVE_SLOTS; i++) reviveClear(revive[i]);
        report("C15: holding F next to a downed teammate revives them in ~4 s; one out of reach is untouched and keeps bleeding", eaten && nearOk && farOk);
    }
    {   // I10 confirm dialogs, I2 keyboard navigation (row ids come from the built rows: the RowId enum is private to menu.cpp)
        bool savedMute = mute; mute = true;
        resetP();
        state = ST_PAUSE; mu.pausePage = 0; mu.confirm = 0; mu.row = 0;
        std::vector<MenuRow> rows; menuBuildRows(rows);
        auto idOf = [&](const char* label) { for (const MenuRow& r : rows) if (r.label == label) return r.id; return -1; };
        int restartId = idOf("RESTART MATCH"), menuId = idOf("LEAVE MATCH");
        menuActivate(menuId);
        bool asked = state == ST_PAUSE && mu.confirm == menuId;
        std::vector<MenuRow> cr; menuBuildRows(cr);
        bool twoRows = cr.size() == 2 && cr[0].label.rfind("YES", 0) == 0 && cr[1].label.rfind("NO", 0) == 0 && mu.row == 1;
        std::memset(pressed, 0, sizeof(pressed)); pressed[VK_ESCAPE] = true; menuFrame(DT, true); std::memset(pressed, 0, sizeof(pressed));
        bool cancelled = state == ST_PAUSE && mu.confirm == 0;            // ESC = No
        menuActivate(menuId); menuActivate(cr[1].id);
        bool no = state == ST_PAUSE && mu.confirm == 0;
        menuActivate(menuId);
        menuActivate(cr[0].id);                                           // YES: now it really leaves
        bool yes = state == ST_MENU && mu.confirm == 0;
        // keyboard navigation: Home / End and Down wrap on the pause menu
        state = ST_PAUSE; mu.pausePage = 0; mu.confirm = 0; mu.row = 2; menuBuildRows(rows);
        std::memset(pressed, 0, sizeof(pressed)); pressed[VK_END] = true; menuFrame(DT, true);
        int endRow = mu.row;
        std::memset(pressed, 0, sizeof(pressed)); pressed[VK_HOME] = true; menuFrame(DT, true);
        int homeRow = mu.row;
        std::memset(pressed, 0, sizeof(pressed)); pressed[VK_UP] = true; menuFrame(DT, true);
        int wrapRow = mu.row;
        std::memset(pressed, 0, sizeof(pressed));
        snprintf(buf, sizeof buf, "restart id %d, asked %d two %d cancel %d no %d yes %d, End row %d, Home row %d, Up-wrap row %d", restartId, asked, twoRows, cancelled, no, yes, endRow, homeRow, wrapRow);
        report("I10: pause menu asks before leaving (ESC / NO cancel, YES leaves); I2: Home / End / Up-wrap keyboard navigation",
               restartId > 0 && menuId > 0 && asked && twoRows && cancelled && no && yes && endRow == (int)rows.size() - 1 && homeRow == 0 && wrapRow == (int)rows.size() - 1, buf);
        state = ST_PLAY; mu.confirm = 0; mute = savedMute;
        resetP();
    }

    {
        bool imported=true, anatomical=true, unique=true;
        std::vector<Vec3> first;
        for(int op=0;op<SKIN_COUNT;op++) {
            MeshBuilder mesh; bool ok=loadOperatorHead(mesh,op);
            imported=imported && ok && mesh.vertices.size()>4000 && mesh.indices.size()>24000;
            if(!ok) continue;
            Vec3 lo(10,10,10),hi(-10,-10,-10);
            float diff=0;
            for(size_t i=0;i<mesh.vertices.size();i++) {
                const auto& v=mesh.vertices[i];
                lo.x=std::min(lo.x,v.pos.x); lo.y=std::min(lo.y,v.pos.y); lo.z=std::min(lo.z,v.pos.z);
                hi.x=std::max(hi.x,v.pos.x); hi.y=std::max(hi.y,v.pos.y); hi.z=std::max(hi.z,v.pos.z);
                anatomical=anatomical && std::isfinite(v.normal.x) && length2(v.normal)>.9f && v.uv.x>=0 && v.uv.x<=1 && v.uv.y>=0 && v.uv.y<=1;
                if(op==0) first.push_back(v.pos);
                else if(i<first.size()) diff+=length2(v.pos-first[i]);
            }
            anatomical=anatomical && hi.y-lo.y>.35f && hi.y-lo.y<.45f && hi.z-lo.z>.25f && hi.x-lo.x>.22f;
            if(op>0) unique=unique && diff>.0001f;
        }
        report("operators: all four anatomical head assets load with full geometry",imported);
        report("operators: head anatomy has finite normals, wrapped UVs and real facial depth",anatomical);
        report("operators: four choices have distinct head geometry",unique);
        bool clothes=true, closed=true;
        const float lengths[]={.290f,.265f,.430f,.415f};
        for(int part=2;part<=5;part++) {
            MeshBuilder mesh; bool ok=loadOperatorUniformLimb(mesh,part);
            clothes=clothes && ok && mesh.vertices.size()>100 && mesh.indices.size()>600;
            if(!ok) continue;
            float lo=1,hi=-1;
            for(const auto& v:mesh.vertices){lo=std::min(lo,v.pos.y);hi=std::max(hi,v.pos.y);}
            clothes=clothes && hi-lo>lengths[part-2]*.8f && hi-lo<lengths[part-2]*1.3f;
            std::map<std::array<int,3>,int> welded;
            std::vector<int> vertexIds;
            for(const auto& v:mesh.vertices) {
                std::array<int,3> key={(int)std::lround(v.pos.x*100000),(int)std::lround(v.pos.y*100000),(int)std::lround(v.pos.z*100000)};
                auto found=welded.find(key);
                if(found==welded.end()) found=welded.emplace(key,(int)welded.size()).first;
                vertexIds.push_back(found->second);
            }
            std::map<std::pair<int,int>,int> edges;
            for(size_t k=0;k<mesh.indices.size();k+=3) for(int j=0;j<3;j++) {
                int a=vertexIds[mesh.indices[k+j]],b=vertexIds[mesh.indices[k+(j+1)%3]];
                if(a>b) std::swap(a,b);
                if(a!=b) edges[{a,b}]++;
            }
            for(const auto& edge:edges) closed=closed && edge.second==2;

        }
        report("operators: anatomical uniform segments fit the existing animated bone lengths",clothes);
        report("operators: uniform surfaces have closed joints and no open seams",closed);
        Enemy soldier,operatorModel;soldier.passive=operatorModel.passive=true;operatorModel.operatorId=0;
        std::set<int> soldierMeshes,operatorMeshes;
        enemyEmitParts(soldier,0,false,[&](const Mat4&,int id){if(id>=0&&id<ENEMY_FLASH_ID)soldierMeshes.insert(id);});
        enemyEmitParts(operatorModel,0,false,[&](const Mat4&,int id){if(id>=0&&id<ENEMY_FLASH_ID)operatorMeshes.insert(id);});
        int shared=0;for(int id:soldierMeshes)shared+=operatorMeshes.count(id)!=0;
        report("enemies: ordinary soldiers use the anatomical uniform body meshes",shared>=15);
    }

    {
        const std::string tmp = settingsPath() + ".hudtest";
        g_set = Settings();
        g_set.hudMinimap = false; g_set.hudCompass = false; g_set.hudKillFeed = false; g_set.hudNameplates = false; g_set.hudHitmarkers = false;
        g_set.hudStreakList = false; g_set.minimapShape = 1; g_set.minimapRotate = false; g_set.hudTextSize = 1.25f; g_set.colorblind = 2;
        g_set.quickModes = 0x15; g_set.quickMaps = (1ull << 40) | 5;
        const bool wrote = settingsSaveTo(tmp);
        settingsLoadFrom(tmp);
        report("HUD and Quick Play settings survive a save and reload", wrote && !hudMinimapOn() && !hudCompassOn() && !hudKillFeedOn() && !hudNameplatesOn() && !hudHitmarkersOn() &&
               !hudStreakListOn() && hudMinimapRound() && !hudMinimapRotates() && hudTextSize() == 1.25f && g_set.colorblind == 2 && g_set.quickModes == 0x15 && g_set.quickMaps == ((1ull << 40) | 5));
        remove(tmp.c_str());
    }

// vehicle actions + shelf/rejoin persistence
    {
        Settings d;
        report("vehicle actions default to F swap, O oil, Backspace reset; camera/grapple/look-back reuse V/H/Mouse3",
               d.key[ACT_VEHICLE_SWAP]=='F'&&d.key[ACT_VEHICLE_OIL]=='O'&&d.key[ACT_VEHICLE_RESET]==VK_BACK&&
               d.key[ACT_KNIFE]=='V'&&d.key[ACT_GRIP]=='H'&&d.key[ACT_PING]==VK_MBUTTON);
        FILE* f=fopen(tmp.c_str(),"wb");fputs("key_knife=70\nkey_forward=69\n",f);fclose(f);
        settingsLoadFrom(tmp);
        bool uniq=true;for(int a=0;a<ACT_COUNT;a++)for(int b=0;b<a;b++)uniq&=g_set.key[a]!=g_set.key[b];
        report("legacy layout with F bound keeps it; vehicle swap takes a free key, oil/reset take defaults",
               g_set.key[ACT_KNIFE]=='F'&&g_set.key[ACT_FORWARD]=='E'&&g_set.key[ACT_VEHICLE_SWAP]!='F'&&
               g_set.key[ACT_VEHICLE_OIL]=='O'&&g_set.key[ACT_VEHICLE_RESET]==VK_BACK&&uniq);
        // Stop-bleeding migration: a pre-version config with every new mode
        // ticked and chaos/grapple/etc forced ON in host prefs, plus a custom
        // binding and no photo/emote/editor keys. One load must reset the QP
        // pool + those prefs, keep the custom binding, and give the Phase 7
        // actions real keys instead of wiping the whole layout.
        { FILE* f=fopen(tmp.c_str(),"wb");
          fputs("key_forward=69\nquick_modes=67108863\nhostcfg_chaos_playlist=1\nhostcfg_grapple_all=1\n"
                "hostcfg_emotes=1\nhostcfg_map_editor=1\nhostcfg_dynamic_events=1\nhostcfg_mode_convoy=1\n"
                "hostcfg_mutator_mask=1023\nsensitivity=1.5\n",f); fclose(f); }
        settingsLoadFrom(tmp);
        bool uniq2=true;for(int a=0;a<ACT_COUNT;a++)for(int b=0;b<a;b++)uniq2&=g_set.key[a]!=g_set.key[b];
        report("stop-bleeding migration resets QP pool + experiment prefs, keeps bindings/settings",
               g_set.quickModes==Settings::QUICK_MODES_DEFAULT &&
               g_set.hostTogglePrefs["chaos_playlist"]==0 && g_set.hostTogglePrefs["grapple_all"]==0 &&
               g_set.hostTogglePrefs["emotes"]==0 && g_set.hostTogglePrefs["map_editor"]==0 &&
               g_set.hostTogglePrefs["dynamic_events"]==0 && g_set.hostTogglePrefs["mode_convoy"]==0 &&
               g_set.hostTogglePrefs["mutator_mask"]==0 &&
               g_set.key[ACT_FORWARD]=='E' && g_set.sens==1.5f &&
               g_set.key[ACT_PHOTO]!=0 && g_set.key[ACT_EMOTE]!=0 && g_set.key[ACT_EDITOR]!=0 && uniq2);
        // Migration runs once: after a save (settings_version=1) the player's
        // own re-ticks and re-enabled chaos survive the next load.
        g_set.quickModes=(1u<<PVP_SKYFALL)|(1u<<PVP_TDM);
        g_set.hostTogglePrefs["chaos_playlist"]=1;
        settingsSaveTo(tmp); settingsLoadFrom(tmp);
        report("stop-bleeding migration is one-time; later choices stick",
               g_set.quickModes==((1u<<PVP_SKYFALL)|(1u<<PVP_TDM)) &&
               g_set.hostTogglePrefs["chaos_playlist"]==1);
        g_set=Settings();
        const int keptModes[7]={PVP_TDM,PVP_FFA,PVP_DOM,PVP_KC,PVP_HP,PVP_EVOLUTION,PVP_WW2};
        for(int i=0;i<7;i++)settingsRecordRecentMatch(1,keptModes[i],"map"+std::to_string(i));
        settingsRecordRecentMatch(1,keptModes[3],"map3");
        report("recent matches cap at five, newest first, deduped",
               g_set.recentMatchCount==5&&g_set.recentMatches[0].mode==keptModes[3]&&g_set.recentMatches[1].mode==keptModes[6]);
        bool on=settingsToggleFavoriteMatch(1,0,"rust");
        bool off=!settingsToggleFavoriteMatch(1,0,"rust");
        for(int i=0;i<7;i++)settingsToggleFavoriteMatch(1,keptModes[i],"m"+std::to_string(i));
        report("favourites toggle and cap at six evicting the oldest",
               on&&off&&g_set.favoriteMatchCount==6&&g_set.favoriteMatches[0].mode==keptModes[6]&&!settingsIsFavoriteMatch(1,0,"m0"));
        RecentMatch decoded[6];
        int n=settingsDecodeMatches("1:0:rust;9:0:rust;1:x:rust;0:2:Bad Key;1:0:rust;garbage;1:3:",decoded,6);
        report("match decoder drops garbage, bad kinds and duplicates",n==1&&decoded[0].mapKey=="rust");
        RecentHost evil{"10.0.0.9",25900,"A|B;C=D#E","MODE;X","MAP|Y",true};
        settingsRecordRecentHost(evil);
        for(int i=0;i<3;i++){RecentHost h{"10.0.0."+std::to_string(i),25900,"H"+std::to_string(i),"TDM","RUST",false};settingsRecordRecentHost(h);}
        const std::string enc=settingsEncodeHosts(g_set.lastHosts,g_set.lastHostCount);
        report("recent hosts cap at three, newest first, text sanitised, no password field",
               g_set.lastHostCount==3&&g_set.lastHosts[0].name=="H2"&&enc.find('#')==std::string::npos&&enc.find("=D")==std::string::npos);
        RecentHost hosts[3];
        int hn=settingsDecodeHosts("192.168.1.5:25900|BOB|DEATH RACE|CIRCUIT|1;999.1.1.1:25900|X|Y|Z|0;10.0.0.2:bad|X|Y|Z|0",hosts,3);
        report("host decoder drops bad addresses and ports",hn==1&&hosts[0].locked&&hosts[0].ip=="192.168.1.5");
        settingsSaveTo(tmp);const Settings keep=g_set;g_set=Settings();settingsLoadFrom(tmp);
        report("shelf and rejoin lists survive a cfg round trip",
               g_set.recentMatchCount==keep.recentMatchCount&&g_set.favoriteMatchCount==keep.favoriteMatchCount&&
               g_set.lastHostCount==3&&g_set.lastHosts[0].ip==keep.lastHosts[0].ip&&g_set.key[ACT_VEHICLE_SWAP]==keep.key[ACT_VEHICLE_SWAP]);
        DeleteFileA(tmp.c_str());
    }

    g_set = saved;
    logLine("[settingstest] %d passed, %d failed", s_pass, s_fail);

    return s_fail;
}
