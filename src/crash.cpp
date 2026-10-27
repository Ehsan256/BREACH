// Crash handler (K10) + peak memory log at exit (K7).
// Writes breach_crash.log next to the exe: exception code/address, loaded modules' base, and the last lines of mw4.log.
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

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
