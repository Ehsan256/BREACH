#include "game.h"
#include <exception>

extern "C" __declspec(dllexport) int MW4_Run(HINSTANCE hInst, const char* cmdline) {
    Game game;
    try { return game.run(hInst, cmdline); }
    catch(const std::exception& error) {
        logLine("Startup/map error: %s",error.what());
        MessageBoxA(nullptr,error.what(),"BREACH - unable to load game data",MB_OK|MB_ICONERROR);
        return 1;
    }
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
