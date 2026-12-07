// Headless HUD layout test.   Breach.exe --hudtest --mute   (results in mw4.log tagged [hudtest], exit code = failures)
// For every resolution / aspect ratio: no two HUD zones intersect, every zone is inside the safe area, the help row is the bottom-most
// element, and the modal pieces (X menu, wave summary card) stay clear of the zones they must not cover.
#include "game.h"
#include "hud_layout.h"
#include "hud_fx.h"
#include "pvp_visibility.h"
#include "ui/hud_context.h"
#include "ui/hud_widgets.h"
#include "ui/ui_project.h"
#include "ui/ui_icons.h"
#include "ui/ui_atlas.h"
#include <cstdio>

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[hudtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
bool inside(const HudRect& r, const HudRect& s) { return r.x >= s.x - 0.01f && r.y >= s.y - 0.01f && r.r() <= s.r() + 0.01f && r.b() <= s.b() + 0.01f; }

void checkFoundation() {
    // one scale rule: 1080p based, clamped
    report("uiScale 1080p / 720p / 4K", std::fabs(uiScale(1920, 1080) - 1) < 1e-4f && std::fabs(uiScale(1280, 720) - 2.0f / 3) < 1e-4f && uiScale(3840, 2160) == 2.0f && uiScale(320, 200) == 0.5f);
    report("720-authored HUD keeps its size", std::fabs(hud720(1280, 720) - 1) < 1e-4f && std::fabs(hud720(1920, 1080) - 1.5f) < 1e-4f);
    // HUD SCALE below 100% shrinks the layout itself: zone size and spacing shrink together, anchored to the edges
    const HudLayout full = hudLayout(1920, 1080);
    g_hudScale = 0.7f;
    const HudLayout small = hudLayout(1920, 1080);
    const HudContext hc = hudContext(1920, 1080);
    g_hudScale = 1.0f;
    report("HUD scale keeps zone spacing proportional", std::fabs(small.ui - full.ui * 0.7f) < 1e-4f &&
           std::fabs((small[HE_AMMO].y - small[HE_SLOTS].y) - 0.7f * (full[HE_AMMO].y - full[HE_SLOTS].y)) < 0.01f &&
           std::fabs(small[HE_AMMO].r() - small.safe.r()) < 0.01f && std::fabs(small[HE_MINIMAP].x - small.safe.x) < 0.01f);
    const HudRect br = hc.place(HA_BOTTOM_RIGHT, 100, 50), tl = hc.place(HA_TOP_LEFT, 100, 50, 10, 20);
    report("HudContext anchors inside the safe area", std::fabs(hc.scale - 0.7f) < 1e-4f && inside(br, hc.safe) && inside(tl, hc.safe) &&
           std::fabs(br.r() - hc.safe.r()) < 0.01f && std::fabs(br.b() - hc.safe.b()) < 0.01f && std::fabs(tl.x - hc.safe.x - 7) < 0.01f);
    // projection and edge clamping
    const Mat4 vp = Mat4::perspective(1.2f, 16.0f / 9.0f, 0.1f, 100.0f);   // camera at origin looking down -Z
    Vec2 p;
    report("worldToScreen centre / behind", worldToScreen(vp, Vec3(0, 0, -5), 1280, 720, p) && std::fabs(p.x - 640) < 0.5f && std::fabs(p.y - 360) < 0.5f && !worldToScreen(vp, Vec3(0, 0, 5), 1280, 720, p));
    const ScreenMarker right = screenMarker(vp, Vec3(50, 0, -5), 1280, 720, 40), behind = screenMarker(vp, Vec3(-3, 0, 5), 1280, 720, 40), back = screenMarker(vp, Vec3(0, 0, 5), 1280, 720, 40);
    report("screenMarker clamps to the correct edge", !right.onScreen && std::fabs(right.pos.x - 1240) < 0.5f && std::fabs(right.angle - PI * 0.5f) < 0.01f &&
           !behind.onScreen && std::fabs(behind.pos.x - 40) < 0.5f && !back.onScreen && std::fabs(back.pos.y - 680) < 0.5f);
    // shared HUD widgets
    const ScreenMarker off = hudw::placeWaypoint(vp, Vec3(0, -50, -5), 1280, 720, 1), on = hudw::placeWaypoint(vp, Vec3(0, 0, -5), 1280, 720, 1);
    report("waypoint arrows stay clear of the bottom panels", !off.onScreen && off.pos.y <= 720 - 170 + 0.5f && on.onScreen && std::fabs(on.pos.y - 360) < 0.5f);
    const Vec3 eye(0, 1.1f, 0), ahead(0, 0, -1);
    report("enemy names require aim", hudw::aimedAt(eye, ahead, Vec3(0.2f, 0, -10)) && !hudw::aimedAt(eye, ahead, Vec3(3, 0, -10)) &&
           !hudw::aimedAt(eye, ahead, Vec3(0, 0, 10)) && !hudw::aimedAt(eye, ahead, Vec3(0, 0, -90)));
    // primitives only emit whole quads inside their bounds (no GL needed: nothing changes texture)
    HUD hud;
    hud.arc(100, 100, 40, 6, 0, PI, Vec4(1, 1, 1, 1));
    bool bounded = !hud.verts.empty() && hud.verts.size() % 4 == 0;
    for (const auto& v : hud.verts) bounded = bounded && v.x >= 99 && v.x <= 141 && v.y >= 59 && v.y <= 141;
    report("arc stays in its half ring", bounded);
    hud.verts.clear();
    hud.outline(10, 10, 100, 50, 2, Vec4(1, 1, 1, 1));
    report("outline is four quads", hud.verts.size() == 16);
    size_t i = 0; const std::string s = "A\xC3\x89\xE9";
    const int a = fontNextCode(s, i), b = fontNextCode(s, i), c = fontNextCode(s, i);
    report("text decodes UTF-8 Latin-1 and raw Latin-1", a == 'A' && b == 0xC9 && c == 0xE9 && i == s.size());
    // baked atlases (build.ps1 runs tools/bake-ui.ps1)
    SdfAtlas font, icons;
    int printable = 0;
    if (uiLoadSdfAtlas("assets/ui/font", font))
        for (const auto& e : font.entries) { const int code = atoi(e.name.c_str()); if (code > 32 && code < 127) printable++; }
    report("font atlas baked with all printable ASCII", printable == 94);
    int found = 0;
    if (uiLoadSdfAtlas("assets/ui/icons", icons))
        for (int k = 0; k < ICON_COUNT; k++)
            for (const auto& e : icons.entries) if (e.name == UI_ICON_NAMES[k]) { found++; break; }
    char detail[48]; snprintf(detail, sizeof detail, "%d of %d", found, (int)ICON_COUNT);
    report("every icon id has an atlas entry", found == ICON_COUNT, detail);
}

// ROUND minimap and HUD TEXT SIZE: both are pure geometry, so no GL or fonts are needed.
void checkPlayerSettings() {
    HUD hud;
    const Vec2 big[4] = {{-50, -50}, {150, -50}, {150, 150}, {-50, 150}};
    hudClipCircle(50, 50, 50);
    hudClipQuad(hud, big, Vec4(1, 1, 1, 1), 0, 0, 100, 100);
    hudClipCircle(0, 0, 0);
    bool inRound = !hud.verts.empty(), reaches = false;
    for (const auto& v : hud.verts) {
        const float d = std::sqrt((v.x - 50) * (v.x - 50) + (v.y - 50) * (v.y - 50));
        inRound = inRound && d <= 50.01f;
        reaches = reaches || d > 49.0f;
    }
    report("round minimap clips map geometry to the circle", inRound && reaches && hud.verts.size() % 4 == 0);
    hud.verts.clear();
    hudClipQuad(hud, big, Vec4(1, 1, 1, 1), 0, 0, 100, 100);
    bool corner = false;
    for (const auto& v : hud.verts) corner = corner || (v.x == 0 && v.y == 0);
    report("square minimap still fills its corners", corner);
    PvpMapTransform m;
    m.size = 100; m.round = true;
    const Vec2 out = m.clampInside(Vec2(100, 100), 10), in = m.clampInside(Vec2(60, 55), 10);
    report("round minimap markers stay on the face", std::fabs(std::sqrt((out.x - 50) * (out.x - 50) + (out.y - 50) * (out.y - 50)) - 40) < .01f && in.x == 60 && in.y == 55);

    Font f;
    f.tex = 1; f.pixelHeight = 30; f.texW = f.texH = 64;
    for (auto& g : f.glyphs) g = {0, 0, 10, 30, 10};
    auto bounds = [&](float& x0, float& y0, float& x1, float& y1) {
        hud.verts.clear();
        hud.text(f, 100, 100, 1.0f, Vec4(1, 1, 1, 1), "ABCD", false);
        x0 = y0 = 1e9f; x1 = y1 = -1e9f;
        for (const auto& v : hud.verts) { x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
    };
    float ax, ay, ar, ab, bx, by, br, bb;
    bounds(ax, ay, ar, ab);
    g_hudTextScale = 1.4f;
    bounds(bx, by, br, bb);
    const float wide = f.measure("ABCD", 1.0f), fitted = f.measure("ABCD", hudFit(1.0f, wide, 40));
    g_hudTextScale = 1.0f;
    report("HUD text size scales drawing and measuring together", std::fabs((br - bx) - 1.4f * (ar - ax)) < .01f && std::fabs(wide - 56) < .01f && std::fabs((br - bx) - wide) < .01f);
    report("larger HUD text keeps its line middle", std::fabs((by + bb) - (ay + ab)) < .01f && std::fabs(bx - ax) < .01f);
    report("fitted text keeps its panel width at the largest size", std::fabs(fitted - 40) < .01f);
}

void checkCase(float W, float H, float us) {
    char tag[96];
    snprintf(tag, sizeof tag, "%dx%d hudScale %.1f", (int)W, (int)H, us);
    g_hudScale = us;
    HudLayout L = hudLayout(W, H);
    g_hudScale = 1.0f;
    HudRect r[HE_COUNT];
    for (int i = 0; i < HE_COUNT; i++) r[i] = L[i];
    const HudRect safe = L.safe;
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
    // help row is the very bottom: nothing extends below its top edge except itself
    bool helpLow = true;
    for (int i = 0; i < HE_COUNT; i++) if (i != HE_HELP && r[i].b() > r[HE_HELP].y + 0.01f) helpLow = false;
    report((std::string("help row is bottom-most ") + tag).c_str(), helpLow);
    // modal pieces: the X menu replaces the left column + banner; the summary card only sits over the reticle by design
    bool menuOk = inside(L.weaponMenu, L.safe), sumOk = inside(L.summary, L.safe);
    for (int i = 0; i < HE_COUNT; i++) {
        bool hiddenByMenu = i == HE_MINIMAP || i == HE_SCORE || i == HE_KILLFEED || i == HE_NOTICES || i == HE_MEDALS || i == HE_TEAMMATES || i == HE_POWERUPS || i == HE_BANNER || i == HE_RETICLE || i == HE_PROMPT;
        if (!hiddenByMenu && hudOverlap(L.weaponMenu, r[i])) { menuOk = false; snprintf(detail, sizeof detail, "weapon menu x %s", hudElName(i)); }
        if (i != HE_RETICLE && i != HE_PROMPT && hudOverlap(L.summary, r[i])) { sumOk = false; snprintf(detail, sizeof detail, "summary card x %s", hudElName(i)); }
    }
    report((std::string("X menu clear of live HUD ") + tag).c_str(), menuOk, detail);
    report((std::string("wave summary card placement ") + tag).c_str(), sumOk, detail);
    // grenade selector is its own box, strictly below the ammo panel
    report((std::string("grenade selector separate from ammo ") + tag).c_str(), L[HE_GRENADE].y >= L[HE_AMMO].b() + 4 * L.ui && L[HE_AMMO].y >= L[HE_SLOTS].b());
}
}

int runHudTests() {
    s_pass = s_fail = 0;
    logLine("[hudtest] ---- begin ----");
    const struct { float w, h; } res[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {1024, 768}, {1600, 1200}, {3440, 1440}, {2560, 1080}, {3840, 2160}, {1366, 768}, {1280, 1024}};
    for (auto& s : res) checkCase(s.w, s.h, 1.0f);
    for (float us : {0.7f, 1.3f}) for (auto& s : res) checkCase(s.w, s.h, us);
    checkFoundation();
    checkPlayerSettings();
    report("ui scale monotonic with height", hudUi(1280, 720) < hudUi(1920, 1080) && hudUi(1920, 1080) <= hudUi(2560, 1440));
    report("ultrawide HUD stays in a 16:9 frame", hudLayout(3440, 1440).safe.w <= 1440 * 16.0f / 9.0f + 1);
    logLine("[hudtest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
