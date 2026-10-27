#include "settings.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

void logLine(const char* fmt, ...);

Settings g_set;
bool g_setDirty = false;

static const char* ACT_NAMES[ACT_COUNT] = {
    "MOVE FORWARD", "MOVE BACKWARD", "MOVE LEFT", "MOVE RIGHT", "JUMP", "CROUCH", "SPRINT",
    "RELOAD", "THROW GRENADE", "KNIFE", "FIRE", "AIM",
    "WEAPON MENU", "INSPECT WEAPON", "CYCLE OPTIC", "SUPPRESSOR", "FOREGRIP"
};
static const char* ACT_CFG[ACT_COUNT] = {
    "key_forward", "key_back", "key_left", "key_right", "key_jump", "key_crouch", "key_sprint",
    "key_reload", "key_grenade", "key_knife", "key_fire", "key_aim",
    "key_weapon_menu", "key_inspect", "key_optic", "key_suppressor", "key_grip"
};

const char* actionName(int act) { return (act >= 0 && act < ACT_COUNT) ? ACT_NAMES[act] : "?"; }

int settingsDefaultKey(int act) {
    static const Settings d;
    return (act >= 0 && act < ACT_COUNT) ? d.key[act] : 0;
}

int settingsAltKey(int act) { return act == ACT_CROUCH ? 'C' : 0; }

void settingsDefaultKeys() {
    Settings d;
    for (int i = 0; i < ACT_COUNT; i++) g_set.key[i] = d.key[i];
}

std::string settingsPath() {
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);   // the exe (the engine DLL is loaded by Breach.exe in the same folder)
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0; else path[0] = 0;
    return std::string(path) + "breach.cfg";
}

static float clampF(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static int clampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

bool keyReserved(int vk) {
    if (vk == VK_ESCAPE || vk == VK_F11 || vk == VK_TAB || vk == 'Q') return true;
    if (vk >= '0' && vk <= '9') return true;
    return false;
}

void settingsLoadFrom(const std::string& p) {
    g_set = Settings();
    g_setDirty = false;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char* c = strchr(line, '#');
        if (c) *c = 0;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char* k = line;
        char* v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (char* e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (char* e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'); ) *--e = 0;
        float fv = (float)atof(v);
        int iv = atoi(v);
        if (!strcmp(k, "sensitivity")) g_set.sens = clampF(fv, 0.1f, 3.0f);
        else if (!strcmp(k, "invert_y")) g_set.invertY = iv != 0;
        else if (!strcmp(k, "fov")) g_set.fov = clampF(fv, 60.0f, 110.0f);
        else if (!strcmp(k, "volume_master")) g_set.master = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_sfx")) g_set.sfx = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_music")) g_set.music = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "volume_voice")) g_set.voice = clampF(fv, 0.0f, 1.0f);
        else if (!strcmp(k, "quality")) g_set.quality = clampI(iv, 0, 2);
        else if (!strcmp(k, "auto_scale")) g_set.autoScale = iv != 0;
        else if (!strcmp(k, "show_fps")) g_set.showFps = iv != 0;
        else if (!strcmp(k, "crosshair_style")) g_set.chStyle = clampI(iv, 0, 4);
        else if (!strcmp(k, "crosshair_color")) g_set.chColor = clampI(iv, 0, 5);
        else if (!strcmp(k, "crosshair_size")) g_set.chSize = clampF(fv, 0.5f, 2.0f);
        else if (!strcmp(k, "damage_numbers")) g_set.showDamageNumbers = iv != 0;
        else if (!strcmp(k, "auto_reload")) g_set.autoReload = iv != 0;
        else if (!strcmp(k, "primary_weapon")) g_set.primary = clampI(iv, -1, 9);
        else if (!strcmp(k, "character_skin")) g_set.skin = clampI(iv, 0, SKIN_COUNT - 1);
        else {
            for (int a = 0; a < ACT_COUNT; a++)
                if (!strcmp(k, ACT_CFG[a]) && iv > 0 && iv < 256 && !keyReserved(iv)) g_set.key[a] = iv;
        }
    }
    fclose(f);
    // a duplicated binding in a hand-edited file would make an action unreachable: fall back to all defaults
    bool dup = false;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int b = 0; b < a; b++)
            if (g_set.key[a] == g_set.key[b]) dup = true;
    if (dup) settingsDefaultKeys();
}

bool settingsSaveTo(const std::string& p) {
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) { logLine("settings: cannot write %s", p.c_str()); return false; }
    fprintf(f, "# BREACH settings (edited by the in-game Settings menu; key_* are Windows virtual-key codes)\r\n");
    fprintf(f, "sensitivity=%.3f\r\n", g_set.sens);
    fprintf(f, "invert_y=%d\r\n", g_set.invertY ? 1 : 0);
    fprintf(f, "fov=%.1f\r\n", g_set.fov);
    fprintf(f, "volume_master=%.3f\r\n", g_set.master);
    fprintf(f, "volume_sfx=%.3f\r\n", g_set.sfx);
    fprintf(f, "volume_music=%.3f\r\n", g_set.music);
    fprintf(f, "volume_voice=%.3f\r\n", g_set.voice);
    fprintf(f, "quality=%d\r\n", g_set.quality);
    fprintf(f, "auto_scale=%d\r\n", g_set.autoScale ? 1 : 0);
    fprintf(f, "show_fps=%d\r\n", g_set.showFps ? 1 : 0);
    fprintf(f, "crosshair_style=%d\r\n", g_set.chStyle);
    fprintf(f, "crosshair_color=%d\r\n", g_set.chColor);
    fprintf(f, "crosshair_size=%.2f\r\n", g_set.chSize);
    fprintf(f, "damage_numbers=%d\r\n", g_set.showDamageNumbers ? 1 : 0);
    fprintf(f, "auto_reload=%d\r\n", g_set.autoReload ? 1 : 0);
    fprintf(f, "primary_weapon=%d\r\n", g_set.primary);
    fprintf(f, "character_skin=%d\r\n", g_set.skin);
    for (int a = 0; a < ACT_COUNT; a++) fprintf(f, "%s=%d\r\n", ACT_CFG[a], g_set.key[a]);
    fclose(f);
    g_setDirty = false;
    return true;
}

void settingsLoad() { settingsLoadFrom(settingsPath()); }
bool settingsSave() { return settingsSaveTo(settingsPath()); }

std::string keyName(int vk) {
    switch (vk) {
        case VK_LBUTTON: return "MOUSE 1";
        case VK_RBUTTON: return "MOUSE 2";
        case VK_MBUTTON: return "MOUSE 3";
        case VK_XBUTTON1: return "MOUSE 4";
        case VK_XBUTTON2: return "MOUSE 5";
        case VK_SPACE: return "SPACE";
        case VK_SHIFT: return "SHIFT";
        case VK_CONTROL: return "CTRL";
        case VK_MENU: return "ALT";
        case VK_RETURN: return "ENTER";
        case VK_BACK: return "BACKSPACE";
        case VK_CAPITAL: return "CAPS LOCK";
        case VK_LEFT: return "LEFT";
        case VK_RIGHT: return "RIGHT";
        case VK_UP: return "UP";
        case VK_DOWN: return "DOWN";
        case VK_TAB: return "TAB";
        case VK_ESCAPE: return "ESC";
        case VK_PRIOR: return "PAGE UP";
        case VK_NEXT: return "PAGE DOWN";
        case VK_HOME: return "HOME";
        case VK_END: return "END";
        case VK_INSERT: return "INSERT";
        case VK_DELETE: return "DELETE";
        case VK_OEM_PERIOD: return ".";
        case VK_OEM_COMMA: return ",";
        case VK_OEM_MINUS: return "-";
        case VK_OEM_PLUS: return "=";
        case VK_OEM_1: return ";";
        case VK_OEM_2: return "/";
        case VK_OEM_3: return "`";
        case VK_OEM_4: return "[";
        case VK_OEM_5: return "\\";
        case VK_OEM_6: return "]";
        case VK_OEM_7: return "'";
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUM " + std::to_string(vk - VK_NUMPAD0);
    char buf[64] = {0};
    UINT sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    if (sc && GetKeyNameTextA((LONG)(sc << 16), buf, sizeof(buf)) > 0) {
        std::string s(buf);
        for (auto& ch : s) if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        return s;
    }
    return "KEY " + std::to_string(vk);
}
