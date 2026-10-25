#include "game.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>

void Game::resetGame() {
    enemies.clear();
    casings.clear();
    droppedMags.clear();
    {   // viewmodel springs back to rest (keep the debug flags / built meshes)
        bool built = vm.extrasBuilt, di = vm.dbgInit; float dr = vm.dbgReload; int df = vm.dbgFlags;
        vm = ViewmodelState();
        vm.extrasBuilt = built; vm.dbgInit = di; vm.dbgReload = dr; vm.dbgFlags = df;
    }
    grenadesList.clear();
    pickups.clear();
    dmgInds.clear();
    feeds.clear();
    lightFx.clear();
    fx.clear();
    vmFx.clear();

    player = PlayerState();
    player.pos = playerSpawn;
    player.eye = 1.7f;
    player.eyeTarget = 1.7f;
    player.health = 100;

    for (int i = 0; i < WEAPON_COUNT; i++) {
        weapons[i] = WeaponState();
        weapons[i].mag = WEAPONS[i].magSize;
        weapons[i].reserve = WEAPONS[i].startReserve;
    }
    curWeapon = 0;
    grenades = 3;
    adsT = 0;
    aiming = false;
    vmKick = vmSwayX = vmSwayY = vmFlash = 0;
    throwTimer = meleeTimer = 0;
    wave = 0;
    toSpawn = 0;
    score = 0;
    kills = 0;
    headshots = 0;
    spawnTimer = 0;
    bannerTimer = 0;
    waveClearTimer = 0;
    waveClear = false;
    hitmarker = 0;
    pointCount = 0;
    muzzleLightT = 0;
    fovNow = 80;
    matchWon = false;
    matchOver = false;
    supplyTimer = 10.0f;
}

void Game::applyDifficulty() {
    static const float hp[4] = {0.80f, 1.00f, 1.30f, 1.60f};
    static const float dm[4] = {0.60f, 1.00f, 1.35f, 1.75f};
    static const float sp[4] = {1.50f, 1.00f, 0.72f, 0.52f};
    static const float rc[4] = {1.70f, 1.00f, 0.68f, 0.48f};
    static const float mv[4] = {0.90f, 1.00f, 1.10f, 1.22f};
    static const int goal[4] = {20, 30, 40, 50};
    static const float aimRate[4] = {3.5f, 6.0f, 9.0f, 13.0f};   // aim tracking speed (1/s)
    static const float tactics[4] = {0.35f, 0.8f, 1.1f, 1.4f};   // cover / flank usage
    int d = (int)difficulty;
    if (d < 0) d = 0;
    if (d > 3) d = 3;
    difficultyHealth = hp[d];
    difficultyDamage = dm[d];
    difficultySpread = sp[d];
    difficultyReaction = rc[d];
    difficultySpeed = mv[d];
    killGoal = goal[d];
    difficultyAim = aimRate[d];
    difficultyTactics = tactics[d];
}

void Game::deploy() {
    if (netChoice != 0 && !net.active()) {
        if (netChoice == 1) {
            bool coop = (gameMode == MODE_ZOMBIE) || netMode == 0;
            if (!net.host(25900, coop, mapIndex, playerName)) {
                menuNotice = net.statusText();
                menuNoticeT = 4.0f;
                audio.play(SND_UI, 0.3f);
                return;
            }
            net.setZombieMode(gameMode == MODE_ZOMBIE ? 1 : 0);
        } else {
            net.beginJoin(25900, joinIp.c_str(), playerName);
            netAutoDeploy = true;
            menuNotice = "SEARCHING THE LAN FOR A HOST...";
            menuNoticeT = 6.0f;
            state = ST_MENU;
            audio.play(SND_UI, 0.3f);
            return;
        }
    }
    if (net.active()) {
        gameMode = net.zombieMode() ? MODE_ZOMBIE : (net.coop() ? MODE_SURVIVAL : MODE_DEATHMATCH);
        mapIndex = (MapId)clampInt(net.netMap(), 0, MAP_COUNT - 1);
        hostilesEnabled = net.coop();
    }
    applyDifficulty();
    buildLevel();
    resetGame();
    if (net.active()) {
        int idx = (net.myId() - 1) % 9;
        if (!net.coop()) {
            int t = net.myTeam();
            playerSpawn = t == 0 ? Vec3(-26, 0, -25) : Vec3(26, 0, -25);
        } else {
            playerSpawn = spawnPoints[clampInt(idx, 0, 8)];
        }
        player.pos = playerSpawn;
    }
    if (startWeapon >= 0 && startWeapon < 5) curWeapon = startWeapon;
    state = ST_PLAY;
    if (gameMode == MODE_PRACTICE || !hostilesEnabled) {
        wave = 0;
        toSpawn = 0;
        bannerTimer = 4.0f;
        addFeed(hostilesEnabled ? "FREE ROAM - PRACTICE" : "HOSTILES DISABLED", Vec3(0.45f, 0.9f, 1.0f));
    } else if (gameMode == MODE_DEATHMATCH) {
        wave = 1;
        toSpawn = 0;
        bannerTimer = 3.6f;
        spawnTimer = 0.5f;
        if (net.active()) {
            addFeed(std::string("LAN TEAM DEATHMATCH - ") + (net.myTeam() == 0 ? "ALPHA" : "BRAVO"), Vec3(0.45f, 0.82f, 1.0f));
        } else {
            addFeed(std::string("DEATHMATCH - FIRST TO ") + std::to_string(killGoal) + " KILLS", Vec3(1.0f, 0.6f, 0.25f));
        }
    } else if (gameMode == MODE_ZOMBIE) {
        wave = 0;
        toSpawn = 0;
        bannerTimer = 4.6f;
        if (net.active()) addFeed(net.isHost() ? "ZOMBIE CO-OP - YOU ARE THE HOST" : "ZOMBIE CO-OP - JOINED HOST", Vec3(0.55f, 0.95f, 0.45f));
        else addFeed("ZOMBIE SURVIVAL - STAY ALIVE", Vec3(0.55f, 0.95f, 0.45f));
        startWave();
    } else {
        if (net.active()) addFeed(net.isHost() ? "LAN CO-OP - YOU ARE THE HOST" : "LAN CO-OP - JOINED HOST", Vec3(0.5f, 0.9f, 1.0f));
        startWave();
    }
    captureMouse(true);
    audio.play(SND_UI, 0.6f);
    audio.setAmbientVolume(0.11f);
}

void Game::startWave() {
    wave++;
    if (gameMode == MODE_ZOMBIE) {
        toSpawn = std::min(6 + wave * 2, 26);
        spawnTimer = 0.15f;
        bannerTimer = 4.2f;
        waveClear = false;
        waveClearTimer = 0;
        audio.play(SND_UI, 0.45f);
        addFeed(std::string("ROUND ") + std::to_string(wave) + " - HOLD THE LINE", Vec3(0.55f, 0.95f, 0.45f));
        return;
    }
    toSpawn = std::min(3 + wave * 2, 30);
    spawnTimer = 0.5f;
    bannerTimer = 3.6f;
    waveClear = false;
    waveClearTimer = 0;
    audio.play(SND_UI, 0.45f);
}

void Game::update(float dt) {
    gameTime += dt;

    if (state == ST_MENU) {
        updateMenu(dt);
        updateFX(dt);
        return;
    }
    if (state == ST_PAUSE) {
        updatePause(dt);
        if (net.active()) net.update(gameTime);
        return;
    }
    if (state == ST_DEAD) {
        player.deathTimer += dt;
        player.eye = lerpf(player.eye, 0.35f, std::min(1.0f, dt * 3.0f));
        player.pitch = lerpf(player.pitch, -0.55f, std::min(1.0f, dt * 2.0f));
        player.landDip = lerpf(player.landDip, 0.0f, dt * 2.0f);
        updateFX(dt);
        if (net.active()) {   // keep syncing while dead: otherwise a dead host freezes every client's world
            netPushLocal();
            net.update(gameTime);
            netHandleEvents();
            if (net.isHost()) netSendBots();
            else syncNetBots();
        }
        updateEnemies(dt);
        updateTimers(dt);
        if (clicked && player.deathTimer > 1.3f) {
            if (net.active()) respawnPlayer();
            else deploy();
        }
        return;
    }

    // playing
    if (demo && !demoStatic) {
        keys['W'] = true;
        mouseDown[0] = true;
        if (demoAds) mouseDown[1] = true;
    }

    updatePlayer(dt);
    if (demo && !demoStatic) {
        player.yaw = 0.04f + std::sin(gameTime * 0.3f) * 0.012f;
        player.pitch = 0.005f;
    }
    updateWeapons(dt);
    if (net.active()) {
        netPushLocal();
        net.update(gameTime);
        netHandleEvents();
        if (net.isHost()) netSendBots();
        else syncNetBots();
    }
    updateEnemies(dt);
    updateGrenades(dt);
    updateCasings(dt);
    updatePickups(dt);
    updateFX(dt);
    updateWaves(dt);
    updateTimers(dt);

    fovNow = currentFov();      // already smoothed in updateAds so zoom stays in sync with the gun

    if (!net.active() || net.isHost()) {
        supplyTimer -= dt;
        if (supplyTimer <= 0.0f) {
            spawnSupplyDrop();
            supplyTimer = 24.0f;
        }
    }

    if (demo && !shotPath.empty() && frameNo == shotFrame) {
        if (!(vm.dbgReload >= 0.0f || (vm.dbgFlags & 1))) {
            Vec3 mpos = cameraPos() + cameraForward() * 0.9f + cameraRight() * 0.13f - cameraUp() * 0.08f;
            Vec3 mdir = cameraForward();
            if (vm.poseValid) {
                mpos = vmToWorld(vm.muzzleV);
                mdir = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 0, -1))));
            }
            vmFlash = 0.5f;
            muzzleLightT = 0.16f;
            muzzleLightPos = mpos;
            addMuzzleFlash(mpos, mdir);
            addTracer(mpos, mpos + cameraForward() * 30.0f);
        }
    }
}

void Game::updateMenu(float dt) {
    menuAngle += dt * 0.055f;

    // keep the LAN socket alive in the menu: hosting stays discoverable and a join finishes without freezing
    if (net.active()) net.update(gameTime);
    if (netAutoDeploy && net.status() == NET_READY) {
        netAutoDeploy = false;
        deploy();
        return;
    }
    if (net.active() && net.status() == NET_FAILED) {
        menuNotice = net.statusText();
        menuNoticeT = 6.0f;
        netAutoDeploy = false;
        net.leave();
        netChoice = 0;
    }
    if (net.isHost() && net.peerCount() > 1) {   // a friend joined while we sat in the menu: drop in together
        deploy();
        return;
    }

    // rows: 0 MODE 1 MAP 2 WEAPON 3 DIFFICULTY 4 HOSTILES 5 NETWORK 6 LAN MODE 7 GFX QUALITY 8 DEPLOY
    const bool typingIp = (menuRow == 5 && netChoice == 2);
    if (pressed[VK_DOWN] || (!typingIp && pressed['S'])) menuRow = (menuRow + 1) % 9;
    if (pressed[VK_UP] || (!typingIp && pressed['W'])) menuRow = (menuRow + 8) % 9;

    if (typingIp) {   // direct-join address entry (leave empty for LAN auto-discovery)
        for (int vk = '0'; vk <= '9'; vk++) if (pressed[vk] && joinIp.size() < 15) joinIp += (char)vk;
        for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; vk++) if (pressed[vk] && joinIp.size() < 15) joinIp += (char)('0' + (vk - VK_NUMPAD0));
        if ((pressed[VK_OEM_PERIOD] || pressed[VK_DECIMAL]) && joinIp.size() < 15) joinIp += '.';
        if (pressed[VK_BACK] && !joinIp.empty()) joinIp.pop_back();
    }

    if (menuRow < 8) {
        int dir = 0;
        if (pressed[VK_LEFT] || pressed['A']) dir = -1;
        if (pressed[VK_RIGHT] || pressed['D']) dir = 1;
        if (dir != 0) {
            switch (menuRow) {
                case 0: gameMode = (GameMode)(((int)gameMode + dir + MODE_COUNT) % MODE_COUNT); break;
                case 1:
                    mapIndex = (MapId)(((int)mapIndex + dir + MAP_COUNT) % MAP_COUNT);
                    buildLevel();
                    if (net.isHost()) {
                        net.host(25900, (gameMode == MODE_ZOMBIE) || netMode == 0, mapIndex, playerName);
                        net.setZombieMode(gameMode == MODE_ZOMBIE ? 1 : 0);
                    }
                    break;
                case 2: startWeapon = ((startWeapon + 1 + dir + 6) % 6) - 1; break;
                case 3: difficulty = (Difficulty)(((int)difficulty + dir + DIFF_COUNT) % DIFF_COUNT); break;
                case 4: hostilesEnabled = !hostilesEnabled; break;
                case 5:
                    netChoice = (netChoice + dir + 3) % 3;
                    net.leave();
                    netAutoDeploy = false;
                    if (netChoice == 1) {
                        net.host(25900, (gameMode == MODE_ZOMBIE) || netMode == 0, mapIndex, playerName);   // live in the menu: friends can already find us
                        net.setZombieMode(gameMode == MODE_ZOMBIE ? 1 : 0);
                        menuNotice = "HOSTING ON UDP 25900 - PRESS ENTER OR DEPLOY WHEN READY";
                        menuNoticeT = 6.0f;
                    } else if (netChoice == 2) {
                        net.beginJoin(25900, joinIp.c_str(), playerName);
                        netAutoDeploy = true;
                        menuNotice = "SEARCHING THE LAN FOR A HOST...";
                        menuNoticeT = 6.0f;
                    }
                    break;
                case 6:
                    netMode = 1 - netMode;
                    if (net.isHost()) {
                        net.host(25900, (gameMode == MODE_ZOMBIE) || netMode == 0, mapIndex, playerName);
                        net.setZombieMode(gameMode == MODE_ZOMBIE ? 1 : 0);
                    }
                    break;
                case 7: gfxQuality = (gfxQuality + dir + 3) % 3; renderScale = 1.0f; govFail = 1.1f; applyGfxQuality(); break;
                default: break;
            }
            audio.play(SND_UI, 0.35f);
        }
    }

    if (pressed[VK_RETURN] || pressed[VK_SPACE] || clicked) deploy();
}

void Game::updatePlayer(float dt) {
    float sens = 0.0022f * sensScale();       // scaled by the FOV ratio only (viewmodel.cpp)
    player.yaw -= mouseDX * sens;
    player.pitch -= mouseDY * sens;
    player.pitch = clampf(player.pitch, -1.52f, 1.52f);

    float swayTX = clampf(-mouseDX * 0.0011f, -0.055f, 0.055f);
    float swayTY = clampf(mouseDY * 0.0008f, -0.04f, 0.04f);
    vmSwayX = lerpf(vmSwayX, swayTX, std::min(1.0f, dt * 14.0f));
    vmSwayY = lerpf(vmSwayY, swayTY, std::min(1.0f, dt * 14.0f));

    mouseDX = mouseDY = 0;

    const float PR = 0.36f;                                  // player collision radius
    const float HULL_STAND = 1.80f, HULL_CROUCH = 1.25f;     // collision hull heights
    bool wantCrouch = keys[VK_CONTROL] || keys['C'];
    if (!wantCrouch && player.crouched) {
        // only stand up when there is headroom for the standing hull
        float ceil = ceilingHeightAt(player.pos.x, player.pos.z, PR, player.pos.y + 0.05f);
        if (ceil - player.pos.y < HULL_STAND) wantCrouch = true;
    }
    player.crouched = wantCrouch;
    const float hull = wantCrouch ? HULL_CROUCH : HULL_STAND;
    player.eyeTarget = wantCrouch ? 1.12f : 1.70f;
    {   // critically damped spring: eases in and out of the crouch instead of an exponential snap
        const float w = 15.0f;
        float h = std::min(dt, 0.033f);
        float acc = w * w * (player.eyeTarget - player.eye) - 2.0f * w * player.eyeV;
        player.eyeV += acc * h;
        player.eye += player.eyeV * h;
        if (std::fabs(player.eyeTarget - player.eye) < 0.0005f && std::fabs(player.eyeV) < 0.01f) { player.eye = player.eyeTarget; player.eyeV = 0.0f; }
    }

    float ix = 0, iz = 0;
    if (keys['W']) iz += 1.0f;
    if (keys['S']) iz -= 1.0f;
    if (keys['D']) ix += 1.0f;
    if (keys['A']) ix -= 1.0f;

    Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    Vec3 wish = fwd * iz + right * ix;
    if (length2(wish) > 1.0f) wish = normalize(wish);

    bool wantSprint = keys[VK_SHIFT] && iz > 0.1f && !aiming && !wantCrouch && player.stamina > 0.04f;
    player.sprinting = wantSprint && length2(wish) > 0.01f;

    if (player.sprinting) {
        player.stamina = std::max(0.0f, player.stamina - dt * 0.23f);
        player.staminaDelay = 1.0f;
    } else {
        player.staminaDelay = std::max(0.0f, player.staminaDelay - dt);
        if (player.staminaDelay <= 0) player.stamina = std::min(1.0f, player.stamina + dt * 0.16f);
    }

    // ---- Source/CS-style movement (metres, seconds) ----
    bool walk = (keys[VK_MENU] || (keys[VK_SHIFT] && iz <= 0.1f)) && !wantCrouch && !player.sprinting;
    player.walking = walk;
    float maxSpeed = 5.3f;
    if (wantCrouch) maxSpeed = 2.6f;
    else if (player.sprinting) maxSpeed = 7.9f;
    else if (aiming) maxSpeed = 3.2f;
    else if (walk) maxSpeed = 2.9f;

    const float GRAVITY = 20.0f, JUMP_SPEED = 7.0f;
    const float GROUND_ACCEL = 6.0f, AIR_ACCEL = 12.0f, AIR_WISH_CAP = 0.76f;
    const float FRICTION = 6.0f, STOP_SPEED = 1.9f, MAX_AIR_SPEED = 11.5f;
    const float FALL_SAFE_SPEED = 13.0f;   // ~4.2 m drop before damage

    float wishLen = std::min(1.0f, length(wish));
    Vec3 wishDir = wishLen > 0.001f ? wish / length(wish) : Vec3(0, 0, 0);
    float wishSpeed = wishLen * maxSpeed;

    // jump (before friction so chained hops keep their speed, like Source)
    if (keys[VK_SPACE] && player.onGround) {
        float hs = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        float cap = std::max(maxSpeed, 5.3f) * 1.12f;   // take-off speed cap (anti-bhop runaway)
        if (hs > cap) { player.vel.x *= cap / hs; player.vel.z *= cap / hs; }
        player.vel.y = JUMP_SPEED;
        player.onGround = false;
        audio.play(SND_JUMP, 0.34f, rndRange(-0.05f, 0.05f), rndRange(0.96f, 1.05f));
    }

    if (player.onGround) {
        float spd = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        if (spd < 0.05f) {
            player.vel.x = player.vel.z = 0;
        } else {
            float drop = std::max(spd, STOP_SPEED) * FRICTION * dt;
            float ns = std::max(0.0f, spd - drop) / spd;
            player.vel.x *= ns;
            player.vel.z *= ns;
        }
        float cur = player.vel.x * wishDir.x + player.vel.z * wishDir.z;
        float add = wishSpeed - cur;
        if (add > 0.0f) {
            float a = std::min(add, GROUND_ACCEL * 5.3f * dt);
            player.vel.x += wishDir.x * a;
            player.vel.z += wishDir.z * a;
        }
    } else {
        float cur = player.vel.x * wishDir.x + player.vel.z * wishDir.z;
        float add = std::min(wishSpeed, AIR_WISH_CAP) - cur;
        if (add > 0.0f) {
            float a = std::min(add, AIR_ACCEL * wishSpeed * dt);
            player.vel.x += wishDir.x * a;
            player.vel.z += wishDir.z * a;
        }
        float spd = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        if (spd > MAX_AIR_SPEED) { player.vel.x *= MAX_AIR_SPEED / spd; player.vel.z *= MAX_AIR_SPEED / spd; }
    }

    // horizontal collision (steps up to STEP_HEIGHT on the ground, almost none in the air)
    Vec3 delta(player.vel.x * dt, 0, player.vel.z * dt);
    Vec3 before = player.pos;
    moveCircle(player.pos, PR, delta, hull, player.onGround ? STEP_HEIGHT : AIR_STEP_HEIGHT);
    clampToWorld(player.pos);
    if (dt > 0.0f) {
        // lose velocity that was absorbed by walls
        if (std::fabs(player.pos.x - before.x) < std::fabs(delta.x) - 1e-4f) player.vel.x = (player.pos.x - before.x) / dt;
        if (std::fabs(player.pos.z - before.z) < std::fabs(delta.z) - 1e-4f) player.vel.z = (player.pos.z - before.z) / dt;
    }

    // vertical: stick to stairs/ramps on the ground, gravity/landing in the air
    if (player.onGround) {
        float g = groundHeightAt(player.pos.x, player.pos.z, PR, player.pos.y, STEP_HEIGHT);
        float diff = g - player.pos.y;
        if (diff >= -STEP_HEIGHT) {
            if (std::fabs(diff) > 0.06f) player.camStep = clampf(player.camStep - diff, -0.7f, 0.7f);
            player.pos.y = g;
            player.vel.y = 0.0f;
        } else {
            player.onGround = false;   // walked off a ledge
            player.vel.y = 0.0f;
        }
    }
    if (!player.onGround) {
        player.vel.y = std::max(-40.0f, player.vel.y - GRAVITY * dt);
        float newY = player.pos.y + player.vel.y * dt;
        if (player.vel.y > 0.0f) {
            float ceil = ceilingHeightAt(player.pos.x, player.pos.z, PR, player.pos.y + 0.05f);
            if (newY + hull > ceil) {
                newY = std::max(player.pos.y, ceil - hull);
                player.vel.y = 0.0f;
            }
        }
        float gA = groundHeightAt(player.pos.x, player.pos.z, PR, player.pos.y, AIR_STEP_HEIGHT);
        if (player.vel.y <= 0.0f && newY <= gA) {
            float impact = -player.vel.y;
            if (impact > 3.0f) player.landDipV += std::min(0.22f, impact * 0.013f) * 22.0f;     // kicks the camera spring (smooth dip)
            if (impact > 2.5f) {
                float lv = clampf(0.16f + impact * 0.045f, 0.2f, 0.95f);              // louder the harder you land
                audio.play(SND_LAND, lv, 0.0f, rndRange(0.94f, 1.06f));
                audio.play((SoundId)stepSoundAt(player.pos), lv * 0.55f, 0.0f, rndRange(0.85f, 0.95f));
            }
            if (impact > FALL_SAFE_SPEED)
                damagePlayer((impact - FALL_SAFE_SPEED) * 8.0f, player.pos + Vec3(0, 0.1f, 0));
            newY = gA;
            player.vel.y = 0.0f;
            player.onGround = true;
        }
        player.pos.y = newY;
    }
    player.camStep *= std::exp(-14.0f * dt);
    if (std::fabs(player.camStep) < 0.001f) player.camStep = 0.0f;
    {   // landing dip: a slightly under-damped spring, so the camera sinks and recovers smoothly instead of snapping
        const float w = 16.0f, z = 0.62f;
        float h = std::min(dt, 0.033f);
        float acc = -w * w * player.landDip - 2.0f * z * w * player.landDipV;
        player.landDipV += acc * h;
        player.landDip = clampf(player.landDip + player.landDipV * h, -0.06f, 0.26f);
        if (std::fabs(player.landDip) < 0.0004f && std::fabs(player.landDipV) < 0.01f) { player.landDip = 0.0f; player.landDipV = 0.0f; }
    }

    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    if (player.onGround && hspeed > 0.6f) {
        player.bobPhase += hspeed * dt * 1.45f;
        player.bobAmt = lerpf(player.bobAmt, player.sprinting ? 1.5f : 1.0f, std::min(1.0f, dt * 8.0f));
        // footsteps are locked to the bob: the head is lowest (foot plant) at bobPhase = 3pi/4 + k*pi
        int stepIdx = (int)std::floor((player.bobPhase - 2.3562f) / PI);
        if (stepIdx != player.bobStepIdx) {
            if (stepIdx > player.bobStepIdx && state == ST_PLAY) {
                bool quiet = player.crouched || player.walking;
                float vol = quiet ? 0.17f : (player.sprinting ? 0.50f : 0.36f);
                float pan = ((stepIdx & 1) ? 0.07f : -0.07f);                          // alternate feet
                audio.play((SoundId)stepSoundAt(player.pos), vol, pan, rndRange(0.94f, 1.06f));
            }
            player.bobStepIdx = stepIdx;
        }
    } else {
        // in the air (or standing still) the bob dies away fast
        player.bobAmt = lerpf(player.bobAmt, 0.0f, std::min(1.0f, dt * (player.onGround ? 6.0f : 12.0f)));
    }
    {   // camera-only bob amplitude: follows speed smoothly, nothing in the air, calmer when aiming down sights / crouched
        float target = player.onGround ? clampf(hspeed / 5.3f, 0.0f, 1.5f) * (player.sprinting ? 1.25f : 1.0f) : 0.0f;
        if (hspeed < 0.6f) target = 0.0f;
        if (player.crouched) target *= 0.7f;
        target *= 1.0f - 0.65f * adsT;
        player.camBob += (target - player.camBob) * std::min(1.0f, dt * (target > player.camBob ? 7.0f : 10.0f));
    }
    {   // subtle roll into strafing (zero while aiming / airborne ramps down)
        Vec3 rgt(std::cos(player.yaw), 0, -std::sin(player.yaw));
        float lat = player.vel.x * rgt.x + player.vel.z * rgt.z;
        float rt = clampf(lat / 5.3f, -1.2f, 1.2f) * 0.017f * (1.0f - 0.75f * adsT) * (player.onGround ? 1.0f : 0.5f);
        player.camRoll += (rt - player.camRoll) * std::min(1.0f, dt * 9.0f);
    }

    if (player.health < 100 && player.lastDamage > 5.0f) {
        player.health = std::min(100.0f, player.health + dt * 16.0f);
    }
}

void Game::updateWeapons(float dt) {
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];

    if (!vm.dbgInit) {      // debug hooks: MW4_RELOADT=0..1 freezes the reload at that fraction, MW4_VMDBG=nofire,sprint
        vm.dbgInit = true;
        const char* e = getenv("MW4_RELOADT");
        if (e && *e) vm.dbgReload = clampf((float)atof(e), 0.0f, 1.0f);
        const char* ea = getenv("MW4_ADS");
        if (ea && *ea) vm.dbgAds = clampf((float)atof(ea), 0.0f, 1.0f);
        const char* vv = getenv("MW4_VMVIEW");
        if (vv && *vv) { float a = 0, dd = 1.2f; sscanf(vv, "%f,%f", &a, &dd); vm.dbgView = true; vm.dbgViewAng = deg2rad(a); vm.dbgViewDist = dd; }
        const char* f = getenv("MW4_VMDBG");
        if (f) {
            if (strstr(f, "nofire")) vm.dbgFlags |= 1;
            if (strstr(f, "sprint")) vm.dbgFlags |= 2;
            if (strstr(f, "wall")) vm.dbgFlags |= 4;
        }
    }
    if (vm.dbgFlags & 1) mouseDown[0] = false;
    if (vm.dbgFlags & 2) player.sprinting = true;
    if (vm.dbgReload >= 0.0f && def.kind == 0) reloadDebugFreeze(w, curWeapon, w.mag <= 0, vm.dbgReload);

    w.cooldown = std::max(0.0f, w.cooldown - dt);
    w.switchTimer = std::max(0.0f, w.switchTimer - dt);
    if (throwTimer > 0) throwTimer = std::max(0.0f, throwTimer - dt);
    if (meleeTimer > 0) meleeTimer = std::max(0.0f, meleeTimer - dt);

    // starting a sprint cancels the reload (ammo untouched unless it was already committed)
    if (player.sprinting && !vm.prevSprinting && w.reloading && !w.rl.dbgFrozen) reloadCancel(w);
    vm.prevSprinting = player.sprinting;

    if (w.reloading) handleReloadEvents(reloadAdvance(w, curWeapon, dt));
    else if (w.rl.phase != RP_NONE) reloadCancel(w);

    aiming = mouseDown[1] && !player.sprinting && !w.reloading && w.switchTimer <= 0 && meleeTimer <= 0 && def.kind == 0;
    updateAds(dt);            // viewmodel.cpp: fixed-time ADS progress, scope state, FOV, breathing

    player.recoilPitch *= std::exp(-dt * 9.0f);
    player.recoilYaw *= std::exp(-dt * 9.0f);
    vmKick *= std::exp(-dt * 13.0f);
    if (vmKick < 0.001f) vmKick = 0;

    for (int i = 0; i < WEAPON_COUNT; i++) if (pressed['1' + i]) switchWeapon(i);
    if (pressed['Q']) switchWeapon((curWeapon + 1) % WEAPON_COUNT);
    if (pressed['R']) startReload();          // ignored while a reload is running / mag full / no reserve
    if (pressed['G']) throwGrenade();
    if (pressed['V']) melee();

    WeaponState& cw = weapons[curWeapon];     // may have changed through switchWeapon
    const WeaponDef& cdef = WEAPONS[curWeapon];
    bool wantFire = cdef.automatic ? mouseDown[0] : mousePressed[0];
    if (wantFire && cw.cooldown <= 0 && !cw.reloading && cw.switchTimer <= 0 &&
        meleeTimer <= 0 && throwTimer <= 0 && state == ST_PLAY) {
        if (cdef.kind == 1) {
            melee();
            cw.cooldown = 60.0f / cdef.rpm;
        } else {
            tryFire();
        }
    }

    updateViewmodel(dt);
}

void Game::tryFire() {
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];

    if (w.mag <= 0) {
        audio.play(SND_EMPTY, 0.55f);
        w.cooldown = 0.25f;
        if (w.reserve > 0) startReload();
        return;
    }

    float spread = lerpf(def.spreadHip, def.spreadAds, adsT);
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    spread *= 1.0f + hspeed * 0.025f + player.bobAmt * 0.28f;
    spread = std::max(spread, deg2rad(0.05f));

    Vec3 ro = cameraPos();
    Vec3 f = cameraForward();
    Vec3 r = cameraRight();
    Vec3 u = normalize(cross(r, f));
    float ang = rnd01() * 2.0f * PI;
    float rad = std::sqrt(rnd01()) * spread;
    Vec3 dir = normalize(f + r * (std::cos(ang) * rad) + u * (std::sin(ang) * rad));

    alertEnemies(ro, curWeapon == 3 ? 70.0f : 52.0f);
    float worldT = 0;
    Vec3 worldN;
    bool wh = rayWorld(ro, dir, def.range, worldT, worldN);
    float maxT = wh ? worldT : def.range;

    float et = 0;
    int ei = -1;
    float mult = 1;
    bool eh = rayEnemy(ro, dir, maxT, et, ei, mult);

    int pi = -1;
    float pt = 1.0e9f;
    bool phead = false;
    if (net.active() && !net.coop()) {
        for (auto& np : net.players()) {
            if (np.local || !np.alive || np.team == net.myTeam()) continue;
            Vec3 base(np.rx, np.ry, np.rz);
            AABB body{base + Vec3(-0.38f, 0.0f, -0.38f), base + Vec3(0.38f, 1.88f, 0.38f)};
            AABB head{base + Vec3(-0.20f, 1.55f, -0.20f), base + Vec3(0.20f, 1.94f, 0.20f)};
            float t0 = 0, t1 = 0;
            if (rayAABB(ro, dir, body, t0, t1) && t0 > 0.05f && t0 < pt) { pt = t0; pi = np.id; phead = false; }
            if (rayAABB(ro, dir, head, t0, t1) && t0 > 0.05f && t0 < pt) { pt = t0; pi = np.id; phead = true; }
        }
    }

    Vec3 end;
    bool playerHit = pi >= 0 && pt < maxT && pt < (eh ? et : 1.0e9f) && pt < (wh ? worldT : 1.0e9f);
    if (playerHit) {
        end = ro + dir * pt;
        float dmg = def.damage * (phead ? 2.6f : 1.0f);
        net.hitPlayer(pi, dmg, phead);
        addImpact(end, normalize(ro - end), true);
        hitmarker = 0.18f;
        hitmarkerHead = phead;
    } else if (eh && ei >= 0) {
        end = ro + dir * et;
        damageEnemy(enemies[ei], def.damage * mult, mult > 2.0f, end);
        hitmarker = 0.18f;
        hitmarkerHead = mult > 2.0f;
    } else if (wh) {
        end = ro + dir * worldT;
        addImpact(end, worldN, false);
        audio.playAt((SoundId)surfaceAt(end), end, cameraPos(), cameraRight(), 0.55f);
    } else {
        end = ro + dir * def.range;
    }

    // flash + tracer start at the real muzzle (viewmodel matrix); the bullet itself was traced from the camera centre above
    Vec3 muzzle, mdir = f;
    if (vm.poseValid) {
        muzzle = vmToWorld(vm.muzzleV);
        mdir = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 0, -1))));
    } else if (adsT > 0.5f) {
        muzzle = ro + f * 0.72f + r * 0.02f - u * 0.075f;
    } else {
        muzzle = ro + f * 0.58f + r * 0.16f - u * 0.11f;
    }
    if (scopeFade < 0.5f) {         // nothing at the muzzle while looking through the scope lens
        addMuzzleFlash(muzzle, mdir);
        addTracer(muzzle, end, 0.02f);
    }
    if (def.optic == 2 && adsT > 0.5f) vm.rechamberT = 0.72f;      // bolt cycle: scope view drops, then re-enters

    w.mag--;
    w.cooldown = 60.0f / def.rpm;
    vmKick = 1.0f;
    vmFlash = 0.055f;
    vmFire(def.recoil);
    float kick = def.recoil * 0.012f;
    player.recoilPitch += kick + rndRange(0.0f, kick * 0.35f);
    player.recoilYaw += rndRange(-kick * 0.4f, kick * 0.4f);
    player.shake = std::min(1.0f, player.shake + 0.045f);

    Vec3 casPos = ro + f * 0.32f + r * 0.20f - u * 0.05f, gr = r, gu = u;
    if (vm.poseValid) {      // eject from the weapon's ejection port, relative to the gun's own axes
        casPos = vmToWorld(vm.ejectV);
        gr = normalize(vmDirToWorld(vm.model.transformDir(Vec3(1, 0, 0))));
        gu = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 1, 0))));
    }
    Casing c;
    c.pos = casPos;
    c.vel = gr * rndRange(2.0f, 4.0f) + gu * rndRange(1.3f, 2.6f) + f * rndRange(-0.3f, 0.4f) + player.vel * 0.5f;
    c.rot = Vec3(rnd01() * 6, rnd01() * 6, rnd01() * 6);
    c.rotVel = Vec3(rndRange(-14, 14), rndRange(-14, 14), rndRange(-14, 14));
    c.life = 7.0f;
    if (casings.size() > 90) casings.erase(casings.begin());
    casings.push_back(c);

    audio.play(curWeapon == 1 ? SND_PISTOL : SND_RIFLE, curWeapon == 2 ? 0.58f : 0.72f, 0.04f);
}

// startReload / finishReload / switchWeapon / cancelReload live in viewmodel.cpp (reload phase machine in weapon_logic.cpp)

void Game::throwGrenade() {
    if (grenades <= 0 || throwTimer > 0) return;
    cancelReload();
    grenades--;
    throwTimer = 0.62f;
    Grenade g;
    Vec3 f = cameraForward();
    Vec3 r = cameraRight();
    g.pos = cameraPos() + f * 0.55f + r * 0.22f - Vec3(0, 0.12f, 0);
    g.vel = f * 13.5f + Vec3(0, 3.2f, 0) + player.vel * 0.35f;
    g.fuse = 2.7f;
    grenadesList.push_back(g);
    audio.play(SND_KNIFE, 0.42f, -0.25f);
}

void Game::melee() {
    if (meleeTimer > 0) return;
    cancelReload();
    meleeTimer = 0.5f;
    Vec3 f = cameraForward();
    Vec3 ro = cameraPos();
    bool katana = curWeapon == 4;
    int best = -1;
    float bestD = katana ? 3.3f : 2.7f;
    for (int i = 0; i < (int)enemies.size(); i++) {
        Enemy& e = enemies[i];
        if (!e.alive) continue;
        Vec3 to = e.pos + Vec3(0, 1.05f, 0) - ro;
        float d = length(to);
        if (d < bestD && dot(normalize(to), f) > 0.35f) {
            bestD = d;
            best = i;
        }
    }
    audio.play(SND_KNIFE, 0.65f);
    if (best >= 0) {
        damageEnemy(enemies[best], katana ? 200.0f : 220.0f, false, enemies[best].pos + Vec3(0, 1.2f, 0));
        hitmarker = 0.22f;
        hitmarkerHead = false;
    }
}

void Game::addMuzzleFlash(const Vec3& pos, const Vec3& dir) {
    for (int i = 0; i < 2; i++) {
        Particle p;
        p.pos = pos + dir * rndRange(0.0f, 0.12f);
        p.vel = dir * rndRange(0.4f, 1.6f);
        p.color = Vec3(1.0f, rndRange(0.55f, 0.78f), 0.25f);
        p.life = p.maxLife = rndRange(0.045f, 0.085f);
        p.size0 = rndRange(0.16f, 0.26f);
        p.size1 = p.size0 * 1.4f;
        p.alpha = 0.95f;
        p.additive = 1;
        p.rot = rnd01() * 6.28f;
        p.rotVel = rndRange(-6, 6);
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 5; i++) {
        Particle p;
        p.pos = pos;
        p.vel = dir * rndRange(3.0f, 9.0f) + Vec3(rndRange(-2, 2), rndRange(-1, 2), rndRange(-2, 2));
        p.color = Vec3(1.0f, rndRange(0.5f, 0.8f), 0.2f);
        p.life = p.maxLife = rndRange(0.10f, 0.22f);
        p.size0 = 0.035f;
        p.size1 = 0.01f;
        p.alpha = 1.0f;
        p.gravity = 5.0f;
        p.additive = 1;
        fx.ps.push_back(p);
    }
    muzzleLightT = 0.065f;
    muzzleLightPos = pos + dir * 0.15f;
}

void Game::addTracer(const Vec3& a, const Vec3& b, float spread) {
    Vec3 d = b - a;
    float len = length(d);
    if (len < 0.1f) return;
    Vec3 n = d / len;
    int count = (int)clampf(len / 2.6f, 2.0f, 7.0f);
    for (int i = 0; i < count; i++) {
        float t = (float)i / count;
        Particle p;
        p.pos = lerp(a, b, t) + Vec3(rndRange(-spread, spread), rndRange(-spread, spread), rndRange(-spread, spread));
        p.vel = n * rndRange(10.0f, 24.0f);
        p.color = Vec3(1.0f, rndRange(0.72f, 0.9f), 0.48f);
        p.life = p.maxLife = rndRange(0.035f, 0.075f);
        p.size0 = 0.035f;
        p.size1 = 0.02f;
        p.alpha = 0.9f;
        p.additive = 1;
        fx.ps.push_back(p);
    }
}

void Game::addImpact(const Vec3& pos, const Vec3& normal, bool flesh) {
    Vec3 n = normalize(normal);
    Vec3 up = std::fabs(n.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
    Vec3 t = normalize(cross(up, n));
    Vec3 b = cross(n, t);

    if (flesh) {
        for (int i = 0; i < 12; i++) {
            Particle p;
            p.pos = pos;
            p.vel = n * rndRange(0.6f, 3.4f) + t * rndRange(-1.4f, 1.4f) + b * rndRange(-1.4f, 1.4f);
            p.color = Vec3(rndRange(0.35f, 0.6f), 0.02f, 0.02f);
            p.life = p.maxLife = rndRange(0.25f, 0.7f);
            p.size0 = rndRange(0.04f, 0.09f);
            p.size1 = 0.02f;
            p.alpha = 1.0f;
            p.gravity = 9.0f;
            p.drag = 1.2f;
            p.additive = 0;
            fx.ps.push_back(p);
        }
        return;
    }

    for (int i = 0; i < 8; i++) {
        Particle p;
        p.pos = pos;
        p.vel = n * rndRange(1.4f, 5.2f) + t * rndRange(-2, 2) + b * rndRange(-2, 2);
        p.color = Vec3(1.0f, rndRange(0.55f, 0.85f), 0.25f);
        p.life = p.maxLife = rndRange(0.12f, 0.32f);
        p.size0 = 0.035f;
        p.size1 = 0.012f;
        p.alpha = 1.0f;
        p.gravity = 6.5f;
        p.additive = 1;
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 5; i++) {
        Particle p;
        p.pos = pos + n * 0.04f;
        p.vel = n * rndRange(0.2f, 0.9f) + t * rndRange(-0.7f, 0.7f) + b * rndRange(-0.7f, 0.7f);
        p.color = Vec3(0.52f, 0.47f, 0.38f);
        p.life = p.maxLife = rndRange(0.45f, 1.1f);
        p.size0 = rndRange(0.10f, 0.20f);
        p.size1 = rndRange(0.35f, 0.6f);
        p.alpha = 0.42f;
        p.gravity = -0.3f;
        p.drag = 2.2f;
        p.additive = 0;
        fx.ps.push_back(p);
    }
    Decal d;
    d.pos = pos;
    d.normal = n;
    d.size = rndRange(0.12f, 0.22f);
    d.rot = rnd01() * 6.28f;
    d.life = d.maxLife = 25.0f;
    fx.decals.push_back(d);
}

void Game::addFeed(const std::string& label, const Vec3& color) {
    FeedEntry f;
    f.text = std::string("YOU  [") + WEAPONS[curWeapon].name + "]  " + label;
    f.color = Vec4(color, 1.0f);
    f.t = 6.0f;
    feeds.insert(feeds.begin(), f);
    if (feeds.size() > 6) feeds.pop_back();
}

void Game::spawnPickup(const Vec3& pos, int forceType) {
    Pickup p;
    p.pos = Vec3(pos.x, 0.28f, pos.z);
    float r = rnd01();
    p.type = forceType >= 0 ? forceType : (r < 0.55f ? 0 : 1);
    p.life = 45.0f;
    p.phase = rnd01() * 6.28f;
    pickups.push_back(p);
}

void Game::spawnSupplyDrop() {
    Vec3 f = cameraForward(false);
    Vec3 r = cameraRight();
    Vec3 p = player.pos + f * rndRange(5.0f, 10.0f) + r * rndRange(-5.0f, 5.0f);
    p.x = clampf(p.x, -32.0f, 32.0f);
    p.z = clampf(p.z, -32.0f, 32.0f);
    spawnPickup(p, 2);
    addFeed("SUPPLY DROP INBOUND", Vec3(0.55f, 0.85f, 1.0f));
    audio.play(SND_UI, 0.4f, -0.2f);
}

void Game::explode(const Vec3& pos, float radius, float maxDmg) {
    audio.playAt(SND_EXPLOSION, pos, cameraPos(), cameraRight(), 1.0f);
    alertEnemies(pos, 60.0f);

    for (int i = 0; i < 34; i++) {
        Particle p;
        p.pos = pos + Vec3(rndRange(-0.3f, 0.3f), rndRange(-0.2f, 0.4f), rndRange(-0.3f, 0.3f));
        Vec3 d = normalize(Vec3(rndRange(-1, 1), rndRange(-0.1f, 1.2f), rndRange(-1, 1)));
        p.vel = d * rndRange(2.0f, 13.0f);
        p.color = Vec3(1.0f, rndRange(0.25f, 0.7f), 0.10f);
        p.life = p.maxLife = rndRange(0.25f, 0.9f);
        p.size0 = rndRange(0.4f, 0.9f);
        p.size1 = rndRange(1.0f, 2.0f);
        p.alpha = 1.0f;
        p.gravity = 2.0f;
        p.drag = 2.4f;
        p.additive = 1;
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 26; i++) {
        Particle p;
        p.pos = pos + Vec3(rndRange(-0.6f, 0.6f), rndRange(0.0f, 1.0f), rndRange(-0.6f, 0.6f));
        p.vel = Vec3(rndRange(-2, 2), rndRange(0.5f, 4.0f), rndRange(-2, 2));
        p.color = Vec3(rndRange(0.08f, 0.16f), rndRange(0.07f, 0.14f), rndRange(0.06f, 0.12f));
        p.life = p.maxLife = rndRange(1.4f, 3.2f);
        p.size0 = rndRange(0.6f, 1.2f);
        p.size1 = rndRange(2.2f, 3.6f);
        p.alpha = 0.5f;
        p.gravity = -0.35f;
        p.drag = 1.3f;
        p.additive = 0;
        p.rot = rnd01() * 6.28f;
        p.rotVel = rndRange(-1, 1);
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 22; i++) {
        Particle p;
        p.pos = pos;
        p.vel = Vec3(rndRange(-9, 9), rndRange(2, 12), rndRange(-9, 9));
        p.color = Vec3(1.0f, 0.8f, 0.45f);
        p.life = p.maxLife = rndRange(0.3f, 0.8f);
        p.size0 = 0.04f;
        p.size1 = 0.02f;
        p.alpha = 1.0f;
        p.gravity = 10.0f;
        p.additive = 1;
        fx.ps.push_back(p);
    }

    LightFx lf;
    lf.pos = pos;
    lf.color = Vec3(1.0f, 0.52f, 0.18f);
    lf.radius = 18.0f;
    lf.t = lf.maxT = 0.55f;
    lightFx.push_back(lf);

    float pd = length(player.pos - pos);
    player.shake = std::min(1.2f, player.shake + clampf(1.0f - pd / 24.0f, 0.0f, 1.0f) * 0.9f);

    for (auto& e : enemies) {
        if (!e.alive) continue;
        float d = length(e.pos - pos);
        if (d < radius) {
            float dmg = maxDmg * (1.0f - d / radius);
            damageEnemy(e, dmg, false, e.pos + Vec3(0, 1.0f, 0));
        }
    }
    float pr = radius * (7.0f / 8.0f);
    if (pd < pr && state == ST_PLAY) {
        damagePlayer(maxDmg * (58.0f / 165.0f) * (1.0f - pd / pr), pos);
    }
}

void Game::damageEnemy(Enemy& e, float dmg, bool head, const Vec3& hitPos) {
    if (!e.alive) return;
    if (net.active() && !net.isHost()) net.hitBot(e.netId, dmg, head);
    e.health -= dmg;
    e.hitFlash = 0.12f;
    addImpact(hitPos, normalize(hitPos - cameraPos()), true);
    enemyHitReact(e, dmg, head, hitPos);                 // flinch direction / leg limp / headshot snap / pain voice (game_ai.cpp)
    if (e.health <= 0.0f) {
        e.alive = false;
        e.deathTime = 0;
        e.deathRoll = rndRange(-0.35f, 0.35f);
        enemyDeathReact(e, head, hitPos);                // death variant from hit direction, ground fit, death voice (game_ai.cpp)
        if (creditKill) {
            kills++;
            netKills++;
            if (head) headshots++;
            score += (head ? 150 : 100) + wave * 5;
        }
        static const int deadFaces[6] = {7, 8, 9, 10, 16, 19};
        e.faceId = deadFaces[(int)(rnd01() * 6.0f) % 6];
        addFeed((head ? std::string("HEADSHOT - ") : std::string("HOSTILE DOWN - ")) + FACE_NAMES[e.faceId],
                head ? Vec3(1.0f, 0.75f, 0.2f) : Vec3(0.85f, 0.9f, 0.95f));
        audio.playAt(head ? SND_HEADSHOT : SND_HIT, e.pos, cameraPos(), cameraRight(), 0.75f);
        float drop = rnd01();
        if (drop < 0.32f) spawnPickup(e.pos, 0);
        else if (drop < 0.42f) spawnPickup(e.pos, 1);
        else if (drop < 0.50f) spawnPickup(e.pos, 2);
    } else {
        audio.playAt(head ? SND_HEADSHOT : SND_HIT, e.pos, cameraPos(), cameraRight(), 0.55f);
    }
}

void Game::damagePlayer(float dmg, const Vec3& source) {
    if (state != ST_PLAY || player.health <= 0) return;
    player.health -= dmg;
    player.lastDamage = 0;
    player.damageFlash = std::min(1.0f, player.damageFlash + 0.65f);
    player.shake = std::min(1.0f, player.shake + 0.24f);
    audio.play(SND_HURT, 0.55f);
    Vec3 d = normalize(source - cameraPos());
    Vec3 f = cameraForward(false);
    Vec3 r = cameraRight();
    float ang = std::atan2(dot(d, r), dot(d, f));
    dmgInds.push_back({ang, 1.4f});
    if (player.health <= 0) killPlayer();
}

void Game::killPlayer() {
    if (state == ST_DEAD) return;
    player.health = 0;
    netDeaths++;
    player.deathTimer = 0;
    state = ST_DEAD;
    captureMouse(false);
    audio.play(SND_HURT, 0.9f);
    logLine("Player killed on wave %d, score %d", wave, score);
}

void Game::updateGrenades(float dt) {
    for (auto& g : grenadesList) {
        if (!g.alive) continue;
        g.fuse -= dt;
        Vec3 prev = g.pos;
        g.vel.y -= 15.0f * dt;
        g.pos += g.vel * dt;

        if (g.pos.y < 0.12f) {
            g.pos.y = 0.12f;
            if (g.vel.y < -0.6f) {
                g.vel.y *= -0.38f;
                g.vel.x *= 0.62f;
                g.vel.z *= 0.62f;
                audio.playAt(SND_BOUNCE, g.pos, cameraPos(), cameraRight(), 0.55f);
            } else {
                g.vel.y = 0;
            }
        }

        for (auto& b : colliders) {
            bool vy = (g.pos.y + 0.12f > b.mn.y && g.pos.y - 0.12f < b.mx.y);
            if (!vy) continue;
            if (g.pos.x > b.mn.x - 0.12f && g.pos.x < b.mx.x + 0.12f &&
                g.pos.z > b.mn.z - 0.12f && g.pos.z < b.mx.z + 0.12f) {
                float px1 = g.pos.x - (b.mn.x - 0.12f);
                float px2 = (b.mx.x + 0.12f) - g.pos.x;
                float pz1 = g.pos.z - (b.mn.z - 0.12f);
                float pz2 = (b.mx.z + 0.12f) - g.pos.z;
                float m = std::min(std::min(px1, px2), std::min(pz1, pz2));
                if (m == px1) { g.pos.x = b.mn.x - 0.12f; g.vel.x *= -0.45f; }
                else if (m == px2) { g.pos.x = b.mx.x + 0.12f; g.vel.x *= -0.45f; }
                else if (m == pz1) { g.pos.z = b.mn.z - 0.12f; g.vel.z *= -0.45f; }
                else { g.pos.z = b.mx.z + 0.12f; g.vel.z *= -0.45f; }
                g.vel *= 0.72f;
                if (length2(g.vel) > 1.0f) audio.playAt(SND_BOUNCE, g.pos, cameraPos(), cameraRight(), 0.35f);
            }
        }

        if (g.fuse <= 0) {
            g.alive = false;
            explode(g.pos);
        }
        (void)prev;
    }
    grenadesList.erase(std::remove_if(grenadesList.begin(), grenadesList.end(),
        [](const Grenade& g) { return !g.alive; }), grenadesList.end());
}

void Game::updateCasings(float dt) {
    for (auto& c : casings) {
        c.life -= dt;
        c.vel.y -= 12.0f * dt;
        c.pos += c.vel * dt;
        if (c.pos.y < 0.02f) {
            c.pos.y = 0.02f;
            if (c.vel.y < -0.5f) {
                c.vel.y *= -0.35f;
                c.vel.x *= 0.65f;
                c.vel.z *= 0.65f;
                c.rotVel *= 0.7f;
            } else {
                c.vel.y = 0;
                c.vel.x *= 0.85f;
                c.vel.z *= 0.85f;
                c.rotVel *= 0.8f;
            }
        }
        c.rot += c.rotVel * dt;
    }
    casings.erase(std::remove_if(casings.begin(), casings.end(), [](const Casing& c) { return c.life <= 0; }), casings.end());
}

void Game::updatePickups(float dt) {
    for (auto& p : pickups) {
        p.life -= dt;
        p.phase += dt * 2.0f;
        if (length(player.pos - p.pos) < 1.5f && state == ST_PLAY) {
            if (p.type == 0) {
                for (int i = 0; i < WEAPON_COUNT; i++)
                    weapons[i].reserve = std::min(WEAPONS[i].maxReserve, weapons[i].reserve + WEAPONS[i].magSize * 3);
            } else if (p.type == 1) {
                player.health = std::min(100.0f, player.health + 35.0f);
            } else {
                for (int i = 0; i < WEAPON_COUNT; i++)
                    weapons[i].reserve = std::min(WEAPONS[i].maxReserve, weapons[i].reserve + WEAPONS[i].startReserve / 2);
                player.health = std::min(100.0f, player.health + 25.0f);
            }
            p.life = 0;
            audio.play(SND_PICKUP, 0.6f);
            addFeed(p.type == 0 ? "AMMO ACQUIRED" : (p.type == 1 ? "MEDKIT ACQUIRED" : "SUPPLIES ACQUIRED"), Vec3(0.5f, 1.0f, 0.65f));
        }
    }
    pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [](const Pickup& p) { return p.life <= 0; }), pickups.end());
}

void Game::updateFX(float dt) {
    fx.update(dt);
    vmFx.update(dt);
    fx.updateDecals(dt);
}

void Game::updateWaves(float dt) {
    if ((demo && gameMode != MODE_ZOMBIE) || !hostilesEnabled || gameMode == MODE_PRACTICE) return;
    if (net.active() && !net.isHost()) return;

    if (gameMode == MODE_DEATHMATCH) {
        if (kills >= killGoal) {
            if (!matchWon) { matchWon = true; matchOver = true; bannerTimer = 6.0f; }
            return;
        }
        spawnTimer -= dt;
        int cap = std::min(6 + (int)difficulty, 12);
        if (spawnTimer <= 0 && aliveEnemies() < cap) {
            spawnEnemy();
            spawnTimer = rndRange(0.85f, 1.9f) * difficultyReaction;
        }
        return;
    }

    if (gameMode == MODE_ZOMBIE) {
        if (wave <= 0) return;
        if (toSpawn > 0) {
            spawnTimer -= dt;
            int cap = std::min(9 + wave * 2, 26);
            if (spawnTimer <= 0 && aliveEnemies() < cap) {
                spawnZombie();
                toSpawn--;
                spawnTimer = rndRange(0.22f, 0.75f);
            }
        } else if (aliveEnemies() == 0) {
            if (!waveClear) {
                waveClear = true;
                waveClearTimer = 6.0f;
                bannerTimer = 4.0f;
                score += 300 + wave * 100;
                for (int i = 0; i < WEAPON_COUNT; i++)
                    weapons[i].reserve = std::min(WEAPONS[i].maxReserve, weapons[i].reserve + WEAPONS[i].startReserve / 3);
                player.health = std::min(100.0f, player.health + 25.0f);
                addFeed("ROUND SURVIVED - RESUPPLIED", Vec3(0.55f, 0.95f, 0.55f));
                audio.play(SND_PICKUP, 0.6f);
            }
            waveClearTimer -= dt;
            if (waveClearTimer <= 0) startWave();
        }
        return;
    }

    if (wave <= 0) return;
    if (toSpawn > 0) {
        spawnTimer -= dt;
        int cap = std::min(4 + wave, 10);
        if (spawnTimer <= 0 && aliveEnemies() < cap) {
            spawnEnemy();
            toSpawn--;
            spawnTimer = rndRange(0.65f, 1.45f);
        }
    } else if (aliveEnemies() == 0) {
        if (!waveClear) {
            waveClear = true;
            waveClearTimer = 3.2f;
            bannerTimer = 3.0f;
            score += 150 + wave * 50;
            for (int i = 0; i < 4; i++)
                weapons[i].reserve = std::min(WEAPONS[i].maxReserve, weapons[i].reserve + WEAPONS[i].startReserve / 4);
            player.health = std::min(100.0f, player.health + 20.0f);
            addFeed("SECTOR CLEARED - RESUPPLIED", Vec3(0.45f, 0.9f, 1.0f));
            audio.play(SND_PICKUP, 0.6f);
        }
        waveClearTimer -= dt;
        if (waveClearTimer <= 0) startWave();
    }
}

void Game::updateTimers(float dt) {
    player.lastDamage += dt;
    player.damageFlash = std::max(0.0f, player.damageFlash - dt * 1.7f);
    player.shake = std::max(0.0f, player.shake - dt * 1.35f);
    vmFlash = std::max(0.0f, vmFlash - dt);
    muzzleLightT = std::max(0.0f, muzzleLightT - dt);
    hitmarker = std::max(0.0f, hitmarker - dt);
    bannerTimer = std::max(0.0f, bannerTimer - dt);

    for (auto& f : feeds) f.t -= dt;
    feeds.erase(std::remove_if(feeds.begin(), feeds.end(), [](const FeedEntry& f) { return f.t <= 0; }), feeds.end());
    for (auto& d : dmgInds) d.t -= dt;
    dmgInds.erase(std::remove_if(dmgInds.begin(), dmgInds.end(), [](const DamageInd& d) { return d.t <= 0; }), dmgInds.end());
    for (auto& l : lightFx) l.t -= dt;
    lightFx.erase(std::remove_if(lightFx.begin(), lightFx.end(), [](const LightFx& l) { return l.t <= 0; }), lightFx.end());

    if (audio.ready()) audio.setAmbientVolume(state == ST_PLAY ? 0.12f : 0.075f);
}

Vec3 Game::cameraPos() const {
    if (freecam) return freecamPos;
    float bob = std::sin(player.bobPhase * 2.0f) * 0.022f * player.camBob;
    float side = std::cos(player.bobPhase) * 0.014f * player.camBob;
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    Vec3 p = player.pos;
    p.y += player.eye + bob - player.landDip + player.camStep;
    p += right * side;
    if (player.shake > 0.0f) {
        p.x += std::sin(gameTime * 71.0f) * player.shake * 0.018f;
        p.y += std::cos(gameTime * 83.0f) * player.shake * 0.014f;
        p.z += std::sin(gameTime * 67.0f + 1.3f) * player.shake * 0.018f;
    }
    return p;
}

Vec3 Game::cameraForward(bool includeShake) const {
    float yaw = player.yaw + player.recoilYaw;
    float pitch = player.pitch + player.recoilPitch;
    if (freecam) { yaw = freecamYaw; pitch = freecamPitch; }
    if (includeShake && player.shake > 0.0f) {
        yaw += std::sin(gameTime * 57.0f) * player.shake * 0.007f;
        pitch += std::cos(gameTime * 63.0f) * player.shake * 0.006f;
    }
    float cp = std::cos(pitch);
    return normalize(Vec3(-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp));
}

Vec3 Game::cameraRight() const {
    float yaw = player.yaw + player.recoilYaw;
    if (freecam) yaw = freecamYaw;
    return Vec3(std::cos(yaw), 0, -std::sin(yaw));
}

Vec3 Game::cameraUp() const {
    Vec3 f = cameraForward(false);
    Vec3 r = cameraRight();
    return normalize(cross(r, f));
}

float Game::currentFov() const {
    // world FOV: hip FOV (with the sprint kick) -> the weapon's zoom FOV, on the same eased ADS value as the gun pose
    return lerpf(vm.fovBase, vm.zoomFov, adsCurve(adsT));
}

void Game::updatePointLights() {
    pointCount = 0;
    auto add = [&](const Vec3& p, const Vec3& c, float radius) {
        if (pointCount >= 12) return;
        int i = pointCount++;
        pointPos[i * 4 + 0] = p.x;
        pointPos[i * 4 + 1] = p.y;
        pointPos[i * 4 + 2] = p.z;
        pointPos[i * 4 + 3] = radius;
        pointColor[i * 3 + 0] = c.x;
        pointColor[i * 3 + 1] = c.y;
        pointColor[i * 3 + 2] = c.z;
    };
    for (size_t i = 0; i < lamps.size(); i++) {
        float flicker = 0.82f + 0.18f * std::sin(gameTime * 6.0f + (float)i * 2.7f);
        add(lamps[i].pos, lamps[i].color * flicker, 9.0f);
    }
    if (muzzleLightT > 0) {
        float k = muzzleLightT / 0.065f;
        add(muzzleLightPos, Vec3(1.0f, 0.62f, 0.22f) * (0.95f * k), 7.0f);
    }
    for (auto& l : lightFx) {
        float k = clampf(l.t / l.maxT, 0.0f, 1.0f);
        add(l.pos, l.color * k, l.radius);
    }
}
