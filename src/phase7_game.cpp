// Phase 7 Game glue: photo mode, emote/taunt wheel, map editor lite.
// Pure rules live in phase7.cpp (docs/PHASE7.md). Enemy draw-call merge
// lives in game_render.cpp / game_shaders.h; dormant-mode tombstones in
// castel_mode.cpp / train_game.cpp / modes.cpp.
#include "game.h"
#include "phase7.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {
// Photo-mode local state that has no Game field (game.h untouched):
// the body anchor the player is pinned to while the camera flies, and
// the shutter countdown (frames until capture, hint hidden meanwhile).
Vec3 photoAnchorPos; float photoAnchorYaw = 0, photoAnchorPitch = 0;
int photoShutterIn = 0;
std::string layoutPath(int arena) {
    return std::string("layouts/") +
           (arena == p7::ARENA_DERBY ? "derby" : "skyfall") + ".layout";
}
} // namespace

// Host/offline authority is Game::p5Authority() (phase5_game.cpp).
int Game::p7Arena() const {
    if (skyfallOn()) return p7::ARENA_SKYFALL;
    if (derbyOn()) return p7::ARENA_DERBY;
    return -1;
}

bool Game::p7PhotoFrozen() const {
    return p7.photo && p7.frozen && !net.active() && state == ST_PLAY;
}

// ---- #13 emotes (host validation) ------------------------------------------
// The host owns the anti-spam cooldown and the replicated pose; clients
// request with MI EM and render from the PV P7 extension.
bool Game::p7EmoteRequest(int id, int epoch, int life, int emote) {
    if (!p5Authority() || !pvpOn() || pvpm.over || epoch != pvpm.epoch)
        return false;
    auto* p = pvpm.find(id);
    if (!p || !p->present || !p->alive || p->life != life) return false;
    const bool sealed = deathRaceOn() || derbyOn() || huntOn() || propPanicOn();
    const float ready = p7.emoteReady.count(id) ? p7.emoteReady[id] : 0.f;
    int lastEmote = -1; float lastAt = -99.f;
    auto it = p7.emoteLast.find(id);
    if (it != p7.emoteLast.end()) { lastEmote = it->second.first; lastAt = it->second.second; }
    const auto gate = p7::emoteGate(matchApplied.emotes, p->alive, sealed,
                                    emote, pvpm.t, ready, lastEmote, lastAt);
    if (!gate.ok) return false;
    p7.emoteReady[id] = pvpm.t + p7::EMOTE_COOLDOWN;
    p7.emoteLast[id] = {emote, pvpm.t};
    pvpm.p7.emotes.erase(std::remove_if(pvpm.p7.emotes.begin(), pvpm.p7.emotes.end(),
        [&](const P7Emote& e) { return e.id == id; }), pvpm.p7.emotes.end());
    pvpm.p7.emotes.push_back({id, emote, pvpm.t + p7::emoteDef(emote).duration});
    return true;
}

// ---- #14 layout apply / share ----------------------------------------------
void Game::p7LayoutApply() {
    const int arena = p7Arena();
    if (arena < 0 || !pvpm.p7.layoutApplied ||
        pvpm.p7.layout.arena != arena)
        return;
    // 2nd-match collider fix: baseColliders was captured once and never
    // refreshed, so after buildLevel() rebuilt the arena for a new match
    // the stale base truncated the fresh level (or kept the old count)
    // and layout colliders silently went missing/wrong. Detect a level
    // rebuild by size: while our pieces are applied, colliders must be
    // exactly base + applied pieces; any other size means the level was
    // rebuilt underneath us and the current arrays are the fresh base.
    static int appliedPieceColliders = 0, appliedPieceRamps = 0;
    const bool levelRebuilt = p7.baseColliders >= 0 &&
        ((int)colliders.size() != p7.baseColliders + appliedPieceColliders ||
         (int)ramps.size() != p7.baseRamps + appliedPieceRamps);
    if (levelRebuilt) {
        p7.baseColliders = (int)colliders.size();
        p7.baseRamps = (int)ramps.size();
        appliedPieceColliders = appliedPieceRamps = 0;
        p7.appliedRev = -1;   // force the rebuild below
    }
    if (p7.appliedRev == pvpm.p7.layoutRev && p7.appliedArena == arena)
        return;
    if (p7.baseColliders < 0 || (int)colliders.size() < p7.baseColliders) {
        p7.baseColliders = (int)colliders.size();
        p7.baseRamps = (int)ramps.size();
    }
    colliders.resize(p7.baseColliders);
    ramps.resize(p7.baseRamps);
    const float floorY = p7::arenaFloorY(arena);
    for (const auto& pc : pvpm.p7.layout.pieces) {
        if (pc.kind == p7::PIECE_CRATE) {
            const Vec3 c = p7::pieceCentre(pvpm.p7.layout, pc);
            const float h = p7::CRATE_SIZE * 0.5f;
            colliders.push_back({c - Vec3(h, h, h), c + Vec3(h, h, h)});
        } else {
            // yaw quarter turns: 0 +X, 1 +Z, 2 -X, 3 -Z ascent.
            static const int DIR[4] = {0, 2, 1, 3};
            const bool alongX = pc.yaw == 0 || pc.yaw == 2;
            addRamp(Vec3((float)pc.gx, floorY, (float)pc.gz),
                    Vec3(alongX ? p7::RAMP_LENGTH : p7::RAMP_WIDTH, 0,
                         alongX ? p7::RAMP_WIDTH : p7::RAMP_LENGTH),
                    DIR[pc.yaw], p7::RAMP_RISE);
        }
    }
    buildCollisionGrid();
    appliedPieceColliders = 0; appliedPieceRamps = 0;
    for (const auto& pc : pvpm.p7.layout.pieces)
        (pc.kind == p7::PIECE_CRATE ? appliedPieceColliders : appliedPieceRamps)++;
    p7.appliedRev = pvpm.p7.layoutRev;
    p7.appliedArena = arena;
}

bool Game::p7LayoutReceive(const std::string& line) {
    // LAY <epoch> <rev> BL1 ...  (host -> clients, reliable)
    if (p5Authority() || line.rfind("LAY ", 0) != 0) return false;
    std::istringstream in(line.substr(4));
    int epoch = -1, rev = -1;
    if (!(in >> epoch >> rev) || epoch != pvpm.epoch || rev < 0) return false;
    std::string rest;
    std::getline(in, rest);
    if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
    p7::Layout layout;
    if (!p7::layoutDecode(rest, layout)) return false;
    if (rev < pvpm.p7.layoutRev) return false;    // stale share
    pvpm.p7.layout = layout;
    pvpm.p7.layoutRev = rev;
    pvpm.p7.layoutHash = p7::layoutHash(layout);
    pvpm.p7.layoutApplied = true;
    p7.appliedRev = -1;                            // force collider rebuild
    p7LayoutApply();
    return true;
}

void Game::p7LayoutShare() {
    if (!net.isHost() || !pvpm.p7.layoutApplied) return;
    net.sendPvp("LAY " + std::to_string(pvpm.epoch) + " " +
                std::to_string(pvpm.p7.layoutRev) + " " +
                p7::layoutEncode(pvpm.p7.layout), true);
}

void Game::p7LayoutCommit(const p7::Layout& layout) {
    pvpm.p7.layout = layout;
    pvpm.p7.layoutRev++;
    pvpm.p7.layoutHash = p7::layoutHash(layout);
    pvpm.p7.layoutApplied = true;
    p7.appliedRev = -1;
    p7LayoutApply();
    p7LayoutShare();
}

void Game::p7Update(float dt) {
    const bool authority = p5Authority();
    // Host: consume emote requests from clients.
    if (net.isHost()) {
        for (auto it = net.evModeIn.begin(); it != net.evModeIn.end();) {
            if (it->line.rfind("MI EM ", 0) == 0) {
                std::istringstream in(it->line.substr(6));
                int epoch, life, emote; std::string extra;
                if (in >> epoch >> life >> emote && !(in >> extra))
                    p7EmoteRequest(it->player, epoch, life, emote);
                it = net.evModeIn.erase(it);
            } else ++it;
        }
    }
    // Expire replicated emotes (host prunes; clients prune their mirror).
    if (pvpOn())
        pvpm.p7.emotes.erase(std::remove_if(pvpm.p7.emotes.begin(),
            pvpm.p7.emotes.end(),
            [&](const P7Emote& e) { return pvpm.t >= e.until; }),
            pvpm.p7.emotes.end());
    // Sound once per newly-seen emote, at the emoter's body.
    for (const auto& e : pvpm.p7.emotes) {
        auto seen = p7.emoteSeenUntil.find(e.id);
        if (seen != p7.emoteSeenUntil.end() && seen->second >= e.until)
            continue;
        p7.emoteSeenUntil[e.id] = e.until;
        const auto* p = pvpm.find(e.id);
        if (!p || e.id == pvpLocalId()) continue;
        audio.playAt(SND_UI, p->pos + Vec3(0, 1.4f, 0), cameraPos(),
                     cameraRight(), .5f, p7::emoteDef(e.emote).soundPitch);
    }
    // Host re-shares the layout so late joiners converge (reliable line).
    if (net.isHost() && pvpm.p7.layoutApplied && pvpOn()) {
        const int peers = net.peerCount();
        if (peers != p7.layoutPeers || pvpm.t >= p7.layoutResendAt) {
            p7.layoutPeers = peers;
            p7.layoutResendAt = pvpm.t + 5.f;
            p7LayoutShare();
        }
    }
    if (pvpOn()) p7LayoutApply();
    if (state != ST_PLAY) {
        // Freecam must not leak into menus/death/pause: clear it with photo.
        p7.photo = false; p7.frozen = false; freecam = false; photoShutterIn = 0;
        p7.editor = false; p7.wheelOpen = false;
        return;
    }
    // Photo exit on death / match end (body no longer yours to fly from).
    if (p7.photo && p7::photoExitNeeded(player.health > 0,
                                        pvpOn() || gameMode == MODE_PRACTICE,
                                        pvpm.over)) {
        p7.photo = false; p7.frozen = false; freecam = false; photoShutterIn = 0;
        addFeed("PHOTO MODE OFF", Vec3(.8f, .85f, .8f));
    }

    // ---- #13 photo mode toggle + free camera
    if (actPressed(ACT_PHOTO)) {
        if (p7.photo) {
            p7.photo = false; p7.frozen = false; freecam = false;
            addFeed("PHOTO MODE OFF", Vec3(.8f, .85f, .8f));
        } else {
            const auto gate = p7::photoGate(matchApplied.photoMode,
                                            pvpOn() || gameMode == MODE_PRACTICE,
                                            pvpm.over);
            if (!gate.ok) addFeed(gate.why, Vec3(.85f, .4f, .35f));
            else {
                p7.photo = true;
                p7.frozen = p7::photoFreezeAllowed(net.active(), net.isHost());
                freecam = true;
                freecamPos = cameraPos();
                freecamYaw = player.yaw; freecamPitch = player.pitch;
                photoAnchorPos = player.pos;
                photoAnchorYaw = player.yaw; photoAnchorPitch = player.pitch;
                photoShutterIn = 0;
                addFeed(p7.frozen ? "PHOTO MODE - FROZEN, WASD/SPACE/C FLY, CLICK SHUTTER, F UNFREEZE"
                                  : "PHOTO MODE - WASD/SPACE/C FLY, CLICK SHUTTER (MATCH RUNS ON)",
                        Vec3(.65f, .95f, .75f));
            }
        }
        pressed[g_set.key[ACT_PHOTO]] = false;
    }
    if (p7.photo) {
        if (pressed['F']) {
            pressed['F'] = false;
            if (p7::photoFreezeAllowed(net.active(), net.isHost()))
                p7.frozen = !p7.frozen;
            else addFeed("FREEZE IS OFFLINE/HOST ONLY", Vec3(.85f, .6f, .35f));
        }
        const float sens = 0.0022f * sensScale() * g_set.sens;
        const float strafe = (actDown(ACT_RIGHT) ? 1.f : 0.f) - (actDown(ACT_LEFT) ? 1.f : 0.f);
        const float forward = (actDown(ACT_FORWARD) ? 1.f : 0.f) - (actDown(ACT_BACK) ? 1.f : 0.f);
        const float rise = (keys[VK_SPACE] ? 1.f : 0.f) - (keys['C'] ? 1.f : 0.f);
        freecamPos = p7::photoCamStep(freecamPos, freecamYaw, freecamPitch,
                                      strafe, rise, forward,
                                      -mouseDX * sens,
                                      -mouseDY * sens * (g_set.invertY ? -1.f : 1.f),
                                      dt, actDown(ACT_SPRINT));
        mouseDX = mouseDY = 0;
        // Shutter: click / Enter captures the last rendered frame to
        // photos/photo_<n>.bmp after one hint-free frame (p7Hud hides
        // its hint while photoShutterIn > 0).
        if (photoShutterIn > 0 && --photoShutterIn == 0) {
            static int photoShotNo = 0;
            std::error_code ec;
            std::filesystem::create_directories("photos", ec);
            const std::string path = "photos/photo_" +
                std::to_string(++photoShotNo) + ".bmp";
            saveScreenshot(path.c_str());
            addFeed("PHOTO SAVED - " + path, Vec3(.65f, .95f, .75f));
            audio.play(SND_UI, .5f, 0, 1.8f);
        } else if (mousePressed[0] || pressed[VK_RETURN]) {
            photoShutterIn = 2;
            pressed[VK_RETURN] = false;
        }
        // Input lock: the body is pinned to its anchor (movement keys
        // fly the camera, they must not walk/fight the body in a live
        // match) and every combat press is swallowed.
        player.pos = photoAnchorPos;
        player.yaw = photoAnchorYaw; player.pitch = photoAnchorPitch;
        player.vel = Vec3(0, 0, 0);
        mouseDown[0] = mousePressed[0] = false;   // no firing from photo
        for (int act : {ACT_RELOAD, ACT_GRENADE, ACT_KNIFE, ACT_OPTIC,
                        ACT_SUPPRESSOR, ACT_GRIP, ACT_GRENADE_TYPE,
                        ACT_SIGNATURE, ACT_THROWKNIFE, ACT_STREAK,
                        ACT_FIELD_UPGRADE, ACT_JUMP})
            pressed[g_set.key[act]] = false;
        return;
    }

    // ---- #14 editor toggle (host/offline, arena modes only)
    if (actPressed(ACT_EDITOR)) {
        pressed[g_set.key[ACT_EDITOR]] = false;
        if (p7.editor) { p7.editor = false; addFeed("EDITOR CLOSED - LAYOUT LIVE", Vec3(.8f, .85f, .8f)); }
        else if (!matchApplied.mapEditor) addFeed("MAP EDITOR DISABLED BY HOST", Vec3(.85f, .4f, .35f));
        else if (!authority) addFeed("ONLY THE HOST EDITS THE ARENA", Vec3(.85f, .6f, .35f));
        else if (p7Arena() < 0) addFeed("EDITOR: SKYFALL / DERBY ARENAS ONLY", Vec3(.85f, .6f, .35f));
        else {
            p7.editor = true;
            if (!pvpm.p7.layoutApplied || pvpm.p7.layout.arena != p7Arena()) {
                // Auto-load the saved layout for this arena if one exists.
                std::ifstream in(layoutPath(p7Arena()));
                std::string line; p7::Layout loaded;
                if (in && std::getline(in, line) &&
                    p7::layoutDecode(line, loaded) && loaded.arena == p7Arena()) {
                    p7LayoutCommit(loaded);
                    addFeed("LAYOUT AUTO-LOADED - " + layoutPath(p7Arena()),
                            Vec3(.65f, .95f, .75f));
                } else {
                    p7::Layout fresh; fresh.arena = p7Arena();
                    p7LayoutCommit(fresh);
                }
            }
            addFeed("EDITOR - 1 CRATE 2 RAMP, B PLACE, N REMOVE, R ROTATE, T STACK, F5 SAVE, F6 LOAD",
                    Vec3(.65f, .95f, .75f));
        }
    }
    if (p7.editor && authority && p7Arena() >= 0) {
        // Ghost cell: where the aim ray meets the arena floor plane.
        const Vec3 ro = cameraPos(), rd = cameraForward();
        const float floorY = p7::arenaFloorY(p7Arena());
        p7.edGhostOk = false;
        if (std::fabs(rd.y) > 0.02f) {
            const float t = (floorY - ro.y) / rd.y;
            if (t > 0 && t < 60.f) {
                p7.edGx = (int)std::lround(ro.x + rd.x * t);
                p7.edGz = (int)std::lround(ro.z + rd.z * t);
                p7.edGhostOk = true;
            }
        }
        auto ghost = [&]() {
            p7::Piece pc; pc.kind = p7.edKind; pc.gx = p7.edGx;
            pc.gz = p7.edGz; pc.yaw = p7.edYaw; pc.level = p7.edLevel;
            return pc;
        };
        if (pressed['1']) { p7.edKind = p7::PIECE_CRATE; pressed['1'] = false; }
        if (pressed['2']) { p7.edKind = p7::PIECE_RAMP; p7.edLevel = 0; pressed['2'] = false; }
        if (pressed['R']) { p7.edYaw = (p7.edYaw + 1) & 3; pressed['R'] = false; }
        if (pressed['T']) { p7.edLevel = (p7.edLevel + 1) % (p7::LAYOUT_MAX_LEVEL + 1); pressed['T'] = false; }
        if (pressed['B'] && p7.edGhostOk) {
            pressed['B'] = false;
            std::string why;
            if (p7::layoutCanAdd(pvpm.p7.layout, ghost(), &why)) {
                p7::Layout next = pvpm.p7.layout;
                next.pieces.push_back(ghost());
                p7LayoutCommit(next);
                audio.play(SND_UI, .45f, 0, 1.2f);
            } else addFeed("CANNOT PLACE: " + why, Vec3(.85f, .4f, .35f));
        }
        if (pressed['N'] && p7.edGhostOk) {
            pressed['N'] = false;
            p7::Layout next = pvpm.p7.layout;
            int best = -1;
            for (int i = 0; i < (int)next.pieces.size(); i++)
                if (next.pieces[i].gx == p7.edGx && next.pieces[i].gz == p7.edGz &&
                    (best < 0 || next.pieces[i].level > next.pieces[best].level))
                    best = i;
            if (best >= 0) {
                next.pieces.erase(next.pieces.begin() + best);
                std::string why;
                if (p7::layoutValid(next, &why)) p7LayoutCommit(next);
                else addFeed("CANNOT REMOVE: " + why, Vec3(.85f, .4f, .35f));
            }
        }
        if (pressed[VK_F5]) {
            pressed[VK_F5] = false;
            std::error_code ec;
            std::filesystem::create_directories("layouts", ec);
            std::ofstream out(layoutPath(p7Arena()));
            if (out) { out << p7::layoutEncode(pvpm.p7.layout) << "\n";
                       addFeed("LAYOUT SAVED - " + layoutPath(p7Arena()), Vec3(.65f, .95f, .75f)); }
            else addFeed("LAYOUT SAVE FAILED", Vec3(.85f, .4f, .35f));
        }
        if (pressed[VK_F6]) {
            pressed[VK_F6] = false;
            std::ifstream in(layoutPath(p7Arena()));
            std::string line;
            p7::Layout loaded;
            if (in && std::getline(in, line) && p7::layoutDecode(line, loaded) &&
                loaded.arena == p7Arena()) {
                p7LayoutCommit(loaded);
                addFeed("LAYOUT LOADED + SHARED", Vec3(.65f, .95f, .75f));
            } else addFeed("NO VALID LAYOUT FILE FOR THIS ARENA", Vec3(.85f, .4f, .35f));
        }
        mouseDown[0] = mousePressed[0] = false;   // editing, not firing
        return;
    }
    p7.editor = false;

    // ---- #13 emote wheel: hold U, steer with the mouse, release to play
    {
        const auto* me = pvpm.find(pvpLocalId());
        const bool sealed = deathRaceOn() || derbyOn() || huntOn() || propPanicOn();
        if (actPressed(ACT_EMOTE) && matchApplied.emotes && pvpOn() && !pvpm.over &&
            (sealed || !me || !me->alive))
            addFeed(sealed ? "EMOTES SEALED IN THIS MODE" : "EMOTES NEED A LIVE BODY",
                    Vec3(.85f, .6f, .35f));
        if (actDown(ACT_EMOTE) && matchApplied.emotes && pvpOn() && !pvpm.over &&
            !sealed && me && me->alive) {
        if (!p7.wheelOpen) { p7.wheelOpen = true; p7.wheelDx = p7.wheelDy = 0; }
        p7.wheelDx += mouseDX * 0.01f;
        p7.wheelDy += mouseDY * 0.01f;
        mouseDX = mouseDY = 0;
        p7.wheelSel = p7::emoteFromWheel(p7.wheelDx, p7.wheelDy);
            mouseDown[0] = mousePressed[0] = false;
            return;
        }
    }
    if (p7.wheelOpen) {
        p7.wheelOpen = false;
        const int emote = p7.wheelSel;
        p7.wheelSel = -1;
        const auto* me = pvpm.find(pvpLocalId());
        if (emote >= 0 && me && me->alive) {
            if (pvpm.t < p7.emoteReadyAt) {
                addFeed("EMOTE COOLDOWN", Vec3(.85f, .6f, .35f));
            } else {
                bool sent = false;
                if (authority) sent = p7EmoteRequest(me->id, pvpm.epoch, me->life, emote);
                else {
                    net.sendModeInput("MI EM " + std::to_string(pvpm.epoch) + " " +
                                      std::to_string(me->life) + " " + std::to_string(emote));
                    sent = true;   // pose arrives via the P7 snapshot extension
                }
                if (sent) {
                    p7.emoteReadyAt = pvpm.t + p7::EMOTE_COOLDOWN;
                    audio.play(SND_UI, .5f, 0, p7::emoteDef(emote).soundPitch);
                    addFeed(p7::emoteDef(emote).name, Vec3(.95f, .85f, .55f));
                }
            }
        }
    }
}

void Game::p7DrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col, float yaw = 0) {
        sceneShader.setMat4("uModel", Mat4::translation(c) *
                            Mat4::rotationY(yaw) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    // #14 applied layout pieces (+ editor ghost).
    const int arena = p7Arena();
    if (arena >= 0 && pvpm.p7.layoutApplied && pvpm.p7.layout.arena == arena) {
        const float floorY = p7::arenaFloorY(arena);
        auto drawPiece = [&](const p7::Piece& pc, const Vec3& col) {
            if (pc.kind == p7::PIECE_CRATE) {
                box(p7::pieceCentre(pvpm.p7.layout, pc),
                    Vec3(p7::CRATE_SIZE, p7::CRATE_SIZE, p7::CRATE_SIZE), col);
            } else {
                const float len = std::sqrt(p7::RAMP_LENGTH * p7::RAMP_LENGTH +
                                            p7::RAMP_RISE * p7::RAMP_RISE);
                const float tilt = std::atan2(p7::RAMP_RISE, p7::RAMP_LENGTH);
                const Vec3 c((float)pc.gx, floorY + p7::RAMP_RISE * 0.5f, (float)pc.gz);
                Mat4 m = Mat4::translation(c) *
                         Mat4::rotationY(-pc.yaw * PI * 0.5f) *
                         Mat4::rotationZ(tilt) *
                         Mat4::scaling(Vec3(len, 0.12f, p7::RAMP_WIDTH));
                sceneShader.setMat4("uModel", m);
                sceneShader.set3f("uBaseColor", col);
                cubeMesh.draw();
            }
        };
        for (const auto& pc : pvpm.p7.layout.pieces)
            drawPiece(pc, pc.kind == p7::PIECE_CRATE ? Vec3(.55f, .38f, .2f)
                                                     : Vec3(.3f, .5f, .65f));
        if (p7.editor && p7.edGhostOk) {
            p7::Piece ghost; ghost.kind = p7.edKind; ghost.gx = p7.edGx;
            ghost.gz = p7.edGz; ghost.yaw = p7.edYaw; ghost.level = p7.edLevel;
            const bool ok = p7::layoutCanAdd(pvpm.p7.layout, ghost);
            drawPiece(ghost, ok ? Vec3(.4f, 2.2f, .6f) : Vec3(2.4f, .35f, .3f));
        }
    }
    // #13 emote poses: bobbing lean marker + raised-arm pillar over the
    // body, scaled by the pose envelope (presentation only, no hitbox).
    for (const auto& e : pvpm.p7.emotes) {
        const auto* p = pvpm.find(e.id);
        if (!p || !p->alive) continue;
        const auto& def = p7::emoteDef(e.emote);
        const float age = def.duration - (e.until - pvpm.t);
        const float env = p7::emoteEnvelope(age, def.duration);
        if (env <= 0) continue;
        const Vec3 feet = e.id == pvpLocalId() ? player.pos : p->pos;
        const float bob = std::sin(age * 9.f) * def.bob * env;
        // Lean shifts the marker sideways; high armRaise poses (WAVE /
        // DANCE / FLEX) raise both arms, low ones a single arm.
        const Vec3 head = feet + Vec3(def.lean * env * 1.6f, 1.95f + bob, 0);
        box(head, Vec3(.34f, .1f, .34f) * (0.6f + 0.4f * env),
            Vec3(2.2f, 1.7f, .45f), def.lean * env * 4.f);
        if (def.armRaise > 0.05f) {
            box(feet + Vec3(.42f, 1.35f + def.armRaise * .45f * env + bob, 0),
                Vec3(.09f, .7f * def.armRaise * env, .09f),
                Vec3(1.9f, 1.45f, .5f));
            if (def.armRaise > 0.75f)
                box(feet + Vec3(-.42f, 1.35f + def.armRaise * .45f * env - bob, 0),
                    Vec3(.09f, .7f * def.armRaise * env, .09f),
                    Vec3(1.9f, 1.45f, .5f));
        }
    }
}

void Game::p7Hud() {
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    if (p7.photo) {
        if (photoShutterIn > 0) return;   // clean frame for the shutter
        hud.centered(fontSmall, cx, height - 34 * ui, .32f * ui,
                     Vec4(.9f, .95f, .9f, .8f),
                     std::string("PHOTO") + (p7.frozen ? " - FROZEN" : "") +
                     " - CLICK SHUTTER - F " + (p7.frozen ? "UNFREEZE" : "FREEZE") +
                     " - " + keyName(g_set.key[ACT_PHOTO]) + " EXIT");
        return;
    }
    if (p7.wheelOpen) {
        for (int i = 0; i < p7::EMOTE_COUNT; i++) {
            const float a = i * PI * 0.25f;   // 0 = top, clockwise
            const float x = cx + std::sin(a) * 120 * ui;
            const float y = height * .5f - std::cos(a) * 120 * ui;
            const bool sel = i == p7.wheelSel;
            hud.rect(x - 52 * ui, y - 14 * ui, 104 * ui, 28 * ui,
                     sel ? Vec4(.95f, .7f, .25f, .9f) : Vec4(.02f, .03f, .03f, .65f));
            hud.centered(fontSmall, x, y - 7 * ui, .36f * ui,
                         sel ? Vec4(.08f, .06f, .02f, 1) : Vec4(.92f, .95f, .9f, .95f),
                         p7::emoteDef(i).name);
        }
        hud.centered(fontSmall, cx, height * .5f - 8 * ui, .34f * ui,
                     Vec4(.92f, .95f, .9f, .9f), "EMOTE");
        return;
    }
    if (p7.editor) {
        std::string line = std::string("EDITOR ") +
            (p7.edKind == p7::PIECE_CRATE ? "CRATE" : "RAMP") +
            "  PIECES " + std::to_string(pvpm.p7.layout.pieces.size()) + "/64" +
            "  STACK " + std::to_string(p7.edLevel) +
            "  B PLACE  N REMOVE  R ROTATE  T STACK  F5 SAVE  F6 LOAD  ] CLOSE";
        hud.centered(fontSmall, cx, 88 * ui, .34f * ui,
                     Vec4(.75f, .95f, .8f, .95f), line);
    }
}
