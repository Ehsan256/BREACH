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
#include "pad.h"

namespace {
Tutorial T;
int s_map = -1;
bool s_init = false;
Vec3 s_prevPos; float s_prevYaw = 0, s_prevPitch = 0; bool s_prevGround = true; float s_prevMantle = 0;
int s_prevHits = 0, s_prevWeapon = 0, s_prevGren = 0; bool s_prevReload = false; float s_prevMelee = 0, s_prevThrow = 0;
float s_respawnT = 0, s_prevSlide = 0;
bool s_classSeen = false;     // the editor pauses the game, so remember it until play resumes

bool isTutorialMap(const Game& g) { const char* k = mapDef(g.mapIndex).key; return k && !strcmp(k, "tutorial"); }

}

// "{KEY}" markers become the player's current bindings (controller buttons while a pad is in use);
// the *HOW markers also follow the hold / toggle settings.
std::string tutorialFill(const char* tmpl, bool pad) {
    std::string s = tmpl;
    auto put = [&](const char* tag, const std::string& text) {
        for (size_t p; (p = s.find(tag)) != std::string::npos; ) s.replace(p, strlen(tag), text);
    };
    auto key = [pad](int act) { return pad ? std::string(padActionName(act)) : keyName(g_set.key[act]); };
    auto how = [&](bool toggle, int act) { return std::string(toggle ? "PRESS " : "HOLD ") + key(act); };
    put("{WALKHOW}", pad ? std::string("WALK WITH THE LEFT STICK") : "WALK WITH " + key(ACT_FORWARD) + " " + key(ACT_LEFT) + " " + key(ACT_BACK) + " " + key(ACT_RIGHT));
    put("{LOOKHOW}", pad ? "MOVE THE RIGHT STICK" : "MOVE THE MOUSE");
    put("{SPRINTHOW}", how(g_set.sprintToggle, ACT_SPRINT));
    put("{TACHOW}", g_set.autoTacSprint ? "JUST SPRINT (AUTO TACTICAL IS ON)"
                  : g_set.sprintToggle ? "PRESS " + key(ACT_SPRINT) + " AGAIN WHILE SPRINTING" : "DOUBLE-TAP " + key(ACT_SPRINT));
    put("{CROUCHHOW}", how(g_set.crouchToggle, ACT_CROUCH));
    put("{AIMHOW}", how(g_set.adsToggle, ACT_AIM));
    put("{CLASSHOW}", pad ? std::string("OPEN THE PAUSE MENU (START)") : g_set.key[ACT_CHANGE_CLASS] ? "PRESS " + key(ACT_CHANGE_CLASS) : std::string("USE THE PAUSE MENU"));
    put("{SWAPHOW}", pad ? "PRESS " + std::string(padButtonName(g_pad.bSwitch)) + " TO SWAP WEAPONS\nD-PAD LEFT GOES BACK TO THE LAST ONE"
                         : std::string("SCROLL OR PRESS 1 / 2 TO SWAP WEAPONS\nQ GOES BACK TO THE LAST ONE"));
    // The upgrade menu has no controller binding.
    put("{UPGRADEHOW}", pad ? "PRESS U ON THE KEYBOARD FOR THE UPGRADE MENU" : "PRESS U FOR THE UPGRADE MENU");
    static const struct { const char* tag; int act; } tags[] = {
        {"{SLIDE}", ACT_SLIDE}, {"{JUMP}", ACT_JUMP}, {"{FIRE}", ACT_FIRE}, {"{RELOAD}", ACT_RELOAD}, {"{GRENADE}", ACT_GRENADE}, {"{KNIFE}", ACT_KNIFE},
        {"{TACTICAL}", ACT_GRENADE_TYPE}, {"{FIELD}", ACT_FIELD_UPGRADE}, {"{STREAK}", ACT_STREAK} };
    for (auto& b : tags) put(b.tag, key(b.act));
    return s;
}

namespace {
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
    // slide along the fan until the dummy stands on the floor of the range, not on top of (or inside) a wall
    for (float shift : { 0.0f, 2.0f, -2.0f, 4.0f, -4.0f, 6.0f, -6.0f }) {
        e.pos = g.playerSpawn + f * dist[idx] + r * (lat[idx] + shift);
        e.pos.y = g.groundHeightAt(e.pos.x, e.pos.z, 0.34f, 2.0f, 2.0f);
        if (std::fabs(e.pos.y - g.playerSpawn.y) < 0.5f && !g.circleBlocked(e.pos.x, e.pos.z, e.pos.y, 0.34f, 1.82f, 0)) break;
    }
    e.yaw = std::atan2(-(g.playerSpawn.x - e.pos.x), -(g.playerSpawn.z - e.pos.z));
    e.passive = true; e.targetId = -2; e.alive = true; e.maxHealth = e.health = 100;
    e.netId = 9000 + (int)(g.gameTime * 10) % 1000;
    e.seed = 1.0f + idx;
    e.lastSeen = g.player.pos;
    g.enemies.push_back(e);
}
}

void tutorialFrame(Game& g, float dt) {
    if (T.active && T.step == TS_LOADOUT && isTutorialMap(g) && g.armoryVisible()) s_classSeen = true;
    if (g.state != ST_PLAY || !isTutorialMap(g)) { if (!isTutorialMap(g)) { T.active = false; s_init = false; } return; }
    if (!s_init || s_map != g.mapIndex) {
        s_init = true; s_map = g.mapIndex; T.begin();
        g.player.yaw = std::atan2(g.playerSpawn.x, g.playerSpawn.z);   // face the range and its dummies, not the wall behind the spawn
        s_prevPos = g.player.pos; s_prevYaw = g.player.yaw; s_prevPitch = g.player.pitch; s_prevGround = g.player.onGround;
        s_prevHits = g.hfx.stats.shotsHit; s_prevWeapon = g.curWeapon; s_prevGren = g.grenades; s_prevReload = false;
        s_prevMantle = g.player.mantleT; s_prevMelee = g.meleeTimer; s_prevThrow = g.throwTimer;
        s_prevSlide = g.player.slideT; s_classSeen = false;
    }
    ensureDummies(g, dt);
    TutInput in; in.dt = dt;
    Vec3 d = g.player.pos - s_prevPos; d.y = 0;
    float moved = std::sqrt(d.x * d.x + d.z * d.z);
    in.moved = moved < 2.0f ? moved : 0;                       // a teleport / respawn is not walking
    in.looked = std::fabs(g.player.yaw - s_prevYaw) + std::fabs(g.player.pitch - s_prevPitch);
    in.sprinting = g.player.sprinting;
    in.tacSprinting = g.player.sprinting && g.player.motion.tacActive;
    in.crouched = g.player.crouched && g.player.slideT <= 0;
    in.slid = g.player.slideT > 0 && s_prevSlide <= 0;
    in.loadoutOpened = s_classSeen;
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
    s_prevMantle = g.player.mantleT; s_prevMelee = g.meleeTimer; s_prevThrow = g.throwTimer; s_prevSlide = g.player.slideT;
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
    std::string line[2] = { tutorialFill(Tutorial::hint(T.step), padInUse()), "" };
    const size_t cut = line[0].find('\n');
    if (cut != std::string::npos) { line[1] = line[0].substr(cut + 1); line[0].resize(cut); }
    const float k = g_hudTextScale;   // larger HUD text: rows move apart
    const float extra = line[1].empty() ? 0.0f : 20.0f * ui * k;
    float panelW = 520.0f * ui;
    for (const auto& l : line) panelW = std::max(panelW, g.fontSmall.measure(l, 0.5f * ui) + 32.0f * ui);
    g.hud.rect(cx - panelW * 0.5f, y - 8.0f * ui, panelW, 70.0f * ui * k + extra, Vec4(0, 0, 0, 0.45f));
    g.hud.centered(g.fontSmall, cx, y, 0.62f * ui, Vec4(1.0f, 0.82f, 0.30f, 1.0f), title);
    g.hud.centered(g.fontSmall, cx, y + 24.0f * ui * k, 0.5f * ui, Vec4(0.92f, 0.94f, 0.92f, 1.0f), line[0]);
    if (!line[1].empty()) g.hud.centered(g.fontSmall, cx, y + 44.0f * ui * k, 0.5f * ui, Vec4(0.92f, 0.94f, 0.92f, 1.0f), line[1]);
    y += extra;
    if (!T.done()) {
        float bw = panelW - 40.0f * ui, bx = cx - bw * 0.5f, by = y + 46.0f * ui * k;
        g.hud.rect(bx, by, bw, 5.0f * ui, Vec4(1, 1, 1, 0.18f));
        g.hud.rect(bx, by, bw * T.progress(), 5.0f * ui, Vec4(0.55f, 0.95f, 0.45f, 0.95f));
        g.hud.centered(g.fontSmall, cx, by + 8.0f * ui, 0.34f * ui, Vec4(0.7f, 0.7f, 0.7f, 0.9f), padInUse() ? "F5 ON THE KEYBOARD SKIPS A STEP" : "F5 SKIP STEP");
    }
    if (T.flash > 0) g.hud.rect(0, 0, W, H, Vec4(0.4f, 1.0f, 0.4f, 0.06f * T.flash));
}
