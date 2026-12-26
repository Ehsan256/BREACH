// What every screen shows and plays for the Bell and Hunter's
// Hour, all of it read from the replicated state (infection_survival.cpp).
#include "game.h"
#include "hud_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
bool living(const PvpPlayer* p) { return p && p->present && p->connected && p->alive && p->health > 0; }
std::string seconds(float left) { return std::to_string(std::max(0, int(std::ceil(left)))) + "s"; }

struct BellMeshes { Mesh frame, bell, clapper, lantern; };

// Origin on the floor under the middle; the bell hangs from the beam and swings about X.
constexpr float BEAM = 2.02f;
void buildBell(BellMeshes& out) {
    const Vec3 oak(.15f, .085f, .045f), grain(.22f, .13f, .07f), iron(.09f, .09f, .1f), bronze(.27f, .155f, .06f), bright(.42f, .26f, .1f), rope(.42f, .33f, .2f);
    MeshBuilder f;
    for (float s : {-1.f, 1.f}) {
        for (float t : {-1.f, 1.f}) {
            f.addCapsule({s*.66f, .04f, t*.36f}, {s*.58f, BEAM, t*.03f}, .05f, 10, oak);
            f.addRoundedBox({s*.66f, .03f, t*.36f}, {.16f, .06f, .16f}, .015f, iron);
        }
        f.addCapsule({s*.632f, .62f, -.27f}, {s*.632f, .62f, .27f}, .032f, 8, grain);
        f.addRoundedBox({s*.585f, BEAM, 0}, {.05f, .17f, .2f}, .015f, iron);
        f.addCapsule({s*.6f, 1.62f, 0}, {s*.33f, BEAM - .02f, 0}, .03f, 8, grain);
    }
    f.addRoundedBox({0, BEAM + .02f, 0}, {1.46f, .13f, .14f}, .025f, grain);
    f.addRoundedBox({0, BEAM + .1f, 0}, {1.56f, .035f, .3f}, .012f, oak);
    out.frame = f.build();

    MeshBuilder b;   // hangs from its own origin
    b.addLathe({{.02f, -.94f}, {.36f, -.93f}, {.385f, -.9f}, {.37f, -.84f}, {.315f, -.7f}, {.272f, -.52f}, {.25f, -.36f},
        {.225f, -.25f}, {.15f, -.18f}, {.06f, -.165f}, {0, -.16f}}, 36, bronze);
    for (const Vec2& band : {Vec2(.378f, -.865f), Vec2(.262f, -.44f), Vec2(.254f, -.39f)})
        for (int i = 0; i < 28; ++i) {
            const float a = i*2*PI/28, c = (i + 1)*2*PI/28;
            b.addCapsule({std::cos(a)*band.x, band.y, std::sin(a)*band.x}, {std::cos(c)*band.x, band.y, std::sin(c)*band.x}, .009f, 6, bright);
        }
    for (float s : {-1.f, 1.f}) b.addCapsule({s*.05f, -.17f, 0}, {s*.035f, -.03f, 0}, .018f, 8, bronze);
    b.addCapsule({-.07f, -.05f, 0}, {.07f, -.05f, 0}, .022f, 8, iron);
    out.bell = b.build();

    MeshBuilder c;
    c.addCapsule({0, -.5f, 0}, {0, -.94f, 0}, .016f, 8, iron);
    c.addSphere({0, -.98f, 0}, {.06f, .068f, .06f}, iron, 14, 10);
    c.addCapsule({0, -1.03f, 0}, {0, -1.36f, 0}, .012f, 6, rope);
    c.addSphere({0, -1.37f, 0}, {.026f, .034f, .026f}, rope, 8, 6);
    out.clapper = c.build();

    MeshBuilder l;
    for (float s : {-1.f, 1.f}) l.addSphere({s*.74f, BEAM - .08f, 0}, {.045f, .06f, .045f}, {1, 1, 1}, 12, 8);
    out.lantern = l.build();
}

}

// ---------------------------------------------------------------- sounds, feed and sparks

bool Game::infectionPowerKeyMuted() {
    const auto* local = infectionOn() ? pvpm.find(pvpLocalId()) : nullptr;
    if (!living(local) || state != ST_PLAY || wpnMenuOpen || showScores || msUi.open || !pvpm.infectionSilenced(local->id)) return false;
    if (!actPressed(ACT_GRENADE) && !pressed['M'] && !pressed['H'] && !pressed['B'] && !pressed['N']) return false;
    infectionMutedAt = gameTime;
    audio.play(SND_UI_CLICK, .4f, 0, .5f);
    return true;
}

void Game::infectionSurvivalPresent() {
    const auto& round = pvpm.infection;
    const auto& bell = round.bell;
    auto& seen = infectionSurvivalSeen;
    const int me = pvpLocalId();
    const bool infected = infectionInfected(me);
    const Vec3 eye = cameraPos(), right = cameraRight(), gold(1.f, .8f, .38f), blood(1.f, .38f, .3f), green(.45f, .95f, .62f);
    if (seen.epoch != pvpm.epoch) {   // joined late: do not replay what already happened
        seen = {};
        seen.epoch = pvpm.epoch; seen.serial = bell.serial; seen.hour = round.hour.serial;
        seen.silent = pvpm.infectionBellOn(); seen.hunting = pvpm.infectionHourOn(); seen.toll = 3;
    }
    // The Bell is heard by everyone on the map; only its side and loudness tell the way.
    const auto ring = [&](float loud, float pitch) {
        const Vec3 to = bell.pos + Vec3(0, 1.6f, 0) - eye;
        const float d = length(to);
        audio.play(SND_CHURCH_BELL, loud*(1 - .55f*clampf(d/70, 0, 1)), d > .1f ? clampf(dot(to/d, right), -1, 1)*.8f : 0, pitch);
    };
    const auto puff = [&](const Vec3& at, const Vec3& color, int count, float speed, bool glow) {
        for (int i = 0; i < count && fxRoom(); ++i) {
            Particle s;
            s.pos = at + Vec3(rndRange(-.2f, .2f), rndRange(-.5f, .5f), rndRange(-.2f, .2f));
            s.vel = Vec3(rndRange(-speed, speed), rndRange(0, speed), rndRange(-speed, speed));
            s.color = color*rndRange(.7f, 1.1f);
            s.life = s.maxLife = rndRange(.35f, .8f);
            s.size0 = glow ? .07f : .16f; s.size1 = glow ? .01f : .45f;
            s.alpha = glow ? .9f : .45f; s.additive = glow; s.texKind = glow ? 1 : 3; s.gravity = glow ? 5.f : -.4f;
            fx.ps.push_back(s);
        }
    };

    // ---- the Bell
    if (bell.ringer != seen.ringer) {
        if (bell.ringer) {
            const auto* who = pvpm.find(bell.ringer);
            if (infected) addFeed("SOMEBODY IS RINGING THE BELL / STOP THEM", blood);
            else if (bell.ringer != me && who) addFeed(who->name + " IS RINGING THE BELL / COVER THEM", gold);
        }
        seen.ringer = bell.ringer;
        seen.knock = -1;
    }
    if (bell.ringer) {
        const int knock = int(bell.progress*INFECTION_BELL_RING/.8f);
        if (knock > seen.knock) { seen.knock = knock; ring(.34f + .07f*knock, 1.32f); }
    }
    if (seen.serial != bell.serial) {
        seen.serial = bell.serial;
        seen.toll = 0;
        player.shake = std::max(player.shake, .18f);
        addFeed(infected ? "THE BELL TOLLS / YOUR POWERS ARE GONE FOR 12s" : "THE BELL TOLLS / NO INFECTED POWERS FOR 12s", infected ? blood : gold);
    }
    const bool silent = pvpm.infectionBellOn();
    if (silent && seen.toll < 3 && pvpm.t - (bell.until - INFECTION_BELL_SILENCE) >= seen.toll*2.2f) { ring(seen.toll ? .7f : 1.f, .82f); ++seen.toll; }
    if (seen.silent && !silent) {
        addFeed(infected ? "YOUR POWERS ARE BACK" : "THE INFECTED HAVE THEIR POWERS BACK", infected ? green : blood);
        audio.play(SND_ENERGY, .45f, 0, .55f);
    }
    seen.silent = silent;

    // ---- Hunter's Hour
    const bool hunting = pvpm.infectionHourOn();
    if (seen.hour != round.hour.serial) {
        seen.hour = round.hour.serial;
        addFeed(infected ? "HUNTER'S HOUR / HIDE" : "HUNTER'S HOUR / ATTACK", infected ? blood : gold);
        audio.play(SND_WAVE_START, .9f, 0, .9f);
        player.shake = std::max(player.shake, .12f);
    }
    if (seen.hunting && !hunting) {
        addFeed(infected ? "THE HUNT IS OVER / YOU ARE THE HUNTER AGAIN" : "THE HUNT IS OVER / THEY ARE FAST AGAIN", infected ? green : blood);
        audio.play(SND_WAVE_CLEAR, .7f, 0, .8f);
    }
    seen.hunting = hunting;
    const float in = pvpm.infectionHourIn(), left = hunting ? round.hour.until - pvpm.t : in;
    const int tick = left > 0 && left <= 5 ? int(std::ceil(left)) : 0;
    if (tick && tick != seen.tick) audio.play(SND_UI_CLICK, .4f, 0, hunting ? .7f : 1.1f);
    seen.tick = tick;
}

// ---------------------------------------------------------------- the world

void Game::infectionSurvivalDraw() {
    const auto& round = pvpm.infection;
    const auto& bell = round.bell;
    if (pvpm.over) return;
    static BellMeshes mesh;
    static bool built = false;
    const Vec3 eye = cameraPos();
    const float sight = infectionSight() + 14;
    const bool infected = infectionInfected(pvpLocalId());
    sceneShader.set1i("uUseTex", 0); sceneShader.set1i("uUseNormal", 0); sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uHeat", 0);
    const auto part = [&](const Mesh& m, const Mat4& at) { sceneShader.setMat4("uModel", at); m.draw(); };
    const auto lit = [&](float rough, float spec) {
        sceneShader.set1f("uEmissive", 0);
        sceneShader.set1f("uRoughness", rough);
        sceneShader.set1f("uSpecular", spec);
        sceneShader.set3f("uBaseColor", 1, 1, 1);
    };
    if (!built) { built = true; buildBell(mesh); }

    if (bell.placed && (round.extras & IXR_BELL) && round.phase >= INFECTION_PREPARING && length2(bell.pos - eye) < sight*sight) {
        const Mat4 root = Mat4::translation(bell.pos);
        const float since = pvpm.t - (bell.until - INFECTION_BELL_SILENCE);
        const float swing = pvpm.infectionBellOn() ? std::sin(since*4.3f)*.62f*std::exp(-since*.16f) : std::sin(pvpm.t*5.2f)*.3f*clampf(bell.progress*3, 0, 1);
        const Mat4 hung = root*Mat4::translation({0, BEAM, 0})*Mat4::rotationX(swing);
        lit(.75f, .06f);
        part(mesh.frame, root);
        lit(.3f, .75f);
        part(mesh.bell, hung);
        lit(.6f, .2f);
        part(mesh.clapper, root*Mat4::translation({0, BEAM, 0})*Mat4::rotationX(-swing*.7f));
        const bool ready = bell.uses > 0;   // lanterns burn as long as it can still be rung
        sceneShader.set1f("uEmissive", 1);
        const float flame = .85f + .15f*std::sin(pvpm.t*7.3f);
        sceneShader.set3f("uBaseColor", ready ? Vec3(2.6f, 1.45f, .4f)*flame : Vec3(.05f, .05f, .05f));
        part(mesh.lantern, root);
    }

    // Additive light over bodies: once through walls, once where they can be seen.
    // Many thin shells instead of one, so the edge melts away.
    const GLboolean blending = glIsEnabled(GL_BLEND);
    sceneShader.set1f("uEmissive", 1);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glDepthMask(GL_FALSE);
    const auto glow = [&](const Vec3& at, const Vec3& size, const Vec3& color) {
        constexpr int SHELLS = 12;
        const auto shells = [&](float share) {
            for (int i = 1; i <= SHELLS; ++i) {
                sceneShader.set3f("uBaseColor", color*(share*2*(1 - (i - .5f)/SHELLS)/SHELLS));   // thinner towards the edge
                part(sphereMesh, Mat4::translation(at)*Mat4::scaling(size*(float(i)/SHELLS)));
            }
        };
        glDisable(GL_DEPTH_TEST);
        shells(.55f);
        glEnable(GL_DEPTH_TEST);
        shells(.9f);
    };
    for (const auto& p : pvpm.pl) {
        if (p.id != pvpLocalId() && pvpm.infectionLit(p.id)) {
            const float pulse = .75f + .25f*std::sin(pvpm.t*6 + p.id);
            glow(infectionSeenBody(p.id) + Vec3(0, .95f, 0), {1.15f, 2.3f, 1.15f}, Vec3(.55f, .17f, .022f)*pulse);
        }
    }
    glDepthMask(GL_TRUE); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blending) glDisable(GL_BLEND);
    sceneShader.set1f("uRoughness", .88f);
    sceneShader.set1f("uSpecular", .02f);
    sceneShader.set3f("uBaseColor", 1, 1, 1);
    sceneShader.setMat4("uModel", Mat4::identity());
}

// ---------------------------------------------------------------- the screen

void Game::infectionSurvivalHud() {
    const auto& round = pvpm.infection;
    const auto& bell = round.bell;
    const auto* local = pvpm.find(pvpLocalId());
    if (!local || pvpm.over || round.phase != INFECTION_ACTIVE) return;
    const float u = hud720(float(width), float(height)), x = width*.5f;
    const Vec4 gold(1, .8f, .38f, 1), red(1, .42f, .33f, 1), green(.45f, .95f, .62f, 1), pale(.85f, .92f, .93f, 1);
    const bool infected = local->team == INFECTION_INFECTED, alive = living(local);
    const Vec3 eye = cameraPos();

    // ---- banners under the score: what is going on and what to do about it
    float y = height*.232f;   // under the role panel and its key line
    infectionBannerY = 0;
    const auto banner = [&](const std::string& title, const std::string& what, const Vec4& color, float fill) {
        const float w = 356*u, h = 41*u;
        hud.rect(x - w*.5f, y, w, h, {.03f, .025f, .025f, .74f});
        hud.rect(x - w*.5f, y, 3*u, h, color);
        hud.centered(fontSmall, x, y + 5*u, .42f*u, color, title);
        hud.centered(fontSmall, x, y + 23*u, .29f*u, pale, what);
        if (fill >= 0) {
            hud.rect(x - w*.5f, y + h - 3*u, w, 3*u, {.1f, .09f, .08f, .9f});
            hud.rect(x - w*.5f, y + h - 3*u, w*clampf(fill, 0, 1), 3*u, color);
        }
        y += h + 6*u;
        infectionBannerY = y;
    };
    const Vec3 toBell = bell.pos - player.pos;
    const float relative = std::remainder(std::atan2(-toBell.x, -toBell.z) - player.yaw, 2*PI);
    const std::string way = std::to_string(int(std::lround(length(toBell)))) + "m " +
        (std::fabs(relative) < .4f ? "AHEAD" : std::fabs(relative) > 2.5f ? "BEHIND" : relative > 0 ? "LEFT" : "RIGHT");
    if (pvpm.infectionHourOn()) {
        const float left = round.hour.until - pvpm.t;
        banner("HUNTER'S HOUR / " + seconds(left), infected ? "HIDE: YOU GLOW, YOU ARE SLOW, A DEATH COSTS TWO LIVES" :
            "ATTACK: THEY GLOW, THEY ARE SLOW, EVERY KILL TAKES TWO LIVES", infected ? red : gold, left/INFECTION_HOUR_SECONDS);
    } else if (const float in = pvpm.infectionHourIn(); in >= 0 && in <= INFECTION_HOUR_WARNING)
        banner("HUNTER'S HOUR IN " + seconds(in), infected ? "CATCH A HUMAN TO STOP IT" : "LOSE NOBODY AND THE INFECTED BECOME THE PREY",
            infected ? red : gold, 1 - in/INFECTION_HOUR_WARNING);
    if (pvpm.infectionBellOn()) {
        const float left = bell.until - pvpm.t;
        const bool tried = infected && gameTime - infectionMutedAt < .8f;
        banner(infected ? "THE BELL / NO POWERS FOR " + seconds(left) : "THE BELL / THEY HAVE NO POWERS FOR " + seconds(left),
            tried ? "THAT POWER IS SILENCED. ONLY YOUR CLAWS WORK" : infected ? "ONLY YOUR CLAWS WORK" : "MOVE OR ATTACK NOW", infected ? red : gold, left/INFECTION_BELL_SILENCE);
    } else if (bell.ringer == local->id && alive)
        banner("RINGING THE BELL", "KEEP HOLDING E / THE INFECTED HEAR YOU", gold, bell.progress);
    else if (bell.ringer) {
        const auto* who = pvpm.find(bell.ringer);
        banner(infected ? "THE BELL IS BEING RUNG" : (who ? who->name : std::string("A HUMAN")) + " IS RINGING THE BELL",
            (infected ? "STOP THEM OR LOSE YOUR POWERS / " : "COVER THEM / ") + way, infected ? red : gold, bell.progress);
    }
    if (!alive) return;
    // ---- marks in the world, through walls
    const auto mark = [&](const Vec3& at, const std::string& label, const Vec4& color) {
        float sx, sy;
        bool visible;
        projectToScreen(sceneFrame.vp, at, sx, sy, visible);
        if (!visible || sx < 30*u || sx > width - 30*u || sy < 30*u || sy > height*.8f) return;
        for (int i = 0; i < 4; ++i) {   // a small diamond
            const float a = i*PI*.5f, b = a + PI*.5f;
            hud.line(sx + std::cos(a)*6*u, sy + std::sin(a)*6*u, sx + std::cos(b)*6*u, sy + std::sin(b)*6*u, 2*u, color);
        }
        hud.centered(fontSmall, sx + u, sy + 10*u, .33f*u, {0, 0, 0, .8f*color.w}, label);
        hud.centered(fontSmall, sx, sy + 9*u, .33f*u, color, label);
    };
    const auto metres = [&](const Vec3& at) { return std::to_string(int(std::lround(length(at - eye)))) + "m"; };
    if ((round.extras & IXR_BELL) && bell.placed && bell.uses > 0 && !pvpm.infectionBellOn()) {
        const Vec3 top = bell.pos + Vec3(0, 2.65f, 0);
        if (bell.ringer == local->id) {}   // the bar is on screen already
        else if (bell.ringer) mark(top, (infected ? "STOP THE BELL  " : "BELL  ") + metres(top), infected ? red : gold);
        else if (!infected && length(top - eye) > 6) mark(top, "BELL  " + metres(top), {gold.x, gold.y, gold.z, .75f});
    }
    for (const auto& p : pvpm.pl) {
        if (p.id != local->id && pvpm.infectionLit(p.id)) {
            const Vec3 top = infectionSeenBody(p.id) + Vec3(0, 2.25f, 0);
            mark(top, metres(top), Vec4(1, .6f, .2f, .95f));
        }
    }
    if (infected) return;

    // ---- prompts for the hand
    if (infectionBellReach(player.pos) && bell.ringer != local->id && !infectionCarrying(local->id)) {
        const float top = height*.665f;
        hud.rect(x - 175*u, top - 6*u, 350*u, 46*u, {.05f, .035f, .01f, .76f});
        hud.centered(fontSmall, x, top, .42f*u, gold, "HOLD E  RING THE BELL");
        hud.centered(fontSmall, x, top + 21*u, .3f*u, pale, "4s: ALL INFECTED LOSE THEIR POWERS FOR 12s / " +
            std::to_string(bell.uses) + (bell.uses == 1 ? " RING LEFT" : " RINGS LEFT"));
    }
}
