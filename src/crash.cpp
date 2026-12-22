// Crash handler (K10) + peak memory log at exit (K7).
// Writes breach_crash.log next to the exe: exception code/address, loaded modules' base, and the last lines of mw4.log.
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "firstrun.h"
void logLine(const char* fmt, ...);

namespace {
std::string exeDir() {
    char p[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    char* s = strrchr(p, 92);
    if (s) s[1] = 0;
    return p;
}

typedef BOOL (WINAPI *GetPMI)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);

bool procMem(SIZE_T& workingSet, SIZE_T& peakWorkingSet, SIZE_T& pagefile, SIZE_T& peakPagefile) {
    HMODULE k = GetModuleHandleA("kernel32.dll");
    GetPMI fn = k ? (GetPMI)GetProcAddress(k, "K32GetProcessMemoryInfo") : nullptr;
    if (!fn) return false;
    PROCESS_MEMORY_COUNTERS pmc; memset(&pmc, 0, sizeof(pmc)); pmc.cb = sizeof(pmc);
    if (!fn(GetCurrentProcess(), &pmc, sizeof(pmc))) return false;
    workingSet = pmc.WorkingSetSize; peakWorkingSet = pmc.PeakWorkingSetSize;
    pagefile = pmc.PagefileUsage; peakPagefile = pmc.PeakPagefileUsage;
    return true;
}

char g_gpuVendor[128], g_gpuRenderer[160], g_gpuVersion[160];

LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
    static volatile LONG busy = 0;
    if (InterlockedExchange(&busy, 1)) return EXCEPTION_CONTINUE_SEARCH;
    std::string dir = exeDir();
    FILE* f = fopen((dir + "breach_crash.log").c_str(), "w");
    if (f) {
        SYSTEMTIME st; GetLocalTime(&st);
        fprintf(f, "BREACH crash report %04d-%02d-%02d %02d:%02d:%02d\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        if (ep && ep->ExceptionRecord) {
            void* addr = ep->ExceptionRecord->ExceptionAddress;
            fprintf(f, "exception code: 0x%08lX at %p\n", (unsigned long)ep->ExceptionRecord->ExceptionCode, addr);
            HMODULE mod = nullptr;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &mod) && mod) {
                char mp[MAX_PATH] = {0};
                GetModuleFileNameA(mod, mp, MAX_PATH);
                fprintf(f, "module: %s base %p (offset 0x%llX)\n", mp, (void*)mod, (unsigned long long)((char*)addr - (char*)mod));
            }
        }
        // Stack frames (exe/module + offset) so a crash can be symbolized against the unstripped DLL.
        {
            void* frames[48];
            USHORT count = CaptureStackBackTrace(0, 48, frames, nullptr);
            fprintf(f, "stack (%u frames):\n", (unsigned)count);
            for (USHORT i = 0; i < count; i++) {
                HMODULE mod = nullptr;
                if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)frames[i], &mod) || !mod) continue;
                char mp[MAX_PATH] = {0};
                GetModuleFileNameA(mod, mp, MAX_PATH);
                fprintf(f, "  #%u %s + 0x%llX\n", (unsigned)i, mp, (unsigned long long)((char*)frames[i] - (char*)mod));
            }
        }
        fprintf(f, "build: Breach %s (%s %s)\n", BREACH_VERSION_STR, __DATE__, __TIME__);
        fprintf(f, "gpu: %s | %s | GL %s\n", g_gpuVendor[0] ? g_gpuVendor : "?", g_gpuRenderer[0] ? g_gpuRenderer : "?", g_gpuVersion[0] ? g_gpuVersion : "?");
        {
            typedef LONG (WINAPI *RtlGetVer)(OSVERSIONINFOW*);
            HMODULE nt = GetModuleHandleA("ntdll.dll");
            RtlGetVer rv = nt ? (RtlGetVer)GetProcAddress(nt, "RtlGetVersion") : nullptr;
            OSVERSIONINFOW vi; memset(&vi, 0, sizeof(vi)); vi.dwOSVersionInfoSize = sizeof(vi);
            if (rv && rv(&vi) == 0) fprintf(f, "os: Windows %lu.%lu build %lu\n", vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
            MEMORYSTATUSEX ms; memset(&ms, 0, sizeof(ms)); ms.dwLength = sizeof(ms);
            SYSTEM_INFO si; GetSystemInfo(&si);
            if (GlobalMemoryStatusEx(&ms)) fprintf(f, "system: %lu logical CPUs, %llu MB RAM (%llu MB free)\n", si.dwNumberOfProcessors, ms.ullTotalPhys >> 20, ms.ullAvailPhys >> 20);
        }
        SIZE_T a, b, c, d;
        if (procMem(a, b, c, d)) fprintf(f, "memory: working set %zu MB, peak %zu MB, commit %zu MB\n", a >> 20, b >> 20, c >> 20);
        fprintf(f, "---- last lines of mw4.log ----\n");
        FILE* lg = fopen((dir + "mw4.log").c_str(), "rb");
        if (lg) {
            fseek(lg, 0, SEEK_END);
            long sz = ftell(lg);
            long from = sz > 8192 ? sz - 8192 : 0;
            fseek(lg, from, SEEK_SET);
            std::vector<char> buf((size_t)(sz - from) + 1, 0);
            size_t n = fread(buf.data(), 1, (size_t)(sz - from), lg);
            buf[n] = 0;
            fclose(lg);
            // keep the last 40 lines
            int lines = 0; size_t start = n;
            while (start > 0 && lines < 40) { start--; if (buf[start] == '\n' && start + 1 < n) lines++; }
            if (lines >= 40) start++;
            fputs(buf.data() + start, f);
        }
        fclose(f);
    }
    return EXCEPTION_CONTINUE_SEARCH;   // let Windows still show its dialog / terminate
}
}

void crashSetGpuInfo(const char* vendor, const char* renderer, const char* version) {
    snprintf(g_gpuVendor, sizeof(g_gpuVendor), "%s", vendor ? vendor : "");
    snprintf(g_gpuRenderer, sizeof(g_gpuRenderer), "%s", renderer ? renderer : "");
    snprintf(g_gpuVersion, sizeof(g_gpuVersion), "%s", version ? version : "");
}

// First start after a crash: true once, with the exception line; the report moves to breach_crash_prev.log so the notice never repeats.
bool crashPreviousRunCrashed(std::string& summary) {
    std::string a = exeDir() + "breach_crash.log", b = exeDir() + "breach_crash_prev.log";
    FILE* f = fopen(a.c_str(), "r");
    if (!f) return false;
    char line[300]; summary.clear();
    while (fgets(line, sizeof(line), f)) if (!strncmp(line, "exception code", 14)) { summary = line; break; }
    fclose(f);
    MoveFileExA(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING);
    return true;
}

void crashInstall() { SetUnhandledExceptionFilter(crashFilter); }

// K7: one line with working set / peak at process end (grep "[mem]" in mw4.log; compare start vs exit for leak checks).
void memLog(const char* when) {
    SIZE_T ws, pws, pf, ppf;
    if (procMem(ws, pws, pf, ppf)) logLine("[mem] %s: working set %zu MB, peak working set %zu MB, commit %zu MB, peak commit %zu MB", when, ws >> 20, pws >> 20, pf >> 20, ppf >> 20);
}

// RAII helper placed at the top of Game::run: installs the handler, logs memory at start and at every return path.
struct CrashScope { CrashScope(); ~CrashScope(); };
CrashScope::CrashScope() { crashInstall(); memLog("start"); }
CrashScope::~CrashScope() { memLog("exit"); }
