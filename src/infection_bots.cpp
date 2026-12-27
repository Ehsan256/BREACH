// Host bots on the infected side: which form each life gets, when its power is
// used, and the two powers that carry a body through the air (the Knightmare's
// hook and the Harpy's leap). Every power goes through the same host action a
// person's key press reaches, with the same charges, ranges and cooldowns.
#include "game.h"
#include "pvp_bot_aim.h"
#include "train_layout.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace {
constexpr float HOOK_SPEED = 24.f, HOOK_NEAR = 6.f, HOOK_FAR = 34.f;   // slower than a person's rope: there must be time to react
constexpr float LEAP_NEAR = 5.f, LEAP_FAR = 24.f, LEAP_RUN = 12.f;
constexpr float HARPY_FALL = 20.f*INFECTION_HARPY_GRAVITY, BODY = 1.82f, HULL = .34f;
bool living(const PvpPlayer* p) { return p && p->present && p->connected && p->alive && p->health > 0; }
Vec3 level(Vec3 v) { v.y = 0; return v; }
}

bool Game::infectionBotActor(int id) const {
    const auto* p = id >= matchset::BOT_ID_BASE && net.isHost() ? pvpm.find(id) : nullptr;
    return p && !net.findById(id);
}

int Game::infectionBotFirstForm(int slot) const {
    static const int forms[] = {INFECTION_KNIGHTMARE, INFECTION_TELEPORTER, INFECTION_SPITTER, INFECTION_HARPY,
        INFECTION_SWAPPER, INFECTION_MIND_CONTROLLER};
    return forms[std::max(0, slot) % 6];
}

// The form of the next life: another one than now, preferably one no other bot has.
// The Ceiling Stalker and the Shape Shifter are left to people: their powers live in the player's own movement and view.
int Game::infectionBotNextForm(const PvpPlayer& bot) const {
    static const int forms[] = {INFECTION_KNIGHTMARE, INFECTION_TELEPORTER, INFECTION_SPITTER, INFECTION_HARPY,
        INFECTION_SWAPPER, INFECTION_MIND_CONTROLLER, INFECTION_SCREAMER, INFECTION_BRUTE, INFECTION_RUNNER, INFECTION_PUTRID};
    std::vector<int> open, fresh;
    for (int form : forms) {
        if (form == bot.infection.kind || pvpm.infectionFormLocked(form)) continue;
        open.push_back(form);
        bool taken = false;
        for (const auto& p : pvpm.pl) taken |= p.id != bot.id && p.present && p.team == INFECTION_INFECTED && p.infection.kind == form;
        if (!taken) fresh.push_back(form);
    }
    const auto& from = fresh.empty() ? open : fresh;
    return from.empty() ? int(INFECTION_RUNNER) : from[std::min(from.size() - 1, size_t(rndRange(0, 1)*from.size()))];
}

void Game::infectionBotAbilities() {
    if (!infectionOn() || !net.isHost() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    static std::unordered_map<int, float> thinkAt; // match time of each bot's next decision
    static std::unordered_map<int, int> pickedFor; // the life whose successor has been chosen
    for (auto& e : enemies) {
        if (!e.alive || e.pvpBotId <= 0) continue;
        auto* bot = pvpm.find(e.pvpBotId);
        if (!living(bot) || bot->team != INFECTION_INFECTED) continue;
        if (pickedFor[bot->id] != pvpm.epoch*1000 + bot->life) {
            pickedFor[bot->id] = pvpm.epoch*1000 + bot->life;
            bot->infection.selected = infectionBotNextForm(*bot);
        }
        if (pvpm.infectionStunned(bot->id) || pvpm.infectionSilenced(bot->id)) continue;
        float& next = thinkAt[bot->id];
        if (pvpm.t < next && next - pvpm.t < 1.f) continue; // a new match restarts the clock
        next = pvpm.t + .25f;
        auto& role = bot->infection;
        const int kind = role.kind;
        const float eager = .6f + .25f*pvpBotSkill(bot->id);   // better bots see their chance sooner
        const Vec3 feet = infectionHostBody(bot->id), from = feet + Vec3(0, 1.5f, 0);
        const bool firm = !e.mind.air && mapIndex != trainMapId();  // a missed flight off the train is a death
        // The swap takes no aim: any human with company will do, unless one is already close enough to claw.
        const auto& swap = role.swap;
        if (kind == INFECTION_SWAPPER && !swap.until && pvpm.t >= swap.ready &&
            (swap.life != bot->life || swap.used < INFECTION_SWAP_CHARGES)) {
            bool open = false, close = false;
            for (const auto& human : pvpm.pl) if (living(&human) && human.team == INFECTION_SURVIVOR) {
                open |= infectionSwapEligible(human.id);
                close |= length(infectionHostBody(human.id) - feet) < 12;
            }
            if (open && !close && rndRange(0, 1) < .08f*eager)
                infectionSwapAction(bot->id, pvpm.epoch, bot->life, swap.request + 1);
        }
        for (const auto& human : pvpm.pl) {
            if (!living(&human) || human.team != INFECTION_SURVIVOR || pvpm.isProtected(human.id)) continue;
            const Vec3 chest = infectionHostBody(human.id) + Vec3(0, 1.1f, 0), d = chest - from;
            const float distance = length(d);
            // These two work through walls.
            const float roll = rndRange(0, 1);
            if (kind == INFECTION_TELEPORTER && distance < INFECTION_TELEPORT_RANGE && distance > 2.8f && roll < .4f*eager) {
                if (infectionTeleport(bot->id, pvpm.epoch, bot->life)) { e.reaction = std::max(e.reaction, .45f); break; }
                continue;
            }
            if (kind == INFECTION_SCREAMER && distance < 32 && roll < .12f*eager) {
                if (infectionScream(bot->id, pvpm.epoch, bot->life)) break;
                continue;
            }
            const bool hook = kind == INFECTION_KNIGHTMARE && firm && distance > HOOK_NEAR && distance < HOOK_FAR && pvpm.t >= role.grapple.ready;
            const bool mind = kind == INFECTION_MIND_CONTROLLER && distance < 40 && human.id < matchset::BOT_ID_BASE && pvpm.t >= role.mind.ready;
            const bool box = !role.box.used && distance < 14 && distance > 3 &&
                pvpm.infectionCampTime(human.id) > 40 && infectionBoxAllowed();
            if (!(hook || mind || box) || !lineOfSight(from, chest)) continue;
            const int yaw = int(std::lround(std::atan2(-d.x, -d.z)*1000));
            const float pitch = std::atan2(d.y, std::sqrt(d.x*d.x + d.z*d.z));
            const int aim = int(std::lround(clampf(pitch, -1.52f, 1.52f)*1000));
            if (box && roll < .2f) {
                // Lob it a little high so it lands near their feet rather than short.
                infectionBoxThrow(bot->id, bot->life, yaw, int(std::lround(clampf(pitch + .2f, -1.52f, 1.52f)*1000)));
            } else if (hook && roll < .12f*eager) {
                if (infectionGrappleAction(bot->id, pvpm.epoch, bot->life, yaw, aim)) e.reaction = std::max(e.reaction, .35f);
            } else if (mind && roll < .25f*eager) {
                infectionMindAction(bot->id, pvpm.epoch, bot->life, yaw, aim, role.mind.request + 1);
            }
            break;
        }
    }
}

// Moves a bot that hangs on its hook, leaps or falls. False = it walks as usual this frame.
bool Game::infectionBotAir(Enemy& e, PvpPlayer& bot, const PvpPlayer* target, float dt) {
    auto& m = e.mind;
    if (dt <= 0) return m.air;
    m.airWait = std::max(0.f, m.airWait - dt);
    const bool stunned = pvpm.infectionStunned(bot.id) || pvpm.infectionSilenced(bot.id), harpy = bot.infection.kind == INFECTION_HARPY;
    const auto sweep = [&] {   // the shared capsule solver; returns the share of the step that was free
        const Vec3 before = e.pos, step(e.vel.x*dt, 0, e.vel.z*dt);
        moveCircle(e.pos, HULL, step, BODY, AIR_STEP_HEIGHT);
        clampToWorld(e.pos);
        float y = e.pos.y + e.vel.y*dt;
        const float roof = ceilingHeightAt(e.pos.x, e.pos.z, HULL, e.pos.y + .05f);
        if (e.vel.y > 0 && y + BODY > roof) { y = std::max(e.pos.y, roof - BODY); e.vel.y = 0; }
        const float floor = groundHeightAt(e.pos.x, e.pos.z, HULL, e.pos.y, AIR_STEP_HEIGHT);
        if (y <= floor) { y = floor; if (e.vel.y < 0) e.vel.y = 0; }
        e.pos.y = y;
        const float wanted = length(step);
        return wanted < .001f ? 1.f : length(level(e.pos - before))/wanted;
    };
    auto& rope = bot.infection.grapple;
    if (infectionGrappleActive(bot.id)) {
        Vec3 anchor;
        if (stunned || !rope.target || !infectionGrappleAnchor(rope, anchor)) infectionGrappleEnd(bot, false);
        else if (pvpm.t < rope.at + INFECTION_GRAPPLE_LAUNCH) { e.vel = {}; return true; }
        else {
            const Vec3 prey = infectionHostBody(rope.target);
            Vec3 away = level(e.pos - prey);
            away = length2(away) > .0001f ? normalize(away) : Vec3(0, 0, 1);
            const Vec3 delta = prey + away*1.3f - e.pos;
            const float distance = length(delta);
            e.vel = delta*(std::min(HOOK_SPEED, distance*12)/std::max(.001f, distance));
            m.air = true;
            m.airStall = sweep() < .25f ? m.airStall + dt : 0;
            if (distance < .5f || m.airStall > .3f) {
                infectionGrappleEnd(bot);
                e.vel = level(e.vel)*.2f; m.airStall = 0; e.path.clear();
            }
            return true;
        }
    }
    if (!m.air && harpy && !stunned && m.airWait <= 0 && target && e.attackT <= 0 && mapIndex != trainMapId()) {
        const Vec3 delta = target->pos - e.pos;
        const float flat = length(level(delta));
        const bool perched = delta.y > 1.5f && flat < 14;           // somebody camping above: seen from the top of the leap
        if ((perched || (flat > LEAP_NEAR && flat < LEAP_FAR)) && std::fabs(e.vel.y) < .001f &&
            ceilingHeightAt(e.pos.x, e.pos.z, HULL, e.pos.y + .05f) > e.pos.y + BODY + 2.5f + std::max(0.f, delta.y) &&
            lineOfSight(e.pos + Vec3(0, perched ? delta.y + 2.5f : 1.6f, 0), target->pos + Vec3(0, 1.2f, 0))) {
            const float rise = clampf(std::sqrt(2*HARPY_FALL*(std::max(0.f, delta.y) + 2.8f)), 8.f, INFECTION_HARPY_JUMP);
            const float time = (rise + std::sqrt(std::max(0.f, rise*rise - 2*HARPY_FALL*delta.y)))/HARPY_FALL;
            const Vec3 run = flat > .01f ? level(delta)*(std::min(LEAP_RUN, std::max(0.f, flat - 1.2f)/time)/flat) : Vec3();
            e.vel = Vec3(run.x, rise, run.z);
            m.air = true; m.airStall = 0;
            audio.playAt(SND_ZOMBIE_GROWL, e.pos, cameraPos(), cameraRight(), .5f, 1.25f);
        } else if (m.airWait <= 0) m.airWait = .3f;                 // look again shortly, not every frame
    }
    if (!m.air) return false;
    // Falling, or steering a leap towards the prey.
    if (harpy && target && !stunned) {
        const Vec3 delta = level(target->pos - e.pos);
        const float flat = length(delta);
        const Vec3 wish = flat > 1.2f ? delta*(std::min(LEAP_RUN, flat*1.5f)/flat) : Vec3();
        const float blend = std::min(1.f, dt*1.6f);
        e.vel.x = lerpf(e.vel.x, wish.x, blend); e.vel.z = lerpf(e.vel.z, wish.z, blend);
    }
    e.vel.y = std::max(-30.f, e.vel.y - (harpy ? HARPY_FALL : 20.f)*dt);
    const bool falling = e.vel.y <= 0;
    sweep();
    if (falling && e.pos.y <= groundHeightAt(e.pos.x, e.pos.z, HULL, e.pos.y, AIR_STEP_HEIGHT) + .01f) {
        m.air = false; e.vel.y = 0; e.path.clear();
        m.airWait = botRange(m, bot.id, 1.5f, 3.5f);
    }
    return true;
}
