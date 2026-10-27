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
    player.armor = 0;
    player.lastDamage = 99;
    hfx.streak = 0;
    hfx.combo = 0;
    player.damageFlash = 0;
    player.deathTimer = 0;
    player.eye = 1.7f;
    player.eyeTarget = 1.7f;
    player.vel = Vec3(0, 0, 0);
    player.rootT = 0.0f;
    player.rootImmuneT = 0.0f;
    player.recoilPitch = player.recoilYaw = 0;
    player.pos = playerSpawn;
    if (net.active() && !net.coop()) {
        int t = net.myTeam();
        player.pos = t == 0 ? spawnPoints[0] : spawnPoints[1];       // per-map team spawns (applyMapSettings fills spawnPoints)
    }
    for (int i = 0; i < WEAPON_COUNT; i++) {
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
    net.setLocalSkin(g_set.skin);       // keep the operator skin in sync (changed in Settings / the lobby)
    net.pushLocal(player.pos.x, player.pos.y, player.pos.z, player.yaw, player.pitch,
                  player.health, player.health > 0.0f, curWeapon, netKills, netDeaths);
    net.setLocalStats(headshots, hfx.stats.shotsFired, hfx.stats.shotsHit, score);   // scoreboard columns for the other players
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
            int scoreBefore = score;
            creditKill = mine;
            NetPlayer* shooterP = net.findById(hb.shooter);
            hfx.shooter = shooterP ? shooterP->name : std::string();       // kill feed credit (hud_fx.cpp)
            hfx.shooterWeapon = shooterP ? shooterP->weapon : -1;
            damageEnemy(enemies[idx], hb.dmg, hb.head, hp);
            hfx.shooter.clear();
            hfx.shooterWeapon = -1;
            creditKill = true;
            if (!mine) score = scoreBefore;                 // a client's kill never changes the host's score
            if (wasAlive && !enemies[idx].alive && !mine) {
                NetPlayer* sp = net.findById(hb.shooter);
                if (sp) sp->kills++;
                kills--;  // local counters stay the host's own
                if (hb.head && headshots > 0) headshots--;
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
        b.type = e.zombie ? 0 : e.type;
        b.tele = e.tele;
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
            e.zKind = b.zkind >= 0 ? clampInt(b.zkind, 0, ZK_COUNT - 1) : 0;
            e.type = (!e.zombie && b.type >= 0 && b.type < ET_COUNT) ? b.type : ET_RIFLEMAN;     // unknown type from a newer host -> rifleman
            e.scale = enemyScaleFor(e.type, e.zombie, e.zKind);
            e.reaction = 99.0f;
            logLine("net client: replicated bot %d type=%d zkind=%d scale=%.2f hp=%.0f", e.netId, e.type, b.zkind, e.scale, e.health);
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
        e.maxHealth = std::max(e.maxHealth, b.hp);           // (boss bar on clients: highest health seen)
        e.tele = b.tele;
        if (e.alive && !b.alive) { e.deathTime = 0.0f; e.deathLift = enemyRestSink(e); }     // (clients: lie on the gear instead of sinking in)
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

// drawScoreboard lives in hud_fx.cpp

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
        tmp.operatorId = p.skin;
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
        applySkinLook(look, p.skin);        // models.cpp: gear / boots / gloves / skin tone from the operator skin
        // Keep operator identity; team labels and name markers identify friendlies.
        drawEnemyParts(tmp, [&](const Mat4& m, int id) {
            sceneShader.setMat4("uModel", m);
            if (id == ENEMY_FLASH_ID) {
                sceneShader.set3f("uBaseColor", Vec3(4.0f, 2.8f, 1.2f));
                sphereMesh.draw();
                return;
            }
            int slot = enemyMeshSlot(id);
            sceneShader.set1i("uOperatorSurface", slot == SL_ACCENT ? 0 : (slot == SL_SKIN ? 1 : 2));
            EnemySurface surface = enemySurfaceForSlot(slot);
            sceneShader.set1f("uRoughness", surface.roughness);
            sceneShader.set1f("uSpecular", surface.specular);
            sceneShader.set3f("uBaseColor", look.col[slot]);
            enemyDrawMesh(id);
        });
    }
    sceneShader.set1i("uOperatorSurface", 0);
    sceneShader.set1i("uUseTex", 0);
}
