#pragma once
#include <array>
#include <cstddef>
#include "material_ids.h"
struct LevelKit;
void christmasStructureLayoutReset();
// Temporarily retain building geometry in the static map (standalone arenas).
class ChristmasStaticLayout {
    bool previous;
public:
    explicit ChristmasStaticLayout(bool enabled);
    ~ChristmasStaticLayout();
};
// Captures exactly one authored building, including trim, snow, lights and
// collision. Nested roof helpers join their parent building automatically.
class ChristmasStructureCapture {
    LevelKit& kit;
    bool owner=false;
    int kind=0,defense=-1;
    std::array<size_t,MAT_COUNT> vertices{},indices{};
    size_t colliders=0,lamps=0,glowVertices=0,glowIndices=0;
public:
    explicit ChristmasStructureCapture(LevelKit&,bool immune=false,int kind=0,int defense=-1);
    ~ChristmasStructureCapture();
    ChristmasStructureCapture(const ChristmasStructureCapture&)=delete;
    ChristmasStructureCapture& operator=(const ChristmasStructureCapture&)=delete;
};
