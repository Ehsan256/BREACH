#pragma once
#include <map>
#include <string>
class Game;

struct HvtRuntime {
    int sequence = 0, seen = -1, request = 0;
    float sendT = 0, syncT = 0;
    std::string pending;
};

void hvtNativeProbe(Game&, float);
int runHvtTests(Game&);
