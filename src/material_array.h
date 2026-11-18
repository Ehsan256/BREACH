#pragma once
#include "render.h"
#include "dds.h"
#include <string>
#include <vector>

struct PackedArrayMip {unsigned width=0,height=0;std::vector<unsigned char> bytes;};
struct PackedTextureArray {DdsFormat format=DdsFormat::BC1;unsigned layers=0;std::vector<PackedArrayMip> mips;};
bool packCompressedMaterialArray(const std::vector<std::vector<unsigned char>>& layers,int firstMip,PackedTextureArray& result,std::string& error);
struct MaterialArray {
    GLuint color=0,normal=0,orm=0;
    unsigned layers=0,width=0,normalMask=0;
    size_t residentBytes=0;
    void destroy();
};
bool loadMaterialArray(const std::vector<int>& materials,int quality,MaterialArray& result);
