// SKYFALL Game glue: ring-outs, shrinking deck, kit, shove, markers and HUD.
#include "game.h"
#include "hud_layout.h"
#include "skyfall.h"
#include <algorithm>
#include <cmath>

// The Flint-Knock is the whole inventory and its ball supply never runs dry.
void Game::skyfallLoadout() {
    for (auto& w : weapons) w.mag = w.reserve = 0;
    weapons[W_FLINTKNOCK].mag = WEAPONS[W_FLINTKNOCK].magSize;
    weapons[W_FLINTKNOCK].reserve = 999;
    curWeapon = lastWeapon = W_FLINTKNOCK;
    grenades = flashGren = smokeGren = 0;
    carry = loadout::Carry();
    carry.restricted = true;
    carry.guns[0] = W_FLINTKNOCK;
    prt.spawnApplied = true;
}

// Host/offline: an accepted melee hit shoves like the Flint-Knock does.
void Game::skyfallShove(int attacker, int victim) {
    const auto* a = pvpm.find(attacker);
    const auto* v = pvpm.find(victim);
    if (!a || !v) return;
    const Vec3 to = v->pos - a->pos;
    for (auto& body : enemies) if (body.pvpBotId == victim) { flintKnockEnemy(body, to, length(to)); return; }
    flintLaunchVictim(victim, flint::enemyKnockback(to, flint::enemyScale(length(to))), a->pos);
}

void Game::skyfallUpdate(float) {
    if (!skyfallOn() || pvpm.over) return;
    knives = 0;   // knives do nothing here, so the HUD must not offer them
    const int stage = sky::stageAt(pvpm.t);
    if (skyfallEpoch != pvpm.epoch) { skyfallEpoch = pvpm.epoch; skyfallStage = stage; skyfallOutside.clear(); }
    if (stage > skyfallStage) {
        addFeed("PLATFORM SHRINKING", Vec3(1, .6f, .3f));
        audio.play(SND_WAVE_START, .5f, 0, .8f);
    }
    skyfallStage = stage;
    if (net.active() && !net.isHost()) return;
    const int me = pvpLocalId();
    const float radius = pvpm.skyfallRadius();
    std::vector<int> fallen;
    for (auto& p : pvpm.pl) {
        // A granted respawn is applied later in the frame; until then the local
        // body is still down in the fog from the previous life. A LAN peer
        // likewise reports its old body until it acknowledges the new life.
        const auto* peer = p.id == me ? nullptr : net.findById(p.id);
        if (!p.present || !p.alive || (p.id == me && p.life != pvpAppliedLife) || (peer && peer->ownerLife != p.life)) {
            skyfallOutside.erase(p.id);
            continue;
        }
        const Vec3 pos = p.id == me ? player.pos : p.pos;
        if (sky::ringOut(pos)) { fallen.push_back(p.id); continue; }
        // The deck outside the ring is gone: short grace, then ring-out.
        if (!sky::outside(pos, radius + .3f) || pos.y >= sky::PLATFORM_Y + 2.5f) { skyfallOutside.erase(p.id); continue; }
        const auto entry = skyfallOutside.emplace(p.id, pvpm.t).first;
        if (pvpm.t - entry->second >= sky::OUTSIDE_GRACE) fallen.push_back(p.id);
    }
    for (int id : fallen) {
        if (pvpm.over) break;
        skyfallOutside.erase(id);
        auto* victim = pvpm.find(id);
        const int credit = pvpm.skyfallCredit(id), weapon = credit >= 0 ? victim->knockWeapon : -1;
        victim->health = 0;
        pvpHandleKill(credit, id, false, weapon);
        victim = pvpm.find(id);
        pvpSyncVitals(id, true, victim->pos);
        const auto* k = credit >= 0 ? pvpm.find(credit) : nullptr;
        const std::string score = k ? std::to_string(k->score) + "/" + std::to_string(pvpm.rules->scoreLimit[PVP_SKYFALL]) : "";
        if (credit == me) addFeed("RING-OUT! " + score, {.45f, 1, .55f});
        else if (id == me) addFeed(k ? "KNOCKED OFF THE PLATFORM" : "YOU FELL OFF", {1, .5f, .35f});
        else if (k) addFeed(k->name + " RING-OUT - " + score, {.8f, .85f, .9f});
    }
}

void Game::skyfallDrawWorld() {
    if (!skyfallOn()) return;
    sceneShader.set1i("uUseTex", 0);
    const float r = pvpm.skyfallRadius();
    if (r < sky::RADIUS - .1f) {
        // Paint the dead annulus so the shrink reads on the floor itself.
        const float mid = (r + sky::RADIUS) * .5f, radial = sky::RADIUS - r;
        sceneShader.set3f("uBaseColor", Vec3(.30f, .05f, .05f));
        for (int i = 0; i < 48; i++) {
            const float a = 2 * PI * i / 48.f;
            sceneShader.setMat4("uModel", Mat4::translation(Vec3(std::sin(a) * mid, sky::PLATFORM_Y + .03f, std::cos(a) * mid)) *
                                Mat4::rotationY(a) * Mat4::scaling(Vec3(2 * PI * mid / 48.f + .15f, .06f, radial + .2f)));
            cubeMesh.draw();
        }
    }
    // Safe ring: amber pillars, red while the next shrink is announced.
    sceneShader.set3f("uBaseColor", sky::warnIn(pvpm.t) >= 0 ? Vec3(2.8f, .4f, .25f) : Vec3(2.2f, 1.4f, .3f));
    for (int i = 0; i < 36; i++) {
        const float a = i * PI / 18.f;
        sceneShader.setMat4("uModel", Mat4::translation(Vec3(std::cos(a) * r, sky::PLATFORM_Y + 1.1f, std::sin(a) * r)) *
                            Mat4::scaling(Vec3(.16f, 2.2f, .16f)));
        cubeMesh.draw();
    }
}

void Game::skyfallDrawHud() {
    if (!skyfallOn() || pvpm.over) return;
    const auto* me = pvpm.find(pvpLocalId());
    if (!me) return;
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    int leader = 0;
    for (const auto& p : pvpm.pl) if (p.present) leader = std::max(leader, p.score);
    const int limit = pvpm.rules ? pvpm.rules->scoreLimit[PVP_SKYFALL] : sky::TARGET;
    hud.centered(fontSmall, cx, 64 * ui, .34f * ui, {.92f, .95f, .9f, .95f},
                 "RING-OUTS " + std::to_string(me->score) + " / " + std::to_string(limit) + " - LEADER " + std::to_string(leader));
    const float radius = pvpm.skyfallRadius(), warn = sky::warnIn(pvpm.t);
    if (warn >= 0)
        hud.centered(fontSmall, cx, 88 * ui, .36f * ui, {1, .55f, .35f, 1},
                     "PLATFORM SHRINKS IN " + std::to_string((int)std::ceil(warn)) + "S - GET INSIDE THE RING");
    else if (radius < sky::RADIUS - .1f)
        hud.centered(fontSmall, cx, 88 * ui, .34f * ui, {.92f, .95f, .9f, .95f},
                     "SAFE RING " + std::to_string((int)std::lround(radius)) + "M");
    if (!me->alive) return;
    const float edge = radius - std::sqrt(player.pos.x * player.pos.x + player.pos.z * player.pos.z);
    if (edge < 0) hud.centered(fontSmall, cx, 112 * ui, .38f * ui, {1, .35f, .25f, 1}, "OUTSIDE THE RING - GET BACK IN!");
    else if (edge < 2.5f)
        hud.centered(fontSmall, cx, 112 * ui, .38f * ui, {1, .75f, .3f, 1}, "EDGE " + std::to_string((int)std::lround(edge)) + "M AWAY");
}
