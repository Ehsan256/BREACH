#pragma once
#include "render.h"
#include <string>

// BMESH001 is independent of the in-memory Vertex ABI. See convert-static-model.py.
struct StaticModelPart {
    std::string name;
    unsigned flags=0; // bit 0: alpha cutout, bit 1: two sided
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};
struct StaticModelLod { float distance=0;std::vector<StaticModelPart> parts; };
struct StaticModel {
    Vec3 low,high;
    std::vector<StaticModelLod> lods;
};
bool parseStaticModel(const std::vector<unsigned char>& bytes,StaticModel& model,std::string& error);
bool loadStaticModel(const std::string& relative,StaticModel& model,std::string& error);
