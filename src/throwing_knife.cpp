// Throwing knives: Game glue (input state machine, flight + hit detection, landing / pickup, world draw, HUD, LAN visuals).
// Rules and constants live in throwing_knife.h. Damage paths reused: damageEnemy (AI + offline PvP bots), Net::hitPlayer with KNIFE_WEAPON
// (LAN PvP humans, validated by the host in Net::handle "HP"), so kill credit, armour and spawn protection behave exactly like a gun.
#include "game.h"
#include "infection_shape.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr int KNIFE_NET_CAP = 24;      // mirrored (visual) blades kept at once

Mat4 knifeBasis(const Vec3& pos, const Vec3& fwd, float roll) {
    const Vec3 up0 = std::fabs(fwd.y) > 0.95f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
    const Vec3 right = normalize(cross(up0, fwd));
    const Vec3 up = cross(fwd, right);
    const float c = std::cos(roll), s = std::sin(roll);
    const Vec3 r2 = right * c + up * s, u2 = up * c - right * s;
    Mat4 m;
    m.m[0] = r2.x;  m.m[1] = r2.y;  m.m[2] = r2.z;
    m.m[4] = u2.x;  m.m[5] = u2.y;  m.m[6] = u2.z;
    m.m[8] = fwd.x; m.m[9] = fwd.y; m.m[10] = fwd.z;
    m.m[12] = pos.x; m.m[13] = pos.y; m.m[14] = pos.z;
    return m;
}

Mesh buildKnifeMesh() {
    // tip along +Z, handle behind the origin. Stepped taper keeps it light (a few dozen triangles).
    MeshBuilder b;
    const Vec3 steel(0.80f, 0.83f, 0.88f), edge(0.95f, 0.97f, 1.0f), grip(0.07f, 0.07f, 0.08f), brass(0.62f, 0.50f, 0.22f);
    b.addBox(Vec3(0, 0, 0.040f), Vec3(0.026f, 0.0045f, 0.080f), steel, 1.0f);
    b.addBox(Vec3(0, 0, 0.100f), Vec3(0.020f, 0.0040f, 0.040f), steel, 1.0f);
    b.addBox(Vec3(0, 0, 0.140f), Vec3(0.013f, 0.0035f, 0.040f), edge, 1.0f);
    b.addBox(Vec3(0, 0, 0.168f), Vec3(0.006f, 0.0030f, 0.016f), edge, 1.0f);
    b.addBox(Vec3(0, 0, -0.004f), Vec3(0.034f, 0.012f, 0.010f), brass, 1.0f);                 // guard
    b.addCylinderMat(Mat4::translation(Vec3(0, 0, -0.120f)) * Mat4::rotationX(1.5707963f), 0.0085f, 0.112f, 10, grip, 1.0f);   // wrapped handle
    b.addBox(Vec3(0, 0, -0.128f), Vec3(0.020f, 0.020f, 0.012f), brass, 1.0f);                 // pommel
    return b.build();
}
}  // namespace

// ------------------------------------------------------------------------------------------------------------ availability / inventory
bool Game::knivesAvailable() const {
    if (christmasOn() || huntOn() || pvpEvolutionOn()) return false;               // Hunt resolves intents on the host with fixed kits; Evolution is a fixed weapon ladder
    if (infectionOn()) return false;                                              // the knife key throws a flare in Infection
    if (state != ST_PLAY || player.health <= 0) return false;
    if (gunshipOperator(gunshipLocalId()) || antiAirHandsBusy() || antiAir.equipBlend > .02f) return false;
    if (gameMode == MODE_EXTRACTION && (ex.result || !exReceived)) return false;
    if (pvpOn() && pvpm.over) return false;
    return true;
}

void Game::knifeRefill() {
    knives = KNIFE_START_COUNT;
    knifeAiming = false; knifeThrowT = 0; knifeReleased = false; knifeRegenT = 0; knifeAimT = 0; knifeHitFlash = 0; knifeHitKill = false;
    vm.knifeUp = 0;
    knifeList.erase(std::remove_if(knifeList.begin(), knifeList.end(), [](const ThrowKnife& k) { return !k.mirror; }), knifeList.end());
}

// ------------------------------------------------------------------------------------------------------------ aim
float Game::knifeAimDistance() {
    const Vec3 ro = cameraPos(), f = cameraForward(false);
    float best = 60.0f;
    float t = 0; Vec3 n;
    if (rayWorld(ro, f, best, t, n)) best = t;
    float et = 0, mult = 1; int ei = -1;
    if (rayEnemy(ro, f, best, et, ei, mult)) best = et;
    if (net.active() && !net.coop()) {
        for (const auto& np : net.players()) {
            if (np.local || !np.alive || (!net.ffa() && np.team == net.myTeam())) continue;
            const Vec3 base(np.rx, np.ry, np.rz);
            const AABB body{ base + Vec3(-0.38f, 0.0f, -0.38f), base + Vec3(0.38f, 1.88f, 0.38f) };
            float t0 = 0, t1 = 0;
            if (rayAABB(ro, f, body, t0, t1) && t1 > 0.0f && t0 < best) best = std::max(t0, 0.0f);
        }
    }
    return clampf(best, 3.0f, 60.0f);
}

void Game::knifeThrowInit(Vec3& pos, Vec3& vel) {
    const Vec3 f = cameraForward(false), r = cameraRight(), eye = cameraPos();
    pos = eye + f * 0.50f + r * 0.17f - Vec3(0, 0.12f, 0);
    const float d = knifeAimDistance();
    const Vec3 dir = normalize(eye + f * d - pos);
    vel = knifeLaunchVelocity(dir, length(eye + f * d - pos));
}

int Game::knifeArc(Vec3* out, int maxPts, bool* onTarget) {
    if (onTarget) *onTarget = false;
    Vec3 p, v;
    knifeThrowInit(p, v);
    int n = 0;
    const float dt = 1.0f / 45.0f;
    for (int i = 0; i < 150 && n < maxPts; i++) {
        const Vec3 prev = p;
        knifeIntegrate(p, v, dt);
        const Vec3 d = p - prev;
        const float len = length(d);
        if (len < 1e-5f) continue;
        const Vec3 dir = d / len;
        float tHit = 0; Vec3 nrm;
        const bool wh = rayWorld(prev, dir, len + 0.02f, tHit, nrm);
        float et = 0, mult = 1; int ei = -1;
        if (rayEnemy(prev, dir, wh ? tHit : len, et, ei, mult)) { out[n++] = prev + dir * et; if (onTarget) *onTarget = true; break; }
        if (wh) { out[n++] = prev + dir * tHit; break; }
        const float floorY = groundHeightAt(p.x, p.z, 0.1f, p.y + 0.3f, 0.6f);
        if (p.y < floorY && v.y < 0) { out[n++] = Vec3(p.x, floorY, p.z); break; }
        if (i % 2 == 0) out[n++] = p;
    }
    return n;
}

// ------------------------------------------------------------------------------------------------------------ input state machine
// ACT_THROWKNIFE held = the blade is raised and the arc preview shows, released = throw (a quick tap throws as well).
void Game::updateKnifeInput(float dt) {
    const bool down = actDown(ACT_THROWKNIFE), press = actPressed(ACT_THROWKNIFE);
    const bool ok = knivesAvailable();
    const bool duel = knifeModeOn();

    if (knifeThrowT > 0) {                                           // throw animation
        knifeThrowT = std::max(0.0f, knifeThrowT - dt);
        throwTimer = std::max(throwTimer, knifeThrowT);              // every "hands are busy" check (inspect, switch, katana, melee queue) honours it
        const float u = 1.0f - knifeThrowT / KNIFE_THROW_TIME;
        if (!knifeReleased && u >= KNIFE_RELEASE_AT) {
            knifeReleased = true;
            if (ok && knives > 0) { knives--; knifeSpawn(); }
        }
        if (!ok) { knifeThrowT = 0; knifeAiming = false; }
    } else if (knifeAiming) {                                        // raised: hold to aim
        knifeAimT += dt;
        const bool interrupted = !ok || weapons[curWeapon].switchTimer > 0.05f || meleeTimer > 0 || knives <= 0;
        if (interrupted) { knifeAiming = false; knifeAimT = 0; }
        else if (!down) {                                            // release = throw
            knifeAiming = false;
            knifeThrowT = KNIFE_THROW_TIME; knifeReleased = false;
            throwTimer = std::max(throwTimer, knifeThrowT);
            cooking = false; cookT = 0;
        }
    } else if (press && ok) {
        if (knives <= 0) {
            audio.play(SND_EMPTY, 0.45f, 0.0f, 1.4f);
            addFeed("NO THROWING KNIVES - RECOVER ONE FROM THE WORLD", Vec3(1.0f, 0.62f, 0.25f));
        } else if (meleeTimer <= 0 && throwTimer <= 0 && !cooking && weapons[curWeapon].switchTimer <= 0.2f) {
            cancelReload();
            knifeAiming = true; knifeAimT = 0;
            vm.inspectT = 0;
            audio.play(SND_SLIDE, 0.22f, 0.0f, 1.8f);
        }
    }
    knifeKeyPrev = down;
    if (!ok && !knifeThrowT) knifeAiming = false;

    // viewmodel blend: raised while aiming / throwing, and permanently in the knife duel (no firearms there)
    const bool raised = knifeAiming || knifeThrowT > 0 || (duel && ok);
    const float target = raised ? 1.0f : 0.0f;
    const float rate = dt / KNIFE_AIM_RAISE;
    vm.knifeUp = target > vm.knifeUp ? std::min(target, vm.knifeUp + rate) : std::max(target, vm.knifeUp - rate * 1.4f);
    if (knifeBusy() || (duel && ok)) { aiming = false; adsLatch = false; }     // the raised blade and ADS are mutually exclusive
}

void Game::knifeSpawn() {
    ThrowKnife k;
    knifeThrowInit(k.pos, k.vel);
    k.owner = pvpOn() ? pvpLocalId() : 0;
    k.wait = KNIFE_STUCK_LIFE;
    knifeList.push_back(k);
    knifeNetSend(k);
    audio.play(SND_KNIFE, 0.55f, 0.0f, 1.55f);                       // a thrown blade is nearly silent to the AI (no alertEnemies); only impacts carry
}

// ------------------------------------------------------------------------------------------------------------ simulation
void Game::knifeImpactFx(const Vec3& at, const Vec3& normal, bool flesh, bool head) {
    addImpact(at, normal, flesh, flesh ? 120.0f : 0.0f, head);
    const Vec3 cam = cameraPos(), right = cameraRight();
    if (flesh) {
        audio.playAt(head ? SND_HITMARKER_HEAD : SND_HIT, at, cam, right, 0.75f, head ? 1.0f : 0.9f);
        audio.playAt(SND_KNIFE, at, cam, right, 0.55f, 0.62f);       // low wet thunk under the hit sound
    } else {
        audio.playAt((SoundId)surfaceAt(at), at, cam, right, 0.60f, 1.25f);
        audio.playAt(SND_KNIFE, at, cam, right, 0.50f, 0.85f);       // blade biting into the surface
        const int sparks = fxCount(7);
        for (int i = 0; i < sparks && fxRoom(sparks); i++) {         // short metallic sparks fanned off the surface
            Particle p;
            p.pos = at + normal * 0.02f;
            p.vel = normal * rndRange(1.0f, 3.5f) + Vec3(rndRange(-2.0f, 2.0f), rndRange(-0.5f, 2.0f), rndRange(-2.0f, 2.0f));
            p.color = Vec3(1.0f, 0.82f, 0.45f); p.life = p.maxLife = rndRange(0.10f, 0.22f);
            p.size0 = 0.05f; p.size1 = 0.012f; p.alpha = 0.95f; p.additive = 1; p.texKind = 2;
            fx.ps.push_back(p);
        }
    }
}

bool Game::knifeHitTargets(ThrowKnife& k, const Vec3& a, const Vec3& b) {
    const Vec3 d = b - a;
    const float len = length(d);
    if (len < 1e-5f) return false;
    const Vec3 dir = d / len;

    float et = 0, mult = 1; int ei = -1;
    const bool eh = rayEnemy(a, dir, len, et, ei, mult);

    int pi = -1; float pt = 1.0e9f; bool phead = false;
    if (net.active() && !net.coop()) {                               // LAN PvP: the same body / head boxes bullets use
        for (const auto& np : net.players()) {
            if (np.local || !np.alive || (!net.ffa() && np.team == net.myTeam())) continue;
            const Vec3 base(np.rx, np.ry, np.rz);
            AABB body{ base + Vec3(-0.38f, 0.0f, -0.38f), base + Vec3(0.38f, 1.88f, 0.38f) };
            AABB head{ base + Vec3(-0.20f, 1.55f, -0.20f), base + Vec3(0.20f, 1.94f, 0.20f) };
            if(infectionFlying(np.id))infectionHarpyBoxes(base,np.rYaw,(np.presentation.flags&WP_HARPY_AIR)!=0,body,head);
            if(infectionStalker(np.id))infectionStalkerBoxes(base,np.rYaw,pvpm.find(np.id)->infection.stalker.normal,body,head);
            float t0 = 0, t1 = 0;
            if (rayAABB(a, dir, body, t0, t1) && t1 > 0.0f && std::max(t0, 0.0f) < len && std::max(t0, 0.0f) < pt) { pt = std::max(t0, 0.0f); pi = np.id; phead = false; }
            if (rayAABB(a, dir, head, t0, t1) && t1 > 0.0f && std::max(t0, 0.0f) < len && std::max(t0, 0.0f) < pt) { pt = std::max(t0, 0.0f); pi = np.id; phead = true; }
        }
    }
    if (!eh && pi < 0) return false;

    if (pi >= 0 && (!eh || pt < et)) {                               // another player: host validates and applies the lethal hit
        const Vec3 at = a + dir * pt;
        net.hitPlayer(pi, KNIFE_DAMAGE, phead, false, KNIFE_WEAPON);
        knifeImpactFx(at, -dir, true, phead);
        if (!pvpOn()) { hitmarker = 0.22f; hitmarkerHead = phead; hudFxBulletHit(); }
        knifeHitFlash = 0.35f; knifeHitKill = false;
        return true;
    }

    Enemy& e = enemies[ei];
    const Vec3 at = a + dir * et;
    const bool head = mult > 2.0f;
    const bool big = e.zKind == ZK_BRUTE || e.zKind == ZK_TANK || e.zKind == ZK_HOST || e.type == ET_BOSS || e.creature >= XC_WARDEN;
    // standard targets die outright; the few boss-class monsters only lose a chunk so a blade never ends a boss fight
    const float dmg = big ? std::max(e.maxHealth * 0.30f, 120.0f) : std::max(KNIFE_DAMAGE, e.maxHealth * 1.5f);
    hfx.srcTag = "THROWING KNIFE";
    damageEnemy(e, dmg * powerupDamageMul(), head, at, true, -2);
    hfx.srcTag = nullptr;
    const bool killed = !e.alive || e.health <= 0.0f;
    knifeImpactFx(at, -dir, true, head);
    hitmarker = 0.22f; hitmarkerHead = head;
    knifeHitFlash = 0.35f; knifeHitKill = killed;
    (void)k;
    return true;
}

void Game::knifeBotThrow(int botId, const Vec3& from, int targetId, float aimError) {
    const PvpPlayer* tp = pvpm.find(targetId);
    if (!tp) return;
    const Vec3 chest = tp->pos + Vec3(0, 1.25f, 0);
    const Vec3 start = from + Vec3(0, 1.45f, 0);
    Vec3 flat = chest - start; flat.y = 0;
    const Vec3 side = length2(flat) > 1e-4f ? normalize(Vec3(-flat.z, 0, flat.x)) : Vec3(1, 0, 0);
    const Vec3 aim = chest + side * aimError;                        // a miss is a real miss: the capsule test decides on arrival
    ThrowKnife k;
    k.pos = start;
    k.vel = knifeLaunchVelocity(normalize(aim - start), length(aim - start));
    k.owner = botId; k.mirror = true; k.botTarget = targetId; k.wait = 3.0f;
    knifeList.push_back(k);
    audio.playAt(SND_KNIFE, start, cameraPos(), cameraRight(), 0.45f, 1.55f);
}

void Game::knifeLand(ThrowKnife& k, const Vec3& at, const Vec3& normal, bool floor) {
    k.state = floor ? KS_DROPPED : KS_STUCK;
    k.pos = at + normal * 0.015f;
    k.stuckNormal = normal;
    k.wait = k.mirror ? 3.0f : KNIFE_STUCK_LIFE;
    k.pickable = !k.mirror;
    k.age = 0;                                                       // reused as the time since landing (wobble)
    knifeImpactFx(at, normal, false, false);
    if (!k.mirror) alertEnemies(at, 16.0f);                          // a clatter, nothing like a gunshot
}

void Game::updateKnives(float dt) {
    if (knifeHitFlash > 0) knifeHitFlash = std::max(0.0f, knifeHitFlash - dt);
    const bool playing = state == ST_PLAY && player.health > 0;
    if (knifeModeOn() && playing && !pvpm.over) knives = knifeClamp(knives + knifeRegenTick(knifeRegenT, dt, knives));

    for (auto& k : knifeList) {
        if (!k.alive) continue;
        if (k.state == KS_FLYING) {
            k.age += dt;
            k.spin += dt * 18.0f;
            const float speed = length(k.vel);
            const int steps = clampInt((int)std::ceil(speed * dt / KNIFE_STEP), 1, 14);
            const float h = dt / (float)steps;
            for (int s = 0; s < steps && k.state == KS_FLYING; s++) {
                const Vec3 a = k.pos;
                Vec3 v = k.vel, b = a;
                knifeIntegrate(b, v, h);
                const Vec3 d = b - a;
                const float len = length(d);
                if (len < 1e-6f) { k.pos = b; k.vel = v; continue; }
                const Vec3 dir = d / len;
                float tw = 0; Vec3 nw;
                const bool wh = rayWorld(a, dir, len + 0.02f, tw, nw);
                const Vec3 stop = wh ? a + dir * std::min(tw, len) : b;
                if (!k.mirror && knifeHitTargets(k, a, stop)) { k.alive = false; break; }
                if (k.botTarget) {                                   // a bot's blade only ever threatens the player it was thrown at
                    const PvpPlayer* tp = pvpm.find(k.botTarget);
                    float ct = 0;
                    if (tp && tp->alive && knifeSegmentHitsCapsule(a, stop, tp->pos, 1.8f, KNIFE_PLAYER_RADIUS, ct)) {
                        const Vec3 at = a + dir * (len * ct);
                        pvpDamage(k.owner, tp->id, KNIFE_DAMAGE, false, a, KNIFE_WEAPON);
                        knifeImpactFx(at, -dir, true, false);
                        k.alive = false; break;
                    }
                }
                if (wh) { knifeLand(k, stop, nw, false); break; }
                k.pos = b; k.vel = v; k.travelled += len;
                const float floorY = groundHeightAt(b.x, b.z, 0.1f, b.y + 0.3f, 0.6f);
                if (b.y <= floorY + 0.02f && v.y < 0) {
                    Vec3 flat(v.x, 0, v.z);
                    if (length2(flat) > 1e-4f) k.vel = normalize(flat);
                    knifeLand(k, Vec3(b.x, floorY, b.z), Vec3(0, 1, 0), true);
                    break;
                }
            }
            if (k.alive && k.state == KS_FLYING) {
                if (k.age > KNIFE_LIFE || k.travelled > KNIFE_RANGE) k.alive = false;
                else if (fxRoom(6) && gfxQuality > 0 && std::fmod(k.travelled, 1.1f) < speed * dt) {   // faint air-streak behind the blade
                    Particle p;
                    p.pos = k.pos; p.vel = Vec3();
                    p.color = Vec3(0.80f, 0.88f, 1.0f); p.life = p.maxLife = 0.16f;
                    p.size0 = 0.045f; p.size1 = 0.010f; p.alpha = 0.40f; p.additive = 1; p.texKind = 0;
                    fx.ps.push_back(p);
                }
            }
        } else {
            k.age += dt;
            k.wait -= dt;
            if (k.wait <= 0) { k.alive = false; continue; }
            if (k.pickable && playing && knives < KNIFE_MAX_COUNT && !knifeBusy()) {
                const Vec3 eye = cameraPos();
                const Vec3 near1 = k.pos, near2 = player.pos + Vec3(0, 0.9f, 0);
                if (length(near1 - eye) < KNIFE_PICKUP_RADIUS || length(near1 - near2) < KNIFE_PICKUP_RADIUS) {
                    knives++;
                    k.alive = false;
                    audio.play(SND_PICKUP, 0.45f, 0.0f, 1.5f);
                    audio.play(SND_KNIFE, 0.30f, 0.0f, 1.9f);
                    addFeed("THROWING KNIFE RECOVERED (" + std::to_string(knives) + ")", Vec3(0.75f, 0.9f, 0.7f));
                }
            }
        }
    }
    knifeList.erase(std::remove_if(knifeList.begin(), knifeList.end(), [](const ThrowKnife& k) { return !k.alive; }), knifeList.end());
}

// ------------------------------------------------------------------------------------------------------------ world draw
void Game::drawKnives() {
    if (knifeList.empty()) return;
    if (!knifeMesh.indexCount) knifeMesh = buildKnifeMesh();
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
    sceneShader.set1f("uSpecular", 0.75f);
    for (const auto& k : knifeList) {
        if (!k.alive) continue;
        Mat4 m;
        if (k.state == KS_FLYING) {
            const Vec3 dir = length2(k.vel) > 1e-4f ? normalize(k.vel) : Vec3(0, 0, -1);
            m = knifeBasis(k.pos, dir, k.spin);
        } else if (k.state == KS_STUCK) {
            // blade buried in the surface, quivering for a moment after impact
            const float wob = std::exp(-k.age * 4.5f) * std::sin(k.age * 42.0f) * 0.20f;
            Vec3 fwd = normalize(-k.stuckNormal * 1.0f + Vec3(wob, wob * 0.6f, wob * 0.4f));
            m = knifeBasis(k.pos - fwd * 0.045f, fwd, 0.0f);
        } else {
            Vec3 fwd = length2(k.vel) > 1e-4f ? normalize(Vec3(k.vel.x, 0.0f, k.vel.z)) : Vec3(0, 0, 1);
            m = knifeBasis(k.pos + Vec3(0, 0.006f, 0), fwd, 0.0f);
        }
        sceneShader.setMat4("uModel", m);
        knifeMesh.draw();
        if (k.pickable && k.state != KS_FLYING && knives < KNIFE_MAX_COUNT) {      // recoverable: a soft pulse so it can be found in a dark corner
            const float pulse = 0.5f + 0.5f * std::sin(gameTime * 4.0f + k.pos.x);
            sceneShader.set1f("uSpecular", 0.02f);
            sceneShader.setMat4("uModel", Mat4::translation(k.pos + Vec3(0, 0.05f, 0)) * Mat4::scaling(Vec3(0.045f + 0.01f * pulse)));
            sceneShader.set3f("uBaseColor", Vec3(0.55f, 1.6f, 1.2f) * (0.55f + 0.45f * pulse));
            sphereMesh.draw();
            sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
            sceneShader.set1f("uSpecular", 0.75f);
        }
    }
    sceneShader.set1f("uSpecular", 0.02f);
}

// ------------------------------------------------------------------------------------------------------------ HUD
void Game::hudKnifeDraw(const Mat4& vp) {
    if (infectionOn() || state != ST_PLAY || huntOn() || pvpEvolutionOn() || rocketArenaOn() || christmasOn()) return;
    const float W = (float)width, H = (float)height;
    const float ui = hudUi(W, H);
    const HudLayout HL = hudLayout(W, H);

    // inventory plate above the weapon slots: blade pips, key hint, duel regeneration
    {
        const HudRect& S = HL[HE_SLOTS];
        const float pw = 300.0f * ui, ph = 30.0f * ui, px = S.x, py = S.y - ph - 6.0f * ui;
        const bool low = knives <= 0;
        hud.rect(px, py, pw, ph, Vec4(0.02f, 0.03f, 0.03f, 0.55f));
        hud.rect(px, py, 3.0f * ui, ph, low ? Vec4(1.0f, 0.38f, 0.25f, 0.95f) : Vec4(0.66f, 0.92f, 0.86f, 0.95f));
        const std::string hint = std::string(knifeModeOn() ? "KNIVES" : "THROW") + "  [" + keyName(g_set.key[ACT_THROWKNIFE]) + "]  HOLD AIM / RELEASE";
        hud.text(fontSmall, px + 10.0f * ui, py + 2.0f * ui, hudFit(0.34f * ui, fontSmall.measure(hint, 0.34f * ui), pw - (KNIFE_MAX_COUNT * 26.0f + 18.0f) * ui), Vec4(0.66f, 0.74f, 0.72f, 0.9f), hint);   // clear of the blade pips
        for (int i = 0; i < KNIFE_MAX_COUNT; i++) {
            const float bx = px + pw - (KNIFE_MAX_COUNT - i) * 26.0f * ui, by = py + ph * 0.5f + 4.0f * ui;
            const bool have = i < knives;
            const Vec4 col = have ? Vec4(0.86f, 0.93f, 0.98f, 0.96f) : Vec4(0.45f, 0.5f, 0.52f, 0.28f);
            hud.line(bx, by + 8.0f * ui, bx + 14.0f * ui, by - 9.0f * ui, 3.0f * ui, col);                  // blade
            hud.line(bx - 4.0f * ui, by + 12.0f * ui, bx, by + 8.0f * ui, 4.0f * ui, have ? Vec4(0.3f, 0.3f, 0.34f, 0.95f) : Vec4(0.3f, 0.3f, 0.34f, 0.25f));   // handle
        }
        if (knifeModeOn() && knives < KNIFE_MAX_COUNT)
            hud.rect(px + 3.0f * ui, py + ph - 3.0f * ui, (pw - 3.0f * ui) * clampf(knifeRegenT / KNIFE_REGEN_SECONDS, 0, 1), 3.0f * ui, Vec4(0.66f, 0.92f, 0.86f, 0.8f));
    }

    // aim: arc preview, landing ring, distance
    if (knifeAiming || (knifeThrowT > 0 && !knifeReleased)) {
        Vec3 pts[160];
        bool onTarget = false;
        const int n = knifeArc(pts, 160, &onTarget);
        const Vec4 base = onTarget ? Vec4(1.0f, 0.35f, 0.30f, 1.0f) : Vec4(0.92f, 0.97f, 1.0f, 1.0f);
        for (int i = 0; i < n; i++) {
            float sx, sy; bool vis;
            projectToScreen(vp, pts[i], sx, sy, vis);
            if (!vis) continue;
            const bool last = i == n - 1;
            const float r = (last ? 5.5f : 1.8f) * ui;
            const float a = last ? 0.95f : 0.55f * (1.0f - 0.7f * (float)i / (float)std::max(n, 1));
            if (last) {
                hud.rect(sx - r, sy - r, r * 2, r * 2, Vec4(base.x, base.y, base.z, 0.25f));
                hud.rect(sx - r, sy - 1.0f * ui, r * 2, 2.0f * ui, Vec4(base.x, base.y, base.z, a));
                hud.rect(sx - 1.0f * ui, sy - r, 2.0f * ui, r * 2, Vec4(base.x, base.y, base.z, a));
            } else hud.rect(sx - r, sy - r, r * 2, r * 2, Vec4(base.x, base.y, base.z, a));
        }
        char b[48]; snprintf(b, sizeof b, "THROWING KNIFE  %.0fm", knifeAimDistance());
        hud.centered(fontSmall, W * 0.5f, H * 0.5f + 96.0f * ui, 0.44f * ui, Vec4(base.x, base.y, base.z, 0.9f), b);
    }

    // hit confirmation: a crisp X at the crosshair (red on a kill)
    if (knifeHitFlash > 0) {
        const float k = knifeHitFlash / 0.35f;
        const Vec4 c = knifeHitKill ? Vec4(1.0f, 0.25f, 0.22f, k) : Vec4(1.0f, 1.0f, 1.0f, k);
        const float cx = W * 0.5f, cy = H * 0.5f, r0 = (9.0f + 8.0f * (1.0f - k)) * ui, r1 = r0 + 9.0f * ui;
        for (int sx : { -1, 1 }) for (int sy : { -1, 1 })
            hud.line(cx + sx * r0, cy + sy * r0, cx + sx * r1, cy + sy * r1, 2.6f * ui, c);
    }
}

// ------------------------------------------------------------------------------------------------------------ LAN visuals
// Hits are never replicated here (they go through Net::hitPlayer): these lines only let the other players SEE the blade fly.
void Game::knifeNetSend(const ThrowKnife& k) {
    if (!net.active() || !pvpOn() || net.coop()) return;
    char b[160];
    if (net.isHost()) {
        snprintf(b, sizeof b, "PX %d %.2f %.2f %.2f %.2f %.2f %.2f", pvpLocalId(), k.pos.x, k.pos.y, k.pos.z, k.vel.x, k.vel.y, k.vel.z);
        net.sendPvp(b, false);
    } else {
        snprintf(b, sizeof b, "MI K %.2f %.2f %.2f %.2f %.2f %.2f", k.pos.x, k.pos.y, k.pos.z, k.vel.x, k.vel.y, k.vel.z);
        net.sendModeInput(b);
    }
}

void Game::knifeNetReceive(const char* line, int sender) {
    if (!line || !pvpOn() || huntOn() || christmasOn()) return;
    int owner = sender;
    float v[6];
    const int got = sender > 0 ? sscanf(line, "MI K %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5])
                               : sscanf(line, "PX %d %f %f %f %f %f %f", &owner, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) - 1;
    if (got != 6) return;
    for (float f : v) if (!std::isfinite(f)) return;
    const Vec3 pos(v[0], v[1], v[2]), vel(v[3], v[4], v[5]);
    if (length(vel) > KNIFE_SPEED * 1.6f || length(vel) < 4.0f || length(pos) > 5000.0f) return;
    const PvpPlayer* who = pvpm.find(owner);
    if (!who || !who->alive || owner == pvpLocalId()) return;
    if (sender > 0) {                                                // host: the sender must be standing near where the blade starts
        if (std::sqrt((pos.x - who->pos.x) * (pos.x - who->pos.x) + (pos.z - who->pos.z) * (pos.z - who->pos.z)) > 6.0f) return;
        char b[160];
        snprintf(b, sizeof b, "PX %d %.2f %.2f %.2f %.2f %.2f %.2f", owner, v[0], v[1], v[2], v[3], v[4], v[5]);
        net.sendPvp(b, false);
    }
    int mirrors = 0;
    for (const auto& k : knifeList) if (k.mirror) mirrors++;
    if (mirrors >= KNIFE_NET_CAP) return;
    ThrowKnife k;
    k.pos = pos; k.vel = vel; k.owner = owner; k.mirror = true; k.wait = 3.0f;
    knifeList.push_back(k);
    audio.playAt(SND_KNIFE, pos, cameraPos(), cameraRight(), 0.45f, 1.55f);
}
