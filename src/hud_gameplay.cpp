// Shared gameplay HUD widgets: rotating minimap, compass, score bar, vitals, equipment, scorestreaks, the unified
// medal / XP popup stack, killed-by card and killcam banner, plus the enemy visibility rule.
// hudEquipment() / hudStreaks() / hudUavRevealsEnemies() are the only places that read the equipment and streak runtime.
#include "game.h"
#include "armory.h"
#include "classic_dust2.h"
#include "level_kit.h"
#include "hud_layout.h"
#include "pad.h"
#include "pvp_teamwork.h"
#include "pvp_visibility.h"
#include "ui/ui_icons.h"
#include "ui/ui_theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using uitheme::alpha;

static const Vec4 W_PANEL = alpha(uitheme::PANEL, uitheme::HUD_PANEL_ALPHA);
static const float BLIP_LIFE = 2.0f;           // seconds an unsuppressed shot stays on the minimap / compass
static const float MEDAL_ARMOR_PLATE = 50.0f;  // armor points per drawn plate

static std::string clockText(float t) {
    const int s = (int)std::max(0.0f, t);
    char b[16];
    snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

// ---------------------------------------------------------------------------------------------------- clipping
// CPU clipping (not scissor): rotated map geometry stays inside its panel and headless tests see the real vertices.
static float s_clipX = 0, s_clipY = 0, s_clipR = 0;
void hudClipCircle(float cx, float cy, float radius) { s_clipX = cx; s_clipY = cy; s_clipR = radius; }
void hudClipPoly(HUD& hud, const HudVertex* in, int count, float x0, float y0, float x1, float y1) {
    static const int SIDES = 32;             // the circle as a polygon: 32 extra clip planes
    HudVertex a[16 + SIDES], b[16 + SIDES];
    int n = std::min(count, 8);
    for (int i = 0; i < n; i++) a[i] = in[i];
    int planes = 4;
    if (s_clipR > 0) {                       // only geometry that reaches the rim needs the circle planes
        const float safe = s_clipR * std::cos(PI / SIDES);
        for (int i = 0; i < n; i++) {
            const float dx = in[i].x - s_clipX, dy = in[i].y - s_clipY;
            if (dx * dx + dy * dy > safe * safe) planes = 4 + SIDES;
        }
    }
    for (int side = 0; side < planes && n > 0; side++) {
        const float an = 2 * PI * (side - 3.5f) / SIDES, nx = std::cos(an), ny = std::sin(an), apothem = s_clipR * std::cos(PI / SIDES);
        auto dist = [&](const HudVertex& v) {
            return side == 0 ? v.x - x0 : side == 1 ? x1 - v.x : side == 2 ? v.y - y0 : side == 3 ? y1 - v.y : apothem - ((v.x - s_clipX) * nx + (v.y - s_clipY) * ny);
        };
        int m = 0;
        for (int i = 0; i < n; i++) {
            const HudVertex &p = a[i], &q = a[(i + 1) % n];
            const float dp = dist(p), dq = dist(q);
            if (dp >= 0) b[m++] = p;
            if ((dp >= 0) != (dq >= 0)) {
                const float k = dp / (dp - dq);
                HudVertex v = p;
                v.x += (q.x - p.x) * k; v.y += (q.y - p.y) * k; v.u += (q.u - p.u) * k; v.v += (q.v - p.v) * k;
                b[m++] = v;
            }
        }
        n = m;
        for (int i = 0; i < n; i++) a[i] = b[i];
    }
    for (int i = 1; i + 1 < n; i += 2) {   // fan, two triangles per quad
        hud.verts.push_back(a[0]);
        hud.verts.push_back(a[i]);
        hud.verts.push_back(a[i + 1]);
        hud.verts.push_back(a[i + 2 < n ? i + 2 : i + 1]);
    }
}
void hudClipQuad(HUD& hud, const Vec2 p[4], const Vec4& c, float x0, float y0, float x1, float y1) {
    hud.setTexture(hud.whiteTex);
    HudVertex v[4];
    for (int i = 0; i < 4; i++) v[i] = {p[i].x, p[i].y, 0, 0, c.x, c.y, c.z, c.w};
    hudClipPoly(hud, v, 4, x0, y0, x1, y1);
}
void hudClipLine(HUD& hud, const Vec2& a, const Vec2& b, float thickness, const Vec4& c, float x0, float y0, float x1, float y1) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    const float nx = -dy / len * thickness * 0.5f, ny = dx / len * thickness * 0.5f;
    const Vec2 p[4] = {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
    hudClipQuad(hud, p, c, x0, y0, x1, y1);
}

// ---------------------------------------------------------------------------------------------------- enemy visibility
// An enemy appears on the compass / minimap only after an unsuppressed shot, while a UAV or drone spots it, or when pinged.
void Game::hudNoteShot(int key, bool player, const Vec3& pos) {
    for (auto& b : hfx.blips)
        if (b.key == key && b.player == player) { b.pos = pos; b.t = BLIP_LIFE; return; }
    if (hfx.blips.size() < 48) hfx.blips.push_back({key, player, pos, BLIP_LIFE});
}
void Game::hudUpdateBlips(float dt) {
    for (auto& b : hfx.blips) b.t -= dt;
    hfx.blips.erase(std::remove_if(hfx.blips.begin(), hfx.blips.end(), [](const HfxBlip& b) { return b.t <= 0; }), hfx.blips.end());
    for (const auto& e : enemies) {       // AI and offline bots; remote operators report from drawNetPlayers
        if (!e.alive || e.coopBotId || e.muzzleFlash <= 0.0f) continue;
        if (e.pvpBotId) {
            const auto found = pvpBotWeapons.find(e.pvpBotId);
            if (found != pvpBotWeapons.end()) {
                const auto& w = found->second;
                if (w.armoryConfigured ? armory::resolve(w.configuration).suppressed : w.suppressor) continue;
            }
            hudNoteShot(e.pvpBotId, true, e.pos);
        } else hudNoteShot(e.netId, false, e.pos);
    }
}
bool Game::hudBlipHostile(const HfxBlip& b) const {
    if (!b.player) return true;
    if (b.key == pvpLocalId() || hudRadarHides(b.key)) return false;
    if (pvpm.active) {
        const auto* me = pvpm.find(pvpLocalId());
        const auto* other = pvpm.find(b.key);
        return me && other && other->alive && !pvpm.sameSide(*me, *other);
    }
    return net.active() && !net.coop();
}
bool Game::hudRadarHides(int playerId) const {
    if (!pvpm.active) return false;
    const auto* me = pvpm.find(pvpLocalId());
    if (me && pvpm.teamMode() && pvpm.ms.teamJammed(pvpm, me->team)) return true;
    const auto* s = pvpm.ms.find(playerId);
    return s && perkIn(s->perks, PERK_GHOST);
}
bool Game::hudUavRevealsEnemies() const {
    if (!pvpm.active || !pvpm.teamMode()) return false;
    const auto* me = pvpm.find(pvpLocalId());
    return me && pvpm.ms.teamSeesEnemies(pvpm, me->team);
}
std::vector<Vec3> Game::hudSpottedEnemies() {
    std::vector<Vec3> out;
    const bool uav = hudUavRevealsEnemies(), drone = pvpm.active && pvpDroneScanning();
    const auto* me = pvpm.find(pvpLocalId());
    if (!me || (!uav && !drone)) return out;
    for (const auto& c : pvpRadarContacts(pvpm, net.players(), me->id, me->team, net.active(), net.ffa()))
        if (!c.friendly && !hudRadarHides(c.id) && (uav || pvpDroneCanReveal(c.id))) out.push_back(c.pos);
    return out;
}

// ---------------------------------------------------------------------------------------------------- data
// A class carries lethal / tactical / field upgrade; runs without one keep the mode's gadget pool.
std::vector<HudEquip> Game::hudEquipment() const {
    std::vector<HudEquip> out;
    const bool split = !openKit() && loadoutPolicyNow().splitEquipment && gadgetPoolSize() > 3;
    static const int actions[3] = {ACT_GRENADE, ACT_GRENADE_TYPE, ACT_FIELD_UPGRADE};
    for (int slot = 0; slot < (split ? 3 : gadgetSlots()); slot++) {
        const int type = split ? equipmentType(slot) : gadgetSlot(slot);
        if (huntOn() && (hunt.hunter(pvpLocalId()) || grenadeCount(type) <= 0)) continue;
        if (lootRunOn() && type == GT_DRONE) continue;   // no drones in Loot Run
        HudEquip e;
        e.type = type;
        e.count = grenadeCount(type);
        e.selected = type == grenadeType;
        e.fieldUpgrade = split ? slot == 2 : armory::isFieldUpgrade(type);
        e.broken = type == GT_GUNSHIP && gunshipBroken(gunshipLocalId());
        e.charge = split && slot == 2 ? fieldCharge() : e.count > 0 && !e.broken ? 1.0f : 0.0f;
        if (split) e.key = g_set.key[actions[slot]];
        e.label = type == GT_DRONE && evoDogsOn() ? "TRACKER DOG" : type == GT_AIR ? "SUPPORT" : type == GT_GUNSHIP ? "C130" : grenadeName(type);
        out.push_back(e);
    }
    return out;
}
std::vector<HudStreak> Game::hudStreaks() const {
    static const UiIcon icons[STK_COUNT] = {ICON_UAV, ICON_UAV, ICON_CARE_PACKAGE, ICON_SENTRY, ICON_AIRSTRIKE, ICON_GUNSHIP, ICON_COUNTER_UAV};
    std::vector<HudStreak> out;
    if (huntOn() || rocketArenaOn() || christmasOn() || lootRunOn() || openKit()) return out;   // no streaks in Loot Run (zone camping)
    const std::vector<int> ready = streakReady();
    for (int id : streakChoices()) {
        HudStreak s;
        s.icon = icons[clampInt(id, 0, STK_COUNT - 1)];
        s.name = STREAK_NAMES[clampInt(id, 0, STK_COUNT - 1)];
        streakProgress(id, s.have, s.need);
        s.ready = std::find(ready.begin(), ready.end(), id) != ready.end();
        s.next = !ready.empty() && ready.front() == id;
        out.push_back(s);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------- score / timer bar
void Game::hudDrawScoreBar() {
    // Hunt, Infection, Christmas, Blackwater, Train and Knockout show their score through ModeHud / their own panel.
    if (huntOn() || infectionOn() || christmasOn() || gameMode == MODE_EXTRACTION || wpnMenuOpen) return;
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& S = HL[HE_SCORE];
    const float u = HL.ui;
    auto C = [&](const Font& f, float x, float y, float scale, const Vec4& c, const std::string& t, float maxW) {
        hud.centered(f, x, y, hudFit(scale * u, f.measure(t, scale * u), maxW), c, t);
    };
    if (pvpm.active) {
        if (trainOn() || knockoutOn()) return;     // these modes draw their own strip
        const PvpPlayer* local = pvpm.find(pvpLocalId());
        const int limit = pvpEvolutionOn() ? pvpm.evolutionStageCount() : pvpm.rules ? pvpm.rules->scoreLimit[pvpm.mode] : 0;
        int own = 0, other = 0;
        Vec4 ownC = uitheme::AMBER, otherC = uitheme::DIM;
        std::string ownName = "YOU", otherName = "BEST";
        if (pvpm.teamMode() && !(derbyOn() && race.derbyFfa)) {   // derby FFA scores per driver, not per team
            const int team = local ? clampInt(local->team, 0, 1) : 0;
            own = pvpm.teamScore[team]; other = pvpm.teamScore[1 - team];
            ownC = pvpTeamColor(team); otherC = pvpTeamColor(1 - team);
            ownName = pvpTeamName(team, pvpm.mode); otherName = pvpTeamName(1 - team, pvpm.mode);
        } else {
            own = local ? local->score : 0;
            for (const auto& p : pvpm.pl)
                if (p.present && p.id != pvpLocalId()) other = std::max(other, p.score);
        }
        hud.rect(S.x, S.y, S.w, S.h, W_PANEL);
        const float side = S.w * 0.31f;
        for (int i = 0; i < 2; i++) {
            const float x = i ? S.r() - side : S.x;
            const Vec4 c = i ? otherC : ownC;
            const int v = i ? other : own;
            C(fontSmall, x + side * 0.5f, S.y + 1 * u, 0.28f, c, i ? otherName : ownName, side - 4 * u);
            C(fontBig, x + side * 0.5f, S.y + 11 * u, 0.30f, uitheme::INK, std::to_string(v), side - 4 * u);
            hud.rect(x, S.b() - 3 * u, side, 3 * u, alpha(c, 0.22f));
            if (limit > 0) hud.rect(x, S.b() - 3 * u, side * clampf((float)v / limit, 0, 1), 3 * u, c);
        }
        const bool timed = pvpm.rules && pvpm.rules->timeLimit[pvpm.mode] > 0;
        const Vec4 timeC = pvpm.timeLeft > 0 && pvpm.timeLeft <= 30 ? uitheme::RED : uitheme::INK;
        C(fontSmall, S.cx(), S.y + 4 * u, 0.52f, timeC, timed ? clockText(pvpm.timeLeft) : std::string("--:--"), S.w - 2 * side);
        C(fontSmall, S.cx(), S.y + 24 * u, 0.26f, uitheme::DIM,
          pvpm.mode == PVP_CASTEL ? std::string("TAKE THE FLAG") : limit > 0 ? "TO " + std::to_string(limit) : std::string(), S.w - 2 * side);
        return;
    }
    hud.rect(S.x, S.y, S.w, S.h, W_PANEL);
    hud.text(fontSmall, S.x + 8 * u, S.y + 2 * u, 0.30f * u, uitheme::DIM, "SCORE");
    hud.text(fontBig, S.x + 8 * u, S.y + 12 * u, 0.30f * u, uitheme::INK, std::to_string(score));
    const std::string time = clockText(gameTime - hfx.runT0), tally = std::to_string(kills) + " KILLS";
    hud.text(fontSmall, S.r() - 8 * u - fontSmall.measure(time, 0.50f * u), S.y + 3 * u, 0.50f * u, uitheme::INK, time);
    hud.text(fontSmall, S.r() - 8 * u - fontSmall.measure(tally, 0.30f * u), S.y + 24 * u, 0.30f * u, uitheme::DIM, tally);
}

// ---------------------------------------------------------------------------------------------------- health / armor / sprint charge
void Game::hudDrawVitals() {
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& V = HL[HE_VITALS];
    const float u = HL.ui;
    const float hr = clampf(player.health / (pvpOn() ? pvpMaxHealth(pvpLocalId()) : 100.0f), 0.0f, 1.0f);
    const Vec4 hc = hr > 0.6f ? uitheme::INK : hr > 0.3f ? uitheme::AMBER : uitheme::RED;
    hud.rect(V.x, V.y, V.w, V.h, W_PANEL);
    const float bx = V.x + 98 * u, bw = V.w - 108 * u;
    auto plates = [&](float y, float h, float fraction, int count, const Vec4& c) {
        const float gap = 2 * u, cell = (bw - gap * (count - 1)) / count;
        for (int i = 0; i < count; i++) {
            const float x = bx + i * (cell + gap), fill = clampf(fraction * count - i, 0.0f, 1.0f);
            hud.rect(x, y, cell, h, Vec4(0, 0, 0, 0.55f));
            if (fill > 0) hud.rect(x, y, cell * fill, h, c);
        }
    };
    uiIcon(hud, ICON_HEALTH, V.x + 16 * u, V.y + 22 * u, 20 * u, hc);
    const std::string hp = std::to_string((int)std::ceil(std::max(0.0f, player.health)));
    hud.text(fontBig, V.x + 32 * u, V.y + 8 * u, hudFit(0.42f * u, fontBig.measure(hp, 0.42f * u), bx - V.x - 36 * u), hc, hp);
    plates(V.y + 12 * u, 14 * u, hr, 4, hc);
    if (player.armor > 0.5f) {
        const float cap = pvpOn() ? std::max(1.f, pvpMaxArmor(pvpLocalId())) : ARMOR_MAX;
        const Vec4 blue(0.45f, 0.70f, 1.0f, 1);
        uiIcon(hud, ICON_ARMOR, V.x + 16 * u, V.y + 47 * u, 16 * u, blue);
        hud.text(fontSmall, V.x + 32 * u, V.y + 38 * u, 0.50f * u, blue, std::to_string((int)std::ceil(player.armor)));
        plates(V.y + 33 * u, 9 * u, player.armor / cap, clampInt((int)std::ceil(cap / MEDAL_ARMOR_PLATE), 2, 6), blue);
    }
    // charge bars only when relevant: tactical sprint first, otherwise stamina while it is not full
    const bool tac = player.motion.tacActive || player.motion.tacCharge < 0.999f;
    const float charge = clampf(tac ? player.motion.tacCharge : player.stamina, 0.0f, 1.0f);
    if (tac || player.stamina < 0.999f) {
        const Vec4 c = tac ? (player.motion.tacActive ? uitheme::AMBER : uitheme::DIM)
                     : dropkickExhausted ? Vec4(0.92f, 0.38f, 0.30f, 0.95f)   // exhausted: next kick needs 60%
                     : Vec4(0.55f, 0.72f, 0.88f, 0.9f);
        uiIcon(hud, ICON_STAMINA, bx - 10 * u, V.y + 52 * u, 13 * u, c);
        hud.rect(bx, V.y + 50 * u, bw, 4 * u, Vec4(0, 0, 0, 0.5f));
        hud.rect(bx, V.y + 50 * u, bw * charge, 4 * u, c);
        if (!tac)   // dropkick threshold tick: 50% normally, 60% while exhausted
            hud.rect(bx + bw * dropkick::staminaRequired(dropkickExhausted), V.y + 49 * u, 1.5f * u, 6 * u, Vec4(1, 1, 1, 0.85f));
    }
}

// ---------------------------------------------------------------------------------------------------- equipment
void Game::hudDrawEquipment() {
    static const UiIcon icons[] = {ICON_FRAG, ICON_FLASH, ICON_SMOKE, ICON_DRONE, ICON_AIRSTRIKE, ICON_GUNSHIP, ICON_ANTIAIR, ICON_SENTRY, ICON_DSHK, ICON_DECOY, ICON_SHOCK, ICON_EMP, ICON_STIM, ICON_AMMO_CRATE, ICON_SHOCK, ICON_EMP};   // Phase 4 gadgets reuse shock/emp glyphs until dedicated art lands
    static_assert(sizeof icons / sizeof icons[0] == GT_COUNT && ICON_MEDAL_MULTIKILL == 30, "one icon per gadget; HfxBanner default icon");
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& G = HL[HE_GRENADE];
    const float u = HL.ui;
    const std::vector<HudEquip> slots = hudEquipment();
    const int count = (int)slots.size();
    if (count == 0) {
        if (huntOn() && !hunt.hunter(pvpLocalId())) hud.text(fontSmall, G.x + 8 * u, G.y + 18 * u, .34f * u, uitheme::DIM, "UTILITY DEPLETED");
        return;
    }
    std::string keys = "[" + keyName(g_set.key[ACT_GRENADE]) + "] USE   [" + keyName(g_set.key[ACT_GRENADE_TYPE]) + "] SWITCH";
    if (slots[0].key) {
        keys.clear();
        for (const auto& e : slots) keys += (keys.empty() ? "[" : "   [") + keyName(e.key) + (e.fieldUpgrade ? "] FIELD" : &e == &slots[0] ? "] LETHAL" : "] TACTICAL");
    }
    const float keysScale = hudFit(0.32f * u, fontSmall.measure(keys, 0.32f * u), G.w);
    hud.text(fontSmall, G.r() - fontSmall.measure(keys, keysScale), G.y, keysScale, uitheme::DIM, keys);
    const float cell = (G.w - (count - 1) * 6 * u) / count, y = G.y + 15 * u, h = G.h - 15 * u;
    for (int i = 0; i < count; i++) {
        const HudEquip& e = slots[i];
        const float x = G.x + i * (cell + 6 * u);
        hud.rect(x, y, cell, h, e.selected ? Vec4(0.12f, 0.15f, 0.11f, 0.84f) : W_PANEL);
        if (e.selected) hud.outline(x, y, cell, h, 2 * u, uitheme::AMBER);
        const Vec4 c = e.broken ? uitheme::RED : e.count <= 0 ? alpha(uitheme::DIM, 0.45f) : e.selected ? uitheme::INK : uitheme::DIM;
        const float icon = std::min(24 * u, cell * 0.4f), ix = x + icon * 0.5f + 6 * u, iy = y + h * 0.5f;
        uiIcon(hud, icons[clampInt(e.type, 0, GT_COUNT - 1)], ix, iy, icon, c);
        if (e.fieldUpgrade && count <= 4) {
            hud.ring(ix, iy, h * 0.48f, 2 * u, Vec4(0, 0, 0, 0.5f));
            if (e.charge > 0) hud.arc(ix, iy, h * 0.48f, 2 * u, 0, 2 * PI * clampf(e.charge, 0, 1), uitheme::GREEN);
        }
        const float tx = x + icon + 12 * u, room = std::max(8 * u, x + cell - tx - 3 * u);
        hud.text(fontSmall, tx, y + 3 * u, hudFit(0.30f * u, fontSmall.measure(e.label, 0.30f * u), room), c, e.label);
        const std::string amount = e.broken ? std::string("BROKEN") : e.fieldUpgrade && e.count <= 0 && e.charge < 1 ? std::to_string((int)(e.charge * 100)) + "%" : "x" + std::to_string(e.count);
        hud.text(fontSmall, tx, y + 18 * u, hudFit(0.50f * u, fontSmall.measure(amount, 0.50f * u), room),
                 e.broken || e.count <= 0 ? uitheme::RED : e.selected ? uitheme::AMBER : uitheme::DIM, amount);
    }
}

// ---------------------------------------------------------------------------------------------------- scorestreaks
void Game::hudDrawStreaks() {
    const std::vector<HudStreak> list = hudStreaks();
    if (list.empty() || wpnMenuOpen || !hudStreakListOn()) return;
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& R = HL[HE_STREAKS];
    const float u = HL.ui, row = R.h / 3;
    for (int i = 0; i < (int)list.size() && i < 3; i++) {
        const HudStreak& s = list[i];
        const float y = R.b() - (i + 1) * row, cx = R.r() - 20 * u, cy = y + row * 0.5f;
        const Vec4 c = s.ready ? uitheme::AMBER : uitheme::DIM;
        hud.rect(R.x, y + 2 * u, R.w, row - 4 * u, s.ready ? Vec4(0.20f, 0.14f, 0.03f, 0.72f) : W_PANEL);
        hud.ring(cx, cy, 16 * u, 2.5f * u, Vec4(0, 0, 0, 0.55f));
        hud.arc(cx, cy, 16 * u, 2.5f * u, 0, 2 * PI * (s.ready || s.need <= 0 ? 1.0f : clampf((float)s.have / s.need, 0, 1)), c);
        uiIcon(hud, (UiIcon)s.icon, cx, cy, 20 * u, s.ready ? uitheme::INK : uitheme::DIM);
        const std::string state = s.ready ? (s.next ? "[" + keyName(g_set.key[ACT_STREAK]) + "] READY" : std::string("READY")) : std::to_string(s.have) + " / " + std::to_string(s.need);
        const float right = R.r() - 42 * u, room = right - R.x - 4 * u;
        const float ns = hudFit(0.32f * u, fontSmall.measure(s.name, 0.32f * u), room), ss = hudFit(0.34f * u, fontSmall.measure(state, 0.34f * u), room);
        hud.text(fontSmall, right - fontSmall.measure(s.name, ns), y + 5 * u, ns, s.ready ? uitheme::INK : uitheme::DIM, s.name);
        hud.text(fontSmall, right - fontSmall.measure(state, ss), y + 20 * u, ss, c, state);
    }
}

// ---------------------------------------------------------------------------------------------------- medals + XP popups
// One stack for PvE and PvP in the lower centre: medal cards (newest first) above the +XP / score lines.
void Game::hudDrawMedals() {
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& Z = HL[HE_MEDALS];
    const float u = HL.ui, cx = Z.cx();
    float y = state == ST_DEAD ? std::max(Z.y, height * 0.80f) : Z.y;
    auto card = [&](const std::string& name, const Vec4& color, int icon, int points, float a, float grow) {
        const std::string value = points > 0 ? "+" + std::to_string(points) : std::string();
        const float scale = hudFit(0.50f * u, fontSmall.measure(name, 0.50f * u), Z.w - 96 * u);
        const float w = std::min(Z.w, fontSmall.measure(name, scale) + (value.empty() ? 52 : 100) * u);
        const float x = cx - w * 0.5f;
        hud.rect(x, y, w, 34 * u, alpha(uitheme::PANEL, 0.82f * a));
        hud.rect(x, y + 32 * u, w, 2 * u, alpha(color, a));
        uiIcon(hud, (UiIcon)icon, x + 20 * u, y + 17 * u, (24 + 8 * grow) * u, alpha(color, a), u);
        hud.text(fontSmall, x + 38 * u, y + 7 * u, scale, alpha(color, a), name);
        if (!value.empty()) hud.text(fontSmall, x + w - 8 * u - fontSmall.measure(value, 0.40f * u), y + 9 * u, 0.40f * u, alpha(uitheme::INK, a), value);
        y += 38 * u;
    };
    int cards = 0;
    if (pvpm.active && !pvpm.over && state != ST_PAUSE && !hfx.pvpMedals.cards.empty()) {
        const auto& m = hfx.pvpMedals.cards.front();
        const float age = hfx.pvpMedals.age;
        const int icon = m.kind == PVP_REVENGE ? ICON_MEDAL_REVENGE : ICON_MEDAL_ASSIST;
        card(pvpMedalName(m.kind), uitheme::AMBER, icon, m.points,
             pvpFeedbackEase(age / .12f) * pvpFeedbackEase((1.8f - age) / .3f), 1 - pvpFeedbackEase(age / .22f));
        cards++;
    }
    for (const auto& b : hfx.banners) {
        if (cards >= 2) break;
        const float age = b.maxT - b.t;
        card(b.text, b.col, b.icon, b.points, clampf(b.t / 0.5f, 0, 1) * clampf(age / 0.10f, 0, 1), clampf(1 - age / 0.20f, 0, 1));
        cards++;
    }
    for (size_t i = 0; i < hfx.pops.size() && i < 3; i++) {
        const HfxPop& p = hfx.pops[i];
        const float a = clampf(p.t / 0.5f, 0, 1), pop = clampf(1 - (p.maxT - p.t) * 6, 0, 1);
        const float scale = hudFit(0.44f * u * (1 + 0.3f * pop), fontSmall.measure(p.text, 0.44f * u * (1 + 0.3f * pop)), Z.w);
        hud.centered(fontSmall, cx, y, scale, alpha(p.col, a), p.text);
        y += 17 * u * g_hudTextScale;
    }
}

// ---------------------------------------------------------------------------------------------------- death: killed-by card, killcam banner
void Game::hudDrawKilledBy() {
    if (state != ST_DEAD || huntOn() || infectionOn() || christmasOn()) return;
    const HfxKillEntry* k = nullptr;
    for (const auto& e : hfx.killFeed)
        if (e.victimYou) { k = &e; break; }
    if (!k) return;
    const float u = hudUi((float)width, (float)height), cx = width * 0.5f;
    const float w = 340 * u, h = 52 * u, x = cx - w * 0.5f, y = std::max(height * 0.71f, height * 0.64f + 86 * u);   // below the PvP respawn card
    hud.rect(x, y, w, h, alpha(uitheme::PANEL, 0.90f));
    hud.rect(x, y, 3 * u, h, uitheme::RED);
    uiIcon(hud, k->head ? ICON_MEDAL_HEADSHOT : ICON_SKULL, x + 26 * u, y + h * 0.5f, 28 * u, uitheme::RED);
    std::string detail = k->weapon;
    for (const auto& p : pvpm.pl)
        if (pvpm.active && p.name == k->killer && p.alive && p.health > 0) {
            detail += (detail.empty() ? "" : "   ") + std::to_string((int)std::ceil(p.health)) + " HP   " + std::to_string((int)length(p.pos - player.pos)) + " M";
            break;
        }
    hud.text(fontSmall, x + 50 * u, y + 4 * u, 0.28f * u, uitheme::DIM, "KILLED BY");
    hud.text(fontSmall, x + 50 * u, y + 15 * u, hudFit(0.50f * u, fontSmall.measure(k->killer, 0.50f * u), w - 60 * u),
             k->kTeam >= 0 ? pvpTeamColor(k->kTeam) : uitheme::INK, k->killer);
    hud.text(fontSmall, x + 50 * u, y + 35 * u, hudFit(0.30f * u, fontSmall.measure(detail, 0.30f * u), w - 60 * u), uitheme::DIM, detail);
}
void Game::hudDrawKillcam() {
    if (!pvpm.active || state != ST_DEAD || !prt.camOn || !prt.kc.active) return;
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& B = HL[HE_BANNER];
    const float u = HL.ui;
    hud.rect(B.x, B.y, B.w, B.h, alpha(uitheme::PANEL, 0.86f));
    hud.rect(B.x, B.y, B.w, 3 * u, uitheme::RED);
    hud.centered(fontBig, B.cx(), B.y + 6 * u, 0.42f * u, uitheme::RED, "KILLCAM");
    hud.centered(fontSmall, B.cx(), B.y + 40 * u, hudFit(0.44f * u, fontSmall.measure(prt.kcKillerName, 0.44f * u), B.w - 20 * u), uitheme::INK, prt.kcKillerName);
    const std::string skip = "SKIP";
    const float kh = 20 * u;
    const float kw = padAvailable() ? uiPadWidth(fontSmall, PAD_A, kh) : uiKeycapWidth(fontSmall, "SPACE", kh);
    const float x = B.cx() - (kw + 6 * u + fontSmall.measure(skip, 0.40f * u)) * 0.5f, y = B.y + 60 * u;
    if (padAvailable()) uiPadGlyph(hud, fontSmall, x, y, kh, PAD_A);
    else uiKeycap(hud, fontSmall, x, y, kh, "SPACE");
    hud.text(fontSmall, x + kw + 6 * u, y + 2 * u, 0.40f * u, uitheme::DIM, skip);
    const float duration = prt.kc.duration();
    if (duration > 0) hud.rect(B.x, B.b() - 3 * u, B.w * clampf(prt.kc.t / duration, 0, 1), 3 * u, uitheme::RED);
}

// ---------------------------------------------------------------------------------------------------- compass
void Game::drawCompass() {
    if (!hudCompassOn()) return;
    const HudLayout HL = hudLayout((float)width, (float)height);
    const HudRect& CR = HL[HE_COMPASS];
    const float ui = HL.ui, cx = CR.cx(), y = CR.y, h = CR.h;
    const float perDegree = 2.7f * ui;
    hud.gradientH(CR.x, y, CR.w * 0.5f, h, alpha(uitheme::PANEL, 0.15f), alpha(uitheme::PANEL, uitheme::HUD_PANEL_ALPHA));
    hud.gradientH(cx, y, CR.w * 0.5f, h, alpha(uitheme::PANEL, uitheme::HUD_PANEL_ALPHA), alpha(uitheme::PANEL, 0.15f));
    hud.rect(cx - ui, y, 2 * ui, 5 * ui, uitheme::AMBER);

    const float heading = std::fmod(rad2deg(-player.yaw) + 720.0f, 360.0f);
    static const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const float first = std::ceil((heading - 70) / 15) * 15;
    for (float deg = first; deg <= heading + 70; deg += 15) {
        const float px = cx + (deg - heading) * perDegree;
        const int a = ((int)std::lround(deg) % 360 + 360) % 360;
        if (a % 45 == 0) hud.centered(fontSmall, px, y + 6 * ui, (a % 90 == 0 ? 0.46f : 0.34f) * ui, a == 0 ? uitheme::AMBER : uitheme::INK, names[a / 45]);
        else hud.rect(px - 0.75f * ui, y + 11 * ui, 1.5f * ui, 7 * ui, alpha(uitheme::DIM, 0.7f));
    }

    const Vec3 fwd = cameraForward(false), right = cameraRight(), cp = cameraPos();
    auto bearing = [&](const Vec3& at) { const Vec3 to = at - cp; return rad2deg(std::atan2(dot(to, right), dot(to, fwd))); };
    const uitheme::TeamPalette pal = uitheme::palette(g_set.colorblind);
    for (const auto& b : hfx.blips) {
        const float ang = bearing(b.pos);
        if (!hudBlipHostile(b) || std::fabs(ang) > 70.0f) continue;
        uiIcon(hud, ICON_PING_ENEMY, cx + ang * perDegree, y + h - 6 * ui, 11 * ui, alpha(pal.enemy, clampf(b.t, 0, 1)));
    }
    for (const Vec3& at : hudSpottedEnemies()) {
        const float ang = bearing(at);
        if (std::fabs(ang) <= 70.0f) uiIcon(hud, ICON_PING_ENEMY, cx + ang * perDegree, y + h - 6 * ui, 11 * ui, pal.enemy);
    }
    if (squadEnabled())
        for (const auto& ping : squadState.pings) {
            if (!squadFriendly(ping.owner)) continue;
            const int kind = squadPingKind(ping);
            const UiIcon icon = kind == squad::ENEMY ? ICON_PING_ENEMY : kind == squad::SUPPLY || kind == squad::AMMO ? ICON_PING_ITEM
                              : kind == squad::HELP ? ICON_PING_DANGER : ICON_PING_MOVE;
            uiIcon(hud, icon, cx + clampf(bearing(ping.pos), -70, 70) * perDegree, y + h - 6 * ui, 13 * ui,
                   kind == squad::ENEMY ? pal.enemy : pal.objective, ui);
        }
    auto objective = [&](const Vec3& at, char letter, const Vec4& c) {
        const float px = cx + clampf(bearing(at), -70, 70) * perDegree;
        hud.rect(px - 7 * ui, y + h - 4 * ui, 14 * ui, 13 * ui, alpha(uitheme::PANEL, 0.85f));
        hud.centered(fontSmall, px, y + h - 5 * ui, 0.32f * ui, c, std::string(1, letter));
    };
    if (pvpm.active && pvpm.rules) {
        const PvpPlayer* me = pvpm.find(pvpLocalId());
        auto side = [&](int owner) { return owner < 0 || !me ? pal.neutral : owner == me->team ? pal.friendly : pal.enemy; };
        const auto& points = pvpm.rules->points;
        if (pvpm.mode == PVP_DOM)
            for (size_t i = 0; i < points.size(); i++) objective(points[i].pos, points[i].name, side(i < pvpm.pts.size() ? pvpm.pts[i].owner : -1));
        if (pvpm.mode == PVP_HP) {
            const std::vector<int> order = modeHillOrder(*pvpm.rules);
            if (!order.empty()) { const auto& p = points[order[pvpm.ms.hpIndex % order.size()]]; objective(p.pos, p.name, side(pvpm.ms.hpOwner)); }
        }
        if (pvpm.mode == PVP_SND) {
            const std::vector<Vec3> sites = modeBombSites(*pvpm.rules);
            for (size_t i = 0; i < sites.size(); i++) objective(sites[i], char('A' + i), pal.objective);
        }
        if (pvpm.mode == PVP_LOOT && !points.empty()) {
            // Loot Run compass: gold L per loot piece, green X extraction,
            // red C for revealed carriers - same intel bots path with.
            for (const auto& item : pvpm.nm.loot) objective(item.pos, 'L', Vec4(1, .8f, .3f, 1));
            objective(points[pvpm.nm.extractPoint % (int)points.size()].pos, 'X', Vec4(.4f, 1, .55f, 1));
            for (const auto& q : pvpm.pl)
                if (q.present && q.alive && q.id != pvpLocalId() &&
                    pvpm.nmCarry(q.id) > 0 && pvpm.nmRevealed(q.id))
                    objective(q.pos, 'C', Vec4(1, .45f, .3f, 1));
        }
    }
    if (gameMode == MODE_EXTRACTION && exReceived && !ex.result) {
        const float px = cx + clampf(bearing(ex.objective()), -66, 66) * perDegree;
        uiIcon(hud, ICON_EXTRACT, px, y + h - 6 * ui, 14 * ui, pal.objective, ui);
    }
}

// ---------------------------------------------------------------------------------------------------- minimap
// Square or round, player-up and player-centred by default; NORTH UP (settings) keeps the whole-map framing.
void Game::drawMinimap() {
    if (huntOn() || infectionOn() || !hudMinimapOn()) return;   // these modes supply their own tracking cues
    const HudLayout HL = hudLayout((float)width, (float)height);
    float mx = HL[HE_MINIMAP].x, my = HL[HE_MINIMAP].y, ms = HL[HE_MINIMAP].w;
    const bool pvp = pvpHudEnabled(pvpOn(), net.active(), net.coop(), gameMode == MODE_EXTRACTION);
    const bool rotate = hudMinimapRotates();
    const float frameX = mx, frameY = my, frameSize = ms, ui = HL.ui;
    const bool round = hudMinimapRound();
    if (round) {
        const float half = ms * 0.5f;
        hud.circle(mx + half, my + half, half + 3, Vec4(0.01f, 0.02f, 0.02f, 0.62f));
        hud.circle(mx + half, my + half, half, Vec4(0.12f, 0.16f, 0.13f, 0.42f));
    } else {
        hud.rect(mx - 3, my - 3, ms + 6, ms + 6, Vec4(0.01f, 0.02f, 0.02f, 0.62f));
        hud.rect(mx, my, ms, ms, Vec4(0.12f, 0.16f, 0.13f, 0.42f));
    }
    if (pvp && !rotate) { mx += 17 * ui; my += 17 * ui; ms -= 34 * ui; }

    // The campaign is almost 400 m long, so Extraction always shows a local window.
    const bool local = gameMode == MODE_EXTRACTION;
    const float full = std::max(bounds.width(), bounds.depth());
    // a round north-up map has to hold the whole diagonal
    const float whole = round ? std::sqrt(bounds.width() * bounds.width() + bounds.depth() * bounds.depth()) : full;
    const float mapSpan = local ? 84.f : rotate ? std::max(20.f, std::min(full, 70.f)) : whole;
    const float padX = local || rotate ? 0 : (mapSpan - bounds.width()) / mapSpan * ms * 0.5f;
    const float padZ = local || rotate ? 0 : (mapSpan - bounds.depth()) / mapSpan * ms * 0.5f;
    const float originX = local || rotate ? player.pos.x - mapSpan * .5f : bounds.minX;
    const float originZ = local || rotate ? player.pos.z - mapSpan * .5f : bounds.minZ;
    PvpMapTransform view{mx, my, ms, mapSpan, originX, originZ, padX, padZ};
    view.round = round;
    if (round) hudClipCircle(mx + ms * 0.5f, my + ms * 0.5f, ms * 0.5f);
    if (rotate) {
        view.rotate = true;
        view.focusX = player.pos.x; view.focusZ = player.pos.z;
        view.c = std::cos(player.yaw); view.s = std::sin(player.yaw);
    }
    auto M = [&](float wx, float wz) { return view.project(Vec3(wx, 0, wz), false); };
    auto edge = [&](Vec2 p, float margin) { return view.clampInside(p, margin); };
    auto inside = [&](Vec2 p) { const Vec2 q = edge(p, 4); return std::fabs(q.x - p.x) < .01f && std::fabs(q.y - p.y) < .01f; };
    // world axis-aligned rectangle -> clipped (possibly rotated) quad
    auto area = [&](float x0, float z0, float x1, float z1, const Vec4& c) {
        const Vec2 p[4] = {M(x0, z0), M(x1, z0), M(x1, z1), M(x0, z1)};
        hudClipQuad(hud, p, c, mx, my, mx + ms, my + ms);
    };

    if (dust2Active() && dust2Radar().id) {
        // The imported radar samples source bounds. Runtime movement bounds include an extra metre.
        const MapBounds& b = mapDef(mapIndex).bounds;
        const Vec2 p[4] = {M(b.minX, b.minZ), M(b.maxX, b.minZ), M(b.maxX, b.maxZ), M(b.minX, b.maxZ)};
        const HudVertex v[4] = {{p[0].x, p[0].y, 0, 0, 1, 1, 1, .65f}, {p[1].x, p[1].y, 1, 0, 1, 1, 1, .65f},
                                {p[2].x, p[2].y, 1, 1, 1, 1, 1, .65f}, {p[3].x, p[3].y, 0, 1, 1, 1, 1, .65f}};
        hud.setTextureRGBA(dust2Radar().id);
        hudClipPoly(hud, v, 4, mx, my, mx + ms, my + ms);
        hud.flush(); hud.setTexture(0);
    }
    const float reach = mapSpan * 0.75f;
    for (auto& b : colliders) {
        const Vec3 s = b.size();
        if (s.x * s.z < 1.2f || s.y < 1.2f) continue;
        if (rotate && (b.mx.x < player.pos.x - reach || b.mn.x > player.pos.x + reach || b.mx.z < player.pos.z - reach || b.mn.z > player.pos.z + reach)) continue;
        float alphaK = .28f;
        if (pvp) alphaK = b.mn.y > player.pos.y + 2.4f ? .10f : b.mx.y < player.pos.y - .5f ? .13f : .38f;
        const float minSize = 1.5f / ms * mapSpan;
        area(b.mn.x, b.mn.z, std::max(b.mx.x, b.mn.x + minSize), std::max(b.mx.z, b.mn.z + minSize), Vec4(0.55f, 0.62f, 0.52f, alphaK));
    }

    Vec2 pc = M(player.pos.x, player.pos.z);
    const Vec2 f = view.dir(Vec2(-std::sin(player.yaw), -std::cos(player.yaw))), r(-f.y, f.x);
    auto localArrow = [&]() {
        const float s = pvp ? ui : 1.f;
        if (pvp) {
            pc = edge(pc, 10 * ui);
            for (int side : {-1, 1}) {
                const Vec2 t = edge(Vec2(pc.x + (f.x * 19 + r.x * side * 9) * ui, pc.y + (f.y * 19 + r.y * side * 9) * ui), ui);
                hud.line(pc.x, pc.y, t.x, t.y, 1 * ui, {.8f, .9f, .95f, .22f});
            }
            hud.rect(pc.x - 5 * ui, pc.y - 5 * ui, 10 * ui, 10 * ui, {.01f, .02f, .03f, .9f});
        }
        const Vec2 tip(pc.x + f.x * 8 * s, pc.y + f.y * 8 * s);
        const Vec2 a(pc.x - f.x * 5 * s + r.x * 4.5f * s, pc.y - f.y * 5 * s + r.y * 4.5f * s);
        const Vec2 b(pc.x - f.x * 5 * s - r.x * 4.5f * s, pc.y - f.y * 5 * s - r.y * 4.5f * s);
        hud.line(tip.x, tip.y, a.x, a.y, 2 * s, {1, 1, 1, .95f});
        hud.line(tip.x, tip.y, b.x, b.y, 2 * s, {1, 1, 1, .95f});
        hud.line(a.x, a.y, b.x, b.y, 2 * s, {1, 1, 1, .95f});
    };
    if (!pvp) localArrow();

    if (!pvp) for (const auto& e : enemies) {     // friendly companions are always shown
        if (!e.alive || !e.coopBotId) continue;
        const Vec2 p = edge(M(e.pos.x, e.pos.z), 4 * ui);
        hud.rect(p.x - 2.5f, p.y - 2.5f, 5, 5, Vec4(.45f, 1, .65f, .95f));
    }

    if (gameMode == MODE_ZOMBIE && zombieEvent > 0 && zombieEvent < 3 && zombieEventWave == wave && zombieEventTime > 0 && zombieEventProgress < 1) {
        const Vec2 p = edge(M(zombieEventPos.x, zombieEventPos.z), 6 * ui); const Vec4 guide(.4f, .95f, 1, 1); const float rad = 5 * ui;
        hud.line(p.x - rad, p.y, p.x, p.y - rad, 1.5f * ui, guide); hud.line(p.x, p.y - rad, p.x + rad, p.y, 1.5f * ui, guide);
        hud.line(p.x + rad, p.y, p.x, p.y + rad, 1.5f * ui, guide); hud.line(p.x, p.y + rad, p.x - rad, p.y, 1.5f * ui, guide);
    }
    if (gameMode == MODE_ZOMBIE && waveSupport.placed) {
        const Vec2 p = edge(M(waveSupport.station.x, waveSupport.station.z), 6 * ui); const Vec4 support(.4f, 1, .7f, 1);
        hud.line(p.x - 5 * ui, p.y, p.x + 5 * ui, p.y, 2 * ui, support); hud.line(p.x, p.y - 5 * ui, p.x, p.y + 5 * ui, 2 * ui, support);
    }

    if (gameMode == MODE_EXTRACTION && !ex.result) for (int id = 1; id < 32; id++) {
        const auto& s = exLife.slots[id]; if (!s.present || s.status >= XL_ELIMINATED) continue;
        const Vec2 p = edge(M(s.pos.x, s.pos.z), 7); const Vec4 c = s.status == XL_DOWN ? Vec4(1, .24f, .12f, 1) : Vec4(.3f, .85f, .7f, 1);
        hud.rect(p.x - 3, p.y - 3, 6, 6, c);
        if (s.status == XL_DOWN) { hud.rect(p.x - 6, p.y - 1, 12, 2, c); hud.rect(p.x - 1, p.y - 6, 2, 12, c); }
    }
    if (local && exReceived && !ex.result) {
        const Vec3 dest = ex.objective();
        const Vec2 p = edge(M(dest.x, dest.z), 7);
        const Vec4 guide(.45f, 1, .82f, 1); const float rad = 5 * ui;
        hud.line(p.x - rad, p.y, p.x, p.y - rad, 1.6f, guide); hud.line(p.x, p.y - rad, p.x + rad, p.y, 1.6f, guide);
        hud.line(p.x + rad, p.y, p.x, p.y + rad, 1.6f, guide); hud.line(p.x, p.y + rad, p.x - rad, p.y, 1.6f, guide);
    }
    for (const auto& strike : air.strikes) if (strike.age < AIR_WARNING + AIR_BARRAGE) {
        const Vec4 danger = strike.gunship ? Vec4(1, .20f, .10f, .95f) : Vec4(.85f, .3f, 1, .9f);
        for (int i = 0; i < 32; i++) {
            const float a = 2 * PI * i / 32, b = 2 * PI * (i + 1) / 32;
            const Vec2 p = M(strike.pos.x + std::cos(a) * AIR_RADIUS, strike.pos.z + std::sin(a) * AIR_RADIUS);
            const Vec2 q = M(strike.pos.x + std::cos(b) * AIR_RADIUS, strike.pos.z + std::sin(b) * AIR_RADIUS);
            if (inside(p) && inside(q)) hud.line(p.x, p.y, q.x, q.y, 1.6f * ui, danger);
        }
        if (strike.gunship) {
            const Vec2 p = M(strike.pos.x, strike.pos.z);
            if (inside(p)) {
                hud.line(p.x - 3 * ui, p.y - 3 * ui, p.x + 3 * ui, p.y + 3 * ui, 1.5f * ui, danger);
                hud.line(p.x - 3 * ui, p.y + 3 * ui, p.x + 3 * ui, p.y - 3 * ui, 1.5f * ui, danger);
                if (p.x > mx + 18 * ui && p.x < mx + ms - 18 * ui && p.y < my + ms - 16 * ui) hud.centered(fontSmall, p.x, p.y + 5 * ui, .22f * ui, danger, "C130");
            }
        }
    }
    squadMinimap(view);
    if (juggernautOn()) if (const auto* owner = pvpm.find(pvpm.juggernautId)) if (owner->alive && owner->id != pvpLocalId()) {
        Vec3 at = owner->pos; if (const auto* peer = net.findById(owner->id)) if (peer->motion.accepted > 0) at = {peer->rx, peer->ry, peer->rz};
        const Vec2 mark = edge(M(at.x, at.z), 8 * ui);
        const float radius = (6 + std::sin(gameTime * 5)) * ui; const Vec4 gold(1, .66f, .18f, 1);
        hud.rect(mark.x - 4 * ui, mark.y - 4 * ui, 8 * ui, 8 * ui, gold);
        for (int i = 0; i < 4; ++i) { const float a = PI * .5f * i, b = a + PI * .5f; hud.line(mark.x + std::cos(a) * radius, mark.y + std::sin(a) * radius, mark.x + std::cos(b) * radius, mark.y + std::sin(b) * radius, 1.6f * ui, gold); }
    }
    if (!local) modesMinimap(mx, my, ms, mapSpan, padX, padZ, &view);
    // New-mode objective markers (Loot / Black Box / Convoy / Evolve /
    // Skyfall): bots path to exact objective positions, so the human gets
    // the same information on the minimap. Edge-clamped like Juggernaut.
    if (pvp && pvpm.active) {
        auto diamondAt = [&](const Vec3& at, float r, const Vec4& c) {
            const Vec2 q = edge(M(at.x, at.z), 8 * ui);
            hud.line(q.x - r * ui, q.y, q.x, q.y - r * ui, 1.6f * ui, c);
            hud.line(q.x, q.y - r * ui, q.x + r * ui, q.y, 1.6f * ui, c);
            hud.line(q.x + r * ui, q.y, q.x, q.y + r * ui, 1.6f * ui, c);
            hud.line(q.x, q.y + r * ui, q.x - r * ui, q.y, 1.6f * ui, c);
            hud.rect(q.x - 1.5f * ui, q.y - 1.5f * ui, 3 * ui, 3 * ui, c);
        };
        const Vec4 goldM(1, .8f, .3f, 1), greenM(.4f, 1, .55f, 1);
        if (lootRunOn()) {
            for (const auto& item : pvpm.nm.loot) diamondAt(item.pos, 5, goldM);
            if (pvpm.rules && !pvpm.rules->points.empty()) {
                const Vec3 zone = pvpm.rules->points[
                    pvpm.nm.extractPoint % (int)pvpm.rules->points.size()].pos;
                diamondAt(zone, 8, greenM);
            }
            // Revealed carriers only (the reveal pulse is the intel rule).
            for (const auto& q : pvpm.pl)
                if (q.present && q.alive && q.id != pvpLocalId() &&
                    pvpm.nmCarry(q.id) > 0 && pvpm.nmRevealed(q.id))
                    diamondAt(q.pos, 6, Vec4(1, .45f, .3f, 1));
        } else if (blackBoxOn()) {
            diamondAt(pvpm.p6.casePos, 7, goldM);
        } else if (convoyOn()) {
            diamondAt(pvpm.p6.truckPos, 8, pvpm.p6.truckContested
                          ? Vec4(1, .45f, .3f, 1) : greenM);
            if (pvpm.rules && pvpm.p6.checkpoint < (int)pvpm.rules->points.size())
                diamondAt(pvpm.rules->points[pvpm.p6.checkpoint].pos, 6, goldM);
        } else if (evolveOn()) {
            const PvpPlayer* leader = nullptr;
            for (const auto& q : pvpm.pl)
                if (q.present && q.alive && q.id != pvpLocalId() &&
                    (!leader || q.evolutionStage > leader->evolutionStage))
                    leader = &q;
            if (leader) diamondAt(leader->pos, 7, goldM);
        } else if (skyfallOn()) {
            // Safe ring as a circle of ticks around the platform centre.
            const float r = pvpm.p5.skyRadius;
            for (int i = 0; i < 24; i++) {
                const float a = i * PI / 12.f;
                const Vec2 q = M(std::cos(a) * r, std::sin(a) * r);
                if (inside(q)) hud.rect(q.x - 1.5f * ui, q.y - 1.5f * ui,
                                        3 * ui, 3 * ui, Vec4(1, .65f, .3f, .9f));
            }
        }
    }
    // recent unsuppressed fire: a fading red dot where the shot was heard
    const Vec4 enemyColor = uitheme::palette(g_set.colorblind).enemy;
    for (const auto& b : hfx.blips) {
        if (!hudBlipHostile(b)) continue;
        const Vec2 p = M(b.pos.x, b.pos.z);
        if (!inside(p)) continue;
        hud.circle(p.x, p.y, 3.5f * ui, alpha(enemyColor, clampf(b.t, 0, 1)));
    }
    // zombies never shoot, so reveal the last few of a wave or they are tedious to find
    if (gameMode == MODE_ZOMBIE && aliveEnemies() <= 4)
        for (const auto& e : enemies) {
            if (!e.alive || e.coopBotId) continue;
            const Vec2 p = edge(M(e.pos.x, e.pos.z), 4 * ui);
            hud.circle(p.x, p.y, 3.5f * ui, enemyColor);
        }
    if (pvp) localArrow();

    const Vec2 north = view.dir(Vec2(0, -1));
    const float reachN = (frameSize * 0.5f - 9 * ui) / (round ? 1.f : std::max(0.01f, std::max(std::fabs(north.x), std::fabs(north.y))));
    hud.centered(fontSmall, frameX + frameSize * 0.5f + north.x * reachN, frameY + frameSize * 0.5f + north.y * reachN - 7 * ui, .36f * ui, uitheme::AMBER, "N");
    std::string status;
    if (pvp && pvpDroneScanning()) status = evoDogsOn() ? "DOG TRACK" : "DRONE SCAN";
    else if (hudUavRevealsEnemies()) status = "UAV " + std::to_string((int)std::ceil(pvpm.ms.uavUntil[pvpm.find(pvpLocalId())->team] - pvpm.t));
    const PvpPlayer* mine = pvpm.active && pvpm.teamMode() ? pvpm.find(pvpLocalId()) : nullptr;
    const bool jammed = mine && pvpm.ms.teamJammed(pvpm, mine->team);
    if (jammed) status = "RADAR JAMMED";
    if (!status.empty()) {
        const float room = round ? frameSize * 0.62f : frameSize - 10 * ui;
        const float scale = hudFit(.30f * ui, fontSmall.measure(status, .30f * ui), room);
        const Vec4 c = jammed ? uitheme::RED : Vec4(.55f, .92f, 1, 1);
        if (round) hud.centered(fontSmall, frameX + frameSize * 0.5f, frameY + frameSize - 30 * ui, scale, c, status);
        else hud.text(fontSmall, frameX + 5 * ui, frameY + 3 * ui, scale, c, status);
    }
    if (round) hud.ring(frameX + frameSize * 0.5f, frameY + frameSize * 0.5f, frameSize * 0.5f + ui, 2 * ui, alpha(uitheme::AMBER, 0.45f));
    else hud.outline(frameX, frameY, frameSize, frameSize, 2 * ui, alpha(uitheme::AMBER, 0.45f));
    hudClipCircle(0, 0, 0);
}
