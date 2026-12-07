#pragma once
// Signed distance field atlases baked by tools/bake-ui.ps1 (font glyphs and icons). A texel holds
// 0.5 + distance / (2 * UI_SDF_SPREAD), distance in atlas pixels, positive inside the shape.
#include <algorithm>
#include <string>
#include <vector>

constexpr float UI_SDF_SPREAD = 6.0f;     // keep in step with tools/bake-ui.ps1
constexpr float UI_SDF_FONT_EM = 48.0f;

// HudVertex::edge for an outline `outlinePx` screen pixels wide when one atlas pixel covers `screenPerAtlasPx`.
inline float uiSdfEdge(float outlinePx, float screenPerAtlasPx) {
    return std::max(0.0f, std::min(0.45f, outlinePx / std::max(0.001f, screenPerAtlasPx) / (2.0f * UI_SDF_SPREAD)));
}

struct SdfAtlas {
    struct Entry { std::string name; float x, y, w, h, ox, oy; };   // atlas pixels
    float w = 0, h = 0, em = 1;
    std::string image;
    std::vector<Entry> entries;
};
// Reads "<base>.txt" (also tried under "../"). False when the atlas was not baked. No GL.
bool uiLoadSdfAtlas(const char* base, SdfAtlas& out);
// R8 mipmapped texture from the atlas PNG, 0 on failure (or without a GL context).
unsigned int uiUploadSdfAtlas(const SdfAtlas& atlas);
