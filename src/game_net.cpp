#include "game.h"
#include "models.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static const Vec4 C_WHITE(0.94f, 0.95f, 0.92f, 1.0f);
static const Vec4 C_DIM(0.60f, 0.66f, 0.62f, 1.0f);

static std::string num(int v) {
    char b[32];
    sprintf(b, "%d", v);
    return std::string(b);
}

void Game::respawnPlayer() {
    player.health = 100;
    player.damageFlash = 0;
    player.deathTimer = 0;
    player.eye = 1.7f;
    player.eyeTarget = 1.7f;
    player.vel = Vec3(0, 0, 0);
    player.recoilPitch = player.recoilYaw = 0;
    player.pos = playerSpawn;
    if (net.active() && !net.coop()) {
        int t = net.myTeam();
        player.pos = t == 0 ? Vec3(-26, 0, -25) : Vec3(26, 0, -25);
    }
    for (int i = 0; i < 5; i++) {
        weapons[i].mag = WEAPONS[i].magSize;
        weapons[i].reserve = WEAPONS[i].startReserve;
        weapons[i].reloading = false;
        weapons[i].reloadTimer = 0;
    }
    grenades = 3;
    state = ST_PLAY;
    captureMouse(true);
    audio.play(SND_UI, 0.5f);
}

void Game::netPushLocal() {
    if (!net.active()) return;
    net.pushLocal(player.pos.x, player.pos.y, player.pos.z, player.yaw, player.pitch,
                  player.health, player.health > 0.0f, curWeapon, netKills, netDeaths);
}

void Game::netHandleEvents() {
    if (!net.active()) return;

    for (auto& hb : net.evHitBots) {
        int idx = -1;
        for (size_t i = 0; i < enemies.size(); i++) {
            if (enemies[i].netId == hb.bot) { idx = (int)i; break; }
        }
        if (idx >= 0 && enemies[idx].alive) {
            Vec3 hp = enemies[idx].pos + Vec3(0, 1.2f, 0);
            bool wasAlive = enemies[idx].alive;
            bool mine = hb.shooter == net.myId();
            creditKill = mine;
            damageEnemy(enemies[idx], hb.dmg, hb.head, hp);
            creditKill = true;
            if (wasAlive && !enemies[idx].alive && !mine) {
                NetPlayer* sp = net.findById(hb.shooter);
                if (sp) sp->kills++;
                kills--;  // local counters stay the host's own
                if (hb.head && headshots > 0) headshots--;
                score -= 100;
            }
        }
    }
    net.evHitBots.clear();
    net.evHitPlayers.clear();
    for (auto& d : net.evDamage) {
        damagePlayer(d.dmg, Vec3(d.sx, 0, d.sz));
    }
    net.evDamage.clear();
}

void Game::netSendBots() {
    if (!net.active() || !net.isHost()) return;
    netBotT -= frameTime;
    if (netBotT > 0.0f) return;
    netBotT = 0.1f;
    std::vector<NetBot> bs;
    bs.reserve(enemies.size());
    for (auto& e : enemies) {
        NetBot b;
        b.id = e.netId;
        b.face = e.faceId;
        b.x = e.pos.x;
        b.y = e.pos.y;
        b.z = e.pos.z;
        b.yaw = e.yaw;
        b.hp = e.health;
        b.alive = e.alive;
        b.muzzle = e.muzzleFlash;
        b.zkind = e.zombie ? e.zKind : -1;
        bs.push_back(b);
    }
    net.sendBots(bs);
}

void Game::syncNetBots() {
    if (!net.active() || net.isHost()) return;
    auto& rb = net.replBots();
    if (rb.empty() && !enemies.empty()) {
        bool anyLive = false;
        for (auto& e : enemies) if (e.alive) { anyLive = true; break; }
        if (!anyLive) { enemies.clear(); return; }
    }
    for (auto& b : rb) {
        int idx = -1;
        for (size_t i = 0; i < enemies.size(); i++) {
            if (enemies[i].netId == b.id) { idx = (int)i; break; }
        }
        if (idx < 0) {
            Enemy e;
            e.netId = b.id;
            e.pos = Vec3(b.x, b.y, b.z);
            e.health = e.maxHealth = b.hp;
            e.alive = b.alive;
            e.faceId = b.face;
            e.yaw = b.yaw;
            e.seed = (float)(b.id % 7);
            e.passive = true;
            e.zombie = b.zkind >= 0;
            e.zKind = b.zkind >= 0 ? b.zkind : 0;
            e.reaction = 99.0f;
            enemies.push_back(e);
            idx = (int)enemies.size() - 1;
        }
        Enemy& e = enemies[idx];
        float dx = b.x - e.pos.x, dz = b.z - e.pos.z;
        if (dx * dx + dz * dz > 9.0f) e.pos = Vec3(b.x, b.y, b.z);
        else {
            e.pos.x += dx * 0.5f;
            e.pos.z += dz * 0.5f;
            e.pos.y = b.y;
        }
        float dy = b.yaw - e.yaw;
        while (dy > PI) dy -= 2.0f * PI;
        while (dy < -PI) dy += 2.0f * PI;
        e.yaw += dy * 0.45f;
        e.health = b.hp;
        if (e.alive && !b.alive) e.deathTime = 0.0f;
        e.alive = b.alive;
        e.faceId = b.face;
        e.muzzleFlash = b.muzzle;
        if (e.alive) e.walkPhase += 0.35f;
    }
    for (size_t i = 0; i < enemies.size();) {
        bool found = false;
        for (auto& b : rb) if (b.id == enemies[i].netId) { found = true; break; }
        if (!found) enemies.erase(enemies.begin() + i);
        else i++;
    }
}

void Game::updatePause(float dt) {
    (void)dt;
    if (pressed[VK_DOWN] || pressed['S']) { pauseRow = (pauseRow + 1) % 3; audio.play(SND_UI, 0.3f); }
    if (pressed[VK_UP] || pressed['W']) { pauseRow = (pauseRow + 2) % 3; audio.play(SND_UI, 0.3f); }
    bool go = pressed[VK_RETURN] || pressed[VK_SPACE] || clicked;
    if (go) {
        if (pauseRow == 0) {
            state = ST_PLAY;
            captureMouse(true);
            audio.play(SND_UI, 0.5f);
        } else if (pauseRow == 1) {
            net.leave();
            state = ST_MENU;
            menuRow = 0;
            pauseRow = 0;
            netChoice = 0;
            audio.play(SND_UI, 0.5f);
        } else {
            running = false;
        }
    }
}

void Game::drawPause() {
    float W = (float)width, H = (float)height;
    float cx = W * 0.5f;
    hud.rect(0, 0, W, H, Vec4(0.01f, 0.015f, 0.015f, 0.62f));
    hud.centered(fontBig, cx, H * 0.20f, 1.15f, Vec4(0.96f, 0.94f, 0.88f, 1), "PAUSED");
    if (net.active()) {
        std::string s = net.isHost() ? "LAN HOST  " : "LAN CLIENT  ";
        s += (net.coop() ? "CO-OP" : "TEAM DEATHMATCH");
        char b[64];
        sprintf(b, "  %d PLAYERS", net.peerCount());
        s += b;
        hud.centered(fontSmall, cx, H * 0.20f + 74, 0.52f, Vec4(0.55f, 0.85f, 1.0f, 1), s);
    }
    const char* opts[3] = { "RESUME", "RETURN TO MAIN MENU", "QUIT TO DESKTOP" };
    float rowH = 52.0f;
    float py = H * 0.36f;
    float panelW = std::min(560.0f, W * 0.5f);
    float px = cx - panelW * 0.5f;
    hud.rect(px - 18, py - 22, panelW + 36, rowH * 3 + 44, Vec4(0.02f, 0.025f, 0.025f, 0.7f));
    hud.rect(px - 18, py - 22, 3, rowH * 3 + 44, Vec4(0.95f, 0.62f, 0.24f, 0.85f));
    for (int i = 0; i < 3; i++) {
        float ry = py + i * rowH;
        bool sel = pauseRow == i;
        if (sel) hud.rect(px - 10, ry - 5, panelW + 20, rowH - 8, Vec4(0.95f, 0.62f, 0.24f, 0.18f));
        hud.centered(fontSmall, cx, ry, 0.72f,
                     sel ? Vec4(1.0f, 0.86f, 0.5f, 1) : Vec4(0.78f, 0.82f, 0.80f, 1), opts[i]);
    }
    hud.centered(fontSmall, cx, H * 0.80f, 0.46f, C_DIM, "TAB SCORES    ESC RESUME    UP/DOWN SELECT    ENTER CONFIRM");
}

void Game::drawScoreboard() {
    float W = (float)width, H = (float)height;
    float cx = W * 0.5f;
    int rows = net.peerCount() + 1;
    float rowH = 30.0f;
    float panelW = std::min(680.0f, W * 0.6f);
    float px = cx - panelW * 0.5f;
    float py = H * 0.22f;
    hud.rect(px - 14, py - 44, panelW + 28, rowH * rows + 68, Vec4(0.02f, 0.03f, 0.03f, 0.72f));
    hud.rect(px - 14, py - 44, panelW + 28, 3, Vec4(0.95f, 0.62f, 0.24f, 0.9f));
    hud.text(fontSmall, px, py - 36, 0.62f, C_WHITE, net.coop() ? "CO-OP SCORES" : "TEAM DEATHMATCH");
    hud.text(fontSmall, px + panelW - 200, py - 36, 0.5f, C_DIM, net.isHost() ? "HOST" : "CLIENT");
    hud.text(fontSmall, px, py - 4, 0.48f, C_DIM, "PLAYER");
    hud.text(fontSmall, px + panelW * 0.55f, py - 4, 0.48f, C_DIM, "TEAM");
    hud.text(fontSmall, px + panelW * 0.72f, py - 4, 0.48f, C_DIM, "K");
    hud.text(fontSmall, px + panelW * 0.84f, py - 4, 0.48f, C_DIM, "D");

    std::vector<NetPlayer*> list;
    for (auto& p : net.players()) list.push_back(&p);
    std::sort(list.begin(), list.end(), [](const NetPlayer* a, const NetPlayer* b) { return a->kills > b->kills; });
    float y = py + 20;
    for (auto* p : list) {
        Vec4 c = p->team == 0 ? Vec4(0.55f, 0.72f, 1.0f, 1) : Vec4(1.0f, 0.78f, 0.42f, 1);
        if (p->local) c = Vec4(0.98f, 0.94f, 0.8f, 1);
        std::string nm = p->name + (p->local ? " (YOU)" : "");
        if (!p->alive) nm += " *";
        hud.text(fontSmall, px, y, 0.52f, c, nm);
        hud.text(fontSmall, px + panelW * 0.55f, y, 0.52f, c, p->team == 0 ? "ALPHA" : "BRAVO");
        hud.text(fontSmall, px + panelW * 0.72f, y, 0.52f, c, num(p->kills));
        hud.text(fontSmall, px + panelW * 0.84f, y, 0.52f, c, num(p->deaths));
        y += rowH;
    }
}

void Game::projectToScreen(const Mat4& vp, const Vec3& p, float& x, float& y, bool& visible) const {
    Vec4 clip = vp * Vec4(p.x, p.y, p.z, 1.0f);
    visible = clip.w > 0.001f;
    if (!visible) { x = y = 0; return; }
    float nx = clip.x / clip.w;
    float ny = clip.y / clip.w;
    x = (nx * 0.5f + 0.5f) * width;
    y = (1.0f - (ny * 0.5f + 0.5f)) * height;
    visible = nx > -1.15f && nx < 1.15f && ny > -1.15f && ny < 1.15f;
}

void Game::drawNetPlayers() {
    if (!net.active()) return;
    sceneShader.use();
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    static std::unordered_map<int, Enemy> animState;
    for (auto& p : net.players()) {
        if (p.local) continue;
        Enemy& tmp = animState[p.id];
        tmp.pos = Vec3(p.rx, p.ry, p.rz);
        tmp.yaw = p.rYaw;
        tmp.alive = p.alive;
        tmp.deathTime = p.alive ? 0.0f : tmp.deathTime + frameTime;
        tmp.deathRoll = 1.0f;
        tmp.faceId = 0;
        tmp.seed = (float)(p.id % 10) + 0.37f;
        tmp.passive = true;
        enemyAnimUpdate(tmp, frameTime, gameTime);          // phase follows the distance the (interpolated) remote player travelled
        if (tmp.animSteps != tmp.animStepsHeard) {          // remote footsteps (same sound as enemies, nearby only)
            tmp.animStepsHeard = tmp.animSteps;
            if (p.alive && length2(tmp.pos - player.pos) < 25.0f * 25.0f)
                audio.playAt(SND_ENEMY_STEP, tmp.pos + Vec3(0, 0.08f, 0), cameraPos(), cameraRight(), 0.2f, 0.95f + 0.1f * hashf((unsigned)(tmp.animSteps * 17 + p.id)));
        }
        bool mate = p.team == net.myTeam();
        Vec3 uni = p.team == 0 ? Vec3(0.26f, 0.33f, 0.48f) : Vec3(0.28f, 0.36f, 0.24f);
        if (!mate) uni = Vec3(0.46f, 0.30f, 0.22f);
        EnemyLook look = enemyLookFor(0, tmp.seed);
        look.col[SL_UNI] = uni;
        look.col[SL_UNI2] = uni * 0.78f;
        look.col[SL_HELM] = uni * 0.65f;
        look.col[SL_VEST] = uni * 0.45f;
        look.pack = 0;
        look.col[SL_SKIN] = Vec3(0.60f, 0.46f, 0.36f);
        drawEnemyParts(tmp, [&](const Mat4& m, int id) {
            sceneShader.setMat4("uModel", m);
            if (id == ENEMY_FLASH_ID) {
                sceneShader.set3f("uBaseColor", Vec3(4.0f, 2.8f, 1.2f));
                sphereMesh.draw();
                return;
            }
            sceneShader.set3f("uBaseColor", look.col[enemyMeshSlot(id)]);
            enemyDrawMesh(id);
        });
    }
    sceneShader.set1i("uUseTex", 0);
}
