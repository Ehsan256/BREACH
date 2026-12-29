#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

// Zombie vocals, driven by events. "Silence is scary": rare distant moans and growls, then the roar of the zombie
// that found you, then the attack. Each listener schedules these locally and only one is ever audible.
// A new sound replaces the current one only if it matters more (see Priority); otherwise it is dropped.
namespace {
enum Clip { IDLE_GROWL, CHASE_GROWL, BREATH, RUNNER_ROAR, RUNNER_GROWL, SPITTER_ROAR, SPITTER_GROWL,
            IRONHIDE_ROAR, IRONHIDE_GROWL, CLAW_BITE, LUNGE_ATTACK, SPIT, FAR_MOAN, SCREAMER_ROAR, SCREAMER_GROWL, LISTENER_ROAR, LISTENER_GROWL };
#define ZOMBIE_CLIP(name) "assets/infection/audio/zombies/" name ".wav"
const char* const CLIP_PATHS[] = {
    ZOMBIE_CLIP("idle_growl"), ZOMBIE_CLIP("chase_growl"), ZOMBIE_CLIP("breath"),
    ZOMBIE_CLIP("runner_signature"), ZOMBIE_CLIP("runner_growl"),
    ZOMBIE_CLIP("spitter_signature"), ZOMBIE_CLIP("spitter_growl"),
    ZOMBIE_CLIP("ironhide_signature"), ZOMBIE_CLIP("ironhide_growl"),
    ZOMBIE_CLIP("claw_bite"), ZOMBIE_CLIP("lunge_attack"), ZOMBIE_CLIP("spit"), ZOMBIE_CLIP("far_moan"),
    ZOMBIE_CLIP("screamer_signature"), ZOMBIE_CLIP("screamer_growl"),
    ZOMBIE_CLIP("listener_signature"), ZOMBIE_CLIP("listener_growl")};
enum Priority { AMBIENT, MURMUR, CHASE, ROAR, ATTACK };

constexpr float DETECT_RANGE = 14, LOSE_AFTER = 4, ENCOUNTER_RESET = 15, ROAR_COOLDOWN = 30;
constexpr float ROAR_HEARING = 34, HOWL_HEARING = 40, GROWL_HEARING = 24, BREATH_HEARING = 8, ATTACK_HEARING = 26;
constexpr float SILENCE_GAP = 1.5f, ATTACK_REPEAT = 1.5f, ATTACK_HOLD = .9f;
float between(float low, float high) { return low + (high-low) * (std::rand() / (float)RAND_MAX); }
int roarOf(int kind) {
    return kind == INFECTION_SPITTER ? SPITTER_ROAR : kind == INFECTION_BRUTE ? IRONHIDE_ROAR :
           kind == INFECTION_SCREAMER ? SCREAMER_ROAR : kind == INFECTION_PUTRID ? LISTENER_ROAR : RUNNER_ROAR;
}
int growlOf(int kind) {
    return kind == INFECTION_SPITTER ? SPITTER_GROWL : kind == INFECTION_BRUTE ? IRONHIDE_GROWL :
           kind == INFECTION_SCREAMER ? SCREAMER_GROWL : kind == INFECTION_PUTRID ? LISTENER_GROWL : RUNNER_GROWL;
}
const Vec3 HEAD(0, 1.45f, 0);
}

// Survival's shamblers and runners use the same recordings and the same single
// channel. False only when the recordings are unavailable (caller keeps the synth).
bool zombieClipVocal(Audio& audio, bool runner, bool attack, const Vec3& source, const Vec3& listener,
                     const Vec3& right, float now) {
    if (!audio.ready()) return false;
    if (!audio.clipsLoaded()) audio.loadClips({std::begin(CLIP_PATHS), std::end(CLIP_PATHS)});
    if (!audio.clipsLoaded()) return false;
    static float until = 0, attackAt = 0;
    if (now + 30 < until) until = attackAt = 0;   // new session: the clock restarted
    if (attack ? now < attackAt : now < until) return true;
    const int clip = attack ? CLAW_BITE : runner ? (std::rand() % 2 ? RUNNER_GROWL : CHASE_GROWL)
                                                 : std::rand() % 3 == 0 ? BREATH : std::rand() % 2 ? IDLE_GROWL : CHASE_GROWL;
    const float seconds = audio.playClip(clip, source, listener, right, attack ? ATTACK_HEARING : GROWL_HEARING,
                                         attack ? 1.f : .8f, between(.92f, 1.08f), 0.f);
    if (seconds > 0) { until = now + seconds; if (attack) attackAt = now + ATTACK_REPEAT; }
    return true;
}

bool Game::infectionVoiceReady() {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE || !audio.ready()) return false;
    if (!audio.clipsLoaded()) audio.loadClips({std::begin(CLIP_PATHS), std::end(CLIP_PATHS)});
    return true;
}

// The single zombie channel. id -1 = ambient sound with no zombie behind it.
bool Game::infectionVoiceSpeak(int id, const Vec3& source, int clip, float range, float volume, int priority) {
    if (infectionScreamRemaining() > 0) return false; // Keep the global scream audible over local vocals.
    if (gameTime < infectionVoiceUntil) {
        // Only something more important cuts in; a newer attack may replace one that has had time to be heard.
        const bool nextAttack = priority == ATTACK && infectionVoicePriority == ATTACK && gameTime - infectionVoiceStarted > ATTACK_HOLD;
        if (priority <= infectionVoicePriority && !nextAttack) return false;
    }
    const Vec3 ear = cameraPos();
    const float seconds = audio.playClip(clip, source, ear, cameraRight(), range, volume * between(.9f, 1.1f),
        between(.95f, 1.05f), id < 0 || lineOfSight(ear, source) ? 0.f : .65f);
    if (seconds <= 0) return false;   // out of hearing range
    infectionVoiceStarted = gameTime;
    infectionVoiceUntil = gameTime + seconds;
    infectionVoicePriority = priority;
    infectionVoiceLast = clip;
    infectionVoiceSpeaker = id;
    infectionVoicePoint = source;
    return true;
}

void Game::infectionVoiceAttack(int id, const Vec3& pos, bool lunge) {
    if (!infectionVoiceReady() || id < 0 || id >= 32) return;
    auto& voice = infectionVoices[id];
    if (gameTime - voice.attackAt < ATTACK_REPEAT) return;   // fast clawing must not become a loop
    if (infectionVoiceSpeak(id, pos + HEAD, lunge ? LUNGE_ATTACK : CLAW_BITE, ATTACK_HEARING,
                            id == pvpLocalId() ? .6f : 1.f, ATTACK)) voice.attackAt = gameTime;
}

void Game::infectionVoiceSpit(int id, const Vec3& pos) {
    if (!infectionVoiceReady()) return;
    infectionVoiceSpeak(id, pos + HEAD, SPIT, ATTACK_HEARING, id == pvpLocalId() ? .6f : 1.f, ATTACK);
}

// The rally howl is the howler's own roar.
void Game::infectionVoiceHowl(int id) {
    const auto* p = pvpm.find(id);
    if (!p || !infectionVoiceReady()) return;
    infectionVoiceSpeak(id, (id == pvpLocalId() ? player.pos : p->pos) + HEAD, roarOf(p->infection.kind),
        HOWL_HEARING, 1.f, ROAR);
}

void Game::infectionVoiceUpdate() {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) {
        if (infectionVoiceUntil > 0) { audio.stopClip(); infectionVoiceUntil = 0; }
        return;
    }
    if (!infectionVoiceReady()) return;
    if (infectionVoiceEpoch != pvpm.epoch || gameTime < infectionVoiceScan - 1) {
        infectionVoiceEpoch = pvpm.epoch;
        for (auto& voice : infectionVoices) voice = InfectionVoice();
        audio.stopClip();
        infectionVoiceUntil = infectionVoiceScan = infectionBreathAt = 0;
        infectionVoiceLast = infectionVoiceSpeaker = -1;
        infectionMoanAt = gameTime + between(35, 60);
    }

    const int me = pvpLocalId();
    const Vec3 ear = cameraPos(), right = cameraRight();
    auto isZombie = [](const PvpPlayer* p) { return p && p->present && p->connected && p->alive && p->team == INFECTION_INFECTED; };
    // Paranoia gives teammates the voice of the monster they look like, and a disguise its own voice back.
    const auto sounds = [&](const PvpPlayer* p) { return isZombie(p) || (p && p->connected && p->alive && infectionPhantom(p->id)); };

    // Every frame: the sound in the air follows its zombie and the listener.
    if (gameTime < infectionVoiceUntil) {
        const auto* speaker = pvpm.find(infectionVoiceSpeaker);
        if (infectionVoiceSpeaker >= 0 && (!sounds(speaker)||(infectionShapeHuman(infectionVoiceSpeaker)&&!infectionPhantom(infectionVoiceSpeaker)&&infectionVoiceLast!=BREATH))) {
            audio.stopClip();   // a dead zombie makes no more noise
            infectionVoiceUntil = gameTime;
        } else {
            const Vec3 source = infectionVoiceSpeaker < 0 ? infectionVoicePoint :
                (speaker->id == me ? player.pos : speaker->pos) + HEAD;
            audio.moveClip(source, ear, right, infectionVoiceSpeaker < 0 || lineOfSight(ear, source) ? 0.f : .65f);
        }
    }
    // Spit event from other players (our own is reported at launch).
    for (const auto& p : pvpm.pl) {
        if (p.id == me || p.id < 0 || p.id >= 32 || !isZombie(&p)) continue;
        auto& voice = infectionVoices[p.id];
        if (p.infection.spitAt > voice.spitSeen + .05f) {
            voice.spitSeen = p.infection.spitAt;
            if (pvpm.t - p.infection.spitAt < .8f) infectionVoiceSpit(p.id, p.pos);
        }
    }
    if (gameTime < infectionVoiceScan) return;
    infectionVoiceScan = gameTime + .2f;

    // Nearest zombies get the channel first.
    std::vector<const PvpPlayer*> zombies;
    for (const auto& p : pvpm.pl) if (p.id != me && p.id >= 0 && p.id < 32 && sounds(&p)) zombies.push_back(&p);
    std::sort(zombies.begin(), zombies.end(), [&](const PvpPlayer* a, const PvpPlayer* b) {
        return length2(a->pos-ear) < length2(b->pos-ear);
    });
    auto quiet = [&] { return gameTime >= infectionVoiceUntil + SILENCE_GAP; };

    for (const auto* zombie : zombies) {
        auto& voice = infectionVoices[zombie->id];
        if (voice.life != zombie->life) {   // new body: new encounter
            const float spitSeen = voice.spitSeen;
            voice = InfectionVoice();
            voice.life = zombie->life;
            voice.spitSeen = spitSeen;
        }
        if(infectionShapeHuman(zombie->id)&&!infectionPhantom(zombie->id)){
            // This close, positional breath is the disguise's audio tell. It
            // replaces ordinary monster roars and is never broadcast map-wide.
            if(voice.shapeSerial!=zombie->infection.shape.serial){voice.shapeSerial=zombie->infection.shape.serial;voice.shapeBreathAt=-1;}
            if(!infectionInfected(me)&&gameTime>=voice.shapeBreathAt&&length2(zombie->pos+HEAD-ear)<INFECTION_SHAPE_BREATH_RANGE*INFECTION_SHAPE_BREATH_RANGE){
                if(infectionVoiceSpeak(zombie->id,zombie->pos+HEAD,BREATH,INFECTION_SHAPE_BREATH_RANGE,.95f,ATTACK))voice.shapeBreathAt=gameTime+3.5f;
            }
            continue;
        }
        bool sees = false;
        for (const auto& prey : pvpm.pl) {
            if (prey.id == zombie->id || !prey.present || !prey.connected || !prey.alive || prey.team != INFECTION_SURVIVOR) continue;
            const Vec3 at = prey.id == me ? player.pos : prey.pos;
            if (length2(at-zombie->pos) < DETECT_RANGE*DETECT_RANGE && lineOfSight(zombie->pos+HEAD, at+HEAD)) { sees = true; break; }
        }
        if (sees) {
            // Roar once per encounter, not on every target switch.
            if (gameTime - voice.seenAt > ENCOUNTER_RESET && gameTime - voice.signatureAt > ROAR_COOLDOWN) voice.pending = true;
            voice.seenAt = gameTime;
        }
        const bool hunting = gameTime - voice.seenAt < LOSE_AFTER;
        if (hunting != voice.hunting || voice.idleAt < 0) {
            voice.hunting = hunting;
            voice.idleAt = gameTime + between(15, 25);
            voice.chaseAt = gameTime + between(12, 20);
        }
        const int kind = infectionPhantom(zombie->id) ? infectionPhantomKind(zombie->id, net.findById(zombie->id) == nullptr) : zombie->infection.kind;
        if (voice.pending) {
            if (gameTime - voice.seenAt > 2) voice.pending = false;   // too late to be a first sighting
            else if (infectionVoiceSpeak(zombie->id, zombie->pos + HEAD, roarOf(kind), ROAR_HEARING, 1.f, ROAR)) {
                voice.pending = false;
                voice.signatureAt = gameTime;
                voice.chaseAt = gameTime + between(12, 20);
            }
            continue;
        }
        if (!quiet()) continue;
        float& due = hunting ? voice.chaseAt : voice.idleAt;
        if (gameTime >= due) {
            int clip = IDLE_GROWL;
            if (hunting) {
                // The class growl or the shared one, never the same twice in a row.
                const int own = growlOf(kind);
                clip = infectionVoiceLast == own ? CHASE_GROWL : infectionVoiceLast == CHASE_GROWL ? own :
                    std::rand() % 2 ? own : CHASE_GROWL;
            }
            infectionVoiceSpeak(zombie->id, zombie->pos + HEAD, clip, GROWL_HEARING, .8f, hunting ? CHASE : MURMUR);
            due = gameTime + (hunting ? between(12, 20) : between(15, 25));
        } else if (!hunting && gameTime >= infectionBreathAt && !infectionInfected(me) &&
                   length2(zombie->pos+HEAD-ear) < BREATH_HEARING*BREATH_HEARING) {
            // Something unaware breathing close by.
            if (infectionVoiceSpeak(zombie->id, zombie->pos + HEAD, BREATH, BREATH_HEARING, .9f, MURMUR))
                infectionBreathAt = gameTime + between(20, 30);
        }
    }

    // A far-off moan, only for a living Survivor with no zombie anywhere near. Its direction is random,
    // so it unsettles without revealing where anyone is.
    const auto* local = pvpm.find(me);
    if (gameTime >= infectionMoanAt && quiet() && local && local->alive && local->team == INFECTION_SURVIVOR &&
        (zombies.empty() || length2(zombies.front()->pos-ear) > GROWL_HEARING*GROWL_HEARING)) {
        const float angle = between(0, 2*PI);
        infectionVoiceSpeak(-1, ear + Vec3(std::sin(angle)*18, 0, std::cos(angle)*18), FAR_MOAN, 32, 1.f, AMBIENT);
        infectionMoanAt = gameTime + between(60, 90);
    }
}
