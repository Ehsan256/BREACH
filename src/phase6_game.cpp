// Phase 6 Game glue: BLACK BOX / CONVOY AMBUSH presentation, Mutation
// Draft UI + LAN requests, dynamic-event feed/effects. Pure rules and
// host match logic live in phase6.cpp (docs/PHASE6.md).
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

const p6::MutationStacks& Game::p6Stacks(int playerId) const {
    static const p6::MutationStacks none;
    auto it = p6local.stacks.find(playerId);
    return it == p6local.stacks.end() ? none : it->second;
}
float Game::p6DraftDamageScale(bool melee) const {
    if (!matchApplied.mutationDraft) return 1.f;
    const auto& s = p6Stacks(pvpLocalId());
    return melee ? p6::mutMeleeScale(s) : p6::mutDamageScale(s);
}

void Game::p6DraftOpen(int wave) {
    if (!matchApplied.mutationDraft) return;
    if (gameMode != MODE_ZOMBIE && gameMode != MODE_GAUNTLET) return;
    p6local.draftWave = wave;
    p6local.draftSeed = 0x51ab3u ^ (unsigned)(mapIndex * 131u);
    p6local.draftUntil = gameTime + p6::DRAFT_SECONDS;
    p6local.draftPicked = false;
    addFeed("MUTATION DRAFT - PRESS 7 / 8 / 9", Vec3(.65f, 1, .5f));
    // Bots auto-pick immediately (deterministic weighted choice).
    for (const auto& slot : botRoster) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, wave, slot.id, offer);
        p6DraftPick(slot.id, wave, offer[p6::draftBotPick(p6local.draftSeed, wave, slot.id)], false);
    }
}

bool Game::p6DraftPick(int playerId, int wave, int mut, bool fromNet) {
    if (!matchApplied.mutationDraft || mut < 0 || mut >= p6::MUT_COUNT) return false;
    if (wave != p6local.draftWave) return false;
    if (!p6::draftOfferContains(p6local.draftSeed, wave, playerId, mut)) return false;
    auto& stacks = p6local.stacks[playerId];
    if (stacks.total() >= wave) return false;   // one pick per wave, ever
    stacks.n[mut]++;
    if (playerId == pvpLocalId()) {
        p6local.draftPicked = true;
        if (mut == p6::MUT_HEALTH) player.health = std::min(p6::mutMaxHealth(stacks), player.health + 25.f);
        if (mut == p6::MUT_ARMOR) player.armor = std::min(100.f, player.armor + 25.f);
        if (mut == p6::MUT_AMMO)
            for (int w = 0; w < WEAPON_COUNT; w++)
                if (weapons[w].reserve >= 0) weapons[w].reserve = std::max(weapons[w].reserve, WEAPONS[w].magSize * 6);
        addFeed(std::string("MUTATION: ") + p6::mutationName(mut), Vec3(.65f, 1, .5f));
        audio.play(SND_UI, .5f);
    }
    (void)fromNet;
    return true;
}

void Game::p6Update(float dt) {
    const bool authority = !net.active() || net.isHost();
    if (net.isHost()) {
        for (auto it = net.evModeIn.begin(); it != net.evModeIn.end();) {
            const std::string& line = it->line;
            if (line.rfind("MI MD ", 0) == 0) {
                std::istringstream in(line.substr(6));
                int wave, mut; std::string extra;
                if (in >> wave >> mut && !(in >> extra))
                    p6DraftPick(it->player, wave, mut, true);   // host validates the offer
                it = net.evModeIn.erase(it);
            } else ++it;
        }
    }
    // Draft input (7/8/9) + timeout auto-pick so nobody stalls a wave.
    if (!p6local.draftPicked && p6local.draftWave > 0 &&
        (gameMode == MODE_ZOMBIE || gameMode == MODE_GAUNTLET)) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, p6local.draftWave, pvpLocalId(), offer);
        for (int i = 0; i < p6::DRAFT_CHOICES; i++) {
            if (pressed['7' + i]) {
                pressed['7' + i] = false;
                if (authority) p6DraftPick(pvpLocalId(), p6local.draftWave, offer[i], false);
                else {
                    net.sendModeInput("MI MD " + std::to_string(p6local.draftWave) + " " + std::to_string(offer[i]));
                    p6DraftPick(pvpLocalId(), p6local.draftWave, offer[i], false);   // local apply; host validates same offer
                }
                break;
            }
        }
        if (!p6local.draftPicked && gameTime >= p6local.draftUntil)
            p6DraftPick(pvpLocalId(), p6local.draftWave,
                        offer[p6::draftBotPick(p6local.draftSeed, p6local.draftWave, pvpLocalId())], false);
    }
    // Regen mutation.
    if (state == ST_PLAY && player.health > 0 && matchApplied.mutationDraft) {
        const float regen = p6::mutRegenPerSec(p6Stacks(pvpLocalId()));
        if (regen > 0)
            player.health = std::min(p6::mutMaxHealth(p6Stacks(pvpLocalId())),
                                     player.health + regen * dt);
    }
    if (!pvpOn()) return;
    pvpm.eventsOn = matchApplied.dynamicEvents;
    // Host events -> feed (clients see the same state via PV P6; the
    // event banner below is snapshot-driven on every peer).
    for (const auto& ev : pvpm.p6.events) {
        const int me = pvpLocalId();
        switch (ev.type) {
            case P6Event::BB_PICKUP:
                addFeed(ev.a == me ? "YOU HAVE THE BLACK BOX - PISTOL ONLY"
                                   : "BLACK BOX TAKEN - HUNT THE MARKER", Vec3(1, .8f, .35f));
                audio.play(SND_WAVE_START, .45f, 0, 1.2f);
                break;
            case P6Event::BB_DROP: addFeed("BLACK BOX DROPPED", Vec3(1, .6f, .3f)); break;
            case P6Event::BB_RETURN: addFeed("BLACK BOX RETURNED TO MID", Vec3(.8f, .85f, .9f)); break;
            case P6Event::CV_CHECKPOINT:
                addFeed("CONVOY CHECKPOINT " + std::to_string(ev.a) + "/3 - TRUCK REPAIRED", Vec3(.45f, 1, .55f));
                audio.play(SND_WAVE_START, .5f);
                break;
            case P6Event::CV_CAR_DOWN: addFeed("ESCORT CAR WRECKED", Vec3(1, .45f, .3f)); break;
            case P6Event::CV_TRUCK_DOWN: addFeed("THE TRUCK IS DESTROYED", Vec3(1, .35f, .25f)); break;
            case P6Event::EV_WARN:
                addFeed(std::string(p6::mapEventName(ev.a)) + " IN 10S", Vec3(.55f, .8f, 1));
                audio.play(SND_UI, .5f, 0, .8f);
                break;
            case P6Event::EV_START:
                addFeed(p6::mapEventName(ev.a), Vec3(.55f, .8f, 1));
                audio.play(SND_WAVE_START, .5f, 0, .9f);
                break;
            case P6Event::EV_END: addFeed("EVENT OVER", Vec3(.8f, .85f, .9f)); break;
            case P6Event::EV_AIRDROP_TAKEN:
                if (ev.a == me) { addFeed("AIRDROP CLAIMED +60 HP +50 ARMOR", Vec3(.45f, 1, .55f)); progObjective(); }
                else addFeed("AIRDROP CLAIMED", Vec3(.8f, .85f, .9f));
                break;
        }
    }
    pvpm.p6.events.clear();
    // Storm wind pushes the local body (host state, local physics).
    if (state == ST_PLAY && pvpm.p6.evKind == p6::EV_STORM && pvpm.t < pvpm.p6.evUntil) {
        const float push = p6::eventWindPush(p6::EV_STORM);
        player.vel.x += push * dt * 2.2f;
        player.vel.z += push * dt * .8f;
    }
    (void)authority;
}

void Game::p6DrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col, float yaw = 0) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::rotationY(yaw) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    const float bob = std::sin(pvpm.t * 3.0f) * 0.08f;
    if (blackBoxOn()) {
        const Vec3 at = pvpm.p6.carrier >= 0 ? pvpm.p6.casePos + Vec3(0, 2.5f + bob, 0)
                                             : pvpm.p6.casePos + Vec3(0, .55f + bob, 0);
        box(at, Vec3(.62f, .42f, .62f), Vec3(.12f, .12f, .14f));            // the case
        box(at + Vec3(0, .26f, 0), Vec3(.66f, .08f, .66f), Vec3(2.8f, .5f, .3f));
        if (pvpm.p6.carrier >= 0)   // permanent marker beacon
            box(at + Vec3(0, 2.2f, 0), Vec3(.16f, 4.4f, .16f), Vec3(2.8f, .45f, .3f));
        else
            box(at + Vec3(0, 1.6f, 0), Vec3(.12f, 3.2f, .12f), Vec3(2.6f, 1.9f, .35f));
    }
    if (convoyOn()) {
        const Vec3 t = pvpm.p6.truckPos;
        const float yaw = pvpm.p6.truckYaw;
        const float hpFrac = std::max(0.f, pvpm.p6.truckHp / p6::CV_TRUCK_HP);
        box(t + Vec3(0, 1.15f, 0), Vec3(2.3f, 2.3f, 6.4f), Vec3(.32f, .38f, .3f), yaw);       // cargo bed
        box(t + Vec3(-std::sin(yaw) * 3.9f, .95f, -std::cos(yaw) * 3.9f),
            Vec3(2.1f, 1.9f, 1.8f), Vec3(.22f, .3f, .34f), yaw);                              // cab
        box(t + Vec3(0, 2.75f, 0), Vec3(2.5f * hpFrac, .18f, .3f),
            Vec3(2.4f * (1 - hpFrac), 2.2f * hpFrac, .3f), yaw);                              // HP bar
        for (int i = 0; i < 2; i++) {   // escort cars (Death Race car state)
            const DeathRaceCar& car = pvpm.p6.cars[i];
            if (car.health <= 0) continue;
            box(car.pos + Vec3(0, .55f, 0), Vec3(1.8f, 1.1f, 4.2f), Vec3(.2f, .45f, .9f), car.yaw);
            box(car.pos + Vec3(0, 1.25f, 0), Vec3(1.6f, .5f, 2.0f), Vec3(.15f, .3f, .6f), car.yaw);
        }
        // Next checkpoint marker.
        if (pvpm.rules && pvpm.p6.checkpoint < 2 &&
            pvpm.p6.checkpoint < (int)pvpm.rules->points.size()) {
            const Vec3 cp = pvpm.rules->points[pvpm.p6.checkpoint].pos;
            box(cp + Vec3(0, 2.4f + bob, 0), Vec3(.5f, .5f, .5f), Vec3(.3f, 2.4f, .8f));
        }
    }
    if (pvpm.p6.evKind == p6::EV_AIRDROP && !pvpm.p6.evTaken && pvpm.t < pvpm.p6.evUntil) {
        box(pvpm.p6.evPos + Vec3(0, .6f + bob, 0), Vec3(.9f, .9f, .9f), Vec3(.35f, .5f, .25f));
        box(pvpm.p6.evPos + Vec3(0, 2.6f, 0), Vec3(.14f, 4.f, .14f), Vec3(.4f, 2.2f, 2.6f));
    }
}

void Game::p6Hud() {
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    // Mutation draft cards (Zombie/Gauntlet).
    if (!p6local.draftPicked && p6local.draftWave > 0 &&
        (gameMode == MODE_ZOMBIE || gameMode == MODE_GAUNTLET) && state == ST_PLAY) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, p6local.draftWave, pvpLocalId(), offer);
        const float cardW = 230 * ui, cardH = 92 * ui, gap = 14 * ui;
        const float x0 = cx - (cardW * 3 + gap * 2) * .5f, y = height * .62f;
        hud.centered(fontSmall, cx, y - 34 * ui, .4f * ui, Vec4(.65f, 1, .5f, 1),
                     "MUTATION DRAFT - WAVE " + std::to_string(p6local.draftWave) +
                     " (" + std::to_string(std::max(0, (int)std::ceil(p6local.draftUntil - gameTime))) + "S)");
        for (int i = 0; i < p6::DRAFT_CHOICES; i++) {
            const float x = x0 + i * (cardW + gap);
            hud.rect(x, y, cardW, cardH, Vec4(.02f, .05f, .03f, .82f));
            hud.rect(x, y, cardW, 3 * ui, Vec4(.4f, .95f, .45f, .95f));
            hud.centered(fontSmall, x + cardW * .5f, y + 16 * ui, .36f * ui,
                         Vec4(.92f, .95f, .9f, 1),
                         "[" + std::to_string(7 + i) + "] " + p6::mutationName(offer[i]));
            hud.centered(fontSmall, x + cardW * .5f, y + 48 * ui, .3f * ui,
                         Vec4(.75f, .85f, .75f, 1), p6::mutationDesc(offer[i]));
            const int stacks = p6Stacks(pvpLocalId()).n[offer[i]];
            if (stacks > 0)
                hud.centered(fontSmall, x + cardW * .5f, y + 70 * ui, .28f * ui,
                             Vec4(.55f, .8f, 1, 1), "STACKS: " + std::to_string(stacks));
        }
    }
    if (!pvpOn() || pvpm.over) return;
    const auto* me = pvpm.find(pvpLocalId());
    if (!me) return;
    // Blackout: the world goes dark for everyone (bots lose sight too).
    if (pvpm.p6.evKind == p6::EV_BLACKOUT && pvpm.t < pvpm.p6.evUntil)
        hud.rectTex(0, 0, (float)width, (float)height, 0, 0, 1, 1, Vec4(0, 0, .02f, .55f));
    std::string line;
    Vec4 col(.92f, .95f, .9f, .95f);
    if (blackBoxOn()) {
        int leader = 0;
        for (const auto& p : pvpm.pl) if (p.present) leader = std::max(leader, p.score);
        line = pvpm.p6.carrier == me->id
            ? "YOU HOLD THE BOX " + std::to_string(me->score) + "/" + std::to_string(p6::BB_TARGET) + " - PISTOL ONLY, MARKED"
            : "BOX " + std::to_string(me->score) + "/" + std::to_string(p6::BB_TARGET) +
              " - LEADER " + std::to_string(leader) +
              (pvpm.p6.carrier >= 0 ? " - HUNT THE MARKER" : " - GRAB THE CASE AT MID");
        if (pvpm.p6.carrier == me->id) col = Vec4(1, .8f, .35f, 1);
    } else if (convoyOn()) {
        const int hpPct = (int)std::lround(100.f * pvpm.p6.truckHp / p6::CV_TRUCK_HP);
        if (me->team == 0)
            line = "ESCORT THE TRUCK - HP " + std::to_string(hpPct) + "% - CHECKPOINT " +
                   std::to_string(pvpm.p6.checkpoint) + "/3 - " +
                   (pvpm.p6.truckContested ? "CONTESTED: CLEAR THE INFECTED"
                    : pvpm.p6.truckMoving ? "ROLLING" : "STAY NEAR THE TRUCK");
        else
            line = std::string("INFECTED AMBUSH: ") + infectionClassDef(me->infection.kind).name +
                   " - TRUCK HP " + std::to_string(hpPct) + "% - CLAW THE TRUCK/CARS";
        if (pvpm.p6.truckContested) col = Vec4(1, .55f, .35f, 1);
    }
    if (!line.empty())
        hud.centered(fontSmall, cx, 64 * ui, .34f * ui, col, line);
    if (pvpm.p6.evKind != p6::EV_NONE && pvpm.t < pvpm.p6.evUntil)
        hud.centered(fontSmall, cx, 112 * ui, .34f * ui, Vec4(.55f, .8f, 1, 1),
                     std::string(p6::mapEventName(pvpm.p6.evKind)) + " - " +
                     std::to_string(std::max(0, (int)std::ceil(pvpm.p6.evUntil - pvpm.t))) + "S");
}
