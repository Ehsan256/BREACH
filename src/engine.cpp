#include "game.h"
#include <cstring>
#include <exception>

extern "C" __declspec(dllexport) int MW4_Run(HINSTANCE hInst, const char* cmdline) {
    Game game;
    try { return game.run(hInst, cmdline); }
    catch(const std::exception& error) {
        logLine("Startup/map error: %s",error.what());
        // a test run has nobody to click OK: a modal box here turns a failure into a hang
        if(!cmdline||!strstr(cmdline,"test"))MessageBoxA(nullptr,error.what(),"BREACH - unable to load game data",MB_OK|MB_ICONERROR);
        return 1;
    }
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
