// See ui/ui_atlas.h.
#include "ui/ui_atlas.h"
#include "render.h"
#include <cstdio>

bool uiLoadSdfAtlas(const char* base, SdfAtlas& out) {
    for (const char* prefix : {"", "../"}) {
        const std::string path = std::string(prefix) + base;
        FILE* f = fopen((path + ".txt").c_str(), "rb");
        if (!f) continue;
        out = SdfAtlas();
        out.image = path + ".png";
        char name[64];
        SdfAtlas::Entry e;
        if (fscanf(f, "sdf %f %f %f", &out.w, &out.h, &out.em) == 3 && out.w > 0 && out.h > 0 && out.em > 0)
            while (fscanf(f, "%63s %f %f %f %f %f %f", name, &e.x, &e.y, &e.w, &e.h, &e.ox, &e.oy) == 7) {
                e.name = name;
                out.entries.push_back(e);
            }
        fclose(f);
        return !out.entries.empty();
    }
    return false;
}

unsigned int uiUploadSdfAtlas(const SdfAtlas& atlas) {
    if (!glGenerateMipmap) return 0;
    std::vector<unsigned char> rgba;
    int w = 0, h = 0;
    if (!loadImagePixels(atlas.image.c_str(), rgba, w, h) || w != (int)atlas.w || h != (int)atlas.h) return 0;
    std::vector<unsigned char> red((size_t)w * h);
    for (size_t i = 0; i < red.size(); i++) red[i] = rgba[i * 4];
    const GLuint id = createTextureEx(w, h, red.data(), 1, false);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return id;
}
