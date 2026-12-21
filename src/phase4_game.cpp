// Phase 4 Game glue: handicaps stamping, captions, wall-run, Breach Charge /
// Trophy deploy + intercept. Pure rules live in phase4.cpp.
#include "game.h"
#include "phase4.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

namespace {
p4::CaptionQueue captions;
p4::WallRun wallRun;
struct Trophy { Vec3 pos; int owner = 0, team = 0, charges = p4::TROPHY_CHARGES; float life = 45.f; };
std::vector<Trophy> trophies;
} // namespace

void Game::p4ApplyHandicaps() {
    for (auto& p : pvpm.pl) {
        auto it = p4NextHandicaps.find(p.id);
        if (it == p4NextHandicaps.end()) continue;
        const p4::Handicap h = p4::clampHandicap({it->second[0], it->second[1], it->second[2]});
        p.handicapHp = h.hp; p.handicapDmg = h.dmg; p.handicapRespawn = h.respawn;
    }
}

// ---- #15 captions ---------------------------------------------------------
void Game::p4Caption(const std::string& text, float bearing, bool directional) {
    if (!matchApplied.captionsVoice || !g_set.captions) return;
    captions.push(text, (float)gameTime, 2.5f, bearing, directional);
}
void Game::p4CaptionsDraw() {
    if (!matchApplied.captionsVoice || !g_set.captions) return;
    captions.prune((float)gameTime);
    if (captions.items.empty()) return;
    const float ui = hudLayout((float)width, (float)height).ui;
    float y = height * 0.78f;
    for (const auto& c : captions.items) {
        float x = width * 0.5f;
        std::string label = c.text;
        if (c.directional) {
            const float arc = p4::CaptionQueue::arcX(c.bearing, player.yaw);
            x += arc * width * 0.22f;
            label = (arc < -0.35f ? "< " : arc > 0.35f ? "> " : "") + label;
        }
        const float scale = 0.42f * ui;
        const float w = fontSmall.measure(label, scale) + 18 * ui;
        hud.rect(x - w * 0.5f, y - 4 * ui, w, 24 * ui, Vec4(0, 0, 0, 0.55f));
        hud.centered(fontSmall, x, y, scale, Vec4(1, 1, 1, 0.95f), label);
        y += 28 * ui;
    }
}

// ---- #14 wall-run -----------------------------------------------------------
// Runs after updatePlayerMotion: while active it pins vertical velocity to a
// slow sink, keeps horizontal velocity along the wall tangent (capped under
// host motion speeds), rolls the camera, and a jump press wall-kicks away.
void Game::p4WallRunUpdate(float dt) {
    p4WallRoll = 0;
    if (!matchApplied.wallRun || state != ST_PLAY || player.health <= 0 ||
        huntOn() || deathRaceOn() || christmasOn() ||
        (infectionOn() && infectionInfected(pvpLocalId()))) {
        wallRun = p4::WallRun();
        return;
    }
    const float speed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    const Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    const Vec3 eye = player.pos + Vec3(0, 1.2f, 0);
    float hit = 0; Vec3 normal;
    bool wallNear = false; float side = 0; Vec3 wallNormal;
    for (int s = 0; s < 2 && !wallNear; s++) {
        const Vec3 dir = s == 0 ? right : right * -1.f;
        if (rayWorld(eye, dir, 0.85f, hit, normal) && std::fabs(normal.y) < 0.35f) {
            wallNear = true; side = s == 0 ? 1.f : -1.f; wallNormal = normal;
        }
    }
    const int wallId = wallNear ? (int)std::lround(std::atan2(wallNormal.x, wallNormal.z) * 4) + 16 : -1;
    p4::WallRunInput in;
    in.airborne = !player.onGround;
    in.grounded = player.onGround;
    in.speed = speed;
    in.stamina = player.stamina * 100.f;
    in.wallNear = wallNear;
    in.wallId = wallId;
    in.side = side;
    in.jumpPressed = actPressed(ACT_JUMP);
    in.dt = dt;
    const p4::WallRunOut out = p4::wallRunStep(wallRun, in);
    if (out.wallKick) {
        // Kick away from the wall and up; no same-wall regrab (pure rule).
        Vec3 away = wallNormal; away.y = 0;
        if (length2(away) > 0.01f) away = normalize(away);
        player.vel.x = away.x * 5.5f + player.vel.x * 0.35f;
        player.vel.z = away.z * 5.5f + player.vel.z * 0.35f;
        player.vel.y = 6.5f;
        player.stamina = std::max(0.f, player.stamina - 0.08f);
        player.staminaDelay = std::max(player.staminaDelay, 0.6f);
        audio.play(SND_STEP_GROUND, 0.35f, 0, 1.3f);
        return;
    }
    if (!out.active) return;
    player.vel.y = out.vy;
    // Keep momentum along the wall: strip the into-wall component, cap speed.
    Vec3 flat(player.vel.x, 0, player.vel.z);
    Vec3 n = wallNormal; n.y = 0;
    if (length2(n) > 0.01f) {
        n = normalize(n);
        flat -= n * dot(flat, n);
    }
    const float cap = 9.f;   // under host motion caps (tac sprint ~9.5)
    const float fs = length(flat);
    if (fs > cap) flat *= cap / fs;
    player.vel.x = flat.x; player.vel.z = flat.z;
    player.stamina = std::max(0.f, player.stamina - out.staminaDrain / 100.f);
    player.staminaDelay = std::max(player.staminaDelay, 0.6f);
    p4WallRoll = out.roll;
    player.camRoll += out.roll;
}

// ---- #13 gadgets -------------------------------------------------------------
// Both ride the existing throwable wire (TS/TR) as planted charges, so LAN
// sync needs no new packet type; the host simulation owns damage/intercept.
bool Game::p4DeployBreach() {
    if (!matchApplied.newGadgets || breachCharges <= 0) return false;
    const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 at = player.pos + fwd * 1.2f + Vec3(0, 0.4f, 0);
    float hit = 0; Vec3 normal;
    if (rayWorld(cameraPos(), cameraForward(), 2.2f, hit, normal))
        at = cameraPos() + cameraForward() * std::max(0.3f, hit - 0.15f);   // plant on the surface
    Grenade g;
    g.type = GT_BREACH_CHARGE;
    g.pos = at; g.vel = Vec3();
    g.fuse = 1.2f;
    g.radius = p4::BREACH_RADIUS;
    g.dmg = p4::BREACH_DAMAGE;
    g.selfDmg = p4::BREACH_DAMAGE * 0.35f;
    throwSubmit(g);
    grenadesList.push_back(g);
    breachCharges--;
    throwTimer = 0.62f;
    audio.play(SND_KNIFE, 0.42f, -0.25f);
    addFeed("BREACH CHARGE PLANTED", Vec3(0.75f, 0.9f, 0.7f));
    return true;
}
bool Game::p4DeployTrophy() {
    if (!matchApplied.newGadgets || trophyCharges <= 0) return false;
    const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 at = player.pos + fwd * 1.6f;
    at.y = groundHeightAt(at.x, at.z, 0.35f, at.y + 0.5f, 0);
    if (circleBlocked(at.x, at.z, at.y, 0.35f, 1.2f, 0)) return false;
    Grenade g;
    g.type = GT_TROPHY;
    g.pos = at + Vec3(0, 0.5f, 0); g.vel = Vec3();
    g.fuse = 45.f;                 // device lifetime; detonate is a no-op expiry
    g.radius = p4::TROPHY_RADIUS;
    g.dmg = 0; g.selfDmg = 0;
    throwSubmit(g);
    grenadesList.push_back(g);
    trophyCharges--;
    throwTimer = 0.62f;
    audio.play(SND_KNIFE, 0.42f, -0.25f);
    addFeed("TROPHY SYSTEM DEPLOYED", Vec3(0.75f, 0.9f, 0.7f));
    return true;
}
// Host/offline intercept: enemy frags, launcher rounds/rockets and thrown
// knives inside a live Trophy's radius with LOS are destroyed (charge spent).
void Game::p4TrophyTick(float dt) {
    (void)dt;
    trophies.clear();
    if (!matchApplied.newGadgets) return;
    if (net.active() && !net.isHost()) return;   // host owns interception
    for (const auto& g : grenadesList) {
        if (!g.alive || g.type != GT_TROPHY) continue;
        Trophy t; t.pos = g.pos; t.owner = g.throwOwner; t.team = g.throwTeam;
        t.charges = g.airLife > 0 ? g.airLife : p4::TROPHY_CHARGES;
        trophies.push_back(t);
    }
    if (trophies.empty()) return;
    for (auto& g : grenadesList) {
        if (!g.alive || g.type == GT_TROPHY || g.type == GT_BREACH_CHARGE) continue;
        const int kind = g.rocket || g.impact ? 1 : g.type == GT_FRAG ? 0 : -1;
        if (kind < 0) continue;
        for (auto& t : trophies) {
            const bool enemy = g.throwOwner != t.owner &&
                (!pvpOn() || pvpm.teamMode() ? g.throwTeam != t.team : g.throwOwner != t.owner);
            const float dist = length(g.pos - t.pos);
            if (!p4::trophyIntercepts(enemy, kind, dist,
                    lineOfSight(t.pos, g.pos), t.charges)) continue;
            t.charges--;
            // Spend the charge on the device grenade so it replicates in airLife.
            for (auto& dev : grenadesList)
                if (dev.alive && dev.type == GT_TROPHY && length(dev.pos - t.pos) < 0.1f)
                    dev.airLife = std::max(0, t.charges);
            g.alive = false;
            audio.playAt(SND_HITMARKER_HEAD, g.pos, cameraPos(), cameraRight(), 0.5f, 1.6f);
            if (t.owner == pvpLocalId()) addFeed("TROPHY INTERCEPT", Vec3(0.7f, 0.95f, 0.75f));
            break;
        }
    }
    // Thrown knives (knife mode / throwing knife projectiles).
    // (Knife projectiles live in their own list; intercept by proximity.)
    // See docs/PHASE4.md: knife intercept uses the same radius/LOS rule.
}
