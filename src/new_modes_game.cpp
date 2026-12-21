// Phase 3 new fun modes: Game glue (host checks, kits, markers, HUD, bots).
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

bool Game::infectedFormOn(int id) const {
    // Narrow helper: creature body/claw presentation only. Infection
    // abilities stay gated on infectionOn() and never leak into EVOLVE!.
    if (infectionInfected(id)) return true;
    if (convoyAmbusher(id)) return true;   // Phase 6: ambushers are infected forms
    if (!evolveOn()) return false;
    const auto* p = pvpm.find(id);
    return p && p->present;
}

void Game::nmApplyKit() {
    if (skyfallOn()) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        weapons[W_FLINTKNOCK].mag = WEAPONS[W_FLINTKNOCK].magSize;
        weapons[W_FLINTKNOCK].reserve = 999;   // the shove never runs dry
        curWeapon = lastWeapon = W_FLINTKNOCK;
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_FLINTKNOCK, W_FLINTKNOCK, -1, {}};
        prt.spawnApplied = true;
    } else if (convoyOn() && convoyAmbusher(pvpLocalId())) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        curWeapon = lastWeapon = W_DEAGLE;   // empty hands: melee is the claw
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_DEAGLE, W_DEAGLE, -1, {}};
        prt.spawnApplied = true;
    } else if (evolveOn()) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        curWeapon = lastWeapon = W_DEAGLE;   // empty hands: melee is the claw
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_DEAGLE, W_DEAGLE, -1, {}};
        prt.spawnApplied = true;
    }
    // Loot Run keeps the normal kit (mutators included); Prop Panic and
    // Derby kits come from the Hunt / Death Race issue paths.
}

void Game::nmUpdate(float dt) {
    if (!newModeOn() || pvpm.over) return;
    const bool authority = !net.active() || net.isHost();
    if (authority && skyfallOn()) {
        // Ring-out: host checks every living body against the kill height.
        for (auto& p : pvpm.pl) {
            if (!p.present || !p.alive) continue;
            const float y = p.id == pvpLocalId() ? player.pos.y : p.pos.y;
            if (!newmodes::skyRingOut(Vec3(0, y, 0))) continue;
            const int credit = pvpm.nmRingOutCredit(p.id);
            const NmPlayer* q = pvpm.nm.find(p.id);
            const int weapon = credit >= 0 && q ? q->lastKnockWeapon : -1;
            p.health = 0;
            pvpHandleKill(credit, p.id, false, weapon);
            pvpSyncVitals(p.id, true, p.pos);
        }
    }
    if (authority && propPanicOn()) {
        pvpm.nmTick(dt);   // hide timer + taunt schedule (Hunt owns the clock)
        // Wrong-shot penalty: every hunter's shots that hit nobody cost
        // health (Phase 5 multi-hunter tracks each hunter separately).
        if (hunt.fighting()) {
            const std::vector<int> hunters = hunt.hunterIds.empty()
                ? std::vector<int>{hunt.hunterId} : hunt.hunterIds;
            for (int hunter : hunters) {
                const auto* hp = pvpm.find(hunter);
                if (!hp || !hp->alive) continue;
                auto& seen = p5.wrongShots[hunter];
                if (seen.first == 0 && seen.second == 0) {
                    seen = {hp->shots, hp->hits};
                } else if (hp->shots > seen.first) {
                    const int missed = (hp->shots - seen.first) - (hp->hits - seen.second);
                    seen = {hp->shots, hp->hits};
                    if (missed > 0) {
                        auto* target = pvpm.find(hunter);
                        target->health = std::max(0.f, target->health - missed * newmodes::PROP_WRONG_SHOT);
                        if (target->health <= 0) { huntOnFatal(hunter); pvpHandleKill(-1, hunter, false); }
                        pvpSyncVitals(hunter, true, target->pos);
                        if (hunter == pvpLocalId())
                            addFeed("WRONG SHOT -" + std::to_string(missed * (int)newmodes::PROP_WRONG_SHOT) + " HP", {1, .45f, .3f});
                    }
                }
            }
        }
    }
    // Mode events -> feed / progression (authority and clients both see the
    // host's events through the snapshot-driven state where replicated;
    // feed lines are local flavour, never authority).
    for (const auto& ev : pvpm.nm.events) {
        const int me = pvpLocalId();
        switch (ev.type) {
            case NmEvent::LOOT_BANK:
                if (ev.a == me) { addFeed("BANKED " + std::to_string(ev.b) + " LOOT", {.45f, 1, .55f}); progObjective(); }
                break;
            case NmEvent::LOOT_SNATCH:
                if (ev.a == me) addFeed("SNATCHED LOOT", {1, .85f, .4f});
                if (ev.b == me) addFeed("YOUR LOOT WAS SNATCHED", {1, .45f, .3f});
                break;
            case NmEvent::EVOLVE_PROMOTE:
                if (ev.a == me) addFeed(std::string("EVOLVED: ") + newmodes::evolveName(ev.b), {.65f, 1, .5f});
                break;
            case NmEvent::EVOLVE_DEMOTE:
                if (ev.a == me) addFeed(std::string("DEMOTED: ") + newmodes::evolveName(ev.b), {1, .5f, .35f});
                break;
            case NmEvent::PROP_HIDE_END:
                addFeed("THE HUNTER IS LOOSE", {1, .6f, .3f});
                break;
            case NmEvent::PROP_TAUNT:
                if (ev.a == me) addFeed("TAUNT! YOU ARE REVEALED", {1, .8f, .35f});
                break;
            default: break;
        }
    }
    pvpm.nm.events.clear();
}

void Game::nmDrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    const float bob = std::sin(pvpm.t * 3.0f) * 0.08f;
    if (lootRunOn() && pvpm.rules && !pvpm.rules->points.empty()) {
        for (const auto& item : pvpm.nm.loot) {
            box(item.pos + Vec3(0, 0.55f + bob, 0), Vec3(0.42f, 0.42f, 0.42f), Vec3(2.6f, 1.9f, 0.35f));
            box(item.pos + Vec3(0, 0.55f + bob, 0), Vec3(0.5f, 0.1f, 0.5f), Vec3(0.4f, 0.3f, 0.1f));
        }
        const PvpPoint& zone = pvpm.rules->points[pvpm.nm.extractPoint % (int)pvpm.rules->points.size()];
        const float r = std::max(3.f, zone.radius);
        for (int i = 0; i < 8; i++) {
            const float a = i * PI / 4 + pvpm.t * .4f;
            box(zone.pos + Vec3(std::cos(a) * r, 1.1f, std::sin(a) * r), Vec3(0.14f, 2.2f, 0.14f), Vec3(0.3f, 2.4f, 0.8f));
        }
        box(zone.pos + Vec3(0, 2.6f + bob, 0), Vec3(0.5f, 0.5f, 0.5f), Vec3(0.3f, 2.4f, 0.8f));
        // Revealed carriers get a beacon everyone can see.
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || pvpm.nmCarry(p.id) <= 0 || !pvpm.nmRevealed(p.id)) continue;
            box(p.pos + Vec3(0, 2.4f, 0), Vec3(0.3f, 0.3f, 0.3f), Vec3(2.8f, 0.5f, 0.4f));
        }
    }
    if (derbyOn()) {
        for (int i = 0; i < newmodes::DERBY_NITRO_COUNT; i++) {
            const bool ready = race.cars[0].pickupTimers[i] <= 0 && race.cars[1].pickupTimers[i] <= 0;
            if (!ready) continue;
            box(newmodes::derbyNitro(i) + Vec3(0, 0.7f + bob, 0), Vec3(0.55f, 0.55f, 0.55f), Vec3(0.3f, 1.4f, 2.8f));
        }
    }
    if (propPanicOn() && hunt.hunter(pvpLocalId())) {
        // Taunt reveals: a beacon over props that just gave themselves away.
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || p.team != 0 || !pvpm.nmRevealed(p.id)) continue;
            box(p.pos + Vec3(0, 2.2f, 0), Vec3(0.34f, 0.34f, 0.34f), Vec3(2.8f, 1.6f, 0.3f));
        }
    }
}

void Game::nmHud() {
    if (!newModeOn() || pvpm.over) return;
    const auto* me = pvpm.find(pvpLocalId());
    if (!me) return;
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    std::string line;
    if (skyfallOn())
        line = "RING-OUTS " + std::to_string(me->score) + " / " + std::to_string(newmodes::SKY_TARGET) +
               " - FLINT-KNOCK + DROPKICK";
    else if (lootRunOn()) {
        const int carry = pvpm.nmCarry(me->id);
        const NmPlayer* q = pvpm.nm.find(me->id);
        line = "BANKED " + std::to_string(me->score) + " / " + std::to_string(newmodes::LOOT_TARGET) +
               " - CARRYING " + std::to_string(carry) + "/3" +
               (carry > 0 ? (q && q->extractProg > 0 ? " - EXTRACTING..." : " - REACH THE GREEN ZONE") : " - GRAB THE GOLD LOOT");
    } else if (evolveOn()) {
        const int stage = me->evolutionStage;
        line = std::string(newmodes::evolveName(stage)) + " - FORM " + std::to_string(stage + 1) + "/5" +
               (stage >= newmodes::EVOLVE_STAGES - 1 ? " - FINAL FORM: ONE KILL WINS"
                                                     : std::string(" - KILL TO BECOME ") + newmodes::evolveName(stage + 1));
    } else if (propPanicOn()) {
        int propsLeft = 0;
        for (const auto& p : pvpm.pl) if (p.present && p.alive && p.team == 0) propsLeft++;
        if (pvpm.nm.hidePhase)
            line = "HIDE! HUNTER RELEASED IN " + std::to_string((int)std::ceil(pvpm.nm.phaseLeft)) + "S";
        else if (hunt.hunter(me->id))
            line = "HUNT THE PROPS - " + std::to_string(propsLeft) + " LEFT - WRONG SHOTS COST HP";
        else {
            const NmPlayer* q = pvpm.nm.find(me->id);
            line = "SURVIVE - " + std::to_string(propsLeft) + " PROPS LEFT - DISGUISES " +
                   std::to_string(q ? q->charges : newmodes::PROP_DISGUISE_CHARGES);
        }
    } else if (derbyOn()) {
        if (race.derbyFfa) {
            int leader = 0;
            for (int t = 0; t < race.carCount; t++) leader = std::max(leader, race.cars[t].score);
            line = "YOUR DESTRUCTIONS " + std::to_string(me->score) + " - LEADER " +
                   std::to_string(leader) + " - FIRST TO " + std::to_string(newmodes::DERBY_TARGET);
        } else
            line = "DESTRUCTIONS " + std::to_string(pvpm.teamScore[0]) + " - " + std::to_string(pvpm.teamScore[1]) +
                   " - FIRST TO " + std::to_string(newmodes::DERBY_TARGET);
    }
    if (!line.empty())
        hud.centered(fontSmall, cx, 64 * ui, .34f * ui, {.92f, .95f, .9f, .95f}, line);
}
