// The infected's Music Box: thrown once per match, it plays a little waltz where
// it lands and flashbangs the survivors every eight seconds. A human can lift it
// and carry it away. The host owns it; every screen plays and draws it from the
// replicated InfectionMusicBox. Also: when host bots use the infected abilities.
#include "game.h"
#include "hud_layout.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {
constexpr float BOX_HANDS = 1.05f, BOX_REACH_OUT = .45f, BOX_SCALE = .92f;
// Seconds between notes; the waltz hurries in the last two seconds before a flash.
constexpr float NOTE_SLOW = .36f, NOTE_FAST = .18f, NOTE_WRONG_AT = 7.7f;
constexpr int REST = -99;
// Our own tune: semitones from the tine's A, a minor waltz that keeps slipping sideways.
constexpr int WALTZ[] = {0, 3, 7,   8, 7, 3,    1, 5, 8,   7, REST, -1,
                         0, 7, 12,  15, 14, 12, 11, 8, 5,  6, 7, REST};
constexpr int WALTZ_NOTES = int(sizeof(WALTZ)/sizeof(WALTZ[0]));

bool living(const PvpPlayer* p) { return p && p->present && p->connected && p->alive && p->health > 0; }

Vec3 flatForward(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }

Mat4 basis(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& at) {
    Mat4 m;
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z;
    m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z;
    m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = at.x; m.m[13] = at.y; m.m[14] = at.z;
    return m;
}

// ---------------------------------------------------------------- the model
// Origin on the floor under the middle of the box, +Z is its front, +Y up.
struct BoxMeshes { Mesh wood, metal, lid, lidMetal, drum, crank, dancer, glow, ball, hands; };

void buildBox(BoxMeshes& out) {
    const Vec3 wood(.17f, .068f, .032f), grain(.27f, .12f, .05f), groove(.07f, .028f, .016f), gold(.86f, .6f, .19f),
        brass(.68f, .47f, .18f), steel(.56f, .58f, .62f), velvet(.38f, .018f, .055f), mirror(.52f, .66f, .76f),
        porcelain(.93f, .87f, .82f), tutu(.95f, .7f, .76f), hair(.12f, .06f, .035f), white(1, 1, 1);
    MeshBuilder w, m;
    // Bevelled case: plinth, four walls around an open top, and a moulded rim.
    w.addRoundedBox({0, .044f, 0}, {.446f, .03f, .306f}, .012f, grain);
    w.addRoundedBox({0, .064f, 0}, {.42f, .022f, .28f}, .006f, wood);
    for (float s : {-1.f, 1.f}) {
        w.addRoundedBox({0, .114f, s*.129f}, {.42f, .118f, .022f}, .008f, wood);
        w.addRoundedBox({s*.199f, .114f, 0}, {.022f, .118f, .238f}, .008f, wood);
        w.addRoundedBox({0, .177f, s*.134f}, {.438f, .016f, .028f}, .007f, grain);
        w.addRoundedBox({s*.204f, .177f, 0}, {.028f, .016f, .244f}, .007f, grain);
        // Carved panels with a rosette, front and back; one long panel on each side.
        for (float x : {-.112f, .112f}) {
            w.addRoundedBox({x, .114f, s*.141f}, {.13f, .068f, .006f}, .0028f, groove);
            w.addRoundedBox({x, .114f, s*.144f}, {.112f, .05f, .007f}, .003f, grain);
            for (int i = 0; i < 6; ++i) {
                const float a = i*PI/3;
                w.addSphere({x + std::cos(a)*.017f, .114f + std::sin(a)*.017f, s*.148f}, {.009f, .009f, .004f}, wood, 8, 6);
            }
            m.addSphere({x, .114f, s*.149f}, Vec3(.0065f), gold, 10, 8);
        }
        w.addRoundedBox({s*.211f, .114f, 0}, {.006f, .068f, .17f}, .0028f, groove);
        w.addRoundedBox({s*.214f, .114f, 0}, {.007f, .048f, .15f}, .003f, grain);
        // Gold beading and corner trims.
        m.addCapsule({-.19f, .077f, s*.141f}, {.19f, .077f, s*.141f}, .0035f, 8, gold);
        m.addCapsule({-.19f, .157f, s*.141f}, {.19f, .157f, s*.141f}, .0035f, 8, gold);
        for (float t : {-1.f, 1.f}) {
            const float x = s*.209f, z = t*.139f;
            m.addRoundedBox({x, .116f, z}, {.022f, .12f, .022f}, .007f, gold);
            m.addSphere({x, .178f, z}, Vec3(.017f), gold, 12, 8);
            m.addSphere({x, .057f, z}, Vec3(.014f), gold, 10, 8);
            m.addRoundedBox({x - s*.036f, .187f, z - t*.004f}, {.06f, .006f, .018f}, .002f, gold);
            m.addRoundedBox({x - s*.004f, .187f, z - t*.034f}, {.018f, .006f, .056f}, .002f, gold);
            m.addLathe({{0, 0}, {.02f, 0}, {.029f, .011f}, {.015f, .022f}, {.025f, .034f}, {0, .038f}}, 14, gold,
                {s*.19f, 0, t*.122f});
        }
        m.addCapsule({s*.12f, .19f, -.143f}, {s*.16f, .19f, -.143f}, .008f, 8, brass); // hinges
    }
    // Keyhole plate.
    m.addRoundedBox({0, .116f, .146f}, {.05f, .072f, .01f}, .004f, gold);
    w.addSphere({0, .127f, .152f}, {.0085f, .0085f, .003f}, groove*.3f, 10, 8);
    w.addRoundedBox({0, .109f, .152f}, {.0065f, .024f, .004f}, .0015f, groove*.3f);
    // Velvet bed and lining.
    w.addRoundedBox({0, .098f, 0}, {.378f, .046f, .238f}, .008f, velvet*.75f);
    for (float x : {-.11f, 0.f, .11f}) for (float z : {-.06f, .06f}) w.addSphere({x, .114f, z}, {.055f, .012f, .058f}, velvet, 12, 8);
    for (float s : {-1.f, 1.f}) {
        w.addRoundedBox({0, .146f, s*.115f}, {.376f, .05f, .008f}, .003f, velvet);
        w.addRoundedBox({s*.185f, .146f, 0}, {.008f, .05f, .23f}, .003f, velvet);
    }
    // Comb beside the drum, and the dancer's mirrored disc.
    m.addRoundedBox({-.083f, .143f, -.066f}, {.15f, .016f, .03f}, .004f, brass);
    for (int i = 0; i < 17; ++i) {
        const float x = -.151f + i*.0085f;
        m.addRoundedBox({x, .149f, -.036f - i*.0004f}, {.0055f, .004f, .034f + i*.0008f}, .0015f, steel);
    }
    for (float x : {-.158f, -.008f}) m.addRoundedBox({x, .145f, .008f}, {.01f, .062f, .032f}, .003f, brass);
    m.addCylinderSmooth({.092f, .115f, .012f}, .058f, .012f, 24, gold);
    m.addCylinderSmooth({.092f, .127f, .012f}, .048f, .003f, 24, mirror);
    out.wood = w.build();
    out.metal = m.build();

    // Lid: local origin on the hinge, standing upright, mirror facing +Z.
    MeshBuilder l, lm;
    l.addRoundedBox({0, .128f, -.006f}, {.436f, .262f, .028f}, .012f, wood);
    l.addRoundedBox({0, .128f, -.022f}, {.35f, .18f, .008f}, .0035f, grain);
    l.addRoundedBox({0, .13f, .009f}, {.386f, .214f, .008f}, .0035f, velvet);
    lm.addRoundedBox({0, .134f, .014f}, {.27f, .142f, .006f}, .0025f, mirror);
    lm.addRoundedBox({-.06f, .15f, .0175f}, {.018f, .09f, .001f}, .0004f, mirror*1.65f); // glints on the glass
    lm.addRoundedBox({-.028f, .136f, .0175f}, {.007f, .066f, .001f}, .0004f, mirror*1.45f);
    for (float s : {-1.f, 1.f}) {
        lm.addCapsule({-.135f, .134f + s*.071f, .018f}, {.135f, .134f + s*.071f, .018f}, .0065f, 10, gold);
        lm.addCapsule({s*.135f, .063f, .018f}, {s*.135f, .205f, .018f}, .0065f, 10, gold);
        for (float t : {-1.f, 1.f}) {
            lm.addSphere({s*.135f, .134f + t*.071f, .02f}, Vec3(.012f), gold, 10, 8);
            lm.addRoundedBox({s*.196f, .128f + t*.108f, .006f}, {.04f, .04f, .016f}, .007f, gold);
        }
    }
    out.lid = l.build();
    out.lidMetal = lm.build();

    // Pinned brass drum, its axis along X through the local origin.
    MeshBuilder d;
    d.addCapsule({-.07f, 0, 0}, {.07f, 0, 0}, .006f, 8, steel);
    for (int i = 0; i < 18; ++i) { // a barrel of staves reads as a cylinder along X
        const float a = i*2*PI/18;
        d.addCapsule({-.055f, std::cos(a)*.023f, std::sin(a)*.023f}, {.055f, std::cos(a)*.023f, std::sin(a)*.023f}, .0055f, 6, brass);
    }
    for (float s : {-1.f, 1.f}) d.addSphere({s*.06f, 0, 0}, {.006f, .03f, .03f}, gold, 14, 8);
    for (int i = 0; i < 40; ++i) {
        const float a = i*2.399f, x = -.05f + .1f*hashf(i*31u + 7u);
        d.addSphere({x, std::cos(a)*.0295f, std::sin(a)*.0295f}, Vec3(.0032f), steel*1.3f, 6, 5);
    }
    out.drum = d.build();

    // Side crank: pivot at the origin, turning about X.
    MeshBuilder c;
    c.addCapsule({0, 0, 0}, {.034f, 0, 0}, .009f, 10, brass);
    c.addSphere({.004f, 0, 0}, {.006f, .019f, .019f}, gold, 14, 8);
    c.addCapsule({.034f, 0, 0}, {.034f, .058f, 0}, .0075f, 10, brass);
    c.addCapsule({.034f, .058f, 0}, {.05f, .058f, 0}, .006f, 8, brass);
    c.addCapsule({.052f, .058f, 0}, {.074f, .058f, 0}, .013f, 10, grain);
    out.crank = c.build();

    // Porcelain ballerina, feet at the origin.
    MeshBuilder b;
    b.addCapsule({0, .004f, 0}, {.001f, .064f, 0}, .0058f, 8, porcelain);           // standing leg
    b.addCapsule({0, .062f, -.002f}, {-.03f, .052f, -.038f}, .0058f, 8, porcelain); // arabesque
    b.addCapsule({-.03f, .052f, -.038f}, {-.05f, .062f, -.062f}, .0042f, 8, porcelain);
    b.addSphere({0, .005f, .002f}, {.007f, .006f, .01f}, tutu, 8, 6);
    b.addLathe({{.004f, .056f}, {.052f, .05f}, {.055f, .055f}, {.03f, .066f}, {.011f, .074f}}, 26, tutu);
    b.addLathe({{.006f, .058f}, {.043f, .059f}, {.012f, .073f}}, 26, porcelain);
    b.addLathe({{.01f, .068f}, {.008f, .083f}, {.015f, .1f}, {.012f, .11f}, {.005f, .115f}}, 14, tutu*.9f);
    b.addCapsule({0, .112f, 0}, {0, .124f, 0}, .0042f, 8, porcelain);
    b.addSphere({0, .136f, 0}, {.0125f, .0145f, .0125f}, porcelain, 12, 10);
    b.addSphere({0, .141f, -.003f}, {.0136f, .0125f, .0136f}, hair, 12, 8);
    b.addSphere({0, .154f, -.006f}, Vec3(.0072f), hair, 8, 6);
    for (float s : {-1.f, 1.f}) {
        b.addCapsule({s*.012f, .106f, 0}, {s*.038f, .128f, .002f}, .0037f, 8, porcelain);
        b.addCapsule({s*.038f, .128f, .002f}, {s*.014f, .17f, .004f}, .003f, 8, porcelain);
        b.addSphere({s*.004f, .137f, .0118f}, Vec3(.0017f), hair, 6, 4);
    }
    b.addSphere({0, .13f, .0122f}, {.003f, .0013f, .0012f}, velvet*1.6f, 6, 4);
    out.dancer = b.build();

    // Light strips just inside the rim, and a soft ball for the halo above.
    MeshBuilder g;
    for (float s : {-1.f, 1.f}) {
        g.addRoundedBox({0, .166f, s*.11f}, {.36f, .006f, .003f}, .001f, white);
        g.addRoundedBox({s*.18f, .166f, 0}, {.003f, .006f, .22f}, .001f, white);
    }
    out.glow = g.build();
    MeshBuilder ball;
    ball.addSphere({0, 0, 0}, Vec3(.5f), white, 20, 14);
    out.ball = ball.build();

    // Gloved hands cradling the local carrier's box.
    MeshBuilder h;
    const Vec3 glove(.085f, .066f, .05f), seam(.14f, .1f, .07f), sleeve(.07f, .085f, .08f);
    for (float s : {-1.f, 1.f}) {
        h.addCapsule({s*.4f, -.13f, .36f}, {s*.29f, .0f, .16f}, .047f, 12, sleeve);
        h.addCapsule({s*.29f, .0f, .16f}, {s*.264f, .026f, .112f}, .046f, 12, seam);
        h.addCapsule({s*.264f, .03f, .108f}, {s*.246f, .052f, .062f}, .031f, 10, glove);
        h.addRoundedBox({s*.244f, .062f, .038f}, {.044f, .092f, .104f}, .019f, glove);
        for (int i = 0; i < 4; ++i) {
            const float z = .08f - i*.029f, r = i == 3 ? .0105f : .0125f;
            h.addCapsule({s*.246f, .032f, z}, {s*.214f, -.006f, z}, r, 8, glove);
            h.addCapsule({s*.214f, -.006f, z}, {s*.158f, -.004f, z}, r*.9f, 8, glove);
        }
        h.addCapsule({s*.244f, .092f, .08f}, {s*.236f, .14f, .132f}, .0155f, 8, glove);
        h.addCapsule({s*.236f, .14f, .132f}, {s*.2f, .158f, .153f}, .0125f, 8, glove);
    }
    out.hands = h.build();
}
}

// ---------------------------------------------------------------- state queries

bool Game::infectionBoxAllowed() const {
    const auto& round = pvpm.infection;
    return infectionOn() && !pvpm.over && round.phase == INFECTION_ACTIVE && (round.extras & IXR_MUSIC_BOX) &&
        round.last <= 0 && pvpm.infectionCount(INFECTION_SURVIVOR) > 1;
}

Vec3 Game::infectionBoxPos(const PvpPlayer& owner) const {
    const auto& box = owner.infection.box;
    if (pvpm.t < box.landed()) return box.path.position(pvpm.t);
    const auto* carrier = box.carrier ? pvpm.find(box.carrier) : nullptr;
    if (!carrier) return box.rest;
    const auto* peer = net.findById(carrier->id);
    const float yaw = carrier->id == pvpLocalId() ? player.yaw : peer ? peer->rYaw : 0.f;
    return infectionSeenBody(carrier->id) + flatForward(yaw)*BOX_REACH_OUT + Vec3(0, BOX_HANDS, 0);
}

float Game::infectionBoxGlow(const PvpPlayer& owner) const {
    const auto& box = owner.infection.box;
    if (!box.live || box.flashes >= INFECTION_BOX_FLASHES) return 0;
    if (pvpm.t < box.landed()) return .15f;
    const float left = std::max(0.f, box.nextFlash() - pvpm.t);
    const float rise = clampf(1 - left/2.f, 0, 1);
    return clampf(.16f + .08f*std::sin(pvpm.t*3) + rise*.7f + rise*.16f*std::sin(pvpm.t*15), 0, 1);
}

int Game::infectionBoxInReach(int id, const Vec3& feet) const {
    if (!infectionOn() || infectionCarrying(id)) return 0;
    for (const auto& p : pvpm.pl) {
        const auto& box = p.infection.box;
        if (!box.live || box.carrier || pvpm.t < box.landed()) continue;
        const Vec3 d = box.rest - feet;
        if (std::fabs(d.y) < 1.5f && d.x*d.x + d.z*d.z <= INFECTION_BOX_REACH*INFECTION_BOX_REACH) return p.id;
    }
    return 0;
}

// ---------------------------------------------------------------- host

bool Game::infectionBoxThrow(int id, int life, int yaw, int pitch) {
    if (!net.isHost() || !infectionBoxAllowed() || yaw < -3142 || yaw > 3142 || pitch < -1520 || pitch > 1520) return false;
    auto* p = pvpm.find(id);
    if (!living(p) || p->life != life || p->team != INFECTION_INFECTED || pvpm.infectionStunned(id) ||
        infectionMindControlled(id) || !infectionTeleportPoseAllowed(id) || !infectionWarpPoseAllowed(id)) return false;
    auto& box = p->infection.box;
    if (box.used) return false;
    const float y = yaw*.001f, pt = pitch*.001f;
    const Vec3 aim(-std::sin(y)*std::cos(pt), std::sin(pt), -std::cos(y)*std::cos(pt));
    box.path = infectionThrowPath(infectionHostBody(id), aim*7.5f + Vec3(0, 2.5f, 0));
    // A wall stops the flight in mid-air; the box still comes to rest on the floor.
    const float floor = groundHeightAt(box.path.end.x, box.path.end.z, .07f, box.path.end.y, .1f);
    box.path.end.y = floor + .09f;
    box.rest = box.path.end - Vec3(0, .09f, 0);
    box.yaw = y;
    box.used = box.live = true;
    box.carrier = box.flashes = 0;
    infectionBroadcastState();
    return true;
}

bool Game::infectionBoxCarry(int id, int life, int owner) {
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    auto* p = pvpm.find(id);
    const auto* peer = net.findById(id);
    if (!living(p) || !peer || p->life != life || p->team != INFECTION_SURVIVOR || infectionMindControlled(id)) return false;
    const Vec3 feet = infectionHostBody(id);
    if (!owner) { // put it down at the feet
        for (auto& q : pvpm.pl) {
            auto& box = q.infection.box;
            if (!box.live || box.carrier != id) continue;
            const float yaw = id == pvpLocalId() ? player.yaw : peer->yaw;
            Vec3 spot = feet + flatForward(yaw)*.5f;
            if (!lineOfSight(feet + Vec3(0, .5f, 0), spot + Vec3(0, .5f, 0))) spot = feet;
            spot.y = groundHeightAt(spot.x, spot.z, .15f, feet.y, .4f);
            box.carrier = 0;
            box.rest = spot;
            box.yaw = std::remainder(yaw, 2*PI);
            infectionBroadcastState();
            return true;
        }
        return false;
    }
    auto* q = pvpm.find(owner);
    if (!q || !infectionBoxAllowed() || infectionCarrying(id)) return false;
    auto& box = q->infection.box;
    if (!box.live || box.carrier || pvpm.t < box.landed()) return false;
    const Vec3 d = box.rest - feet;
    if (std::fabs(d.y) >= 1.5f || d.x*d.x + d.z*d.z > (INFECTION_BOX_REACH + .4f)*(INFECTION_BOX_REACH + .4f) ||
        !lineOfSight(feet + Vec3(0, 1.3f, 0), box.rest + Vec3(0, .25f, 0))) return false;
    box.carrier = id;
    infectionBroadcastState();
    return true;
}

void Game::infectionBoxUpdate() {
    if (!infectionOn() || !net.isHost()) return;
    const bool running = !pvpm.over && pvpm.infection.phase == INFECTION_ACTIVE;
    for (auto& p : pvpm.pl) {
        auto& box = p.infection.box;
        if (!box.live) continue;
        if (!running || !infectionBoxAllowed()) { // last survivor or round over: it breaks without flashing
            box.live = false;
            box.carrier = 0;
            infectionBroadcastState();
            continue;
        }
        if (box.carrier) {
            const auto* carrier = pvpm.find(box.carrier);
            if (!living(carrier) || carrier->team != INFECTION_SURVIVOR) { // rest holds where they last stood
                box.carrier = 0;
                infectionBroadcastState();
            } else {
                Vec3 spot = infectionHostBody(carrier->id);
                spot.y = groundHeightAt(spot.x, spot.z, .15f, spot.y, .4f);
                box.rest = spot;
            }
        }
        if (box.flashes >= INFECTION_BOX_FLASHES || pvpm.t < box.nextFlash()) continue;
        const Vec3 at = infectionBoxPos(p) + Vec3(0, .25f, 0);
        // Survivor bots are blinded here; people blind themselves in infectionBoxFlash.
        for (auto& e : enemies) {
            const auto* bot = pvpm.find(e.pvpBotId);
            if (!e.alive || !living(bot) || bot->team != INFECTION_SURVIVOR) continue;
            const Vec3 head = e.pos + Vec3(0, 1.6f, 0);
            const float d = length(head - at);
            if (d >= INFECTION_BOX_RANGE || !(bot->id == box.carrier || lineOfSight(at, head))) continue;
            const float blind = 1 + 2*(1 - d/INFECTION_BOX_RANGE);
            e.blindT = std::max(e.blindT, blind);
            e.reaction = std::max(e.reaction, blind);
        }
        // The third flash breaks it; a broken box has no carrier.
        if (++box.flashes >= INFECTION_BOX_FLASHES) { box.live = false; box.carrier = 0; }
        infectionBroadcastState();
    }
}

// ---------------------------------------------------------------- input

bool Game::infectionBoxInput() {
    if (!infectionOn() || state != ST_PLAY || wpnMenuOpen || showScores || msUi.open || pvpm.over ||
        pvpm.infection.phase != INFECTION_ACTIVE) return false;
    const auto* local = pvpm.find(pvpLocalId());
    if (!living(local) || local->life != pvpAppliedLife || pvpm.infectionStunned(local->id)) return false;
    if (infectionCarrying(local->id)) { // both hands are full: no other E / G / Y action
        if (pressed['E'] && gameTime - infectionBoxSentAt > .3f) {
            infectionBoxSentAt = gameTime;
            infectionWorldSend('k', 0);
        }
        return true;
    }
    if (local->team == INFECTION_INFECTED) {
        if (!pressed['M'] || local->infection.box.used || !infectionBoxAllowed() || gameTime - infectionBoxSentAt <= .5f) return false;
        infectionBoxSentAt = gameTime;
        infectionWorldSend('m', int(std::lround(std::remainder(player.yaw, 2*PI)*1000)),
            int(std::lround(clampf(player.pitch, -1.52f, 1.52f)*1000)));
        return true;
    }
    if (!pressed['E']) return false;
    const int owner = infectionBoxInReach(local->id, player.pos);
    if (!owner) return false;
    if (gameTime - infectionBoxSentAt > .3f) {
        infectionBoxSentAt = gameTime;
        infectionWorldSend('k', owner);
    }
    return true;
}

// ---------------------------------------------------------------- presentation

void Game::infectionBoxFlash(const Vec3& pos) {
    const Vec3 eye = cameraPos(), right = cameraRight();
    audio.playAt(SND_EXPLOSION, pos, eye, right, .34f, 1.5f);
    audio.playAt(SND_HITMARKER_HEAD, pos, eye, right, .7f, .45f);
    audio.playAt(SND_MUSIC_BOX, pos, eye, right, 1.f, .5f);
    LightFx light;
    light.pos = pos + Vec3(0, .3f, 0); light.color = {1.4f, 1.2f, .9f}; light.radius = 24; light.t = light.maxT = .4f;
    lightFx.push_back(light);
    for (int i = 0; i < 22 && fxRoom(); ++i) {
        Particle s;
        const bool note = i >= 6;
        s.pos = pos + Vec3(0, .15f, 0);
        s.vel = Vec3(rndRange(-3.f, 3.f), rndRange(.3f, 3.5f), rndRange(-3.f, 3.f));
        s.color = note ? Vec3(1, .72f, .34f) : Vec3(1, .96f, .88f);
        s.life = s.maxLife = note ? rndRange(.4f, .9f) : rndRange(.15f, .35f);
        s.size0 = note ? .06f : .35f; s.size1 = note ? .01f : 1.2f;
        s.alpha = .85f; s.additive = 1; s.texKind = note ? 6 : 2; s.gravity = note ? 3.f : 0.f;
        fx.ps.push_back(s);
    }
    const auto* local = pvpm.find(pvpLocalId());
    if (!living(local) || local->team != INFECTION_SURVIVOR || (state != ST_PLAY && state != ST_PAUSE)) return;
    const auto* carried = pvpm.infectionCarriedBox(local->id);
    // A box that goes off at arm's length is in this player's own hands.
    const bool held = carried || length(pos - (player.pos + Vec3(0, BOX_HANDS + .25f, 0))) < .9f;
    const float distance = held ? .5f : length(eye - pos);
    if (distance >= INFECTION_BOX_RANGE) return;
    const float facing = held ? 1.f : dot(normalize(pos - eye), cameraForward(false));
    const bool sight = held || distance < .6f || lineOfSight(pos, eye);
    // The frag flashbang's curve, stretched to this box's range.
    float blind = flashPlayerBlind(distance*FLASH_RADIUS/INFECTION_BOX_RANGE, facing, sight);
    if (blind <= 0) return;
    blind *= perkFlashScale(hasPerk(PERK_HARDENED) ? PERK_HARDENED : 0);
    if (blind > flashBlind) { flashBlind = blind; flashBlindTotal = blind; }
    audio.playTinnitus(std::min(blind, 4.5f));
}

void Game::infectionBoxPresent() {
    if (!infectionOn()) return;
    const Vec3 eye = cameraPos(), right = cameraRight();
    for (const auto& p : pvpm.pl) {
        const auto& box = p.infection.box;
        auto& seen = infectionExtrasSeen[p.id];
        if (!box.used) { seen.flashes = 0; seen.note = -1; seen.box = seen.carried = false; continue; }
        const Vec3 at = infectionBoxPos(p) + Vec3(0, .2f, 0);
        const float cover = lineOfSight(eye, at) ? 0.f : .45f;
        if (box.live && !seen.box && pvpm.t - box.path.born < 1.f) {
            audio.playAt(SND_BOLT, at, eye, right, .8f, .65f, cover);
            seen.note = -1;
        }
        if (box.flashes > seen.flashes) {
            // A late joiner is not flashed by history.
            // The last flash breaks the box in the same snapshot: if it was carried it went off in those hands.
            const Vec3 source = at + Vec3(0, !box.live && seen.carried ? BOX_HANDS : .05f, 0);
            if (pvpm.t - (box.landed() + INFECTION_BOX_BEAT*box.flashes) < 1.5f) infectionBoxFlash(source);
        } else if (seen.box && !box.live) { // broken early
            audio.playAt(SND_IMPACT_WOOD, at, eye, right, 1.f, .8f, cover);
            audio.playAt(SND_MUSIC_BOX, at, eye, right, .8f, .42f, cover);
        }
        seen.flashes = box.flashes;
        const bool carried = box.live && box.carrier != 0;
        if (carried != seen.carried && box.live) audio.playAt(SND_EQUIP, at, eye, right, .7f, .8f, cover);
        seen.carried = carried;
        seen.box = box.live;
        if (!box.live || pvpm.t < box.landed()) continue;
        // The note to play follows from the time since landing, so every screen hears the same tune.
        const float since = pvpm.t - box.landed();
        const int beat = int(since/INFECTION_BOX_BEAT);
        const float s = since - beat*INFECTION_BOX_BEAT, hurry = INFECTION_BOX_BEAT - 2.f;
        const int slowNotes = int(hurry/NOTE_SLOW) + 1;
        const int step = s >= NOTE_WRONG_AT ? 100 : s < hurry ? int(s/NOTE_SLOW) : slowNotes + int((s - hurry)/NOTE_FAST);
        const int note = beat*1000 + step;
        if (note == seen.note) continue;
        seen.note = note;
        if (step == 100) { audio.playAt(SND_MUSIC_BOX, at, eye, right, 1.f, .53f, cover); continue; }
        const int tone = WALTZ[(beat*(slowNotes + 9) + step) % WALTZ_NOTES];
        if (tone != REST) audio.playAt(SND_MUSIC_BOX, at, eye, right, step % 3 == 0 ? .9f : .68f, std::pow(2.f, tone/12.f), cover);
    }
}

void Game::infectionBoxDraw() {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    static BoxMeshes mesh;
    static bool built = false;
    const Vec3 eye = cameraPos();
    const float sight = infectionSight() + 10;
    const int me = pvpLocalId();
    for (const auto& p : pvpm.pl) {
        const auto& box = p.infection.box;
        if (!box.live) continue;
        if (!built) { built = true; buildBox(mesh); }
        const bool flying = pvpm.t < box.landed(), mine = !flying && box.carrier == me;
        const Vec3 pos = infectionBoxPos(p);
        if (!mine && length2(pos - eye) > sight*sight) continue;
        if (!flying && box.carrier && infectionPhantom(box.carrier)) continue; // no monster carries a music box
        Mat4 root;
        if (mine) { // low in front of the camera, with a slow heavy bob
            const Vec3 forward = cameraForward(), side = cameraRight(), up = cameraUp();
            const float walk = player.camBob;
            const Vec3 at = eye + forward*.72f - up*(.43f - std::sin(player.bobPhase)*.016f*walk - std::sin(gameTime*1.7f)*.004f) +
                side*(std::cos(player.bobPhase*.5f)*.014f*walk);
            root = basis(side, up, -forward, at)*Mat4::rotationX(.3f)*Mat4::rotationZ(std::sin(player.bobPhase*.5f)*.035f*walk)*
                Mat4::scaling(Vec3(BOX_SCALE));
        } else if (flying) {
            const float spin = (pvpm.t - box.path.born)*7;
            root = Mat4::translation(pos)*Mat4::rotationY(box.yaw)*Mat4::rotationX(spin)*Mat4::translation({0, -.1f, 0});
        } else if (box.carrier) {
            const auto* peer = net.findById(box.carrier);
            root = Mat4::translation(pos - Vec3(0, .1f, 0))*Mat4::rotationY((peer ? peer->rYaw : box.yaw) + PI); // the open front faces away from the carrier
        } else {
            root = Mat4::translation(pos)*Mat4::rotationY(box.yaw)*Mat4::rotationZ(.06f)*Mat4::rotationX(-.04f);
        }
        const float glow = infectionBoxGlow(p);
        const float turn = flying ? 0.f : (pvpm.t - box.landed())*(2.6f + glow*5);
        sceneShader.set1i("uUseTex", 0);
        sceneShader.set1i("uUseNormal", 0);
        sceneShader.set1i("uUseRough", 0);
        sceneShader.set1f("uHeat", 0);
        sceneShader.set1f("uEmissive", 0);
        sceneShader.set3f("uBaseColor", .30f, .29f, .28f); // aged wood and gilt: a flashlight must not bleach it
        // The carried box never sinks into a wall the player stands against.
        if (mine) glDepthRange(0, .05);
        const auto part = [&](const Mesh& m, const Mat4& local) { sceneShader.setMat4("uModel", root*local); m.draw(); };
        const Mat4 lid = Mat4::translation({0, .188f, -.142f})*Mat4::rotationX(-.3f);
        sceneShader.set1f("uRoughness", .5f);
        sceneShader.set1f("uSpecular", .16f);
        part(mesh.wood, Mat4::identity());
        part(mesh.lid, lid);
        sceneShader.set1f("uRoughness", .24f);
        sceneShader.set1f("uSpecular", .8f);
        part(mesh.metal, Mat4::identity());
        part(mesh.lidMetal, lid);
        part(mesh.drum, Mat4::translation({-.083f, .146f, .008f})*Mat4::rotationX(turn*.6f));
        part(mesh.crank, Mat4::translation({.214f, .11f, -.01f})*Mat4::rotationX(turn));
        sceneShader.set1f("uRoughness", .22f);
        sceneShader.set1f("uSpecular", .55f);
        part(mesh.dancer, Mat4::translation({.092f, .13f, .012f})*Mat4::rotationY(turn*.9f));
        if (mine) {
            sceneShader.set1f("uRoughness", .7f);
            sceneShader.set1f("uSpecular", .08f);
            part(mesh.hands, Mat4::identity());
        }
        // Warm light from inside, swelling before the flash.
        sceneShader.set1f("uEmissive", 1);
        sceneShader.set3f("uBaseColor", Vec3(1.f, .6f, .2f)*(.12f + 1.7f*glow*glow));
        part(mesh.glow, Mat4::identity());
        const GLboolean blending = glIsEnabled(GL_BLEND);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        sceneShader.set3f("uBaseColor", Vec3(.05f, .028f, .009f)*(.12f + glow*glow*3.f));
        for (float size : {.7f, 1.f, 1.35f})
            part(mesh.ball, Mat4::translation({0, .19f, 0})*Mat4::scaling(Vec3(.34f, .12f, .21f)*(size*(1 + glow*.35f))));
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (!blending) glDisable(GL_BLEND);
        if (mine) glDepthRange(0, 1);
    }
    sceneShader.set1f("uEmissive", 1);
    sceneShader.set1f("uRoughness", .88f);
    sceneShader.set1f("uSpecular", .02f);
    sceneShader.set3f("uBaseColor", 1, 1, 1);
    sceneShader.setMat4("uModel", Mat4::identity());
}

void Game::infectionBoxHud() {
    const auto* local = pvpm.find(pvpLocalId());
    if (!infectionOn() || !living(local) || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    const float u = hud720(float(width), float(height)), x = width*.5f;
    const Vec4 warm(1, .8f, .46f, 1), red(1, .45f, .34f, 1);
    if (local->team == INFECTION_INFECTED) {
        if (!local->infection.box.used && infectionBoxAllowed())
            hud.centered(fontSmall, x, height*.765f, .29f*u, warm, "M  MUSIC BOX");
        return;
    }
    const auto* carried = pvpm.infectionCarriedBox(local->id);
    const int reach = carried ? 0 : infectionBoxInReach(local->id, player.pos);
    const auto* owner = carried ? carried : reach ? pvpm.find(reach) : nullptr;
    if (!owner) return;
    const int seconds = int(std::ceil(std::max(0.f, owner->infection.box.nextFlash() - pvpm.t)));
    const float y = height*(carried ? .405f : .665f); // above the lid in your arms, below the box on the ground
    hud.rect(x - 150*u, y - 12*u, 300*u, 52*u, {.05f, .03f, .01f, .72f});
    hud.centered(fontSmall, x, y, .42f*u, warm, carried ? "CARRYING / E PUT DOWN" : "E  LIFT THE MUSIC BOX");
    hud.centered(fontSmall, x, y + 22*u, .34f*u, seconds <= 2 ? red : warm, "FLASH IN " + std::to_string(seconds) + "s");
}

// ---------------------------------------------------------------- host bots

void Game::infectionBotAbilities() {
    if (!infectionOn() || !net.isHost() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    static std::unordered_map<int, float> thinkAt; // match time of each bot's next decision
    for (const auto& e : enemies) {
        if (!e.alive || e.pvpBotId <= 0) continue;
        auto* bot = pvpm.find(e.pvpBotId);
        if (!living(bot) || bot->team != INFECTION_INFECTED || pvpm.infectionStunned(bot->id)) continue;
        float& next = thinkAt[bot->id];
        if (pvpm.t < next && next - pvpm.t < 1.f) continue; // a new match restarts the clock
        next = pvpm.t + .25f;
        const Vec3 feet = infectionHostBody(bot->id), from = feet + Vec3(0, 1.5f, 0);
        const int kind = bot->infection.kind;
        for (const auto& human : pvpm.pl) {
            if (!living(&human) || human.team != INFECTION_SURVIVOR || pvpm.isProtected(human.id)) continue;
            const Vec3 chest = infectionHostBody(human.id) + Vec3(0, 1.1f, 0), d = chest - from;
            const float distance = length(d);
            const bool swap = kind == INFECTION_SWAPPER && distance > 15 && distance < 80 && !bot->infection.swap.until;
            const bool leash = kind == INFECTION_LEASH && distance > 4 && distance < 10 && pvpm.t >= bot->infection.leash.ready;
            const bool box = !bot->infection.box.used && distance < 14 && distance > 3 &&
                pvpm.infectionCampTime(human.id) > 40 && infectionBoxAllowed();
            if (!(swap || leash || box) || !lineOfSight(from, chest)) continue;
            const float roll = rndRange(0, 1);
            const int yaw = int(std::lround(std::atan2(-d.x, -d.z)*1000));
            const float pitch = std::atan2(d.y, std::sqrt(d.x*d.x + d.z*d.z));
            const int aim = int(std::lround(clampf(pitch, -1.52f, 1.52f)*1000));
            if (box && roll < .2f) {
                // Lob it a little high so it lands near their feet rather than short.
                infectionBoxThrow(bot->id, bot->life, yaw, int(std::lround(clampf(pitch + .2f, -1.52f, 1.52f)*1000)));
            } else if (swap && roll < .03f) {
                infectionSwapAction(bot->id, pvpm.epoch, bot->life, yaw, aim, bot->infection.swap.request + 1);
            } else if (leash && roll < .35f) {
                infectionLeashAction(bot->id, pvpm.epoch, bot->life, yaw, aim, bot->infection.leash.request + 1);
            }
            break;
        }
    }
}
