// Shared gameplay HUD widgets (ui/hud_widgets.h).
#include "game.h"
#include "hud_layout.h"
#include "pvp_visibility.h"
#include "hunt_props.h"

namespace {
const Vec4 PANEL_INK = uitheme::alpha(uitheme::PANEL, uitheme::HUD_PANEL_ALPHA);
float fit(const Font& f, const std::string& s, float scale, float width) { return hudFit(scale, f.measure(s, scale), width); }
void line(HUD& hud, const Font& f, float cx, float y, float scale, float width, const Vec4& c, const std::string& s) {
    if (!s.empty()) hud.centered(f, cx, y, fit(f, s, scale, width), c, s);
}
}

void Game::hudScoreStrip(const hudw::ScoreStrip& s) {
    const HudLayout L = hudLayout((float)width, (float)height);
    const float u = L.ui;
    const HudRect& r = L[HE_STATUS];
    hud.rect(r.x, r.y, r.w, 44 * u, PANEL_INK);
    const hudw::ScoreSide* sides[2] = {&s.left, &s.right};
    for (int i = 0; i < 2; i++) {
        const auto& side = *sides[i];
        const float x = r.cx() + (i ? 112.0f : -112.0f) * u;
        line(hud, fontSmall, x, r.y + 2 * u, .28f * u, 130 * u, side.color, side.label);
        line(hud, fontSmall, x, r.y + 15 * u, .62f * u, 130 * u, uitheme::INK, side.value);
        if (side.fraction >= 0) {
            hud.rect(x - 56 * u, r.y + 41 * u, 112 * u, 3 * u, uitheme::alpha(side.color, .22f));
            hud.rect(x - 56 * u, r.y + 41 * u, 112 * u * clampf(side.fraction, 0, 1), 3 * u, side.color);
        }
    }
    line(hud, fontSmall, r.cx(), r.y + 5 * u, .52f * u, 94 * u, s.clockColor, s.clock);
    line(hud, fontSmall, r.cx(), r.y + 28 * u, .24f * u, 94 * u, s.captionColor, s.caption);
}

void Game::hudObjective(const hudw::Objective& o) {
    if (o.text.empty()) return;
    const HudLayout L = hudLayout((float)width, (float)height);
    const float u = L.ui;
    const HudRect& r = L[HE_OBJECTIVE];
    const float h = (o.detail.empty() ? 24.0f : 38.0f) * u, x = r.x - 30 * u, w = r.w + 60 * u;
    hud.rect(x, r.y, w, h, PANEL_INK);
    hud.rect(x, r.y, 2 * u, h, o.color);
    line(hud, fontSmall, r.cx(), r.y + 4 * u, .36f * u, w - 16 * u, o.color, o.text);
    line(hud, fontSmall, r.cx(), r.y + 21 * u, .28f * u, w - 16 * u, uitheme::INK, o.detail);
    if (o.progress >= 0) {
        hud.rect(x, r.y + h, w, 3 * u, uitheme::alpha(o.color, .22f));
        hud.rect(x, r.y + h, w * clampf(o.progress, 0, 1), 3 * u, o.color);
    }
}

void Game::hudBanner(const hudw::Banner& b) {
    if (b.title.empty() || b.alpha <= 0) return;
    const HudLayout L = hudLayout((float)width, (float)height);
    const float u = L.ui;
    const HudRect& r = L[HE_BANNER];
    const float y = b.y >= 0 ? b.y : r.y, a = clampf(b.alpha, 0, 1), h = (b.foot.empty() ? 76.0f : 92.0f) * u;
    hud.rect(r.x, y, r.w, h, uitheme::alpha(PANEL_INK, a));
    hud.rect(r.x, y, r.w, 3 * u, uitheme::alpha(b.color, a));
    line(hud, fontBig, r.cx(), y + 9 * u, .56f * u, r.w - 24 * u, uitheme::alpha(b.color, a), b.title);
    line(hud, fontSmall, r.cx(), y + 54 * u, .32f * u, r.w - 20 * u, uitheme::alpha(uitheme::INK, a), b.sub);
    line(hud, fontSmall, r.cx(), y + 73 * u, .26f * u, r.w - 20 * u, uitheme::alpha(uitheme::DIM, a), b.foot);
}

void Game::hudCard(const hudw::Card& c) {
    if (c.title.empty()) return;
    const HudLayout L = hudLayout((float)width, (float)height);
    const float u = L.ui;
    const HudRect& r = L[HE_TEAMMATES];
    const float head = (c.big.empty() ? 27.0f : 60.0f) * u, h = head + c.lines.size() * 19 * u + 4 * u, w = r.w - 18 * u;
    hud.rect(r.x, r.y, r.w, h, PANEL_INK);
    hud.rect(r.x, r.y, r.w, 2 * u, c.accent);
    hud.text(fontSmall, r.x + 9 * u, r.y + 7 * u, fit(fontSmall, c.title, .32f * u, w), c.accent, c.title);
    if (!c.big.empty()) hud.text(fontSmall, r.x + 9 * u, r.y + 26 * u, fit(fontSmall, c.big, .66f * u, w), uitheme::INK, c.big);
    float y = r.y + head;
    for (const auto& l : c.lines) {
        hud.text(fontSmall, r.x + 9 * u, y, fit(fontSmall, l.text, .28f * u, w), l.color, l.text);
        y += 19 * u;
    }
}

void Game::hudPrompt(const hudw::Prompt& p) {
    if (p.text.empty()) return;
    const HudLayout L = hudLayout((float)width, (float)height);
    const float u = L.ui;
    const float y = p.y >= 0 ? p.y : L[HE_PROMPT].y, h = 24 * u;
    const float scale = fit(fontSmall, p.text, .40f * u, 420 * u), tw = fontSmall.measure(p.text, scale);
    const float kw = p.key.empty() ? 0 : uiKeycapWidth(fontSmall, p.key, h * .78f), ringR = std::max(h * .5f + 3 * u, kw * .5f + 5 * u);
    const float lead = p.key.empty() ? 0 : ringR * 2 + 8 * u, x = width * .5f - (lead + tw) * .5f;
    hud.rect(x - 8 * u, y, lead + tw + 16 * u, h, PANEL_INK);
    if (!p.key.empty()) {
        const float cx = x + ringR, cy = y + h * .5f;
        if (p.progress >= 0) {
            hud.circle(cx, cy, ringR + 2 * u, PANEL_INK);
            hud.ring(cx, cy, ringR, 3 * u, uitheme::alpha(p.color, .25f));
            hud.arc(cx, cy, ringR, 3 * u, -PI * .5f, 2 * PI * clampf(p.progress, 0, 1), p.color);
        }
        uiKeycap(hud, fontSmall, cx - kw * .5f, cy - h * .39f, h * .78f, p.key);
    }
    hud.text(fontSmall, x + lead, y + 4 * u, scale, p.color, p.text);
}

void Game::hudWaypoint(const Mat4& vp, const hudw::Waypoint& w) {
    const float W = (float)width, H = (float)height, u = hudUi(W, H);
    const ScreenMarker m = hudw::placeWaypoint(vp, w.pos, W, H, u);
    if (!m.onScreen && !w.edge) return;
    const float x = m.pos.x, y = m.pos.y, r = (9.0f + 3.0f * w.pulse) * u;
    hud.circle(x, y, r + 3 * u, uitheme::alpha(PANEL_INK, w.color.w));
    if (w.ring >= 0) hud.arc(x, y, r + 5 * u, 3 * u, -PI * .5f, 2 * PI * clampf(w.ring, 0, 1), w.color);
    uiIcon(hud, w.icon, x, y, r * 1.8f, w.color, 1.0f);
    if (!m.onScreen) uiIcon(hud, ICON_ARROW, x + std::sin(m.angle) * (r + 14 * u), y - std::cos(m.angle) * (r + 14 * u), 13 * u, w.color, 1.0f, m.angle);
    std::string text = w.label;
    if (w.distance) text += (text.empty() ? "" : "  ") + std::to_string((int)length(w.pos - player.pos)) + " M";
    if (text.empty()) return;
    const float scale = .30f * u, half = fontSmall.measure(text, scale) * .5f;
    hud.centered(fontSmall, clampf(x, half + 4 * u, W - half - 4 * u), y + r + 6 * u, scale, w.color, text);
}

void Game::drawModeHud(const ModeHud& m, const Mat4& vp) {
    for (const auto& w : m.waypoints) hudWaypoint(vp, w);
    if (m.score.show) hudScoreStrip(m.score);
    hudObjective(m.objective);
    hudCard(m.card);
    hudBanner(m.banner);
    hudPrompt(m.prompt);
}

// Teammates are always named; opponents only while the crosshair is on them (name, no vitals).
void Game::hudNameplates(const Mat4& vp) {
    if ((!net.active() && !pvpOn()) || !hudNameplatesOn()) return;
    const float u = hudUi((float)width, (float)height);
    const bool pvpHud = pvpHudEnabled(pvpOn(), net.active(), net.coop(), gameMode == MODE_EXTRACTION);
    const bool ffaHud = pvpOn() ? !pvpm.teamMode() : net.ffa();
    const PvpPlayer* local = pvpOn() ? pvpm.find(pvpLocalId()) : nullptr;
    const int hudTeam = local ? local->team : net.myTeam();
    const Vec3 eye = cameraPos(), forward = cameraForward();
    const uitheme::TeamPalette colors = uitheme::palette(g_set.colorblind);
    auto plate = [&](const Vec3& feet, const std::string& label, bool mate, float health) {
        float sx = 0, sy = 0;
        bool visible = false;
        projectToScreen(vp, feet + Vec3(0, 2.02f, 0), sx, sy, visible);
        if (!visible) return;
        hud.centered(fontSmall, sx, sy, 0.38f * u, mate ? colors.friendly : colors.enemy, label);
        if (!mate) return;
        const float hf = clampf(health, 0.0f, 1.0f);
        hud.rect(sx - 26 * u, sy + 19 * u, 52 * u, 4 * u, Vec4(0, 0, 0, 0.6f));
        hud.rect(sx - 26 * u, sy + 19 * u, 52 * u * hf, 4 * u, hf > 0.5f ? uitheme::GREEN : uitheme::RED);
    };
    auto aimed = [&](const Vec3& feet) { return hudw::aimedAt(eye, forward, feet) && lineOfSight(eye, feet + Vec3(0, 1.4f, 0)); };
    if (!net.active()) {                    // offline match: the bots only exist as match participants
        if (!local || huntOn() || infectionOn()) return;
        for (const auto& p : pvpm.pl) {
            if (p.id == pvpLocalId() || !p.present || !p.alive) continue;
            const bool mate = pvpm.sameSide(*local, p);
            if (mate || aimed(p.pos)) plate(p.pos, p.name, mate, p.health / std::max(1.f, pvpMaxHealth(p.id)));
        }
        return;
    }
    for (auto& p : net.players()) {
        if (p.local || (gameMode == MODE_EXTRACTION && !extractionActive(p.id))) continue;
        if (huntOn() && (huntPlayerDisguised(hunt, p.id) || !p.huntVisible || (!net.isHost() && netSnapshotAge(p.huntSeen) > .6f) || !huntCanObserve(pvpLocalId(), p.id))) continue;
        const PvpPlayer* match = pvpOn() ? pvpm.find(p.id) : nullptr;
        bool mate = !pvpHud || pvpHudFriendly(ffaHud, hudTeam, match ? match->team : p.team);     // outside PvP everyone is a partner
        const bool falseSurvivor=infectionShapeHuman(p.id)&&!infectionInfected(pvpLocalId());
        if(falseSurvivor)mate=true;
        if (juggernautOn() && match && local) mate = pvpm.sameSide(*local, *match);
        const bool alive = p.alive && (!match || match->alive);
        const Vec3 feet(p.rx, p.ry, p.rz), marker = feet + Vec3(0, 1.6f, 0);
        const bool infectionVisible = infectionOn() && match && alive && length2(marker - eye) < infectionSight() * infectionSight() && lineOfSight(eye, marker);
        if (infectionOn() && (!infectionVisible || !mate)) continue;
        const bool shown = infectionVisible || pvpWorldMarkerVisible(pvpHud, mate, alive, !pvpOn() || (match && match->present));
        if (!shown && (mate || !alive || huntOn() || !aimed(feet))) continue;
        std::string label = falseSurvivor?match->infection.shape.name:p.name;
        if (infectionVisible) label += falseSurvivor?" / SURVIVOR":match->id == pvpm.infection.first ? " / PATIENT ZERO" : match->team == INFECTION_INFECTED ? " / INFECTED" : " / SURVIVOR";
        if (mate && net.coop()) label += "  " + std::to_string((int)length(feet - player.pos)) + " M";
        plate(feet, label, mate, (pvpHud && match ? match->health : p.health) / (infectionOn() ? pvpMaxHealth(p.id) : 100.f));
    }
}
