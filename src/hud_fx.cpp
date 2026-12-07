// Combat feedback: damage numbers, hit marker, damage direction arcs, kill feed, combo / streak banners,
// low-health effects, health regen rule, armor, end-of-wave summary card, live scoreboard (Tab).
// Everything here is Game member functions (declared in game.h, state in hud_fx.h).
#include "game.h"
#include "armory_game.h"
#include "hud_layout.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// =====================================================================================================
// TUNABLES
// =====================================================================================================
static const float COMBO_WINDOW = 4.0f;        // seconds between kills that keep a combo alive
static const float COMBO_MULT_STEP = 0.10f;    // score multiplier gained per extra kill in the combo
static const float COMBO_MULT_MAX = 2.0f;
static const float IND_LIFE = 1.5f;            // damage direction arc lifetime (s)
static const float LOW_HP_START = 35.0f;       // red vignette / desaturation start below this health
static const float HEARTBEAT_HP = 30.0f;       // heartbeat sound + pulse below this health

// ---- HEALTH REGEN RULES (plan 4.9) -------------------------------------------------------------------
// LEGACY rule (the original game, unchanged): full regeneration 5 s after the last hit at 16 HP/s.
// SLOW rule: regenerates REGEN_SLOW_RATE HP/s starting REGEN_SLOW_DELAY s after the last hit, only up to REGEN_SLOW_CAP HP.
// Which modes use the slow rule: ZOMBIE = ON by default, SURVIVAL = OFF (flip REGEN_SLOW_SURVIVAL to try it).
// Deathmatch / practice always keep the legacy rule so the existing balance there does not change.
static const bool  REGEN_SLOW_SURVIVAL = false;
static const bool  REGEN_SLOW_ZOMBIE = true;
static const float REGEN_SLOW_DELAY = 10.0f;
static const float REGEN_SLOW_RATE = 4.0f;
static const float REGEN_SLOW_CAP = 60.0f;
static const float REGEN_LEGACY_DELAY = 5.0f;
static const float REGEN_LEGACY_RATE = 16.0f;

static const Vec4 H_WHITE(0.94f, 0.95f, 0.92f, 1.0f);
static const Vec4 H_DIM(0.62f, 0.68f, 0.66f, 1.0f);
static const Vec4 H_GOLD(1.0f, 0.80f, 0.24f, 1.0f);
static const Vec4 H_RED(0.95f, 0.25f, 0.18f, 1.0f);
static const Vec4 H_ACCENT(0.98f, 0.72f, 0.24f, 1.0f);

static std::string numS(int v) {
    char b[32];
    snprintf(b, sizeof(b), "%d", v);
    return std::string(b);
}

static Vec4 withA(const Vec4& c, float a) { return Vec4(c.x, c.y, c.z, c.w * a); }

static std::string clockS(float t) {
    int s = (int)std::max(0.0f, t);
    char b[32];
    snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
    return std::string(b);
}

static std::string victimName(const Enemy& e) {
    if (e.creature >= 0 && e.creature < XC_COUNT) return EX_CREATURES[e.creature].name;
    if (e.zombie) {
        switch (e.zKind) {
            case ZK_RUNNER: return "RUNNER";
            case ZK_BRUTE: return "BRUTE";
            case ZK_SPITTER: return "SPITTER";
            case ZK_TANK: return "TANK";
            case ZK_EXPLODER: return "EXPLODER";
            case ZK_CRAWLER: return "CRAWLER";
            case ZK_HOST: return "HOST";
            case ZK_VOLATILE: return "VOLATILE";
            case ZK_ANCHOR: return "ANCHOR";
            case ZK_TELEPORTER: return "TELEPORTER";
            default: return "SHAMBLER";
        }
    }
    char b[32];
    snprintf(b, sizeof(b), "HOSTILE %02d", (clampInt(e.faceId, 0, 19) + 1));
    return std::string(b);
}

// queued text: HUD texture switches flush the batch, so geometry is drawn first and text afterwards (one flush per font)
struct HfxText {
    const Font* f;
    float x, y, s;
    Vec4 c;
    std::string t;
};

// =====================================================================================================
// state
// =====================================================================================================
void Game::hudFxReset() {
    HudFx& h = hfx;
    h.pvpKill.reset();
    h.nums.clear();
    h.killFeed.clear();
    h.banners.clear();
    h.pops.clear();
    h.stats = HfxStats();
    h.snap = HfxWaveSnap();
    h.sum = HfxSummary();
    h.hmT = 0; h.hmFresh = false; h.prevHitmarker = 0;
    h.lastHitShot = -1;
    h.lastHitSnd = -1.0f;
    h.lastKillTime = -99.0f;
    h.combo = 0;
    h.streak = 0;
    h.lowK = 0; h.hbT = 0; h.hbPulse = 0;
    h.armorFlash = h.healFlash = 0;
    h.regenCarry = 0;
    h.lastAttacker.clear();
    h.lastAttackerWeapon.clear();
    h.shooter.clear();
    h.shooterWeapon = -1;
    h.srcTag = nullptr;
    h.runT0 = gameTime;
}

int Game::accuracyPct() const {
    if (hfx.stats.shotsFired <= 0) return -1;
    return clampInt((int)std::lround(100.0f * hfx.stats.shotsHit / hfx.stats.shotsFired), 0, 100);
}

float Game::lowHealthDesat() const {
    return state == ST_PLAY || state == ST_DEAD ? hfx.lowK * 0.70f : 0.0f;
}

void Game::hudFxBulletHit() {
    HudFx& h = hfx;
    if (h.lastHitShot != h.stats.shotsFired) {       // one hit per trigger pull, however many pellets connect
        h.lastHitShot = h.stats.shotsFired;
        h.stats.shotsHit++;
    }
}

void Game::hudFxHitmarker(bool head, bool kill) {
    HudFx& h = hfx;
    h.hmFresh = true;
    if (kill) { h.hmKill = true; h.hmHead = head; h.hmDur = 0.55f; }
    else if (h.hmT <= 0.0f || !h.hmKill) { h.hmKill = false; h.hmHead = head || (h.hmT > 0.0f && h.hmHead); h.hmDur = 0.24f; }
    else return;
    h.hmT = h.hmDur;
}

void Game::addKillFeed(const std::string& killer, const std::string& victim, const std::string& weapon, bool head, bool byYou, bool victimYou) {
    HfxKillEntry k;
    k.killer = killer; k.victim = victim; k.weapon = weapon;
    k.head = head; k.byYou = byYou; k.victimYou = victimYou;
    k.t = 6.0f;
    hfx.killFeed.insert(hfx.killFeed.begin(), k);
    if (hfx.killFeed.size() > 5) hfx.killFeed.pop_back();
}

// ---- called from damageEnemy (after the health was reduced). `mine` = this client gets the credit / feedback.
void Game::hudFxEnemyHit(const Enemy& e, float dmg, bool head, const Vec3& hitPos, bool killed, bool mine) {
    HudFx& h = hfx;
    if (killed) {
        std::string killer, wpn;
        if (mine) {
            killer = "YOU";
            wpn = h.srcTag ? h.srcTag : WEAPON_SHORT[clampInt(curWeapon, 0, WEAPON_COUNT - 1)];
        } else {
            killer = h.shooter;
            wpn = h.srcTag ? h.srcTag : (h.shooterWeapon >= 0 ? WEAPON_SHORT[clampInt(h.shooterWeapon, 0, WEAPON_COUNT - 1)] : "");
        }
        if (!killer.empty()) addKillFeed(killer, victimName(e), wpn, head, mine, false);
    }
    if (!mine) return;

    hudFxHitmarker(head, killed);
    if (gameTime - h.lastHitSnd > 0.045f || killed) {      // one tick per volley, not one per pellet
        h.lastHitSnd = gameTime;
        hudFxHitConfirm(head, killed, e.armorMul < 0.95f && !head);          // B20 layered tink / thud / ding (weapon_logic.cpp)
    }

    // floating number: stack onto a recent number of the same target
    HfxDmgNum* n = nullptr;
    if (e.netId != 0) {
        for (auto& q : h.nums) if (q.target == e.netId && q.age < 0.55f && !q.kill) { n = &q; break; }
    }
    if (n) {
        n->amount += dmg;
        n->head = n->head || head;
        n->limb = n->limb && !head && h.nextLimb;
        n->kill = n->kill || killed;
        n->pos = hitPos;
        n->t = n->maxT;
        n->age = 0.0f;
        n->pop = 0.7f;
    } else {
        HfxDmgNum q;
        q.pos = hitPos;
        q.amount = dmg;
        q.head = head;
        q.limb = !head && h.nextLimb;
        q.kill = killed;
        q.t = q.maxT;
        q.pop = 1.0f;
        q.target = e.netId;
        q.xo = rndRange(-16.0f, 16.0f);
        if (h.nums.size() >= 24) h.nums.erase(h.nums.begin());
        h.nums.push_back(q);
    }
}

// ---- kills: combo multiplier, multi-kill / streak banners, score pops. Returns the score to award.
int Game::hudFxKillScore(bool head) {
    HudFx& h = hfx;
    if (gameTime - h.lastKillTime <= COMBO_WINDOW) h.combo++;
    else h.combo = 1;
    h.lastKillTime = gameTime;
    h.streak++;
    h.stats.bestStreak = std::max(h.stats.bestStreak, h.streak);
    h.stats.bestCombo = std::max(h.stats.bestCombo, h.combo);

    float mult = std::min(COMBO_MULT_MAX, 1.0f + COMBO_MULT_STEP * (h.combo - 1));
    int base = (head ? 150 : 100) + wave * 5;       // original kill score
    int gain = (int)(base * mult + 0.5f);

    auto banner = [&](const char* text, const Vec4& col) {
        HfxBanner b;
        b.text = text; b.col = col; b.t = b.maxT = 2.4f;
        h.banners.insert(h.banners.begin(), b);
        if (h.banners.size() > 3) h.banners.pop_back();
    };
    if (h.combo == 2) banner("DOUBLE KILL", Vec4(1.0f, 0.62f, 0.22f, 1));
    else if (h.combo == 3) banner("TRIPLE KILL", Vec4(1.0f, 0.50f, 0.18f, 1));
    else if (h.combo == 4) banner("MULTI KILL", Vec4(1.0f, 0.38f, 0.16f, 1));
    else if (h.combo == 6) banner("MEGA KILL", Vec4(1.0f, 0.28f, 0.14f, 1));
    else if (h.combo == 8) banner("MONSTER KILL", Vec4(1.0f, 0.20f, 0.12f, 1));
    if (h.streak == 5) banner("KILLING SPREE", H_GOLD);
    else if (h.streak == 10) banner("RAMPAGE", H_GOLD);
    else if (h.streak == 15) banner("UNSTOPPABLE", H_GOLD);
    else if (h.streak == 20) banner("GODLIKE", H_GOLD);
    else if (h.streak > 20 && h.streak % 10 == 0) banner("GODLIKE", H_GOLD);

    auto pop = [&](const std::string& s, const Vec4& c) {
        HfxPop p;
        p.text = s; p.col = c; p.t = p.maxT = 1.6f;
        h.pops.insert(h.pops.begin(), p);
        if (h.pops.size() > 4) h.pops.pop_back();
    };
    std::string main = "+" + numS(gain);
    if (mult > 1.04f) {
        char b[16];
        snprintf(b, sizeof(b), "  X%.1f", mult);
        main += b;
    }
    pop(main, H_WHITE);
    if (head) pop("HEADSHOT +" + numS((int)(50 * mult + 0.5f)), H_GOLD);
    return gain;
}

// ---- player damage bookkeeping: direction arcs + who hurt us
void Game::hudFxPlayerHurt(float dmg, const Vec3& src) {
    HudFx& h = hfx;
    h.stats.damageTaken += dmg;

    // who was it (for the death line)
    h.lastAttacker.clear();
    h.lastAttackerWeapon.clear();
    float best = 2.2f;
    for (auto& e : enemies) {
        if (!e.alive) continue;
        float d = length(e.pos - src);
        if (d < best) { best = d; h.lastAttacker = victimName(e); h.lastAttackerWeapon = e.zombie ? "CLAWS" : "RIFLE"; }
    }
    if (h.lastAttacker.empty() && net.active()) {
        float bd = 3.0f;
        for (auto& p : net.players()) {
            if (p.local) continue;
            float dx = p.rx - src.x, dz = p.rz - src.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d < bd) { bd = d; h.lastAttacker = p.name; h.lastAttackerWeapon = WEAPON_SHORT[clampInt(p.weapon, 0, WEAPON_COUNT - 1)]; }
        }
    }
    if (h.lastAttacker.empty()) {
        bool fall = length(src - player.pos) < 0.6f;
        h.lastAttacker = fall ? "FALL" : "EXPLOSION";
        h.lastAttackerWeapon = "";
    }

    // direction arc (skip when the source is basically on top of us)
    Vec3 d = src - cameraPos();
    d.y = 0;
    if (length(d) < 0.5f) return;
    Vec3 f = cameraForward(false);
    f.y = 0;
    f = normalize(f);
    Vec3 r = cameraRight();
    d = normalize(d);
    float ang = std::atan2(dot(d, r), dot(d, f));
    for (auto& i : dmgInds) {      // merge hits from nearly the same direction instead of stacking arcs
        Vec3 id = i.src - cameraPos();
        id.y = 0;
        if (length(id) < 0.5f) continue;
        id = normalize(id);
        float ia = std::atan2(dot(id, r), dot(id, f));
        float da = std::fabs(ia - ang);
        if (da > PI) da = 2.0f * PI - da;
        if (da < 0.30f) { i.t = IND_LIFE; i.src = src; i.dmg = std::max(i.dmg, dmg); return; }
    }
    DamageInd di;
    di.angle = ang;
    di.t = IND_LIFE;
    di.src = src;
    di.dmg = dmg;
    dmgInds.push_back(di);
    if (dmgInds.size() > 8) dmgInds.erase(dmgInds.begin());
}

void Game::hudFxPlayerDied(const std::string& by) {
    HudFx& h = hfx;
    if(pvpOn())h.pvpKill.breakCombo();
    h.stats.deaths++;
    h.streak = 0;
    h.combo = 0;
    if(pvpOn())return; // the confirmed PvP kill event already owns this feed entry
    std::string who = by.empty() ? h.lastAttacker : by;
    if (who.empty()) who = "UNKNOWN";
    addKillFeed(who, "YOU", h.lastAttackerWeapon, false, false, true);
}

void Game::hudFxWaveStart() {
    runRecapStart();
    HudFx& h = hfx;
    h.snap.kills = kills;
    h.snap.headshots = headshots;
    h.snap.shots = h.stats.shotsFired;
    h.snap.hits = h.stats.shotsHit;
    h.snap.score = score;
    h.snap.t0 = gameTime;
    h.snap.dmgTaken = h.stats.damageTaken;
    h.sum.t = 0;
}

void Game::hudFxWaveClear() {
    HudFx& h = hfx;
    HfxSummary& s = h.sum;
    s.zombie = gameMode == MODE_ZOMBIE;
    s.wave = wave;
    s.kills = kills - h.snap.kills;
    s.headshots = headshots - h.snap.headshots;
    int shots = h.stats.shotsFired - h.snap.shots, hits = h.stats.shotsHit - h.snap.hits;
    s.accuracy = shots > 0 ? clampInt((int)std::lround(100.0f * hits / shots), 0, 100) : -1;
    s.score = score - h.snap.score;
    s.time = gameTime - h.snap.t0;
    s.maxT = s.t = std::max(2.6f, waveClearTimer);
    if(!net.active()||net.isHost())runRecapClear();
}

void Game::hudFxPickup(int type) {
    HudFx& h = hfx;
    switch (type) {
        case 0: audio.play(SND_PICKUP, 0.6f); break;
        case 1: audio.play(SND_PICKUP_HEALTH, 0.8f); h.healFlash = 1.0f; break;
        case 3: audio.play(SND_PICKUP_ARMOR, 0.8f); h.armorFlash = 1.0f; break;
        default: audio.play(SND_POWERUP, 0.8f); h.healFlash = 0.7f; break;
    }
}

// ---- per-mode regen rule (see tunables). Called every frame from updatePlayer while playing.
void Game::updateHealthRegen(float dt) {
    if(gameMode==MODE_EXTRACTION)return; // host-owned health, including limited recovery
    if(pvpOn())return;                  // every PvP participant heals on the host clock
    bool slow = (gameMode == MODE_ZOMBIE && REGEN_SLOW_ZOMBIE) || (gameMode == MODE_SURVIVAL && REGEN_SLOW_SURVIVAL);
    if (slow) {
        if (player.health < REGEN_SLOW_CAP && player.lastDamage > REGEN_SLOW_DELAY)
            player.health = std::min(REGEN_SLOW_CAP, player.health + dt * REGEN_SLOW_RATE * modesRegenMul());
    } else {
        if (player.health < 100 && player.lastDamage > REGEN_LEGACY_DELAY)
            player.health = std::min(100.0f, player.health + dt * REGEN_LEGACY_RATE * modesRegenMul());
    }
}

// =====================================================================================================
// per-frame update (from updateTimers)
// =====================================================================================================
void Game::hudFxUpdate(float dt) {
    HudFx& h = hfx;
    if(pvpOn())h.pvpKill.update(dt);else h.pvpKill.reset();

    // ---- MW4_HUDDBG: fake events so every element can be screenshotted (bit 1 events, 2 scoreboard, 4 wave card, 8 low health, 16 low ammo, 32 empty mag, 128 banners + score pops)
    if (h.dbg < 0) {
        const char* e = getenv("MW4_HUDDBG");
        h.dbg = e ? (atoi(e) == 0 ? 1 : atoi(e)) : 0;
    }
    if (h.dbg > 0 && state == ST_PLAY) {
        if (h.dbg & 1) {
            Vec3 cp = cameraPos(), f = cameraForward(false), r = cameraRight(), u = cameraUp();
            if (h.dbgT <= 0.0f) {          // spawn the static scene once
                h.dbgT = 1.0f;
                h.nums.clear(); h.killFeed.clear(); h.banners.clear(); h.pops.clear();
                struct N { float dx, dy; float amt; bool head, kill; };
                const N ns[] = { {-2.2f, 0.3f, 27, false, false}, {1.6f, 0.9f, 81, true, false}, {0.2f, -0.4f, 115, false, true},
                                 {-0.9f, 1.4f, 52, false, false}, {3.0f, -0.5f, 36, true, false} };
                int id = -1000;
                for (auto& q : ns) {
                    HfxDmgNum n;
                    n.pos = cp + f * 9.0f + r * q.dx + u * q.dy;
                    n.amount = q.amt; n.head = q.head; n.kill = q.kill;
                    n.target = id--; n.xo = q.dx * 6.0f; n.t = n.maxT; n.age = 0.3f;
                    h.nums.push_back(n);
                }
                addKillFeed("YOU", "HOSTILE 07", "AK47", true, true, false);
                addKillFeed("YOU", "SHAMBLER", "SPAS", false, true, false);
                addKillFeed("MAYA", "BRUTE", "M4A1", false, false, false);
                addKillFeed("HOSTILE 12", "YOU", "RIFLE", false, false, true);
                addKillFeed("YOU", "RUNNER", "FRAG", false, true, false);
                for (auto& k : h.killFeed) k.t = 1000.0f;
                if (h.dbg & 128) {
                HfxBanner b1; b1.text = "TRIPLE KILL"; b1.col = Vec4(1.0f, 0.50f, 0.18f, 1); b1.t = b1.maxT = 1000.0f;
                HfxBanner b2; b2.text = "KILLING SPREE"; b2.col = H_GOLD; b2.t = b2.maxT = 1000.0f;
                h.banners.push_back(b1); h.banners.push_back(b2);
                HfxPop p1; p1.text = "+165  X1.3"; p1.col = H_WHITE; p1.t = p1.maxT = 1000.0f;
                HfxPop p2; p2.text = "HEADSHOT +65"; p2.col = H_GOLD; p2.t = p2.maxT = 1000.0f;
                h.pops.push_back(p2); h.pops.push_back(p1);
                }
                if (player.armor < 1.0f) player.armor = 65.0f;
                h.combo = 3; h.lastKillTime = gameTime; h.streak = 6;
                if (h.stats.shotsFired == 0) { h.stats.shotsFired = 48; h.stats.shotsHit = 31; }
            }
            {   // keep the fake numbers anchored in front of the (moving) demo camera
                static const float offs[5][2] = { {-2.2f, 0.3f}, {1.6f, 0.9f}, {0.2f, -0.4f}, {-0.9f, 1.4f}, {3.0f, -0.5f} };
                for (auto& n : h.nums) {
                    if (n.target > -1000) continue;
                    int k = clampInt(-1000 - n.target, 0, 4);
                    n.t = 0.8f; n.age = 0.3f; n.pop = 0.0f;
                    n.pos = cp + f * 9.0f + r * offs[k][0] + u * offs[k][1];
                }
            }
            for (auto& k : h.killFeed) k.t = 1000.0f;
            for (auto& b : h.banners) b.t = b.maxT - 0.4f;
            for (auto& p : h.pops) p.t = p.maxT * 0.6f;
            h.lastKillTime = gameTime - 1.0f;
            // direction arcs: front-right, behind-left, left
            dmgInds.clear();
            const Vec3 offs[3] = { f * 8.0f + r * 6.0f, -f * 7.0f - r * 4.0f, -r * 8.0f + f * 1.0f };
            for (int i = 0; i < 3; i++) {
                DamageInd di;
                di.src = cp + offs[i]; di.t = IND_LIFE * (i == 0 ? 0.95f : (i == 1 ? 0.7f : 0.45f)); di.dmg = 18.0f + 8.0f * i;
                dmgInds.push_back(di);
            }
            h.hmT = 0.12f; h.hmDur = 0.24f; h.hmKill = true; h.hmHead = true; h.hmFresh = true;
        }
        if (h.dbg & 4) {
            HfxSummary& s = h.sum;
            s.zombie = gameMode == MODE_ZOMBIE; s.wave = std::max(1, wave); s.kills = 12; s.headshots = 5; s.accuracy = 63;
            s.score = 1840; s.time = 74.0f; s.maxT = 6.0f; s.t = 3.0f;
            bannerTimer = 3.0f; waveClear = true;
            if(!shotPath.empty()&&getenv("MW4_RUN_RECAP_SHOT")) {
                auto& r=runProgress.last;r.wave=s.wave;r.damage=32840;r.taken=184;r.downs=2;r.rescues=2;r.shots=410;r.hits=258;r.humans=3;r.pressure=1;r.nextPressure=.92f;
                static bool logged=false;if(!logged){logLine("[run-recap-probe] capture=1 synthetic=1");logged=true;}
            }
        }
        if (h.dbg & 64) {      // pickups ahead of the player: ammo, medkit, armor vest, armored supply crate (kept alive)
            static bool spawned = false;
            if (!spawned) {
                spawned = true;
                pickups.clear();
                Vec3 base = (freecam ? freecamPos : player.pos) + cameraForward(false) * 6.5f;
                Vec3 rr = cameraRight();
                const float lat[4] = {-3.4f, -2.0f, 2.0f, 3.4f};
                const int typ[4] = {0, 1, 3, 2};
                for (int i = 0; i < 4; i++) {
                    spawnPickup(base + rr * lat[i], typ[i]);
                    if (typ[i] == 2) pickups.back().armor = ARMOR_SUPPLY;
                }
            }
            for (auto& p : pickups) p.life = 40.0f;
        }
        if (h.dbg & 256) {     // auto-fire at the nearest hostile through the real damageEnemy path (numbers, kills, drops, banners)
            h.dbgT2 -= dt;
            if (h.dbgT2 <= 0.0f) {
                h.dbgT2 = 0.35f;
                Enemy* best = nullptr;
                float bd = 40.0f;
                for (auto& e : enemies) {
                    if (!e.alive) continue;
                    float d = length(e.pos - player.pos);
                    if (d < bd) { bd = d; best = &e; }
                }
                if (best) {
                    bool head = rnd01() < 0.3f;
                    hfx.stats.shotsFired++;
                    hudFxBulletHit();
                    creditKill = true;
                    damageEnemy(*best, head ? 70.0f : 34.0f, head, best->pos + Vec3(0, head ? 1.75f : 1.2f, 0));
                }
            }
        }
        if (h.dbg & 8) { player.health = 24.0f; player.lastDamage = 0.0f; }
        if (h.dbg & 16) { weapons[curWeapon].mag = std::max(1, weaponMagSize(weapons[curWeapon], curWeapon) / 5); weapons[curWeapon].reloading = false; }
        if (h.dbg & 32) { weapons[curWeapon].mag = 0; weapons[curWeapon].reloading = false; }
    }

    // ---- hit marker: legacy `hitmarker` timer rising without our own trigger = a hit we did not see (LAN player hit)
    if (hitmarker > h.prevHitmarker + 0.001f && !h.hmFresh) {
        hudFxHitmarker(hitmarkerHead, false);
        audio.play(hitmarkerHead ? SND_HITMARKER_HEAD : SND_HITMARKER, 0.5f);
    }
    h.hmFresh = false;
    h.prevHitmarker = hitmarker;
    if (!(h.dbg & 1)) h.hmT = std::max(0.0f, h.hmT - dt);

    // ---- lists
    for (auto& n : h.nums) { if (n.target > -1000) { n.t -= dt; n.age += dt; } n.pop = std::max(0.0f, n.pop - dt * 6.0f); }
    h.nums.erase(std::remove_if(h.nums.begin(), h.nums.end(), [](const HfxDmgNum& n) { return n.t <= 0; }), h.nums.end());
    for (auto& k : h.killFeed) k.t -= dt;
    h.killFeed.erase(std::remove_if(h.killFeed.begin(), h.killFeed.end(), [](const HfxKillEntry& k) { return k.t <= 0; }), h.killFeed.end());
    for (auto& b : h.banners) b.t -= dt;
    h.banners.erase(std::remove_if(h.banners.begin(), h.banners.end(), [](const HfxBanner& b) { return b.t <= 0; }), h.banners.end());
    for (auto& p : h.pops) p.t -= dt;
    h.pops.erase(std::remove_if(h.pops.begin(), h.pops.end(), [](const HfxPop& p) { return p.t <= 0; }), h.pops.end());
    if (h.sum.t > 0 && !(h.dbg & 4)) h.sum.t -= dt;
    h.armorFlash = std::max(0.0f, h.armorFlash - dt * 2.2f);
    h.healFlash = std::max(0.0f, h.healFlash - dt * 1.8f);
    h.hbPulse = std::max(0.0f, h.hbPulse - dt * 2.6f);

    // ---- low health: smoothed strength, heartbeat, slight shake
    float target = 0.0f;
    if (state == ST_PLAY && player.health > 0.0f) target = clampf((LOW_HP_START - player.health) / LOW_HP_START, 0.0f, 1.0f);
    h.lowK += (target - h.lowK) * std::min(1.0f, dt * 3.0f);
    if (state == ST_PLAY && player.health > 0.0f && player.health < HEARTBEAT_HP) {
        float sev = clampf((HEARTBEAT_HP - player.health) / HEARTBEAT_HP, 0.0f, 1.0f);
        h.hbT -= dt;
        if (h.hbT <= 0.0f) {
            h.hbT = lerpf(1.10f, 0.58f, sev);
            h.hbPulse = 1.0f;
            audio.play(SND_HEARTBEAT, 0.55f + 0.35f * sev);
        }
        // a faint tremor in time with the pulse (camera shake only; kept tiny so aim is unaffected)
        player.shake = std::max(player.shake, (0.05f + 0.20f * sev) * h.hbPulse);
    } else {
        h.hbT = 0.0f;
    }
}

// =====================================================================================================
// drawing
// =====================================================================================================
void Game::drawLowHealthFx() {
    HudFx& h = hfx;
    float W = (float)width, H = (float)height;
    if (h.lowK > 0.01f) {
        float pulse = 0.5f + 0.5f * std::sin(gameTime * 2.6f);
        float k = std::sqrt(h.lowK);         // rises quickly once health drops under the threshold
        float a = k * (0.50f + 0.22f * pulse + 0.30f * h.hbPulse);
        hud.setTexture(texVignette.id);
        hud.rectTex(0, 0, W, H, 0, 0, 1, 1, Vec4(0.62f, 0.02f, 0.02f, clampf(a, 0.0f, 0.85f)));
    }
    if (h.healFlash > 0.01f) {
        hud.setTexture(texVignette.id);
        hud.rectTex(0, 0, W, H, 0, 0, 1, 1, Vec4(0.20f, 0.85f, 0.35f, h.healFlash * 0.22f));
    }
    if (h.armorFlash > 0.01f) {
        hud.setTexture(texVignette.id);
        hud.rectTex(0, 0, W, H, 0, 0, 1, 1, Vec4(0.35f, 0.62f, 1.0f, h.armorFlash * 0.26f));
    }
}

void Game::drawHudFx(const Mat4& vp) {
    HudFx& h = hfx;
    float W = (float)width, H = (float)height;
    float cx = W * 0.5f, cy = H * 0.5f;
    const HudLayout HL = hudLayout(W, H);
    const float ui = HL.ui;
    std::vector<HfxText> small, big;

    // looking through a scope lens: only the hit feedback stays (hit marker, damage numbers, damage arcs); the kill feed, notices,
    // banners and summary card would sit on top of the black scope surround, so they are put aside for this frame
    const bool scopeHide = scopeFade > 0.5f;
    std::vector<HfxKillEntry> stashKF; std::vector<HfxBanner> stashBn; std::vector<HfxPop> stashPop; std::vector<FeedEntry> stashFeed;
    float stashSumT = 0.0f;
    if (scopeHide) {
        stashKF.swap(h.killFeed); stashBn.swap(h.banners); stashPop.swap(h.pops); stashFeed.swap(feeds);
        stashSumT = h.sum.t; h.sum.t = 0.0f;
    }

    // ---------------- A. geometry (white texture) ----------------
    // damage direction arcs around the crosshair
    if (!dmgInds.empty()) {
        Vec3 cp = cameraPos();
        Vec3 f = cameraForward(false);
        f.y = 0;
        f = normalize(f);
        Vec3 r = cameraRight();
        float R = 118.0f * ui;
        for (auto& d : dmgInds) {
            Vec3 to = d.src - cp;
            to.y = 0;
            if (length(to) < 0.5f) continue;
            to = normalize(to);
            float ang = std::atan2(dot(to, r), dot(to, f));      // 0 = ahead, +pi/2 = right
            float life = clampf(d.t / IND_LIFE, 0.0f, 1.0f);
            float inten = clampf(0.55f + d.dmg / 45.0f, 0.55f, 1.0f) * (life < 0.35f ? life / 0.35f : 1.0f);
            const int N = 8;
            const float half = 0.40f;
            float px = 0, py = 0;
            for (int i = 0; i <= N; i++) {
                float u = (float)i / N * 2.0f - 1.0f;
                float a = ang + u * half;
                float x = cx + std::sin(a) * R, y = cy - std::cos(a) * R;
                if (i > 0) {
                    float um = u - 1.0f / N;
                    float edge = 1.0f - 0.8f * (u * u + um * um) * 0.5f;
                    hud.line(px, py, x, y, (3.0f + 5.0f * edge) * ui, Vec4(0.95f, 0.10f, 0.07f, inten * (0.35f + 0.60f * edge)));
                }
                px = x; py = y;
            }
        }
    }

    // hit marker: X that pops in, red on a kill, doubled + gold on a headshot
    if (h.hmT > 0.0f) {
        float t01 = clampf(h.hmT / h.hmDur, 0.0f, 1.0f);
        float pop = 1.0f + 0.55f * t01 * t01;
        float a = h.hmKill ? clampf(t01 * 2.2f, 0.0f, 1.0f) : clampf(t01 * 1.6f, 0.0f, 1.0f);
        Vec4 c = h.hmKill ? Vec4(1.0f, 0.18f, 0.12f, a) : (h.hmHead ? Vec4(1.0f, 0.80f, 0.22f, a) : Vec4(1, 1, 1, a));
        float g = (h.hmKill ? 6.0f : 5.0f) * ui * pop, l = (h.hmKill ? 12.0f : (h.hmHead ? 10.0f : 8.0f)) * ui * pop;
        float th = (h.hmHead || h.hmKill ? 2.8f : 2.0f) * ui;
        const float sx[4] = {-1, 1, -1, 1}, sy[4] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; i++)
            hud.line(cx + sx[i] * (g + l), cy + sy[i] * (g + l), cx + sx[i] * g, cy + sy[i] * g, th, c);
        if (h.hmHead && !h.hmKill) {      // headshot: a second, shorter outer tick pair so it reads differently from a body hit
            for (int i = 0; i < 4; i++)
                hud.line(cx + sx[i] * (g + l + 5 * ui), cy + sy[i] * (g + l + 5 * ui), cx + sx[i] * (g + l + 10 * ui), cy + sy[i] * (g + l + 10 * ui), th, withA(c, 0.8f));
        }
        if (h.hmKill) {                    // kill: expanding ring
            float rr = (14.0f + 30.0f * (1.0f - t01)) * ui;
            const int M = 14;
            for (int i = 0; i < M; i++) {
                float a0 = i * 2.0f * PI / M, a1 = (i + 1) * 2.0f * PI / M;
                hud.line(cx + std::cos(a0) * rr, cy + std::sin(a0) * rr, cx + std::cos(a1) * rr, cy + std::sin(a1) * rr, 1.6f * ui, withA(c, a * 0.7f));
            }
        }
    }

    // kill feed backgrounds (top right) + system notices below it
    const HudRect& KF = HL[HE_KILLFEED];
    float feedR = KF.r() - 8.0f * ui;
    float fy = KF.y + 3.0f * ui;
    float rowH = 27.0f * ui;
    struct FeedLayout { float x0, y, wK, wW, wHS, wV; };
    std::vector<FeedLayout> lay;
    float fs = 0.46f * ui;
    {   // shrink the whole feed so the widest row fits the kill feed zone
        float widest = 0.0f;
        for (auto& k : h.killFeed) {
            std::string wk = k.weapon.empty() ? "" : "[" + k.weapon + "]";
            float t = fontSmall.measure(k.killer, fs) + 10.0f * ui + (wk.empty() ? 0.0f : fontSmall.measure(wk, fs) + 52.0f * ui) +
                      (k.head ? 28.0f * ui : 0.0f) + fontSmall.measure(k.victim, fs) + 16.0f * ui + 28.0f * ui;
            widest = std::max(widest, t);
        }
        fs = hudFit(fs, widest, KF.w);
    }
    if (h.killFeed.size() > 5) h.killFeed.resize(5);
    for (auto& k : h.killFeed) {
        float a = clampf(k.t / 1.0f, 0.0f, 1.0f);
        std::string wk = k.weapon.empty() ? "" : "[" + k.weapon + "]";
        FeedLayout L;
        L.wK = fontSmall.measure(k.killer, fs);
        L.wW = wk.empty() ? 0.0f : fontSmall.measure(wk, fs) + 52.0f * ui;
        L.wHS = k.head ? 28.0f * ui : 0.0f;
        L.wV = fontSmall.measure(k.victim, fs) + 16.0f * ui;       // + arrow
        float total = L.wK + 10.0f * ui + L.wW + L.wHS + L.wV;
        L.x0 = feedR - total - 8.0f * ui;
        L.y = fy;
        lay.push_back(L);
        Vec4 bg = k.victimYou ? Vec4(0.45f, 0.04f, 0.03f, 0.62f * a) : (k.byYou ? Vec4(0.20f, 0.14f, 0.03f, 0.58f * a) : Vec4(0.02f, 0.03f, 0.03f, 0.55f * a));
        hud.rect(L.x0 - 6.0f * ui, fy - 3.0f * ui, total + 20.0f * ui, rowH - 2.0f * ui, bg);
        hud.rect(L.x0 - 6.0f * ui, fy - 3.0f * ui, 2.0f * ui, rowH - 2.0f * ui, k.byYou ? withA(H_ACCENT, a) : (k.victimYou ? withA(H_RED, a) : Vec4(0.5f, 0.6f, 0.65f, a)));
        const float iconX=L.x0+L.wK+10*ui,iconY=fy+9*ui;
        int weapon=-1;
        for(int w=0;w<WEAPON_COUNT;w++)if(k.weapon==WEAPON_SHORT[w]){weapon=w;break;}
        if(k.weapon=="RPG")weapon=W_RPG;
        if(L.wW>0) {
            if(weapon>=0) {
                bakeWeaponIcons();
                if(texWeaponIcon) {
                    hud.setTextureRGBA(texWeaponIcon);
                    hud.rectTex(iconX,fy-1*ui,40*ui,20*ui,weaponIconUV[weapon][0],weaponIconUV[weapon][1],weaponIconUV[weapon][2],weaponIconUV[weapon][3],Vec4(1,1,1,a));
                    hud.setTexture(hud.whiteTex);
                }
            } else {
                // Action glyph: blade for knife, blast rays for explosions/world.
                const Vec4 col(.88f,.85f,.73f,a);
                if(k.weapon=="DSHK") {
                    hud.rect(iconX+6*ui,iconY-4*ui,15*ui,7*ui,col);hud.line(iconX+20*ui,iconY-2*ui,iconX+37*ui,iconY-2*ui,2.5f*ui,col);
                    hud.line(iconX+17*ui,iconY+3*ui,iconX+10*ui,iconY+10*ui,1.5f*ui,col);hud.line(iconX+17*ui,iconY+3*ui,iconX+24*ui,iconY+10*ui,1.5f*ui,col);
                } else if(k.weapon.find("KNIFE")!=std::string::npos||k.weapon=="MELEE") {
                    hud.line(iconX+10*ui,iconY+7*ui,iconX+28*ui,iconY-7*ui,3*ui,col);
                    hud.line(iconX+14*ui,iconY-2*ui,iconX+22*ui,iconY+6*ui,2*ui,col);
                } else for(int ray=0;ray<8;ray++) {
                    const float angle=ray*PI*.25f;
                    hud.line(iconX+(20+std::cos(angle)*4)*ui,iconY+std::sin(angle)*4*ui,
                             iconX+(20+std::cos(angle)*9)*ui,iconY+std::sin(angle)*9*ui,2*ui,col);
                }
            }
        }
        if(k.head) {
            const float hx=iconX+L.wW+10*ui,hy=iconY;
            const Vec4 gold(1,.80f,.22f,a);
            for(int edge=0;edge<12;edge++) {
                const float angle=edge*PI/6,next=(edge+1)*PI/6;
                hud.line(hx+std::cos(angle)*6*ui,hy+std::sin(angle)*6*ui,hx+std::cos(next)*6*ui,hy+std::sin(next)*6*ui,1.5f*ui,gold);
            }
            hud.line(hx-10*ui,hy,hx+10*ui,hy,1.4f*ui,gold);
            hud.line(hx,hy-10*ui,hx,hy+10*ui,1.4f*ui,gold);
        }
        fy += rowH;
    }
    // notices (pickups, wave messages): small, no background
    float noticeY0 = HL[HE_NOTICES].y;

    // wave summary card geometry
    float cardX = HL.summary.x, cardY = HL.summary.y, cardW = HL.summary.w, cardH = 0;
    float cardA = 0;
    if (h.sum.t > 0.0f && (gameMode == MODE_SURVIVAL || gameMode == MODE_ZOMBIE) && state == ST_PLAY) {
        cardA = clampf(h.sum.t / 0.5f, 0.0f, 1.0f) * clampf((h.sum.maxT - h.sum.t) / 0.25f + 0.0f, 0.0f, 1.0f);
        cardH = (runProgress.last.wave==h.sum.wave?326.0f:196.0f)*ui;
        hud.rect(cardX, cardY, cardW, cardH, Vec4(0.02f, 0.03f, 0.03f, 0.74f * cardA));
        hud.rect(cardX, cardY, cardW, 3.0f * ui, Vec4(0.95f, 0.62f, 0.24f, 0.95f * cardA));
        hud.rect(cardX + 16 * ui, cardY + 48.0f * ui, cardW - 32 * ui, 1.0f, Vec4(0.8f, 0.8f, 0.8f, 0.25f * cardA));
    }

    // banners underline
    float by = H * 0.30f;
    if (bannerTimer > 0.0f && state == ST_PLAY) by = std::max(by, HL[HE_BANNER].y + HL[HE_BANNER].h + 6.0f * ui);   // wave / round banner on screen: streak banners stack underneath it
    for (size_t i = 0; i < h.banners.size(); i++) {
        auto& b = h.banners[i];
        float a = clampf(b.t / 0.5f, 0.0f, 1.0f) * clampf((b.maxT - b.t) / 0.10f, 0.0f, 1.0f);
        float w = fontBig.measure(b.text, 0.62f * ui) * 0.5f + 28.0f * ui;
        float yy = by + i * 56.0f * ui + 42.0f * ui;
        hud.rect(cx - w, yy, w * 2.0f, 1.5f, Vec4(b.col.x, b.col.y, b.col.z, a * 0.65f));
    }

    // combo meter under the score block
    float comboLeft = COMBO_WINDOW - (gameTime - h.lastKillTime);
    bool comboOn = h.combo >= 2 && comboLeft > 0.0f && state == ST_PLAY && !scopeHide;
    const HudRect& SC = HL[HE_SCORE];
    float scx = SC.x + 10.0f * ui, scy = SC.y + 2.0f * ui;      // combo meter = bottom strip of the score panel
    if (comboOn) {
        hud.rect(SC.x, SC.b() - 4.0f * ui, SC.w, 4.0f * ui, Vec4(0, 0, 0, 0.5f));
        hud.rect(SC.x, SC.b() - 4.0f * ui, SC.w * clampf(comboLeft / COMBO_WINDOW, 0.0f, 1.0f), 4.0f * ui, Vec4(1.0f, 0.62f, 0.22f, 0.95f));
    }

    // ---------------- B. queue text ----------------
    // damage numbers
    if (g_set.showDamageNumbers) {
        for (auto& n : h.nums) {
            float sx, sy;
            bool vis;
            projectToScreen(vp, n.pos, sx, sy, vis);
            if (!vis) continue;
            float life = clampf(1.0f - n.t / n.maxT, 0.0f, 1.0f);
            float rise = (1.0f - (1.0f - life) * (1.0f - life)) * 46.0f * ui;
            float crit = (n.head || n.amount >= 90.0f) ? 1.0f : 0.0f;
            float sc = (0.42f + 0.14f * clampf(n.amount / 120.0f, 0.0f, 1.0f)) * ui;
            if (n.head) sc *= 1.22f;
            else if (crit > 0.0f) sc *= 1.30f;
            sc *= 1.0f + 0.5f * n.pop;
            float a = n.t < 0.35f ? n.t / 0.35f : 1.0f;
            // head = orange, heavy body hit = gold, limb = pale grey-blue, everything else white
            Vec4 col = n.head ? Vec4(1.0f, 0.50f, 0.10f, a) : (crit > 0.0f ? Vec4(1.0f, 0.82f, 0.28f, a) : (n.limb ? Vec4(0.70f, 0.78f, 0.88f, a) : Vec4(0.97f, 0.98f, 0.96f, a)));
            std::string s = numS(std::max(1, (int)std::lround(n.amount)));
            float w = fontBig.measure(s, sc);
            big.push_back({&fontBig, sx + n.xo * life - w * 0.5f, sy - rise - 24.0f * ui, sc, col, s});
        }
    }
    // kill feed text
    {
        size_t i = 0;
        for (auto& k : h.killFeed) {
            const FeedLayout& L = lay[i++];
            float a = clampf(k.t / 1.0f, 0.0f, 1.0f);
            float x = L.x0;
            Vec4 kc = k.byYou ? withA(H_ACCENT, a) : Vec4(0.62f, 0.82f, 1.0f, a);
            if (k.killer == "EXPLOSION" || k.killer == "FALL") kc = Vec4(0.85f, 0.85f, 0.85f, a);
            if (k.kTeam >= 0) kc = withA(pvpTeamColor(k.kTeam), a);      // PvP team colours
            small.push_back({&fontSmall, x, L.y, fs, kc, k.killer});
            x += L.wK + 10.0f * ui;
            if (L.wW > 0.0f) { small.push_back({&fontSmall, x+42*ui, L.y, fs, Vec4(0.76f, 0.79f, 0.77f, a), "[" + k.weapon + "]"}); x += L.wW; }
            x += L.wHS;
            small.push_back({&fontSmall, x, L.y, fs, Vec4(0.6f, 0.62f, 0.6f, a), ">"});
            small.push_back({&fontSmall, x + 16.0f * ui, L.y, fs, k.vTeam >= 0 ? withA(pvpTeamColor(k.vTeam), a) : (k.victimYou ? Vec4(1.0f, 0.42f, 0.36f, a) : Vec4(0.95f, 0.50f, 0.42f, a)), k.victim});
        }
    }
    // notices
    {
        float ny = noticeY0;
        int nn = 0;
        for (auto& f : feeds) {
            if (nn++ >= 3) break;                                  // three notice lines; the fourth is reserved for the combo label
            float a = clampf(f.t / 1.2f, 0.0f, 1.0f);
            float ns = hudFit(0.42f * ui, fontSmall.measure(f.text, 0.42f * ui), HL[HE_NOTICES].w);
            small.push_back({&fontSmall, HL[HE_NOTICES].r() - fontSmall.measure(f.text, ns), ny, ns, Vec4(f.color.x, f.color.y, f.color.z, a), f.text});
            ny += 22.0f * ui;
        }
    }
    // score pops next to the crosshair
    for (size_t i = 0; i < h.pops.size(); i++) {
        auto& p = h.pops[i];
        float life = 1.0f - p.t / p.maxT;
        float a = p.t < 0.5f ? p.t / 0.5f : 1.0f;
        float sc = 0.48f * ui * (1.0f + 0.35f * clampf(1.0f - life * 6.0f, 0.0f, 1.0f));
        small.push_back({&fontSmall, cx + 52.0f * ui, cy - 14.0f * ui + (float)i * 22.0f * ui - life * 24.0f * ui, sc, withA(p.col, a), p.text});
    }
    // combo label
    if (comboOn) {
        float mult = std::min(COMBO_MULT_MAX, 1.0f + COMBO_MULT_STEP * (h.combo - 1));
        char b[48];
        snprintf(b, sizeof(b), "COMBO X%d   SCORE X%.1f", h.combo, mult);
        small.push_back({&fontSmall, HL[HE_NOTICES].r() - fontSmall.measure(b, 0.42f * ui), HL[HE_NOTICES].b() - 22.0f * ui, 0.42f * ui, Vec4(1.0f, 0.70f, 0.30f, 1.0f), b});   // last line of the notice zone
    }
    // wave summary text
    if (cardA > 0.0f) {
        const HfxSummary& s = h.sum;
        float x0 = cardX + 22.0f * ui, x1 = cardX + cardW - 22.0f * ui;
        std::string title = (s.zombie ? "ROUND " : "WAVE ") + numS(s.wave) + " COMPLETE";
        small.push_back({&fontSmall, cx - fontSmall.measure(title, 0.66f * ui) * 0.5f, cardY + 10.0f * ui, 0.66f * ui, withA(Vec4(0.98f, 0.9f, 0.7f, 1), cardA), title});
        struct Rw { const char* l; std::string v; Vec4 c; };
        Rw rows[5] = {
            {"KILLS", numS(s.kills), H_WHITE},
            {"HEADSHOTS", numS(s.headshots), H_GOLD},
            {"ACCURACY", s.accuracy >= 0 ? numS(s.accuracy) + "%" : std::string("--"), H_WHITE},
            {"TIME", clockS(s.time), H_WHITE},
            {"SCORE", "+" + numS(s.score), H_ACCENT},
        };
        for (int i = 0; i < 5; i++) {
            float yy = cardY + 60.0f * ui + i * 26.0f * ui;
            small.push_back({&fontSmall, x0, yy, 0.52f * ui, withA(H_DIM, cardA), rows[i].l});
            small.push_back({&fontSmall, x1 - fontSmall.measure(rows[i].v, 0.56f * ui), yy, 0.56f * ui, withA(rows[i].c, cardA), rows[i].v});
        }
        if(runProgress.last.wave==s.wave) {
            const auto& r=runProgress.last;
            const std::string pressure=std::to_string((int)std::lround(r.pressure*100))+"% > "+std::to_string((int)std::lround(r.nextPressure*100))+"%";
            Rw extra[5]={{"TEAM DAMAGE",std::to_string((long long)std::llround(r.damage)),H_WHITE},{"DOWNS / RESCUES",numS(r.downs)+" / "+numS(r.rescues),H_WHITE},{"TEAM SHOTS",numS(r.shots),H_WHITE},{"DAMAGE TAKEN",std::to_string((int)std::lround(r.taken)),H_WHITE},{"NEXT PRESSURE",pressure,r.nextPressure<r.pressure?Vec4(.5f,1,.7f,1):H_GOLD}};
            for(int i=0;i<5;i++){const float y=cardY+(190+i*26)*ui;small.push_back({&fontSmall,x0,y,.46f*ui,withA(H_DIM,cardA),extra[i].l});small.push_back({&fontSmall,x1-fontSmall.measure(extra[i].v,.48f*ui),y,.48f*ui,withA(extra[i].c,cardA),extra[i].v});}
        }
    }
    // streak / multi-kill banners (big font)
    for (size_t i = 0; i < h.banners.size(); i++) {
        auto& b = h.banners[i];
        float age = b.maxT - b.t;
        float a = clampf(b.t / 0.5f, 0.0f, 1.0f) * clampf(age / 0.10f, 0.0f, 1.0f);
        float sc = 0.62f * ui * (1.0f + 0.7f * clampf(1.0f - age / 0.20f, 0.0f, 1.0f));
        float w = fontBig.measure(b.text, sc);
        big.push_back({&fontBig, cx - w * 0.5f, by + i * 56.0f * ui, sc, withA(b.col, a), b.text});
    }

    // ---------------- C. emit text (one font at a time) ----------------
    for (auto& t : small) hud.text(*t.f, t.x, t.y, t.s, t.c, t.t);
    for (auto& t : big) hud.text(*t.f, t.x, t.y, t.s, t.c, t.t);
    hudKnifeDraw(vp);               // throwing knives: inventory plate, arc preview, hit X (throwing_knife.cpp)
    hudFxDrawGrenadeHud(vp);        // B10 cook bar + arc preview
    hudFxDrawFlash();               // B11 white-out on top of everything
    if (scopeHide) {         // give the queues back untouched (they keep ageing in hudFxUpdate)
        h.killFeed.swap(stashKF); h.banners.swap(stashBn); h.pops.swap(stashPop); feeds.swap(stashFeed);
        h.sum.t = stashSumT;
    }
}

// =====================================================================================================
// scoreboard (hold Tab): works in every mode, solo or LAN
// =====================================================================================================
void Game::drawScoreboard() {
    HudFx& h = hfx;
    float W = (float)width, H = (float)height;
    float cx = W * 0.5f;
    float ui = hudUi(W, H);

    struct Row { std::string name; int team = 0; bool local = false, alive = true, juggernaut=false; int kills = 0, deaths = 0, hs = -1, acc = -1, score = -1, ping = -1, assists=0, bonus=0, held=0; };
    std::vector<Row> rows;
    int myAcc = accuracyPct();
    const bool siegeScores=christmasOn()&&christmas.stage==CHRISTMAS_SIEGE;
    if (pvpOn()) {
        for(const auto& p:pvpm.pl)if(p.present){
            Row r;r.name=p.name;r.team=p.team;r.local=p.id==pvpLocalId();r.alive=p.alive;
            r.kills=p.kills;r.deaths=p.deaths;r.score=p.score;r.hs=p.headshots;r.assists=p.teamwork.assists+p.teamwork.recon;r.bonus=p.teamwork.bonus;
            if(siegeScores)if(const auto* cookie=christmas.find(p.id))r.kills=cookie->siegeKills;
            r.acc=p.shots>0?clampInt((int)std::lround(100.f*p.hits/p.shots),0,100):-1;
            if(const auto* peer=net.findById(p.id)){r.name="L"+std::to_string(peer->level)+" "+p.name;r.ping=peer->local&&net.isHost()?0:peer->ping;}
            r.juggernaut=juggernautOn()&&p.id==pvpm.juggernautId;r.held=p.objective;
            rows.push_back(r);
        }
        std::sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){return a.score!=b.score?a.score>b.score:a.kills!=b.kills?a.kills>b.kills:a.deaths<b.deaths;});
    } else if (net.active()) {
        for (auto& p : net.players()) {
            Row r;
            r.name = "L" + std::to_string(p.level) + " " + p.name; r.team = p.team; r.local = p.local; r.alive = p.alive;   // profile level (progression.h)
            if (p.local) {
                r.kills = netKills; r.deaths = netDeaths; r.hs = headshots; r.acc = myAcc; r.score = score;
                r.ping = net.isHost() ? 0 : p.ping;
                r.alive = state != ST_DEAD;
            } else {
                r.kills = p.kills; r.deaths = p.deaths; r.hs = p.headshots;
                r.acc = p.shots > 0 ? clampInt((int)std::lround(100.0f * p.hits / p.shots), 0, 100) : -1;
                r.score = p.score; r.ping = p.ping;
            }
            rows.push_back(r);
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.kills != b.kills ? a.kills > b.kills : a.deaths < b.deaths; });
    } else {
        Row r;
        r.name = playerName; r.local = true; r.alive = state != ST_DEAD;
        r.kills = kills; r.deaths = h.stats.deaths; r.hs = headshots; r.acc = myAcc; r.score = score;
        rows.push_back(r);
    }
    bool team = pvpOn()?(pvpm.teamMode()||siegeScores):net.active()&&!net.coop();
    bool showPing = net.active();

    float panelW = std::min(W * 0.88f, 940.0f * ui);
    float px = cx - panelW * 0.5f;
    float rowH = 31.0f * ui;
    float headH = 114.0f * ui;
    float footH = 44.0f * ui;
    float panelH = headH + rowH * (float)rows.size() + footH;
    float py = std::max(24.0f, H * 0.5f - panelH * 0.5f - 20.0f * ui);

    // column anchors (right edges for numbers)
    float cName = px + 22.0f * ui;
    float cTeam = px + panelW * 0.36f;
    float cK = px + panelW * (showPing ? 0.52f : 0.58f), cD = cK + panelW * 0.075f, cHS = cD + panelW * 0.085f;
    float cAcc = cHS + panelW * 0.095f, cScore = cAcc + panelW * 0.115f, cPing = px + panelW - 22.0f * ui;

    // geometry
    hud.rect(0, 0, W, H, Vec4(0.0f, 0.0f, 0.0f, 0.28f));
    hud.rect(px, py, panelW, panelH, Vec4(0.02f, 0.03f, 0.03f, 0.84f));
    hud.rect(px, py, panelW, 3.0f * ui, Vec4(0.95f, 0.62f, 0.24f, 0.95f));
    hud.rect(px + 16 * ui, py + headH - 8.0f * ui, panelW - 32 * ui, 1.0f, Vec4(0.8f, 0.8f, 0.8f, 0.28f));
    for (size_t i = 0; i < rows.size(); i++) {
        float y = py + headH + i * rowH;
        if (rows[i].local) hud.rect(px + 8 * ui, y - 3.0f * ui, panelW - 16 * ui, rowH - 2.0f * ui, Vec4(0.95f, 0.62f, 0.24f, 0.17f));
        else if (i % 2 == 1) hud.rect(px + 8 * ui, y - 3.0f * ui, panelW - 16 * ui, rowH - 2.0f * ui, Vec4(1, 1, 1, 0.035f));
    }

    std::vector<HfxText> small;
    auto L = [&](float x, float y, float s, const Vec4& c, const std::string& t) { small.push_back({&fontSmall, x, y, s, c, t}); };
    auto R = [&](float xr, float y, float s, const Vec4& c, const std::string& t) { small.push_back({&fontSmall, xr - fontSmall.measure(t, s), y, s, c, t}); };

    std::string mode = gameMode==MODE_EXTRACTION?"EXTRACTION CO-OP":net.active() ? (net.coop() ? (gameMode == MODE_ZOMBIE ? "ZOMBIE CO-OP" : "LAN CO-OP") : "LAN TEAM DEATHMATCH") : MODE_NAMES[(int)gameMode];
    if(pvpOn())mode=PVP_MODE_NAMES[pvpm.mode];
    L(cName, py + 14.0f * ui, 0.74f * ui, H_WHITE, "SCOREBOARD");
    std::string sub = mode + "   " + mapDisplayName((int)mapIndex) + "   " + DIFF_NAMES[(int)difficulty];
    L(cName, py + 14.0f * ui + 34.0f * ui, 0.44f * ui, H_DIM, sub);
    {
        std::string right = (gameMode == MODE_ZOMBIE ? "ROUND " : "WAVE ") + numS(wave) + "   TIME " + clockS(gameTime - h.runT0);
        if(pvpOn())right="MATCH TIME "+clockS(pvpm.t);
        else if(gameMode==MODE_EXTRACTION)right="CHAPTER "+numS(ex.stage+1)+"   TIME "+clockS(ex.elapsed);
        else if (gameMode == MODE_PRACTICE || !hostilesEnabled) right = "TIME " + clockS(gameTime - h.runT0);
        else if (gameMode == MODE_DEATHMATCH) right = "TARGET " + numS(kills) + "/" + numS(killGoal) + "   TIME " + clockS(gameTime - h.runT0);
        if(siegeScores)right="COOKIES "+numS(christmas.siegeCookieKills)+"/"+numS(christmas.cookieGoal())+
            "   SANTA "+numS(christmas.siegeSantaKills)+"/"+numS(christmas.santaGoal())+"   "+clockS(christmas.phaseLeft);
        R(px + panelW - 22.0f * ui, py + 16.0f * ui, 0.50f * ui, H_ACCENT, right);
    }
    float hy = py + headH - 34.0f * ui;
    float hs = 0.44f * ui;
    L(cName, hy, hs, H_DIM, "PLAYER");
    if (team) L(cTeam, hy, hs, H_DIM, siegeScores?"ROLE":"TEAM");
    R(cK, hy, hs, H_DIM, siegeScores?"SIEGE KILLS":"KILLS");
    R(cD, hy, hs, H_DIM, "DEATHS");
    R(cHS, hy, hs, H_DIM, juggernautOn()?"HOLD SEC":pvpOn()&&!pvpEvolutionOn()?"ASSISTS":"HS");
    R(cAcc, hy, hs, H_DIM, "ACC");
    R(cScore, hy, hs, H_DIM, "SCORE");
    if (showPing) R(cPing, hy, hs, H_DIM, "PING");

    for (size_t i = 0; i < rows.size(); i++) {
        const Row& r = rows[i];
        float y = py + headH + i * rowH;
        float s = 0.52f * ui;
        Vec4 c = r.juggernaut?Vec4(1,.68f,.23f,1):r.local ? Vec4(1.0f, 0.92f, 0.72f, 1) : (team ? pvpTeamColor(r.team) : H_WHITE);
        if (!r.alive) c = withA(c, 0.55f);
        std::string nm = r.name + (r.local ? " (YOU)" : "") + (r.juggernaut?" [JUGGERNAUT]":"") + (r.alive ? "" : "  X");
        const float nameScale=juggernautOn()?hudFit(s,fontSmall.measure(nm,s),cK-cName-54*ui):s;
        L(cName, y, nameScale, c, nm);
        if (team) L(cTeam, y, s, c, siegeScores?(r.team==1?"SANTA":"COOKIE"):pvpTeamName(r.team,pvpm.mode));
        R(cK, y, s, c, numS(r.kills));
        R(cD, y, s, c, numS(r.deaths));
        R(cHS, y, s, c, juggernautOn()?numS(r.held):pvpOn()&&!pvpEvolutionOn()?numS(r.assists):(r.hs >= 0 ? numS(r.hs) : "-"));
        R(cAcc, y, s, c, r.acc >= 0 ? numS(r.acc) + "%" : "-");
        R(cScore, y, s, c, r.score >= 0 ? numS(r.score) : "-");
        if (showPing) {
            Vec4 pc = r.ping < 0 ? withA(c, 0.5f) : (r.ping < 60 ? Vec4(0.5f, 0.9f, 0.55f, 1) : (r.ping < 130 ? Vec4(0.95f, 0.8f, 0.3f, 1) : Vec4(0.95f, 0.35f, 0.25f, 1)));
            R(cPing, y, s, pc, r.ping < 0 ? "-" : numS(r.ping) + " MS");
        }
    }
    float fyy = py + headH + rows.size() * rowH + 8.0f * ui;
    {
        char b[160];
        snprintf(b, sizeof(b), "SHOTS %d   HITS %d   BEST STREAK %d   BEST COMBO %d   DAMAGE TAKEN %d   HOSTILES ALIVE %d",
                 h.stats.shotsFired, h.stats.shotsHit, h.stats.bestStreak, h.stats.bestCombo, (int)h.stats.damageTaken, aliveEnemies());
        if(knockoutOn())snprintf(b,sizeof(b),"GOAL +5 / ENEMY KILL +1 / FIVE MINUTES / TIED TEAMS ENTER SUDDEN DEATH");else if(rocketRiotOn())snprintf(b,sizeof(b),"MOST KILLS IN FIVE MINUTES WINS   /   SHARED ARENA EVENTS   /   TIES ENTER SUDDEN DEATH");else if(juggernautOn())snprintf(b,sizeof(b),"+1 POINT PER SECOND AS JUGGERNAUT / +25 FOR DEFEATING THE JUGGERNAUT / HIGHEST SCORE WINS");
        else if(pvpOn()&&!pvpEvolutionOn()) {
            const auto* me=pvpm.find(pvpLocalId());
            if(me)snprintf(b,sizeof(b),"SUPPORT +%d   DAMAGE ASSISTS %d   RECON ASSISTS %d   REVENGE %d   SAVIOR %d",me->teamwork.bonus,me->teamwork.assists,me->teamwork.recon,me->teamwork.revenge,me->teamwork.savior);
        }
        L(cName, fyy, 0.42f * ui, H_DIM, b);
    }
    for (auto& t : small) hud.text(*t.f, t.x, t.y, t.s, t.c, t.t);
}

// =====================================================================================================
//  Plan 3: layered hit confirm (B20), per-weapon crosshair (B19), flashbang white-out (B11), grenade cook bar + arc (B10)
// =====================================================================================================
void Game::hudFxHitConfirm(bool head, bool kill, bool armored) {
    HitLayer L[4];
    unsigned rnd = (unsigned)(gameTime * 1000.0f) * 2654435761u + (unsigned)hfx.stats.shotsFired * 40503u;   // own hash: effects never touch the gameplay RNG stream
    int n = hitConfirmLayers(head, kill, armored, hfx.streak, hitVariant, rnd >> 11, L);
    for (int i = 0; i < n; i++) audio.play((SoundId)L[i].snd, L[i].vol, 0.0f, L[i].pitch);
}

void Game::hudFxDrawCrosshair(float cx, float cy, float gap, float len, float lineA, float dotA) {
    const WeaponDef& d = WEAPONS[clampInt(curWeapon, 0, WEAPON_COUNT - 1)];
    if (d.kind == 1) { drawCrosshair(cx, cy, gap, len, lineA, dotA); return; }
    // the real spread of THIS weapon (same formula as tryFire: hip -> ADS, movement, bob, plus the hip bloom)
    float hsp = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    float spread = weaponShotSpread(weapons[curWeapon], curWeapon, adsT, adsCurve(adsT), hsp, player.bobAmt, bloom);
    float g = 5.0f + rad2deg(spread) * 16.0f + hsp * 0.9f;
    if (weaponCrosshairFixed(curWeapon)) g = 4.0f;               // sniper: a fixed dot, the scope is the real aid
    g = std::min(g, 72.0f);
    const int saved = g_set.chStyle;
    if (saved == 0) g_set.chStyle = weaponCrosshairStyle(curWeapon);       // only while the user keeps the default CROSS
    drawCrosshair(cx, cy, g, len, lineA, dotA);
    g_set.chStyle = saved;
}

void Game::hudFxDrawFlash() {
    rpgDrawHud();      // RPG close-blast white-out
    float a = flashWhiteAlpha(flashBlind, flashBlindTotal);
    if (a <= 0.01f) return;
    hud.rect(0, 0, (float)width, (float)height, Vec4(1.0f, 1.0f, 0.97f, a));
}

void Game::hudFxDrawGrenadeHud(const Mat4& vp) {
    if (!cooking || state != ST_PLAY || (grenadeType==GT_DRONE||grenadeType==GT_DECOY)) return;
    float W = (float)width, H = (float)height;
    float ui = hudUi(W, H);
    // cook bar under the crosshair (frag: fuse burning down; flash / smoke: just the type name)
    const float fuse = grenadeFuse(grenadeType);
    float left = grenadeCookable(grenadeType) ? clampf(1.0f - cookT / std::min(fuse, GRENADE_COOK_MAX), 0.0f, 1.0f) : 1.0f;
    float bw = 120.0f * ui, bx = W * 0.5f - bw * 0.5f, by = H * 0.5f + 96.0f * ui;
    hud.rect(bx, by, bw, 5.0f * ui, Vec4(0, 0, 0, 0.55f));
    Vec4 col = left > 0.4f ? Vec4(0.85f, 0.9f, 0.55f, 0.95f) : Vec4(1.0f, 0.35f, 0.15f, 0.95f);
    hud.rect(bx, by, bw * left, 5.0f * ui, col);
    hud.centered(fontSmall, W * 0.5f, by + 9.0f * ui, 0.44f * ui, Vec4(0.9f, 0.95f, 0.85f, 0.9f), std::string(grenadeName(grenadeType)) + (grenadeCookable(grenadeType) ? "  COOKING" : "  READY"));
    // arc preview: dots along the predicted flight, ring at the first impact
    Vec3 pts[96];
    int n = grenadeArc(pts, 96);
    for (int i = 0; i < n; i++) {
        float sx, sy; bool vis;
        projectToScreen(vp, pts[i], sx, sy, vis);
        if (!vis) continue;
        bool last = i == n - 1;
        if (!last && (i % 2)) continue;
        float r = (last ? 5.0f : 2.0f) * ui;
        float a = last ? 0.95f : 0.65f * (1.0f - 0.6f * (float)i / (float)std::max(n, 1));
        hud.rect(sx - r, sy - r, r * 2.0f, r * 2.0f, Vec4(0.95f, 0.95f, 0.8f, a));
    }
}


// =====================================================================================================
//  PvP (pvp.h): score / timer strip, domination points, end-of-match summary card
// =====================================================================================================
void Game::hudFxPvpKill(int eventId,const std::string& victim,bool head,bool credited) {
    if(!pvpOn()||!hfx.pvpKill.confirm(eventId,victim,head,credited))return;
    hudFxBulletHit();
    hudFxHitmarker(head,true);
    hudFxHitConfirm(head,true,false);
}

static void drawPvpElimination(HUD& hud,const Font& big,const Font& small,const HudLayout& layout,const PvpKillFeedback& kill) {
    const auto visual=kill.visual();if(visual.alpha<=0)return;
    const float ui=layout.ui,a=visual.alpha,cx=layout.W*.5f;
    const float x=cx-198*ui,w=396*ui,h=86*ui;
    const float y=std::min(layout[HE_BANNER].y,layout[HE_RETICLE].y-109*ui)+visual.slide*ui;
    const Vec4 red(1.f,.12f,.16f,a),softRed(1.f,.35f,.37f,a);
    hud.rect(x,y,w,h,Vec4(.035f,.012f,.018f,.74f*a));
    hud.rect(x,y,3*ui,h,red);
    // A short sweep, then a quiet underline. It never flashes the whole screen.
    hud.rect(x+3*ui,y+h-2*ui,(w-3*ui)*(1-.55f*visual.burst),2*ui,Vec4(.85f,.06f,.10f,.62f*a));
    const float ix=x+38*ui,iy=y+38*ui,s=ui*visual.scale;
    for(int side:{-1,1})for(int vertical:{-1,1}) {
        hud.line(ix+side*8*s,iy+vertical*8*s,ix+side*20*s,iy+vertical*20*s,4*s,red);
        hud.line(ix+side*22*s,iy,ix,iy+vertical*28*s,1.2f*s,Vec4(1,.15f,.20f,.55f*a));
        if(visual.burst>0) {
            float spread=26+18*(1-visual.burst);
            hud.line(ix+side*spread*s,iy+vertical*spread*s,ix+side*(spread+8)*s,iy+vertical*(spread+8)*s,1.6f*s,Vec4(1,.20f,.24f,a*visual.burst));
        }
    }
    if(kill.head) {
        hud.rect(ix-2*s,iy-2*s,4*s,4*s,Vec4(1,.78f,.75f,a));
        hud.line(ix-9*s,iy-30*s,ix+9*s,iy-30*s,2*s,softRed);
    }
    std::string label=kill.combo==2?"DOUBLE KILL":kill.combo==3?"TRIPLE KILL":kill.combo>3?"MULTI KILL  X"+numS(kill.combo):"CONFIRMED";
    if(kill.head)label=kill.combo>1?label+" / HEADSHOT":"HEADSHOT";
    const float tx=x+78*ui,maxWidth=w-92*ui;
    float labelScale=hudFit(.31f*ui,small.measure(label,.31f*ui),maxWidth);
    float titleScale=hudFit(.52f*ui,big.measure("ELIMINATED",.52f*ui),maxWidth);
    float nameScale=hudFit(.40f*ui,small.measure(kill.victim,.40f*ui),maxWidth);
    hud.text(small,tx,y+5*ui,labelScale,softRed,label);
    hud.text(big,tx,y+16*ui,titleScale,red,"ELIMINATED");
    hud.text(small,tx,y+62*ui,nameScale,Vec4(.96f,.93f,.93f,a),kill.victim);
}

void Game::pvpDrawHud() {
    if (infectionOn()) { infectionHud(); return; }
    if (!pvpm.active || huntOn()) return;
    if(juggernautOn()&&(wpnMenuOpen||gadgetPickOpen||upg.open))return;
    pvpEvolutionHud();
    evoRivalryDrawHud();evolutionChaosDrawHud();evoDecoyDrawHud();evoDogsHud();
    float W = (float)width, H = (float)height, cx = W * 0.5f;
    float ui = hudUi(W, H);
    std::vector<HfxText> small;
    auto C = [&](float x, float y, float s, const Vec4& c, const std::string& t) { small.push_back({&fontSmall, x - fontSmall.measure(t, s) * 0.5f, y, s, c, t}); };
    const HudLayout HL = hudLayout(W, H);
    float y0 = HL[HE_STATUS].y;
    int limit = pvpEvolutionOn()?pvpm.evolutionStageCount():pvpm.rules ? pvpm.rules->scoreLimit[pvpm.mode] : 0;
    const PvpPlayer* local = pvpm.find(pvpLocalId());
    if(!trainOn()&&!knockoutOn()){
    const float stripWidth=340*ui,stripX=cx-stripWidth*.5f;
    hud.rect(stripX,y0,stripWidth,42*ui,Vec4(.015f,.025f,.035f,.79f));
    hud.rect(cx-43*ui,y0+5*ui,1*ui,30*ui,Vec4(.55f,.65f,.72f,.18f));
    hud.rect(cx+43*ui,y0+5*ui,1*ui,30*ui,Vec4(.55f,.65f,.72f,.18f));
    int own=0,opponent=0;
    if (pvpm.teamMode()) {
        for(int team=0;team<2;team++) {
            const float tx=cx+(team?106.f:-106.f)*ui;
            Vec4 color=pvpTeamColor(team);
            C(tx,y0+2*ui,.28f*ui,color,std::string(pvpTeamName(team,pvpm.mode))+(local&&local->team==team?" / YOU":""));
            C(tx,y0+13*ui,.64f*ui,H_WHITE,numS(pvpm.teamScore[team]));
            float fraction=limit>0?clampf((float)pvpm.teamScore[team]/limit,0,1):0;
            hud.rect(tx-53*ui,y0+39*ui,106*ui,3*ui,withA(color,.2f));
            hud.rect(tx-53*ui,y0+39*ui,106*ui*fraction,3*ui,color);
        }
        int team=local?clampInt(local->team,0,1):0;own=pvpm.teamScore[team];opponent=pvpm.teamScore[1-team];
    } else {
        own=local?local->score:0;opponent=0;
        for(const auto& p:pvpm.pl)if(p.present&&p.id!=pvpLocalId())opponent=std::max(opponent,p.score);
        C(cx-106*ui,y0+2*ui,.28f*ui,H_ACCENT,"YOU");
        C(cx-106*ui,y0+13*ui,.64f*ui,H_WHITE,numS(own));
        C(cx+106*ui,y0+2*ui,.28f*ui,H_DIM,"BEST OPPONENT");
        C(cx+106*ui,y0+13*ui,.64f*ui,H_WHITE,numS(opponent));
        if(limit>0)hud.rect(stripX+11*ui,y0+39*ui,106*ui*clampf((float)own/limit,0,1),3*ui,H_ACCENT);
    }
    Vec4 timeColor=pvpm.timeLeft>0&&pvpm.timeLeft<=30?Vec4(1,.40f,.34f,1):H_WHITE;
    C(cx,y0+5*ui,.52f*ui,timeColor,pvpm.rules&&pvpm.rules->timeLimit[pvpm.mode]>0?clockS(pvpm.timeLeft):std::string("--:--"));
    C(cx,y0+27*ui,.25f*ui,own>=opponent?Vec4(.60f,.82f,.88f,1):Vec4(.95f,.52f,.45f,1),own==opponent?"TIED":own>opponent?"LEADING":"TRAILING");
    C(cx,y0+46*ui,.35f*ui,H_DIM,std::string(PVP_MODE_NAMES[pvpm.mode])+(pvpm.mode==PVP_CASTEL?"   RETURN THEIR FLAG TO WIN":limit>0?"   FIRST TO "+numS(limit):std::string()));
    }
    // domination points
    if (pvpm.mode == PVP_DOM) {
        for (size_t i = 0; i < pvpm.pts.size(); i++) {
            const PvpPointState& s = pvpm.pts[i];
            float px = cx + ((float)i - 1.0f) * 54.0f * ui, py = HL[HE_OBJECTIVE].y + 2.0f * ui;
            Vec4 c = s.owner >= 0 ? pvpTeamColor(s.owner) : Vec4(0.7f, 0.7f, 0.7f, 1);
            hud.rect(px - 20.0f * ui, py, 40.0f * ui, 28.0f * ui, Vec4(0, 0, 0, 0.5f));      // inside HE_OBJECTIVE (32 ui tall)
            float f = std::fabs(s.progress);
            Vec4 pc = s.progress >= 0 ? pvpTeamColor(0) : pvpTeamColor(1);
            hud.rect(px - 20.0f * ui, py + 24.0f * ui, 40.0f * ui * f, 4.0f * ui, pc);
            C(px, py + 3.0f * ui, 0.55f * ui, c, std::string(1, (char)('A' + i)));
        }
    }
    // Read the host-owned deadline. Reaching zero does not grant a local spawn.
    float remaining=local&&local->respawnAt>=0?std::max(0.f,local->respawnAt-pvpm.t):-1;
    if(state==ST_DEAD&&pvpm.mode!=PVP_SND)
        remaining=std::max(remaining,std::max(0.f,(pvpm.rules?pvpm.rules->respawnDelay:2.f)-player.deathTimer));
    const auto respawn=pvpRespawnVisual(true,pvpm.over,state==ST_DEAD||(local&&!local->alive),pvpm.mode==PVP_SND,remaining,pvpm.rules?pvpm.rules->respawnDelay:2.f);
    if(respawn.status!=PVP_RESPAWN_HIDDEN&&state!=ST_PAUSE) {
        const float rw=340*ui,rh=80*ui,rx=cx-rw*.5f,ry=H*.64f;
        const Vec4 accent(.96f,.18f,.21f,1);
        hud.rect(rx,ry,rw,rh,Vec4(.025f,.018f,.025f,.90f));
        hud.rect(rx,ry,3*ui,rh,accent);
        if(respawn.status==PVP_RESPAWN_COUNTDOWN) {
            C(cx-105*ui,ry+14*ui,.90f*ui,accent,numS(respawn.seconds));
            C(cx+24*ui,ry+14*ui,.42f*ui,H_WHITE,(juggernautOn()||rocketArenaOn())?"AUTO RESPAWN IN":"RESPAWN READY IN");
            C(cx+24*ui,ry+38*ui,.32f*ui,H_DIM,loadoutPolicyNow().weaponsEditable()?"L  EDIT LOADOUT    /    Y  GADGETS":"MODE ASSIGNED WEAPONS");
            hud.rect(rx+18*ui,ry+65*ui,rw-36*ui,3*ui,Vec4(.35f,.38f,.40f,.45f));
            hud.rect(rx+18*ui,ry+65*ui,(rw-36*ui)*respawn.progress,3*ui,accent);
        } else {
            const char* title=respawn.status==PVP_RESPAWN_ROUND?"NEXT ROUND":knockoutOn()?"RETURNING TO THE STADIUM":rocketRiotOn()?"REJOINING THE RIOT":juggernautOn()?"REJOINING THE RELAY":local&&local->respawnRequested?"RESPAWN REQUESTED":padAvailable()?"A TO RESPAWN":"SPACE TO RESPAWN";
            C(cx,ry+13*ui,.57f*ui,accent,title);
            C(cx,ry+44*ui,.32f*ui,H_DIM,respawn.status==PVP_RESPAWN_ROUND?"WAITING FOR THE NEXT ROUND":loadoutPolicyNow().weaponsEditable()?"L  EDIT LOADOUT    /    Y  GADGETS":"MODE ASSIGNED WEAPONS");
        }
    } else if(local&&local->alive&&!pvpm.over&&pvpm.isProtected(local->id)) {
        C(cx,HL[HE_PROMPT].y+4*ui,.40f*ui,Vec4(.5f,.85f,1,1),"SPAWN PROTECTED / FIRING ENDS PROTECTION");
    }
    for (auto& t : small) hud.text(*t.f, t.x, t.y, t.s, t.c, t.t);
    modesDrawHud();      // modes_glue.cpp: S&D / KC / HP strip, streaks, perk
    if (!pvpm.active) supportDrawHud();
    if(!pvpm.over&&state!=ST_PAUSE)drawPvpElimination(hud,fontBig,fontSmall,HL,hfx.pvpKill);
    pvpDrawMedals();
}
