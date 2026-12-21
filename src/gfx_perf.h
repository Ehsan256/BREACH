#pragma once
// Rendering instrumentation: draw-call counters, GPU timer queries, frametime ring, --bench state.
#include "gl_loader.h"

enum GpuPass { GP_SHADOW, GP_WORLD, GP_ENEMY, GP_SKY, GP_FX, GP_VM, GP_POST, GP_DEPTH, GP_AO, GP_COUNT };

extern int g_gfxDraws;      // draw calls issued this frame (Mesh::draw, particle / decal batches, post quads)
extern long g_gfxTris;      // triangles submitted this frame
inline void gfxCount(long idxCount) { g_gfxDraws++; g_gfxTris += idxCount / 3; }

namespace gfxperf {
    extern bool gpuOn;                 // timer queries active (graph visible, MW4_PERF or --bench)
    extern double gpuMs[GP_COUNT];     // latest resolved per-pass GPU time (a few frames old)
    extern double gpuTotalMs;
    // Previous frame's CPU wall time; submit includes driver waits, excludes SwapBuffers.
    extern double cpuUpdateMs, cpuSubmitMs;
    extern int lastDraws; extern long lastTris;   // totals of the last completed frame
    extern int enemyDrawsBefore, enemyDrawsAfter; // Phase 7 enemy merge accounting (per frame)
    extern bool graphOn;               // F3 toggles the in-game frametime graph
    bool gpuInit();                    // true when timer queries are usable
    void frameBegin();                 // call at the start of Game::render
    void frameEnd();                   // call after the last GL work of the frame (before SwapBuffers)
    void passBegin(int pass);
    void passEnd(int pass);
    void pushFrame(float ms);          // wall frame time into the graph ring
    const float* ring(int& count, int& head);
    const char* passName(int p);
}
bool benchActive();

// first-run GPU detection from GL_RENDERER: 0 = discrete / unknown (keep the stock HIGH default), 1 = integrated GPU (Intel UHD / Iris / Xe,
// AMD Vega / Radeon Graphics / 6xxM-7xxM), 2 = software renderer (GDI Generic, Microsoft Basic Render, llvmpipe)
int gfxClassifyGpu(const char* renderer);
void gfxPresetForGpu(int gpuClass, int& quality, float& scale, bool& governor);   // quality tier 0..3 + base render scale + dynamic resolution
float gfxLowerRenderScale(float current, float ceiling, float frameSeconds);
bool gfxPerfSelfTest(char* detail, int n);   // headless checks (GPU classification, preset mapping, ring statistics); used by --settingstest
