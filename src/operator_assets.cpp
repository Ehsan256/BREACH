#include "unity_presentation.h"
#include "models.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

void logLine(const char* fmt, ...);

namespace {
const char* NAMES[4] = {"ghost", "price", "soap", "farah"};
std::string assetPath(int op, const char* folder, const char* suffix, bool parent) {
    return std::string(parent ? "../assets/operators/" : "assets/operators/") + folder + "/" + NAMES[op] + suffix;
}
}

static bool readOperatorMesh(MeshBuilder& mesh, const std::string& stem, bool head) {
    std::string path="assets/operators/models/"+stem+".obj";
    std::ifstream file(unityAssetPath(("operators/models/"+stem+".obj").c_str()));
    if(!file){file.clear();file.open(path);}
    if (!file) file.open("../"+path);
    if (!file) { logLine("Operator %s: anatomical mesh missing", stem.c_str()); return false; }
    MeshBuilder result;
    std::vector<Vec3> positions;
    std::vector<Vec2> uv;
    std::string line;
    bool valid = true;
    while (valid && std::getline(file, line)) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "v") {
            Vec3 p;
            valid = bool(row >> p.x >> p.y >> p.z) && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)
                && std::fabs(p.x) < .4f && p.y >= (head ? -.05f : -.5f) && p.y <= .5f && std::fabs(p.z) < .4f;
            positions.push_back(p);
        } else if (kind == "vt") {
            Vec2 t;
            valid = bool(row >> t.x >> t.y) && std::isfinite(t.x) && std::isfinite(t.y) && std::fabs(t.x) <= 4 && std::fabs(t.y) <= 4;
            uv.push_back(t);
        } else if (kind == "f") {
            for (int k = 0; k < 3; k++) {
                std::string token;
                row >> token;
                unsigned p = 0, t = 0;
                if (sscanf(token.c_str(), "%u/%u", &p, &t) != 2 || p == 0 || p > positions.size() || t != p || t > uv.size()) { valid = false; break; }
                result.indices.push_back(p-1);
            }
        }
        if (positions.size() > 30000 || result.indices.size() > 180000) valid = false;
    }
    if (!valid || positions.size() != uv.size() || positions.size() < (head ? 1000u : 100u) || result.indices.empty() || result.indices.size()%3) {
        logLine("Operator %s: invalid anatomical mesh", stem.c_str()); return false;
    }
    result.vertices.resize(positions.size());
    for (size_t i = 0; i < positions.size(); i++) {
        result.vertices[i].pos = positions[i];
        result.vertices[i].uv = uv[i];
        result.vertices[i].normal = Vec3();
        result.vertices[i].color = Vec3(1,1,1);
    }
    for (size_t i = 0; i < result.indices.size(); i += 3) {
        auto a=result.indices[i], b=result.indices[i+1], c=result.indices[i+2];
        Vec3 normal = cross(positions[b]-positions[a], positions[c]-positions[a]);
        result.vertices[a].normal += normal; result.vertices[b].normal += normal; result.vertices[c].normal += normal;
    }
    for (Vertex& v : result.vertices) v.normal = length2(v.normal) > 1e-16f ? normalize(v.normal) : Vec3(0,1,0);
    mesh = std::move(result);
    logLine("Operator %s: %d anatomical vertices, %d triangles", stem.c_str(), (int)mesh.vertices.size(), (int)mesh.indices.size()/3);
    return true;
}

bool loadOperatorHead(MeshBuilder& mesh, int op) {
    return op >= 0 && op < 4 && readOperatorMesh(mesh,std::string(NAMES[op])+"_head",true);
}
bool loadOperatorUniformLimb(MeshBuilder& mesh, int part) {
    if(part==6) return readOperatorMesh(mesh,"farah_wrap",false);
    static const char* names[]={"upperarm","forearm","thigh","shin"};
    return part>=2 && part<=5 && readOperatorMesh(mesh,std::string("uniform_")+names[part-2],false);
}

GLuint operatorHeadTexture(int op) {
    if (op < 0 || op >= 5) return 0;
    static Texture textures[5];
    static bool loaded[5] = {};
    if (!loaded[op]) {
        loaded[op] = true;
        std::vector<unsigned char> pixels;
        int w=0,h=0;
        std::string path=op==4 ? "assets/operators/textures/farah_wrap.png" : assetPath(op,"textures","_head.png",false);
        bool ok = loadImagePixels(path.c_str(),pixels,w,h) || loadImagePixels(("../"+path).c_str(),pixels,w,h);
        if (ok) {
            textures[op].id = createTextureEx(w,h,pixels.data(),4,true); // sRGB albedo; lighting operates in linear space
            textures[op].w=w; textures[op].h=h;
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,op==4 ? GL_REPEAT : GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,op==4 ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        } else logLine("Operator %d: surface texture missing",op);
    }
    return textures[op].id;
}
