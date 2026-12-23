// SKYFALL Game glue: ring-outs, kit, shove and HUD.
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
    if (net.active() && !net.isHost()) return;
    const int me = pvpLocalId();
    std::vector<int> fallen;
    for (auto& p : pvpm.pl) {
        // A granted respawn is applied later in the frame; until then the local
        // body is still down in the fog from the previous life. A LAN peer
        // likewise reports its old body until it acknowledges the new life.
        const auto* peer = p.id == me ? nullptr : net.findById(p.id);
        if (!p.present || !p.alive || (p.id == me && p.life != pvpAppliedLife) || (peer && peer->ownerLife != p.life)) continue;
        const Vec3 pos = p.id == me ? player.pos : p.pos;
        if (sky::ringOut(pos)) fallen.push_back(p.id);
    }
    for (int id : fallen) {
        if (pvpm.over) break;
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

// Nothing is drawn over the arena: the level mesh is the whole platform.
void Game::skyfallDrawWorld() {}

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
    if (!me->alive) return;
    const float edge = sky::RADIUS - std::sqrt(player.pos.x * player.pos.x + player.pos.z * player.pos.z);
    if (edge >= 0 && edge < 2.5f)
        hud.centered(fontSmall, cx, 112 * ui, .38f * ui, {1, .75f, .3f, 1}, "EDGE " + std::to_string((int)std::lround(edge)) + "M AWAY");
}
