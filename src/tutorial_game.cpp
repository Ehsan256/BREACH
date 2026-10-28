// Tutorial glue: derives TutInput facts from the Game, keeps target dummies standing, draws the prompt in the HUD prompt zone.
// Active only on the hidden map with key "tutorial" (TRAINING GROUNDS). F5 skips the current step.
#include <cmath>
#include <cstring>
#include <string>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "hud_layout.h"
#include "tutorial.h"

namespace {
Tutorial T;
int s_map = -1;
bool s_init = false;
Vec3 s_prevPos; float s_prevYaw = 0, s_prevPitch = 0; bool s_prevGround = true; float s_prevMantle = 0;
int s_prevHits = 0, s_prevWeapon = 0, s_prevGren = 0; bool s_prevReload = false; float s_prevMelee = 0, s_prevThrow = 0;
float s_respawnT = 0;

bool isTutorialMap(const Game& g) { const char* k = mapDef(g.mapIndex).key; return k && !strcmp(k, "tutorial"); }

std::string fill(const char* tmpl) {
    std::string s = tmpl, out;
    struct B { const char* tag; int act; };
    static const B tags[] = { {"{FORWARD}", ACT_FORWARD}, {"{BACK}", ACT_BACK}, {"{LEFT}", ACT_LEFT}, {"{RIGHT}", ACT_RIGHT}, {"{SPRINT}", ACT_SPRINT},
                              {"{JUMP}", ACT_JUMP}, {"{FIRE}", ACT_FIRE}, {"{AIM}", ACT_AIM}, {"{RELOAD}", ACT_RELOAD}, {"{GRENADE}", ACT_GRENADE}, {"{KNIFE}", ACT_KNIFE} };
    for (auto& b : tags) for (size_t p; (p = s.find(b.tag)) != std::string::npos; ) s.replace(p, strlen(b.tag), keyName(g_set.key[b.act]));
    return s;
}

void ensureDummies(Game& g, float dt) {
    int alive = 0;
    for (auto& e : g.enemies) if (e.alive) alive++;
    s_respawnT -= dt;
    if (alive >= 5 || s_respawnT > 0) return;
    s_respawnT = 1.5f;
    // dummies stand on a fan in front of the spawn, 10..24 m toward the middle of the range
    int idx = (int)g.enemies.size() % 5;
    Vec3 to = Vec3(0, 0, 0) - g.playerSpawn; to.y = 0;
    float len = std::sqrt(to.x * to.x + to.z * to.z); if (len < 0.1f) return;
    Vec3 f(to.x / len, 0, to.z / len), r(-f.z, 0, f.x);
    static const float dist[5] = { 10, 14, 18, 22, 26 }, lat[5] = { 0, 3.5f, -3.5f, 7, -7 };
    Enemy e;
    e.pos = g.playerSpawn + f * dist[idx] + r * lat[idx];
    e.pos.y = g.groundHeightAt(e.pos.x, e.pos.z, 0.34f, 2.0f, 2.0f);
    e.yaw = std::atan2(-(g.playerSpawn.x - e.pos.x), -(g.playerSpawn.z - e.pos.z));
    e.passive = true; e.targetId = -2; e.alive = true; e.maxHealth = e.health = 100;
    e.netId = 9000 + (int)(g.gameTime * 10) % 1000;
    e.seed = 1.0f + idx;
    e.lastSeen = g.player.pos;
    g.enemies.push_back(e);
}
}

void tutorialFrame(Game& g, float dt) {
    if (g.state != ST_PLAY || !isTutorialMap(g)) { if (!isTutorialMap(g)) { T.active = false; s_init = false; } return; }
    if (!s_init || s_map != g.mapIndex) {
        s_init = true; s_map = g.mapIndex; T.begin();
        s_prevPos = g.player.pos; s_prevYaw = g.player.yaw; s_prevPitch = g.player.pitch; s_prevGround = g.player.onGround;
        s_prevHits = g.hfx.stats.shotsHit; s_prevWeapon = g.curWeapon; s_prevGren = g.grenades; s_prevReload = false;
        s_prevMantle = g.player.mantleT; s_prevMelee = g.meleeTimer; s_prevThrow = g.throwTimer;
    }
    ensureDummies(g, dt);
    TutInput in; in.dt = dt;
    Vec3 d = g.player.pos - s_prevPos; d.y = 0;
    float moved = std::sqrt(d.x * d.x + d.z * d.z);
    in.moved = moved < 2.0f ? moved : 0;                       // a teleport / respawn is not walking
    in.looked = std::fabs(g.player.yaw - s_prevYaw) + std::fabs(g.player.pitch - s_prevPitch);
    in.sprinting = g.player.sprinting;
    in.jumped = s_prevGround && !g.player.onGround && g.player.vel.y > 1.0f;
    in.mantled = g.player.mantleT > 0 && s_prevMantle <= 0;
    in.hits = std::max(0, g.hfx.stats.shotsHit - s_prevHits);
    in.aiming = g.aiming && g.adsT > 0.8f;
    bool rl = g.weapons[g.curWeapon].reloading;
    in.reloaded = rl && !s_prevReload;
    in.grenade = g.grenades < s_prevGren || (g.throwTimer > 0 && s_prevThrow <= 0);
    in.melee = g.meleeTimer > 0 && s_prevMelee <= 0;
    in.swapped = g.curWeapon != s_prevWeapon;
    in.upgradeOpen = g.upg.open;
    if (g.pressed[VK_F5]) T.skip(); else T.update(in);
    s_prevPos = g.player.pos; s_prevYaw = g.player.yaw; s_prevPitch = g.player.pitch; s_prevGround = g.player.onGround;
    s_prevHits = g.hfx.stats.shotsHit; s_prevWeapon = g.curWeapon; s_prevGren = g.grenades; s_prevReload = rl;
    s_prevMantle = g.player.mantleT; s_prevMelee = g.meleeTimer; s_prevThrow = g.throwTimer;
    if (T.step == TS_RELOAD && g.weapons[g.curWeapon].mag > 2) g.weapons[g.curWeapon].mag = 2;   // make the reload step meaningful
    if (T.step >= TS_GRENADE && g.grenades < 2) g.grenades = 2;
}

void tutorialDraw(Game& g) {
    if (!T.active || g.state != ST_PLAY) return;
    float W = (float)g.width, H = (float)g.height;
    const HudLayout HL = hudLayout(W, H);
    const float ui = HL.ui;
    float y = HL[HE_PROMPT].y + 40.0f * ui;
    float cx = W * 0.5f;
    std::string title = T.done() ? "TRAINING COMPLETE" : (std::to_string(T.step + 1) + "/" + std::to_string((int)TS_COUNT) + "  " + Tutorial::title(T.step));
    float panelW = 520.0f * ui;
    g.hud.rect(cx - panelW * 0.5f, y - 8.0f * ui, panelW, 70.0f * ui, Vec4(0, 0, 0, 0.45f));
    g.hud.centered(g.fontSmall, cx, y, 0.62f * ui, Vec4(1.0f, 0.82f, 0.30f, 1.0f), title);
    g.hud.centered(g.fontSmall, cx, y + 24.0f * ui, 0.5f * ui, Vec4(0.92f, 0.94f, 0.92f, 1.0f), fill(Tutorial::hint(T.step)));
    if (!T.done()) {
        float bw = panelW - 40.0f * ui, bx = cx - bw * 0.5f, by = y + 46.0f * ui;
        g.hud.rect(bx, by, bw, 5.0f * ui, Vec4(1, 1, 1, 0.18f));
        g.hud.rect(bx, by, bw * T.progress(), 5.0f * ui, Vec4(0.55f, 0.95f, 0.45f, 0.95f));
        g.hud.centered(g.fontSmall, cx, by + 8.0f * ui, 0.34f * ui, Vec4(0.7f, 0.7f, 0.7f, 0.9f), "F5 SKIP STEP");
    }
    if (T.flash > 0) g.hud.rect(0, 0, W, H, Vec4(0.4f, 1.0f, 0.4f, 0.06f * T.flash));
}
