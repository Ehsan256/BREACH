// First-run flow + optional update check (items 36, 38). Nothing here ever runs silently with elevated rights or touches the network
// unless the user opted in:
//  * firstRunPrepare() / firstRunFinish(): one in-game notice (resolution / quality info + firewall rule missing). Elevation happens only when the user
//    answers YES (UAC prompt follows); the answer is remembered in breach_firstrun.flag so it is never asked twice.
//  * update check: OFF by default (breach_update.cfg "enabled=0"). Only when enabled=1 does updateCheckRun() fetch version.json
//    from the configured url. Called from nowhere automatically except at startup when enabled.
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "firstrun.h"

void logLine(const char* fmt, ...);

namespace {
std::string exeDir() {
    char p[MAX_PATH] = {0}; GetModuleFileNameA(nullptr, p, MAX_PATH);
    char* s = strrchr(p, 92); if (s) s[1] = 0;
    return p;
}
bool fileExists(const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
}

// 0 rule present, 1 missing, -1 unknown (netsh failed to run)
int firewallRuleState() {
    STARTUPINFOA si; memset(&si, 0, sizeof(si)); si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi; memset(&pi, 0, sizeof(pi));
    char cmd[] = "netsh advfirewall firewall show rule name=\"Breach LAN (UDP 25900)\"";
    if (!CreateProcessA(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    DWORD w = WaitForSingleObject(pi.hProcess, 6000);
    DWORD code = 1;
    if (w == WAIT_TIMEOUT) { TerminateProcess(pi.hProcess, 1); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return -1; }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code == 0 ? 0 : 1;
}

FirstRunNotice firstRunPrepare(bool firstRun, bool crashed, int width, int height, int quality, const char* gpu) {
    FirstRunNotice n;
    n.firstRun = firstRun && !fileExists(exeDir() + "breach_firstrun.flag");   // asked before
    n.show = n.firstRun || crashed;
    if (!n.show) return n;
    n.title = n.firstRun ? "WELCOME TO BREACH" : "BREACH CLOSED UNEXPECTEDLY";
    if (crashed) n.body = "The last run closed unexpectedly. A report with GPU, driver and the last log lines was saved as breach_crash_prev.log next to the game. Please send it along if you report the problem.\n";
    if (!n.firstRun) return n;
    logLine("[firstrun] resolution %dx%d, quality tier %d, GPU %s", width, height, quality, gpu ? gpu : "?");
    const int st = firewallRuleState();
    logLine("[firstrun] firewall rule state %d (0 present, 1 missing, -1 unknown)", st);
    n.script = exeDir() + "allow-lan-firewall.ps1";
    if (!fileExists(n.script)) n.script = exeDir() + "..\\allow-lan-firewall.ps1";
    static const char* q[] = {"LOW", "MEDIUM", "HIGH", "ULTRA"};
    char msg[400];
    snprintf(msg, sizeof(msg), "Detected %dx%d on %s.\nQuality preset chosen for you: %s. Change it any time in Settings, Video.\n",
             width, height, gpu ? gpu : "an unknown GPU", q[quality < 0 ? 0 : (quality > 3 ? 3 : quality)]);
    n.body += msg;
    n.askFirewall = st == 1 && fileExists(n.script);
    if (n.askFirewall) n.body += "LAN play needs a Windows Firewall rule (UDP 25900, only for PCs on your own network), which requires administrator rights. Windows will ask for your permission. You can also run allow-lan-firewall.ps1 yourself later.";
    return n;
}

void firstRunFinish(const FirstRunNotice& n, bool allowFirewall) {
    if (!n.firstRun) return;
    if (n.askFirewall && allowFirewall) {
        std::string args = "-NoProfile -ExecutionPolicy Bypass -File \"" + n.script + "\"";
        HINSTANCE h = ShellExecuteA(nullptr, "runas", "powershell.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        logLine("[firstrun] user consented, elevated script launched (code %d)", (int)(INT_PTR)h);
    } else if (n.askFirewall) logLine("[firstrun] user declined the firewall rule");
    FILE* f = fopen((exeDir() + "breach_firstrun.flag").c_str(), "w"); if (f) { fputs("asked\n", f); fclose(f); }
}

// ---- update check -----------------------------------------------------------------------------------------------------------------
bool updateParseVersion(const char* json, int v[3]) {
    v[0] = v[1] = v[2] = 0;
    if (!json) return false;
    const char* p = strstr(json, "\"version\"");
    if (!p) return false;
    p = strchr(p + 9, ':'); if (!p) return false;
    p = strchr(p, '"'); if (!p) return false;
    return sscanf(p + 1, "%d.%d.%d", &v[0], &v[1], &v[2]) >= 1;
}
bool updateIsNewer(const int a[3], const int cur[3]) {
    for (int i = 0; i < 3; i++) { if (a[i] != cur[i]) return a[i] > cur[i]; }
    return false;
}
UpdateCfg updateCfgLoad() {
    UpdateCfg c;
    FILE* f = fopen((exeDir() + "breach_update.cfg").c_str(), "r");
    if (!f) return c;
    char line[400];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line); while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (!strncmp(line, "enabled=", 8)) c.enabled = atoi(line + 8) != 0;
        else if (!strncmp(line, "url=", 4)) c.url = line + 4;
    }
    fclose(f);
    return c;
}
void updateCfgSave(const UpdateCfg& c) {
    FILE* f = fopen((exeDir() + "breach_update.cfg").c_str(), "w"); if (!f) return;
    fprintf(f, "enabled=%d\nurl=%s\n", c.enabled ? 1 : 0, c.url.c_str());
    fclose(f);
}
// returns 1 newer version available, 0 up to date, -1 disabled / failed. Only touches the network when cfg.enabled.
int updateCheckRun() {
    UpdateCfg c = updateCfgLoad();
    if (!c.enabled || c.url.empty()) return -1;
    if (c.url.compare(0, 8, "https://") != 0 && c.url.compare(0, 7, "http://") != 0) return -1;
    typedef HRESULT (WINAPI *DL)(void*, const char*, const char*, DWORD, void*);
    HMODULE m = LoadLibraryA("urlmon.dll");
    DL dl = m ? (DL)GetProcAddress(m, "URLDownloadToFileA") : nullptr;
    if (!dl) return -1;
    std::string tmp = exeDir() + "version.json.tmp";
    HRESULT hr = dl(nullptr, c.url.c_str(), tmp.c_str(), 0, nullptr);
    if (hr != 0) { logLine("[update] check failed (0x%08lX)", (unsigned long)hr); return -1; }
    char buf[2048] = {0};
    FILE* f = fopen(tmp.c_str(), "rb"); if (f) { fread(buf, 1, sizeof(buf) - 1, f); fclose(f); }
    DeleteFileA(tmp.c_str());
    int v[3], cur[3] = {BREACH_VER_MAJOR, BREACH_VER_MINOR, BREACH_VER_PATCH};
    if (!updateParseVersion(buf, v)) { logLine("[update] version.json unreadable"); return -1; }
    bool nw = updateIsNewer(v, cur);
    logLine("[update] remote %d.%d.%d, local %d.%d.%d -> %s", v[0], v[1], v[2], cur[0], cur[1], cur[2], nw ? "update available" : "up to date");
    return nw ? 1 : 0;
}
