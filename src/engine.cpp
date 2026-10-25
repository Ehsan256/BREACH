#include "game.h"

extern "C" __declspec(dllexport) int MW4_Run(HINSTANCE hInst, const char* cmdline) {
    Game game;
    return game.run(hInst, cmdline);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
