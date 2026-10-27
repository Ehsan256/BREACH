// Headless HUD layout test.   Breach.exe --hudtest --mute   (results in mw4.log tagged [hudtest], exit code = failures)
// For every resolution / aspect ratio: no two HUD zones intersect, every zone is inside the safe area, the help row is the bottom-most
// element, and the modal pieces (X menu, wave summary card) stay clear of the zones they must not cover.
#include "game.h"
#include "hud_layout.h"
#include <cstdio>

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[hudtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
// same mapping HUD::flush applies for the user HUD scale slider (render.cpp): sizes scale, centres move toward the nearest edge
HudRect userScaled(const HudRect& r, float W, float H, float s) {
    float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f, tx = cx / W, ty = cy / H;
    float ncx = (1 - tx) * (cx * s) + tx * (W - (W - cx) * s), ncy = (1 - ty) * (cy * s) + ty * (H - (H - cy) * s);
    HudRect o; o.w = r.w * s; o.h = r.h * s; o.x = ncx - o.w * 0.5f; o.y = ncy - o.h * 0.5f; return o;
}
bool inside(const HudRect& r, const HudRect& s) { return r.x >= s.x - 0.01f && r.y >= s.y - 0.01f && r.r() <= s.r() + 0.01f && r.b() <= s.b() + 0.01f; }

void checkCase(float W, float H, float us) {
    char tag[96];
    snprintf(tag, sizeof tag, "%dx%d hudScale %.1f", (int)W, (int)H, us);
    const bool shrink = us < 1.0f;                     // shrink = HUD::flush edge-anchored scaling, grow = layout ui boost
    g_hudBoost = us > 1.0f ? us : 1.0f;
    HudLayout L = hudLayout(W, H);
    g_hudBoost = 1.0f;
    HudRect r[HE_COUNT];
    for (int i = 0; i < HE_COUNT; i++) r[i] = shrink ? userScaled(L[i], W, H, us) : L[i];
    HudRect screen; screen.w = W; screen.h = H;
    HudRect safe = shrink ? screen : L.safe;
    int bad = 0; char detail[160] = "";
    for (int i = 0; i < HE_COUNT; i++) {
        if (!inside(r[i], safe)) { bad++; snprintf(detail, sizeof detail, "%s outside the safe area", hudElName(i)); }
        if (r[i].w <= 0 || r[i].h <= 0) { bad++; snprintf(detail, sizeof detail, "%s empty", hudElName(i)); }
    }
    report((std::string("inside safe area ") + tag).c_str(), bad == 0, detail);
    bad = 0; detail[0] = 0;
    for (int i = 0; i < HE_COUNT; i++)
        for (int j = i + 1; j < HE_COUNT; j++)
            if (hudOverlap(r[i], r[j])) { bad++; snprintf(detail, sizeof detail, "%s x %s", hudElName(i), hudElName(j)); }
    report((std::string("no pairwise overlap ") + tag).c_str(), bad == 0, detail);
    if (shrink) return;
    // help row is the very bottom: nothing extends below its top edge except itself
    bool helpLow = true;
    for (int i = 0; i < HE_COUNT; i++) if (i != HE_HELP && r[i].b() > r[HE_HELP].y + 0.01f) helpLow = false;
    report((std::string("help row is bottom-most ") + tag).c_str(), helpLow);
    // modal pieces: the X menu replaces the left column + banner; the summary card only sits over the reticle by design
    bool menuOk = inside(L.weaponMenu, L.safe), sumOk = inside(L.summary, L.safe);
    for (int i = 0; i < HE_COUNT; i++) {
        bool hiddenByMenu = i == HE_MINIMAP || i == HE_TEAMMATES || i == HE_POWERUPS || i == HE_BANNER || i == HE_RETICLE || i == HE_PROMPT;
        if (!hiddenByMenu && hudOverlap(L.weaponMenu, r[i])) { menuOk = false; snprintf(detail, sizeof detail, "weapon menu x %s", hudElName(i)); }
        if (i != HE_RETICLE && i != HE_PROMPT && hudOverlap(L.summary, r[i])) { sumOk = false; snprintf(detail, sizeof detail, "summary card x %s", hudElName(i)); }
    }
    report((std::string("X menu clear of live HUD ") + tag).c_str(), menuOk, detail);
    report((std::string("wave summary card placement ") + tag).c_str(), sumOk, detail);
    // grenade selector is its own box, strictly below the ammo panel
    report((std::string("grenade selector separate from ammo ") + tag).c_str(), L[HE_GRENADE].y >= L[HE_AMMO].b() + 4 && L[HE_AMMO].y >= L[HE_SLOTS].b());
}
}

int runHudTests() {
    s_pass = s_fail = 0;
    logLine("[hudtest] ---- begin ----");
    const struct { float w, h; } res[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {1024, 768}, {1600, 1200}, {3440, 1440}, {2560, 1080}, {3840, 2160}, {1366, 768}, {1280, 1024}};
    for (auto& s : res) checkCase(s.w, s.h, 1.0f);
    for (float us : {0.7f, 1.3f}) for (auto& s : res) checkCase(s.w, s.h, us);
    report("ui scale monotonic with height", hudUi(1280, 720) < hudUi(1920, 1080) && hudUi(1920, 1080) <= hudUi(2560, 1440));
    report("ultrawide HUD stays in a 16:9 frame", hudLayout(3440, 1440).safe.w <= 1440 * 16.0f / 9.0f + 1);
    logLine("[hudtest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
