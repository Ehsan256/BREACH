// Headless settings / key binding / input routing test.   Breach.exe --settingstest   (results in mw4.log, exit code = failures)
#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
    g_set.showDamageNumbers = false; g_set.autoReload = false; g_set.key[ACT_FORWARD] = 'U'; g_set.key[ACT_RELOAD] = 'T'; g_set.key[ACT_FIRE] = VK_MBUTTON;
    g_set.key[ACT_WEAPON_MENU] = 'Z'; g_set.key[ACT_OPTIC] = 'O'; g_set.primary = 7; g_set.skin = 3;
    bool wrote = settingsSaveTo(tmp);
    Settings want = g_set;
    g_set = Settings();
    settingsLoadFrom(tmp);
    bool same = std::fabs(g_set.sens - want.sens) < 1e-3f && g_set.invertY == want.invertY && std::fabs(g_set.fov - want.fov) < 0.05f &&
                std::fabs(g_set.master - want.master) < 1e-3f && std::fabs(g_set.sfx - want.sfx) < 1e-3f && std::fabs(g_set.music - want.music) < 1e-3f &&
                std::fabs(g_set.voice - want.voice) < 1e-3f && g_set.quality == want.quality && g_set.autoScale == want.autoScale &&
                g_set.showFps == want.showFps && g_set.chStyle == want.chStyle && g_set.chColor == want.chColor && std::fabs(g_set.chSize - want.chSize) < 0.01f &&
                g_set.showDamageNumbers == want.showDamageNumbers && g_set.autoReload == want.autoReload && g_set.skin == want.skin;
    bool keysSame = true;
    for (int a = 0; a < ACT_COUNT; a++) keysSame = keysSame && g_set.key[a] == want.key[a];
    report("save then load keeps every value", wrote && same && keysSame);

    // ---- hostile / hand-edited file: clamped values, reserved + duplicate keys fall back, garbage ignored
    {
        FILE* f = fopen(tmp.c_str(), "wb");
        fputs("character_skin=999\nsensitivity=99\nfov=5\nvolume_master=-3\nquality=9\ncrosshair_style=77\nkey_jump=27\nkey_forward=65\nkey_left=65\nnonsense\n=\nkey_aim=abc\n# comment\n", f);
        fclose(f);
        settingsLoadFrom(tmp);
        snprintf(buf, sizeof buf, "sens %.2f fov %.0f master %.2f q %d style %d jump %d fwd %d left %d", g_set.sens, g_set.fov, g_set.master, g_set.quality, g_set.chStyle, g_set.key[ACT_JUMP], g_set.key[ACT_FORWARD], g_set.key[ACT_LEFT]);
        report("bad values are clamped, reserved / duplicate keys fall back to the defaults",
               g_set.skin == SKIN_COUNT-1 && g_set.sens <= 3.0f && g_set.fov >= 60.0f && g_set.master == 0.0f && g_set.quality == 2 && g_set.chStyle == 4 &&
               g_set.key[ACT_JUMP] == ' ' && g_set.key[ACT_FORWARD] == 'W' && g_set.key[ACT_LEFT] == 'A',
               buf);
    }
    DeleteFileA(tmp.c_str());
    {
        settingsLoadFrom(tmp);   // missing file = defaults
        Settings d;
        bool ok = std::fabs(g_set.sens - d.sens) < 1e-6f && g_set.fov == d.fov && g_set.autoReload && g_set.showDamageNumbers;
        for (int a = 0; a < ACT_COUNT; a++) ok = ok && g_set.key[a] == d.key[a];
        report("missing file gives the defaults (W A S D, SPACE, CTRL, SHIFT, R, G, V, mouse 1 / 2)", ok);
    }

    // ---- input routing through the settings
    state = ST_PLAY;
    mouseCaptured = false;
    colliders.clear(); ramps.clear();
    buildCollisionGrid();
    auto resetP = [&]() {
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

    // reload key + auto reload toggle
    {
        resetP();
        weapons[0].mag = 10; weapons[0].reserve = 90;
        g_set.key[ACT_RELOAD] = 'T';
        pressed['R'] = true; updateWeapons(DT); pressed['R'] = false;
        bool rIgnored = !weapons[0].reloading;
        pressed['T'] = true; updateWeapons(DT); pressed['T'] = false;
        bool tReloads = weapons[0].reloading;
        report("reload bound to T: R ignored, T reloads", rIgnored && tReloads);
        g_set = Settings();

        for (int on = 0; on < 2; on++) {
            resetP();
            g_set.autoReload = on != 0;
            weapons[0].mag = 0; weapons[0].reserve = 90;
            for (int i = 0; i < 90; i++) updateWeapons(DT);   // 1.5 s with an empty magazine
            bool reloaded = weapons[0].reloading || weapons[0].mag > 0;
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
        g_set.key[ACT_WEAPON_MENU] = 'Z'; g_set.key[ACT_OPTIC] = 'O'; g_set.primary = 7;
        settingsSaveTo(tmp); g_set = Settings(); settingsLoadFrom(tmp);
        bool rt = g_set.key[ACT_WEAPON_MENU] == 'Z' && g_set.key[ACT_OPTIC] == 'O' && g_set.primary == 7 && g_set.key[ACT_INSPECT] == 'I';
        FILE* f = fopen(tmp.c_str(), "wb"); fputs("primary_weapon=99\nkey_weapon_menu=27\n", f); fclose(f);
        settingsLoadFrom(tmp);
        report("new bindings and primary weapon persist; primary is clamped, a reserved key falls back to X",
               rt && g_set.primary == 9 && g_set.key[ACT_WEAPON_MENU] == 'X');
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

    g_set = saved;
    logLine("[settingstest] %d passed, %d failed", s_pass, s_fail);
    return s_fail;
}
