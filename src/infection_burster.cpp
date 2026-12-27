// PUTRID: the infected with no power in life. It bursts when killed and poisons the open ground around it, up to 40 m.
// The host owns the damage; every screen draws the boils, the gurgling and the cloud from the snapshot.
#include "game.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {
float burstReach(float age) { return INFECTION_BURST_RADIUS*clampf(age/INFECTION_BURST_SPREAD, 0, 1); }
}

// Looked at from above head height, so crates and cover hide nobody but walls, doors and floors do.
bool Game::infectionBurstReaches(const Vec3& from, const Vec3& to) const {
    const Vec3 a = from + Vec3(0, 1.9f, 0), delta = to + Vec3(0, 1.7f, 0) - a;
    const float distance = length(delta);
    float wall; Vec3 normal;
    return distance < .1f || !rayBallistic(a, delta/distance, distance - .05f, wall, normal);
}

void Game::infectionBurstSpawn(int victim) {
    const auto* p = pvpm.find(victim);
    if (!p || p->infection.kind != INFECTION_PUTRID || pvpm.infection.phase != INFECTION_ACTIVE || pvpm.infectionBellOn()) return;
    auto& round = pvpm.infection;
    if ((int)round.bursts.size() >= INFECTION_BURSTS) round.bursts.erase(round.bursts.begin());
    round.bursts.push_back({++round.burstSerial, infectionHostBody(victim), pvpm.t});
    infectionBroadcastState();
}

void Game::infectionBurstUpdate() {
    if (!net.isHost() || !infectionOn()) return;
    auto& bursts = pvpm.infection.bursts;
    if (pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) { bursts.clear(); return; }
    bursts.erase(std::remove_if(bursts.begin(), bursts.end(), [&](const InfectionBurst& b) {
        return pvpm.t - b.at >= INFECTION_BURST_SECONDS || b.at > pvpm.t; }), bursts.end());
    static std::unordered_map<int, float> burntAt;   // overlapping clouds never multiply the damage
    std::vector<std::pair<int, Vec3>> hit;
    for (const auto& p : pvpm.pl) {
        if (!p.present || !p.connected || !p.alive || p.team != INFECTION_SURVIVOR) continue;
        float& last = burntAt[p.id];
        if (last <= pvpm.t && pvpm.t - last < INFECTION_BURST_TICK) continue;
        const Vec3 feet = infectionHostBody(p.id);
        for (const auto& b : bursts) {
            const float x = feet.x - b.pos.x, z = feet.z - b.pos.z, reach = burstReach(pvpm.t - b.at);
            if (x*x + z*z > reach*reach || !infectionBurstReaches(b.pos, feet)) continue;
            last = pvpm.t;
            hit.push_back({p.id, b.pos});
            break;
        }
    }
    for (const auto& h : hit) {
        pvpDamage(-1, h.first, INFECTION_BURST_DPS*INFECTION_BURST_TICK, false, h.second, INFECTION_POISON_WEAPON);
        if (pvpm.over) break;
    }
}

void Game::infectionBurstPresent() {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    static int epoch = -1, seen = 0;
    static float squelchAt = 0;
    if (epoch != pvpm.epoch) { epoch = pvpm.epoch; seen = pvpm.infection.burstSerial; squelchAt = 0; }
    const Vec3 ear = cameraPos(), right = cameraRight();
    for (const auto& b : pvpm.infection.bursts) {
        if (b.id <= seen) continue;
        seen = b.id;
        addFeed("A PUTRID BURST / GET 40 M AWAY FROM IT", Vec3(.55f, 1.f, .2f));
        audio.play(SND_EX_TOXIC_SPLASH, 1.f, 0, .45f);
        audio.play(SND_EX_HEAVY_IMPACT, .8f, 0, .55f);
        audio.playAt(SND_EX_TOXIC_SPLASH, b.pos, ear, right, 1.f, .7f);
        audio.playAt(SND_ZOMBIE_GROWL, b.pos, ear, right, 1.f, .45f);
        player.shake = std::max(player.shake, .2f);
    }
    // Alive, it squelches and gurgles: you hear one before you see it.
    if (gameTime >= squelchAt || gameTime + 5 < squelchAt) {
        squelchAt = gameTime + rndRange(.7f, 1.4f);
        for (const auto& p : pvpm.pl) {
            if (p.id == pvpLocalId() || !p.alive || p.team != INFECTION_INFECTED || p.infection.kind != INFECTION_PUTRID) continue;
            const Vec3 at = infectionSeenBody(p.id) + Vec3(0, 1.1f, 0);
            if (length2(at - ear) > 18.f*18.f) continue;
            audio.playAt(SND_EX_TOXIC_SPLASH, at, ear, right, .28f, rndRange(.35f, .55f));
        }
    }
}

void Game::infectionBurstDraw() {
    if (!infectionOn() || pvpm.over) return;
    sceneShader.set1i("uUseTex", 0); sceneShader.set1i("uUseNormal", 0); sceneShader.set1i("uUseRough", 0);
    const auto ball = [&](const Vec3& at, const Vec3& size, const Vec3& color, float glow) {
        sceneShader.set1f("uEmissive", glow);
        sceneShader.set3f("uBaseColor", color);
        sceneShader.setMat4("uModel", Mat4::translation(at)*Mat4::scaling(size));
        sphereMesh.draw();
    };
    // Swollen boils, raw sores and slime dripping off the body.
    for (const auto& p : pvpm.pl) {
        if (p.id == pvpLocalId() || !p.alive || p.team != INFECTION_INFECTED || p.infection.kind != INFECTION_PUTRID) continue;
        const Vec3 base = infectionSeenBody(p.id);
        for (int i = 0; i < 18; ++i) {
            const float angle = i*2.4f + p.id, height = .55f + std::fmod(i*.37f, 1.f)*1.05f;
            const float swell = 1 + .28f*std::sin(pvpm.t*(3 + i%4) + i);
            const Vec3 at = base + Vec3(std::sin(angle)*.23f, height, std::cos(angle)*.23f);
            const float size = (.045f + .012f*(i%5))*swell;
            ball(at, Vec3(size), i%4 == 0 ? Vec3(.42f, .07f, .05f) : Vec3(.45f, .5f, .08f), i%4 == 0 ? 0.f : .35f);
        }
        ball(base + Vec3(0, 1.0f, 0), Vec3(.27f, .24f, .27f)*(1 + .06f*std::sin(pvpm.t*4)), Vec3(.24f, .3f, .07f), .15f);   // bloated gut
        for (int i = 0; i < 6; ++i) {
            const float fall = std::fmod(pvpm.t*.9f + i*.29f, 1.f), angle = i*1.9f + p.id;
            ball(base + Vec3(std::sin(angle)*.2f, 1.1f*(1 - fall), std::cos(angle)*.2f), {.022f, .06f, .022f}, {.4f, .7f, .06f}, .8f);
        }
    }
    // The burst: globs flying out, then puddles and bubbles over the open ground the poison can reach.
    static std::unordered_map<int, std::vector<char>> open;   // per burst, worked out once
    static int openEpoch = -1;
    if (openEpoch != pvpm.epoch) { openEpoch = pvpm.epoch; open.clear(); }
    for (const auto& b : pvpm.infection.bursts) {
        const float age = pvpm.t - b.at;
        if (age < 0 || age >= INFECTION_BURST_SECONDS) continue;
        const float reach = burstReach(age), fade = 1 - smoothstepf(INFECTION_BURST_SECONDS - .8f, INFECTION_BURST_SECONDS, age);
        auto& seen = open[b.id];
        if (seen.empty()) for (int i = 0; i < 240; ++i) {
            const float angle = i*2.39996f, dist = INFECTION_BURST_RADIUS*std::sqrt((i + .5f)/240.f);
            Vec3 spot = b.pos + Vec3(std::sin(angle)*dist, 0, std::cos(angle)*dist);
            spot.y = groundHeightAt(spot.x, spot.z, .05f, b.pos.y + 2.5f, 3.f);
            seen.push_back(infectionBurstReaches(b.pos, spot));
        }
        for (int i = 0; i < 240; ++i) {
            if (!seen[i]) continue;
            const float angle = i*2.39996f, dist = INFECTION_BURST_RADIUS*std::sqrt((i + .5f)/240.f);
            const float out = std::min(dist, reach);
            Vec3 at = b.pos + Vec3(std::sin(angle)*out, 0, std::cos(angle)*out);
            if (dist > reach) {   // still in the air
                ball(at + Vec3(0, 1.2f + 2.5f*std::sin(PI*clampf(reach/dist, 0, 1)), 0), Vec3(.16f), {.35f, .8f, .05f}, 2.2f);
                continue;
            }
            at.y = groundHeightAt(at.x, at.z, .05f, b.pos.y + 2.5f, 3.f) + .04f;
            ball(at, {1.1f*fade, .03f, 1.1f*fade}, Vec3(.18f, .55f, .03f)*(.3f + .7f*fade), 1.4f*fade);
            const float rise = std::fmod(pvpm.t*.8f + i*.13f, 1.f);
            ball(at + Vec3(0, rise*.9f, 0), Vec3(.09f*(1 - rise)*fade), {.45f, .95f, .1f}, 2.f*fade);
        }
    }
    sceneShader.set1f("uEmissive", 0); sceneShader.set3f("uBaseColor", 1, 1, 1); sceneShader.setMat4("uModel", Mat4::identity());
}
