// Weather and atmosphere (item 25): per-map presets (keyed by MapDef::key so no shared header changes), a cheap screen-space precipitation /
// drift overlay drawn additively into the HDR scene after the fx pass, wet-surface specular boost and fog presets.
// Scaled by the quality tier (LOW = off, MEDIUM = 1 layer, HIGH = 2, ULTRA = 3). MW4_WEATHER=0 disables, =1 forces rain everywhere (A/B aid).
#include "game.h"
#include "weather.h"
#include "weather_dust.h"
#include "mapdef.h"
#include "gfx_perf.h"
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <string>

namespace {
struct WeatherPreset { const char* key; float rain, snow, dust, wet, fogMul; };
const WeatherPreset kPresets[] = {
    { "frostlight_infected", 0, .65f, 0, .10f, 1.05f },
    { "street",     0.75f, 0, 0,     1.0f, 1.25f },    // blackout street: steady rain, slick asphalt
    { "dock",       0.35f, 0, 0,     0.8f, 1.40f },    // drizzle and harbour haze
    { "desert",     0,     0, 0.80f, 0,    1.15f },    // wind-blown dust
    { "night",      0,     0.55f, 0, 0.15f, 1.10f },   // cold rail yard: light snow
    { "oldquarter", 0.45f, 0, 0,     0.7f, 1.20f },
    { "summit",     0,     0.85f, 0, 0.10f, 1.30f },   // mountain: heavy snow drift
    { "rust",       0,     0, 0.55f, 0,    1.10f },
    { "nuketown",   0,     0, 0.45f, 0,    1.08f },
};
const WeatherPreset* find(int mapIdx) {
    const char* k = mapDef(mapIdx).key;
    for (auto& p : kPresets) if (!strcmp(p.key, k)) return &p;
    return nullptr;
}
int envMode() { static int m = getenv("MW4_WEATHER") ? atoi(getenv("MW4_WEATHER")) : -1; return m; }
const WeatherPreset kForced = { "forced", 0.8f, 0, 0, 1.0f, 1.0f };

const char* WVS = R"(#version 330 core
out vec2 vUv;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vUv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
const char* WFS = R"(#version 330 core
in vec2 vUv; out vec4 frag;
uniform float uTime, uAspect, uAmt; uniform int uMode, uLayers; uniform vec3 uTint;
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
void main() {
    vec2 uv = vUv; float a = 0.0;
    for (int l = 0; l < uLayers; l++) {
        float fl = float(l);
        if (uMode == 0) {            // rain: slanted falling streaks
            float s = (46.0 + 30.0 * fl) * uAspect;
            vec2 q = vec2(uv.x * s - uv.y * s * 0.10, uv.y * 1.6 + uTime * (1.7 + 0.5 * fl));
            float col = floor(q.x), fx = fract(q.x);
            float r = h(vec2(col, fl + 7.0));
            float t = fract(q.y * (0.55 + r * 0.45) + r * 13.0);
            float tail = clamp(1.0 - t / 0.16, 0.0, 1.0);
            float wid = 1.0 - smoothstep(0.0, 0.16, abs(fx - 0.5));
            a += tail * tail * wid * step(0.62, r) * (0.55 - 0.12 * fl);
        } else if (uMode == 1) {     // snow: soft drifting flakes
            float s = (16.0 + 14.0 * fl);
            vec2 p = vec2(uv.x * s * uAspect + uTime * (0.5 + 0.3 * fl) + sin(uv.y * 6.0 + uTime) * 0.3, uv.y * s + uTime * (1.2 + 0.5 * fl));
            vec2 c = floor(p), f = fract(p) - 0.5;
            float r = h(c + fl * 17.0);
            vec2 o = vec2(h(c + 3.1) - 0.5, h(c + 5.7) - 0.5) * 0.5;
            a += step(0.6, r) * (1.0 - smoothstep(0.0, 0.16 + 0.05 * fl, length(f - o))) * 0.9;
        } else {                     // dust: faint warm specks drifting sideways
            float s = (12.0 + 9.0 * fl);
            vec2 p = vec2(uv.x * s * uAspect - uTime * (1.4 + 0.6 * fl), uv.y * s * 0.7 + sin(uTime * 0.4 + fl) * 0.4);
            vec2 c = floor(p), f = fract(p) - 0.5;
            float r = h(c + fl * 11.0);
            vec2 o = vec2(h(c + 1.7) - 0.5, h(c + 9.3) - 0.5) * 0.5;
            vec2 d = (f - o) * vec2(0.35, 1.0);
            a += step(0.55, r) * (1.0 - smoothstep(0.0, 0.2, length(d))) * 0.45;
        }
    }
    a *= uAmt;
    frag = vec4(uTint * a, a);
}
)";
Shader g_ws; GLuint g_wVao = 0; bool g_wTried = false, g_wOk = false;
}

float weatherFogMul(int mapIdx, int quality) {
    if (envMode() == 0 || quality <= 0) return 1.0f;
    const WeatherPreset* p = find(mapIdx);
    return p ? p->fogMul : 1.0f;
}
float weatherWet(int mapIdx, int quality) {       // 0..1 wet-surface amount (specular up, roughness down)
    if (envMode() == 0 || quality <= 0) return 0.0f;
    const WeatherPreset* p = envMode() == 1 ? &kForced : find(mapIdx);
    return p ? p->wet : 0.0f;
}
void weatherPrepare(int mapIdx,int quality) {
    if(envMode()==0||quality<=0||!glGenVertexArrays)return;
    const auto* p=envMode()==1?&kForced:find(mapIdx);
    if(p&&p->dust>0&&!std::strcmp(mapDef(mapIdx).key,"desert"))weatherDustPrepare();
}
void weatherDraw(int mapIdx, int quality, float time, float aspect, const Vec3& ambient,const WeatherView& view) {
    if (envMode() == 0 || quality <= 0 || !glGenVertexArrays) return;
    const WeatherPreset* p = envMode() == 1 ? &kForced : find(mapIdx);
    if (!p) return;
    int mode = p->rain > 0 ? 0 : p->snow > 0 ? 1 : 2;
    float amt = mode == 0 ? p->rain : mode == 1 ? p->snow : p->dust;
    if(mode==2&&!std::strcmp(mapDef(mapIdx).key,"desert")) {
        float lum=.35f+.65f*std::min(1.f,(ambient.x+ambient.y+ambient.z)*.9f);
        if(weatherDustDraw(mapIdx,quality,time,amt,Vec3(1,.82f,.55f)*lum*.8f,view))return;
    }
    if (!g_wTried) {
        g_wTried = true; std::string err;
        g_wOk = g_ws.compile(WVS, WFS, err);
        if (!g_wOk) logLine("weather shader: %s", err.c_str()); else glGenVertexArrays(1, &g_wVao);
    }
    if (!g_wOk) return;
    int layers = quality >= 3 ? 3 : quality == 2 ? 2 : 1;
    float lum = 0.35f + 0.65f * std::min(1.0f, (ambient.x + ambient.y + ambient.z) * 0.9f);   // dim maps: dimmer precipitation
    Vec3 tint = mode == 2 ? Vec3(1.0f, 0.82f, 0.55f) : mode == 1 ? Vec3(0.9f, 0.95f, 1.0f) : Vec3(0.62f, 0.7f, 0.82f);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    g_ws.use();
    g_ws.set1f("uTime", time); g_ws.set1f("uAspect", aspect); g_ws.set1f("uAmt", amt * lum * 0.5f);
    g_ws.set1i("uMode", mode); g_ws.set1i("uLayers", layers); g_ws.set3f("uTint", tint);
    glBindVertexArray(g_wVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
    gfxCount(3);
}
void weatherRelease() {
    weatherDustRelease();g_ws.destroy();
    if(g_wVao)glDeleteVertexArrays(1,&g_wVao);
    g_wVao=0;g_wTried=g_wOk=false;
}
