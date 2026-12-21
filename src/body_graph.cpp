#include "body_graph.h"
#include "weapon_presentation.h"
#include "weapon_roster.h"
#include <algorithm>
#include <cmath>

namespace {
float approach(float v, float target, float rate, float dt) { return v + (target - v) * (1.f - std::exp(-rate * dt)); }
float wrap(float a) { return std::remainder(a, 2 * PI); }
float smooth(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
float frac(float x) { return x - std::floor(x); }
void mix(float& v, float target, float w) { v += (target - v) * w; }
void mix(Vec3& v, const Vec3& target, float w) { v = v + (target - v) * w; }
}

int bodyFootfalls(float before, float after) {
    float travelled = wrap(after - before);
    if (travelled <= 0) return 0;
    const float from = (before - BODY_FOOTFALL) / PI;
    return clampInt((int)std::floor(from + travelled / PI) - (int)std::floor(from), 0, 2);
}

void bodyUpdate(BodyAnim& b, const BodyInput& in, float dt) {
    dt = clampf(dt, 0.f, .1f);
    if (!b.init) {
        b.init = true;
        b.lastPos = in.pos;
        b.footYaw = in.yaw;
        b.weapon = in.weapon;
        b.senderPhase = b.loco.gaitPhase;
        b.phase = wrap(b.loco.gaitPhase - BODY_FOOTFALL + PI * .5f);
    }
    Vec3 delta = in.pos - b.lastPos;
    b.lastPos = in.pos;
    if (length(delta) > 2.f) delta = Vec3();
    const Vec3 seen = dt > 1e-5f ? delta / dt * std::min(1.f, 40.f * dt / std::max(1e-5f, length(delta))) : Vec3();   // capped at 40 m/s

    if (!b.driven) {
        LocoFacts f;
        f.vel = Vec3(seen.x, clampf(in.verticalSpeed, -60.f, 60.f), seen.z);
        f.yaw = in.yaw;
        f.grounded = std::fabs(in.verticalSpeed) < .5f;
        f.sprint = (in.flags & WP_SPRINT) != 0;
        f.crouched = (in.flags & WP_CROUCH) != 0;
        f.aiming = (in.flags & WP_AIM) != 0;
        f.slide = (in.flags & WP_SLIDE) != 0;
        f.stance = f.crouched || f.slide ? 1.f : 0.f;
        const float flat = std::sqrt(seen.x * seen.x + seen.z * seen.z);
        f.gaitPhase = std::fmod(b.loco.gaitPhase + (f.grounded && !f.slide ? flat * dt * 1.45f : 0.f), 2 * PI);
        if (f.slide) { f.from = b.loco.from; f.to = b.loco.to; f.actionDur = .9f; }
        locoStep(b.loco, f, dt);
    }
    const LocoState& s = b.loco;
    const Loco st = s.state;

    const float flat = std::sqrt(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
    const float speed = st == Loco::Mantle || st == Loco::Ladder ? 0.f : std::min(flat, 14.f);
    b.speed = approach(b.speed, speed, 14, dt);
    if (speed > .3f) b.dir = wrap(b.dir + wrap(s.moveDir - b.dir) * (1.f - std::exp(-12.f * dt)));

    // start / stop / pivot: lean into the change of velocity
    const float vf = std::cos(s.moveDir) * speed, vr = std::sin(s.moveDir) * speed;
    const float oldF = b.velF, oldR = b.velR;
    b.velF = approach(b.velF, vf, 9, dt);
    b.velR = approach(b.velR, vr, 9, dt);
    const float inv = dt > 1e-5f ? 1.f / dt : 0.f;
    b.leanF = approach(b.leanF, clampf((b.velF - oldF) * inv * .012f, -.22f, .22f), 8, dt);
    b.leanR = approach(b.leanR, clampf((b.velR - oldR) * inv * .010f, -.18f, .18f), 8, dt);

    const bool tac = st == Loco::TacSprint, sprint = tac || st == Loco::Sprint;
    const bool crouched = st == Loco::Crouch || st == Loco::CrouchWalk;
    const bool gaited = st != Loco::Slide && st != Loco::Air && st != Loco::Mantle && st != Loco::Ladder && st != Loco::Swim && st != Loco::Down;
    b.move = approach(b.move, gaited ? smooth((b.speed - .2f) / 1.f) : 0.f, 12, dt);
    b.run = approach(b.run, !crouched && !(in.flags & WP_AIM) ? smooth((b.speed - 3.2f) / 1.2f) : 0.f, 9, dt);
    b.sprint = approach(b.sprint, sprint ? 1.f : 0.f, 9, dt);
    b.tac = approach(b.tac, tac ? 1.f : 0.f, 10, dt);
    // Stance covers crouch walking; a standing state wins over a lingering eye height.
    b.crouch = approach(b.crouch, crouched || ((in.flags & WP_CROUCH) && gaited) ? 1.f : 0.f, 11, dt);
    b.slide = approach(b.slide, st == Loco::Slide ? 1.f : 0.f, 14, dt);
    b.air = approach(b.air, st == Loco::Air ? 1.f : 0.f, 14, dt);
    b.mantle = approach(b.mantle, st == Loco::Mantle ? 1.f : 0.f, st == Loco::Mantle ? 16.f : 10.f, dt);
    b.ladder = approach(b.ladder, st == Loco::Ladder ? 1.f : 0.f, 11, dt);
    b.swim = approach(b.swim, st == Loco::Swim ? 1.f : 0.f, 8, dt);
    b.ads = approach(b.ads, (in.flags & WP_AIM) && !sprint ? 1.f : 0.f, 14, dt);
    b.vy = approach(b.vy, s.vel.y, 14, dt);
    b.fire = approach(b.fire, (in.flags & WP_FIRE) ? 1.f : 0.f, 25, dt);

    // landing: remember the fall, then dip once on touchdown
    if (st == Loco::Air) b.fallSpeed = std::max(b.fallSpeed, -s.vel.y);
    else {
        if (b.fallSpeed > 1.5f) { b.landT = 0; b.landAmp = clampf(b.fallSpeed * .022f, .05f, .22f); }
        b.fallSpeed = 0;
    }
    b.landT = std::min(1.f, b.landT + dt);

    // gait phase: advance with the distance, then pull softly onto the owner's footfalls
    const bool longStep = st == Loco::Run || sprint || b.speed > 3.6f;
    const float harmonic = longStep && !crouched ? 1.f : 2.f;
    b.cycle = approach(b.cycle, 2 * PI / (1.45f * harmonic), 8, dt);
    if (gaited && speed > .3f) {
        b.phase += speed * dt * 2 * PI / b.cycle;
        const float target = harmonic * (s.gaitPhase - BODY_FOOTFALL) + PI * .5f;
        b.phase = wrap(b.phase + wrap(target - b.phase) * (1.f - std::exp(-5.f * dt)));
    }
    b.senderPhase = s.gaitPhase;

    // turn in place: planted feet keep their heading until the twist is too large, then step round
    float offset = wrap(b.footYaw - in.yaw);
    if (b.move > .3f || !gaited) {
        b.turning = false;
        b.footYaw = wrap(b.footYaw - offset * (1.f - std::exp(-10.f * dt)));
        b.stepping = approach(b.stepping, 0, 10, dt);
    } else {
        if (std::fabs(offset) > .95f) b.turning = true;
        else if (std::fabs(offset) < .08f) b.turning = false;
        if (b.turning) b.footYaw = wrap(b.footYaw - clampf(offset, -7.f * dt, 7.f * dt));
        b.stepping = approach(b.stepping, b.turning ? 1.f : 0.f, 10, dt);
    }
    offset = clampf(wrap(b.footYaw - in.yaw), -1.35f, 1.35f);
    b.footYaw = wrap(in.yaw + offset);
    // hips turn part of the way into the movement direction; the feet cover the rest (eight directions)
    const float travel = -.45f * std::sin(2.f * b.dir);   // continuous: diagonals turn the hips, strafe / backpedal do not
    b.hipYaw = approach(b.hipYaw, lerpf(offset, travel, b.move), 16, dt);

    if (b.weapon != in.weapon) { b.weapon = in.weapon; b.draw = BODY_DRAW_TIME; }
    else b.draw = std::max(0.f, b.draw - dt);
}

Vec3 bodyFootProbe(const BodyAnim& b, int side) {
    const float sg = side == 0 ? 1.f : -1.f;
    const float u = frac((b.phase - PI * .5f) / (2 * PI) + (side == 0 ? .5f : 0.f));
    const float along = .35f * std::cos(2 * PI * u) * b.move;
    return Vec3(sg * BODY_HIP_X + std::sin(b.dir) * along, 0, -std::cos(b.dir) * along);
}

BodyPose bodySample(const BodyAnim& b, const BodyInput& in, float bulk) {
    BodyPose p;
    bulk = bulk > .5f ? bulk : 1.f;
    const float run = b.run * b.move, sprint = b.sprint * b.move, tac = b.tac * b.move, cr = b.crouch;
    const Vec3 d(std::sin(b.dir), 0, -std::cos(b.dir));
    const float sideways = std::fabs(std::sin(b.dir)), back = std::max(0.f, -std::cos(b.dir));
    const float hc = std::cos(b.hipYaw), hs = std::sin(b.hipYaw);
    const auto turn = [&](const Vec3& v) { return Vec3(hc * v.x + hs * v.z, v.y, -hs * v.x + hc * v.z); };

    // ---- gait: during stance the foot moves back exactly as fast as the body moves forward
    float reach = .86f;                      // longest stance travel, metres
    mix(reach, .94f, run); mix(reach, 1.02f, sprint); mix(reach, .72f, cr);
    reach *= 1.f - .42f * sideways - .22f * back;
    const float beta = std::min(.56f, reach / std::max(.5f, b.cycle));
    const float stroke = beta * b.cycle / bulk;
    float lift = .09f;
    mix(lift, .17f, run); mix(lift, .24f, sprint); mix(lift, .30f, tac); mix(lift, .08f, cr);
    float kick = .05f * run + .20f * sprint + .08f * tac;
    const float cycleU = (b.phase - PI * .5f) / (2 * PI);
    for (int side = 0; side < 2; ++side) {
        const float sg = side == 0 ? 1.f : -1.f;
        const float u = frac(cycleU + (side == 0 ? .5f : 0.f));
        float along, up = 0;
        if (u < beta) along = stroke * (.5f - u / beta);
        else {
            const float w = (u - beta) / (1.f - beta), arc = std::sin(PI * w);
            along = stroke * (smooth(w) - .5f);
            up = lift * arc + kick * arc * (1.f - w);
            along -= kick * .5f * arc * (1.f - w);
        }
        // idle stance: a slight fighting stagger, wider when crouched
        Vec3 rest(sg * (BODY_HIP_X + .035f + .04f * cr), 0, side == 0 ? .09f + .20f * cr : -.07f - .05f * cr);
        Vec3 moving(sg * (BODY_HIP_X + .03f * sideways), 0, side == 0 ? .07f * sideways : -.07f * sideways);
        Vec3 pos = turn(rest) + (turn(moving) - turn(rest)) * b.move + d * (along * b.move);
        pos.y = BODY_ANKLE + up * b.move;
        // turn in place: alternate little steps
        pos.y += .075f * b.stepping * (1.f - b.move) * std::max(0.f, std::sin(b.footYaw * 6.f + (side == 0 ? 0.f : PI)));
        p.foot[side].pos = pos;
        p.foot[side].pitch = u >= beta ? -(.35f + .5f * sprint) * std::sin(PI * (u - beta) / (1.f - beta)) * b.move : 0.f;
    }

    const float bob = std::cos(2.f * b.phase);
    p.pelvisY = .915f;
    p.pelvisY -= b.move * (.025f + .018f * bob) + run * .03f + sprint * .035f;
    p.pelvisY -= cr * .31f;
    p.pelvisX = .022f * b.move * std::sin(b.phase) * (1.f - sprint);
    p.pelvisRoll = .035f * b.move * std::cos(b.phase) - b.leanR * .4f;
    p.hipYaw = b.hipYaw + .10f * b.move * std::sin(b.phase) * std::cos(b.dir);

    // ---- upper body
    p.torsoYaw = -.08f * b.move * std::sin(b.phase) - .13f * (1.f - sprint);
    p.torsoPitch = -(.06f * run + .24f * sprint + .13f * tac + .22f * cr) - b.leanF + back * .06f * b.move;
    p.torsoRoll = -b.leanR - .03f * sideways * b.move * (std::sin(b.dir) > 0 ? 1.f : -1.f);
    const float pitch = clampf(in.aimPitch, -1.4f, 1.4f);
    const float aimable = (1.f - .8f * sprint) * (1.f - b.mantle) * (1.f - b.ladder) * (1.f - b.swim);
    p.spineAim = pitch * .45f * aimable;
    p.neckAim = pitch * .38f * (1.f - b.mantle) * (1.f - b.ladder);
    p.gunAim = pitch * .50f * aimable;

    // ---- gun hold per state (torso space)
    p.gunPos = Vec3(.12f, .27f, -.26f);
    const auto gun = [&](const Vec3& pos, float yaw, float pit, float roll, float w) {
        w = clampf(w, 0, 1);
        if (w <= 0) return;
        const float total = p.gunW * (1.f - w) + w;  // "over" compositing: continuous for any weights
        const float k = w / total;
        mix(p.gunPos, pos, k); mix(p.gunYaw, yaw, k); mix(p.gunPitch, pit, k); mix(p.gunRoll, roll, k);
        p.gunW = total;
    };
    const float firing = b.fire;
    const auto hand = [&](int side, const Vec3& pos, float w) {   // same compositing as the gun
        w = clampf(w, 0, 1);
        if (w <= 0) return;
        const float total = p.handW[side] * (1.f - w) + w;
        mix(p.hand[side], pos, w / total);
        p.handW[side] = total;
    };
    gun(Vec3(.105f, .425f, -.265f), .05f, 0, -.07f, b.ads);                                  // shouldered, on the sight line
    p.headRoll = -.16f * b.ads; p.headPitch = -.07f * b.ads; p.headYaw = -.06f * b.ads;
    const float pump = std::sin(b.phase);
    gun(Vec3(.07f + .03f * pump, .24f + .03f * bob, -.25f), .95f, -.38f, .28f, b.sprint * (1.f - b.tac) * (1.f - firing));
    gun(Vec3(.25f, .36f + .05f * bob, -.20f - .06f * pump), .15f, 1.30f, -.20f, b.tac * (1.f - firing));
    hand(1, Vec3(-.30f, p.pelvisY + .18f - .10f * std::fabs(pump), -.08f + .36f * pump), b.tac * (1.f - firing));   // the free arm pumps

    // ---- slide: low, one leg leading, leaning back with the gun up
    if (b.slide > 0) {
        const float w = b.slide;
        const Vec3 side(-d.z, 0, d.x);
        mix(p.foot[0].pos, d * .62f + side * .10f + Vec3(0, BODY_ANKLE + .02f, 0), w);
        mix(p.foot[1].pos, d * .12f - side * .26f + Vec3(0, BODY_ANKLE + .03f, 0), w);
        mix(p.foot[0].pitch, .25f, w); mix(p.foot[1].pitch, -.5f, w);
        mix(p.pelvisY, .34f, w); mix(p.pelvisZ, -d.z * -.10f, w); mix(p.pelvisX, -d.x * .10f, w);
        mix(p.pelvisPitch, .12f, w);
        mix(p.torsoPitch, .30f, w);
        mix(p.torsoRoll, -.16f, w);
        gun(Vec3(.11f, .39f, -.30f), .08f, 0, -.22f, w * (1.f - b.ads));
    }
    // ---- jump / fall
    if (b.air > 0) {
        const float w = b.air, rise = smooth(b.vy / 5.f), fall = smooth(-b.vy / 8.f);
        mix(p.foot[0].pos, Vec3(.14f, BODY_ANKLE + .16f + .20f * rise - .06f * fall, .20f), w);
        mix(p.foot[1].pos, Vec3(-.14f, BODY_ANKLE + .30f + .14f * rise - .16f * fall, -.16f), w);
        mix(p.foot[0].pitch, -.5f, w); mix(p.foot[1].pitch, -.2f + .25f * fall, w);
        mix(p.pelvisY, .90f, w);
        mix(p.torsoPitch, -.10f - .06f * fall, w);
        gun(Vec3(.12f, .30f, -.27f), .22f, -.12f - .15f * fall, .08f, w * (1.f - b.ads) * (1.f - firing));
    }
    // ---- landing: one knee-bend scaled by the fall
    if (b.landT < .34f) {
        const float dip = b.landAmp * std::sin(PI * std::sqrt(b.landT / .34f)) * (1.f - b.slide) * (1.f - b.air);
        p.pelvisY -= dip;
        p.torsoPitch -= dip * 1.1f;
        gun(Vec3(.12f, .24f, -.26f), .25f, -.25f, .10f, clampf(dip * 4.f, 0, 1) * (1.f - b.ads));
    }
    const auto stow = [&](float w) {             // slung across the back
        gun(Vec3(.04f, .24f, .19f), 1.45f, .95f, .10f, w);
    };
    // ---- mantle: hands on the ledge, push up, bring a knee over
    if (b.mantle > 0) {
        const float w = b.mantle;
        const float t = clampf(b.loco.stateT / std::max(.1f, b.loco.actionDur), 0, 1);
        const float ledge = clampf(b.loco.to.y - in.pos.y, 0, 1.9f);
        const float over = smooth((t - .35f) / .55f);
        for (int side = 0; side < 2; ++side) {
            const float sg = side == 0 ? 1.f : -1.f;
            hand(side, Vec3(sg * .24f, clampf(ledge + .03f, .35f, 1.75f), -.38f + .10f * over),
                 w);       // the gun is slung: hands stay forward until the mantle blends out
        }
        mix(p.foot[0].pos, Vec3(.14f, BODY_ANKLE + clampf(ledge, 0, .60f) * over + .06f, .10f - .38f * over), w);
        mix(p.foot[1].pos, Vec3(-.13f, BODY_ANKLE + .08f + .12f * over, .22f), w);
        mix(p.foot[0].pitch, -.2f, w); mix(p.foot[1].pitch, -.8f, w);
        mix(p.pelvisY, .86f - .16f * std::sin(PI * t), w);
        mix(p.torsoPitch, -.20f - .55f * std::sin(PI * clampf(t * .9f, 0, 1)), w);
        stow(w);
    }
    // ---- ladder: alternate hands and feet with the height climbed
    if (b.ladder > 0) {
        const float w = b.ladder, c = std::sin(in.pos.y * 5.2f);
        for (int side = 0; side < 2; ++side) {
            const float sg = side == 0 ? 1.f : -1.f, k = .5f + .5f * c * sg;
            hand(side, Vec3(sg * .21f, 1.22f + .40f * k, -.34f), w);
            mix(p.foot[side].pos, Vec3(sg * .15f, BODY_ANKLE + .06f + .36f * (1.f - k), -.22f), w);
            mix(p.foot[side].pitch, .15f, w);
        }
        mix(p.pelvisY, .90f, w); mix(p.torsoPitch, -.10f, w); mix(p.torsoYaw, .10f * c, w); mix(p.hipYaw, 0, w);
        stow(w);
    }
    // ---- swim: body tipped forward, flutter kick, breaststroke arms
    if (b.swim > 0) {
        const float w = b.swim, t = b.loco.stateT * 5.f;
        for (int side = 0; side < 2; ++side) {
            const float sg = side == 0 ? 1.f : -1.f, k = std::sin(t * 1.4f + (side == 0 ? 0.f : PI));
            mix(p.foot[side].pos, Vec3(sg * .15f, .42f + .17f * k, .52f), w);
            mix(p.foot[side].pitch, -1.0f, w);
            const float stroke2 = std::sin(t * .7f);
            hand(side, Vec3(sg * (.22f + .22f * std::max(0.f, stroke2)), 1.18f + .06f * stroke2, -.55f + .22f * std::cos(t * .7f)), w);
        }
        mix(p.pelvisY, .92f, w); mix(p.pelvisZ, .12f, w);
        mix(p.torsoPitch, -.95f, w);
        p.neckAim += .70f * w;
        stow(w);
    }
    // ---- draw / holster after a weapon change
    if (b.draw > 0) {
        const float u = 1.f - b.draw / BODY_DRAW_TIME;
        const float w = u < .25f ? smooth(u / .25f) : 1.f - smooth((u - .25f) / .75f);
        gun(Vec3(.24f, .05f, .05f), .35f, -1.25f, .35f, w);
    }
    // ---- dropkick: both feet driven forward, pelvis dropped, torso thrown
    // back, gun pulled in tight. actionU runs the whole kick: the feet peak
    // at the contact frame (u = 0.5, ~0.18 s), HOLD through u = 0.62 so
    // observers clearly read the kick, then tuck back for the landing.
    if (in.flags & WP_DROPKICK) {
        const float u = clampf(in.actionU / 1000.f, 0, 1);
        const float thrust = u < .5f ? smooth(u / .5f)
                           : u < .62f ? 1.f
                           : 1.f - smooth((u - .62f) / .38f);
        const float w = clampf(thrust * 1.4f, 0, 1);
        for (int side = 0; side < 2; ++side) {
            const float sg = side == 0 ? 1.f : -1.f;
            mix(p.foot[side].pos, Vec3(sg * .16f, .72f, -.78f), w);
            mix(p.foot[side].pitch, -.95f, w);  // soles toward the victim
        }
        mix(p.pelvisY, .50f, w);
        mix(p.pelvisZ, .08f, w);                // hips back, feet through the target
        mix(p.pelvisPitch, .50f, w);
        mix(p.torsoPitch, .58f, w);             // lean back into the kick
        mix(p.torsoYaw, 0.f, w);
        p.headPitch += -.18f * w;               // chin tucked, eyes on the victim
        gun(Vec3(.18f, .14f, -.14f), .65f, -.6f, .4f, w);
    }
    // ---- knockdown: thrown onto the back, sprawled. actionU is the fallen
    // weight 0..1000 (dropkick::KnockState::pose): fast drop, held sprawl,
    // then the get-up as the weight falls back to 0.
    if (in.flags & WP_KNOCKDOWN) {
        const float w = smooth(clampf(in.actionU / 1000.f, 0, 1));
        mix(p.foot[0].pos, Vec3(.20f, .10f, -.58f), w);
        mix(p.foot[1].pos, Vec3(-.24f, .12f, -.46f), w);   // staggered sprawl
        mix(p.foot[0].pitch, .45f, w); mix(p.foot[1].pitch, .30f, w);
        mix(p.pelvisY, .24f, w);
        mix(p.pelvisZ, .10f, w);
        mix(p.pelvisPitch, 1.15f, w);
        mix(p.pelvisRoll, .16f, w);
        mix(p.torsoPitch, 1.32f, w);            // flat on the back
        mix(p.torsoRoll, .22f, w);
        mix(p.torsoYaw, .10f, w);
        p.headPitch += -.55f * w;               // head up, still looking around
        p.spineAim *= 1.f - w; p.neckAim *= 1.f - .5f * w; p.gunAim *= 1.f - w;
        gun(Vec3(.24f, .02f, -.08f), .8f, -.9f, .55f, w);   // gun loose across the body
    }
    // ---- gun bash: pull back, drive the stock through
    if ((in.flags & WP_MELEE) && !(in.flags & WP_DROPKICK) && !(in.flags & WP_KNOCKDOWN) && in.weapon != W_KATANA) {
        const float u = clampf(in.actionU / 1000.f, 0, 1);
        const float wind = u < .22f ? smooth(u / .22f) : 1.f - smooth((u - .22f) / .16f);
        const float hit = u < .22f ? 0.f : (u < .45f ? smooth((u - .22f) / .23f) : 1.f - smooth((u - .45f) / .55f));
        gun(Vec3(.22f, .36f, -.10f), .85f, .35f, .5f, std::max(0.f, wind));
        gun(Vec3(-.02f, .40f, -.46f), 1.65f, .10f, .75f, hit);
        p.torsoYaw += -.35f * std::max(0.f, wind) + .48f * hit;
        p.torsoPitch -= .16f * hit;
    }

    // ---- feet on the ground, pelvis within leg reach
    const float grounded = (1.f - b.air) * (1.f - b.mantle) * (1.f - b.ladder) * (1.f - b.swim);
    p.pelvisY += std::min(0.f, std::min(b.ground[0], b.ground[1])) * grounded;
    for (int side = 0; side < 2; ++side) p.foot[side].pos.y += b.ground[side] * grounded;
    for (int side = 0; side < 2; ++side) {
        const Vec3 hip = Vec3(p.pelvisX, 0, p.pelvisZ) + turn(Vec3((side == 0 ? 1.f : -1.f) * BODY_HIP_X, 0, 0));
        const float x = p.foot[side].pos.x - hip.x, z = p.foot[side].pos.z - hip.z, max = BODY_LEG * .995f;
        const float highest = p.foot[side].pos.y + std::sqrt(std::max(.04f, max * max - x * x - z * z));
        p.pelvisY = std::min(p.pelvisY, highest);
    }
    p.pelvisY = std::max(p.pelvisY, .26f);
    return p;
}

BodyAnim bodySettled(const BodyInput& in, const LocoState* loco) {
    BodyAnim b;
    if (loco) { b.loco = *loco; b.driven = true; }
    for (int i = 0; i < 8; ++i) bodyUpdate(b, in, .1f);
    return b;
}

// Same joint chain as the rendered body (models.cpp), without its cosmetic breathing and flinches.
BodyHit bodyHit(const BodyAnim& b, const BodyInput& in) {
    const BodyPose p = bodySample(b, in, 1.f);
    const Mat4 pelvis = Mat4::translation({p.pelvisX, p.pelvisY, p.pelvisZ}) * Mat4::rotationY(p.hipYaw) *
        Mat4::rotationX(p.pelvisPitch) * Mat4::rotationZ(p.pelvisRoll);
    const Mat4 torso = pelvis * Mat4::translation({0, .02f, 0}) * Mat4::rotationY(p.torsoYaw - p.hipYaw) *
        Mat4::rotationX(p.torsoPitch - p.pelvisPitch + p.spineAim) * Mat4::rotationZ(p.torsoRoll - p.pelvisRoll);
    const Mat4 head = torso * Mat4::translation({0, .51f, 0}) * Mat4::rotationX(-.8f * p.torsoPitch + p.neckAim + p.headPitch) *
        Mat4::rotationY(-.8f * p.torsoYaw + p.headYaw) * Mat4::rotationZ(-.7f * (p.torsoRoll - p.pelvisRoll) + p.headRoll);
    const auto frame = [](const Mat4& m) {
        return BodyFrame{m.transformPoint({0, 0, 0}), m.transformDir({1, 0, 0}), m.transformDir({0, 1, 0}), m.transformDir({0, 0, 1})};
    };
    BodyHit h;
    h.pelvis = frame(pelvis);
    h.torso = frame(torso);
    h.head = head.transformPoint({0, .165f, -.012f});
    const float thigh = .43f, shin = BODY_LEG - thigh;
    const Mat4 hips = Mat4::rotationY(p.hipYaw);
    for (int side = 0; side < 2; ++side) {            // the two-bone leg the renderer solves
        const float sg = side == 0 ? 1.f : -1.f;
        const Vec3 hip = h.pelvis.at({sg * BODY_HIP_X, 0, 0}), to = p.foot[side].pos - hip;
        const float len = clampf(length(to), .05f, BODY_LEG - .001f);
        const Vec3 dir = length(to) > 1e-4f ? normalize(to) : Vec3(0, -1, 0);
        const float along = (len * len + thigh * thigh - shin * shin) / (2 * len);
        Vec3 bend = hips.transformDir({sg * .12f, 0, -1});
        bend = bend - dir * dot(bend, dir);
        bend = length(bend) > 1e-4f ? normalize(bend) : Vec3(0, 0, -1);
        h.hip[side] = hip;
        h.knee[side] = hip + dir * along + bend * std::sqrt(std::max(0.f, thigh * thigh - along * along));
        h.ankle[side] = hip + dir * len;
    }
    return h;
}
