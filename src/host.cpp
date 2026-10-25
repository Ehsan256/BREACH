#include <windows.h>

typedef int (*MW4RunFn)(HINSTANCE, const char*);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, int) {
    SetProcessDPIAware();

    HMODULE dll = LoadLibraryA("mw4_engine.dll");
    if (!dll) {
        MessageBoxA(nullptr, "Could not load mw4_engine.dll.\nKeep Breach.exe and mw4_engine.dll in the same folder.",
                    "Breach", MB_OK | MB_ICONERROR);
        return 1;
    }

    MW4RunFn run = (MW4RunFn)GetProcAddress(dll, "MW4_Run");
    if (!run) {
        MessageBoxA(nullptr, "mw4_engine.dll is missing the MW4_Run export.", "Breach", MB_OK | MB_ICONERROR);
        FreeLibrary(dll);
        return 1;
    }

    int rc = run(hInst, lpCmdLine);
    FreeLibrary(dll);
    return rc;
}
