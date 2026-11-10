#include "game.h"
#include "models.h"
#include <cmath>

// RPG launcher tests: tuning table, blast maths, knockback physics, launched-body integration, rocket flight and blast through Game.
int runRpgTests(Game& g) {
    int passed = 0, failed = 0;
    auto ck = [&](const char* label, bool ok) { (ok ? passed : failed)++; logLine("[rpg] %s %s", ok ? "PASS" : "FAIL", label); };
    rpg::resetConfig();
    const rpg::Config c = rpg::config();

    // config parsing / clamping
    rpg::Config t;
    ck("config line parses", rpg::parseLine(t, "radius = 9.5") && std::fabs(t.radius - 9.5f) < 1e-4f);
    ck("unknown key rejected", !rpg::parseLine(t, "bogus 3"));
    rpg::parseLine(t, "knockback 100000"); rpg::sanitize(t);
    ck("absurd values clamp", t.knockback <= 80.0f);
    t.damage = NAN; rpg::sanitize(t);
    ck("NaN replaced by default", std::isfinite(t.damage) && t.damage > 0);

    // blast maths
    ck("falloff 1 at centre, 0 at radius", rpg::falloff(0, 7.5f, 1) > 0.999f && rpg::falloff(7.5f, 7.5f, 1) < 0.001f);
    ck("damage falls with distance", rpg::playerDamage(1, false, c) > rpg::playerDamage(5, false, c) && rpg::playerDamage(9, false, c) == 0);
    ck("self damage scaled", rpg::playerDamage(2, true, c) < rpg::playerDamage(2, false, c));
    Vec3 blast(0, 0, 0);
    rpg::Impulse impNear = rpg::knockbackImpulse(blast, Vec3(1.5f, 0.9f, 0), Vec3(), c);
    rpg::Impulse impFar = rpg::knockbackImpulse(blast, Vec3(6, 0.9f, 0), Vec3(), c);
    ck("close blast launches up and away", impNear.v.x > 5 && impNear.v.y > 4);
    ck("push scales with distance", length(impNear.v) > length(impFar.v) && impFar.scale > 0);
    ck("outside radius no push", rpg::knockbackImpulse(blast, Vec3(20, 0.9f, 0), Vec3(), c).scale == 0);
    Vec3 capped = rpg::applyImpulse(Vec3(30, 0, 0), impNear, c);
    ck("launch speed capped", length(capped) <= c.maxLaunchSpeed + 0.01f);

    // flight
    rpg::Flight f; rpg::flightLaunch(f, Vec3(), Vec3(0, 0, -1), Vec3(), c);
    for (int i = 0; i < 120; i++) rpg::flightStep(f, 1.0f / 60, c);
    ck("rocket accelerates to cruise speed", std::fabs(length(f.vel) - c.speed) < 3.0f && f.pos.z < -40);

    // launch state machine
    rpg::Launch L; rpg::launchBegin(L, Vec3(10, 12, 0), Vec3(1, 0, 0), 7, c);
    ck("launch reduces control", L.active && rpg::controlScale(L, c) < 0.3f);
    rpg::launchLand(L, 9, c);
    ck("recovery ramps control back", !L.active && rpg::controlScale(L, c) < 1 && rpg::launchBusy(L));
    for (int i = 0; i < 120; i++) rpg::launchStep(L, 1.0f / 60, true);
    ck("control fully regained after recovery", rpg::controlScale(L, c) > 0.999f && !rpg::launchBusy(L));

    // through Game: floor slab, a launched player flies, bounces off a wall, lands, control returns
    g.net.leave(); g.pvpStop(); g.ballisticWorld.clear(); g.colliders.clear(); g.ramps.clear();
    AABB floor; floor.mn = {-100, -1, -100}; floor.mx = {100, 0, 100}; floor.mat = MAT_WOOD; g.colliders.push_back(floor);
    AABB wall; wall.mn = {14, 0, -20}; wall.mx = {15, 8, 20}; wall.mat = MAT_WOOD; g.colliders.push_back(wall);
    g.buildCollisionGrid();
    g.state = ST_PLAY; g.player.health = 100; g.player.pos = {0, 0, 0}; g.player.vel = {}; g.player.onGround = true; g.player.launch = rpg::Launch();
    g.rpgLaunchLocal(Vec3(24, 14, 0), Vec3(-1, 0, 0));
    ck("launch lifts the player off the ground", g.player.launch.active && !g.player.onGround && g.player.vel.y > 5);
    float peak = 0; bool hitWall = false, inside = false;
    for (int i = 0; i < 600 && g.player.launch.active; i++) {
        g.rpgUpdateLocal(1.0f / 60, g.player.onGround);
        g.rpgMoveLaunched(1.0f / 60, 1.8f, 0.36f);
        peak = std::max(peak, g.player.pos.y);
        if (g.player.pos.x > 13.4f) hitWall = true;
        if (g.player.pos.x > 14.0f - 0.3f && g.player.pos.x < 15.3f && g.player.pos.y < 8) inside = true;
    }
    ck("player arcs through the air", peak > 3.0f);
    ck("wall stops the player (no pass-through, no sticking)", g.player.pos.x < 14.0f - 0.3f && !inside && g.player.pos.y >= -0.01f);
    ck("player lands and launch ends", !g.player.launch.active && g.player.onGround && g.player.launch.recover > 0);
    (void)hitWall;

    // rocket through Game: flies, hits the wall and the blast pushes a bystander
    g.grenadesList.clear(); g.player.pos = {10, 0, 0}; g.player.vel = {}; g.player.onGround = true; g.player.launch = rpg::Launch();
    Grenade r; r.pos = {0, 1.2f, 0}; r.origin = r.pos; r.rocket = r.impact = true; r.radius = c.radius; r.dmg = c.enemyDamage; r.selfDmg = c.damage;
    rpg::Flight rf; rpg::flightLaunch(rf, r.pos, Vec3(1, 0, 0), Vec3(), c); r.vel = rf.vel; r.heading = Vec3(1, 0, 0); r.throwOwner = 1;
    bool ended = false; int steps = 0;
    while (!ended && steps++ < 600) ended = g.rpgStepRocket(r, 1.0f / 120, true);
    ck("rocket detonates on the wall, short of it", ended && r.pos.x > 12 && r.pos.x < 14.0f);
    float hp = g.player.health; int before = g.rpgs.blasts;
    g.rpgBlast(r, r.pos);
    ck("blast ran once and hurt the nearby player", g.rpgs.blasts == before + 1 && g.player.health < hp);
    ck("blast launched the nearby player", g.player.launch.active || g.player.vel.y > 1 || g.player.health <= 0);
    g.player.launch = rpg::Launch();

    // Point rays skip an entry at zero; contact rockets must not escape from
    // a face or a muzzle embedded in a close wall, on authority and mirrors.
    bool contactStops=true;
    for(bool authority:{false,true})for(float start:{14.f,14.0005f,14.35f}) {
        Grenade close;close.rocket=close.impact=true;close.pos={start,1.2f,0};close.origin=close.pos;
        close.vel={c.launchSpeed,0,0};close.heading={1,0,0};
        contactStops &= g.rpgStepRocket(close,1.f/60,authority)&&close.pos.x<start+.01f;
    }
    ck("surface and embedded rockets detonate immediately on host and mirrors",contactStops);
    g.player.health=100;g.player.vel={};g.grenadesList.clear();
    g.rpgFire({14.6f,1.6f,0},{1,0,0},{13.6f,1.6f,0});
    bool launchBlocked=!g.grenadesList.empty()&&g.grenadesList.back().pos.x<14;
    bool closeExploded=false;
    if(launchBlocked)for(int frame=0;frame<15&&!closeExploded;frame++)closeExploded=g.rpgStepRocket(g.grenadesList.back(),1.f/120,true);
    ck("clipped viewmodel muzzle launches before close wall and detonates",launchBlocked&&closeExploded);
    g.grenadesList.clear();g.fx.ps.clear();
    MeshBuilder tube[VMM_COUNT],rocket;
    buildWeaponModel(W_RPG,tube);buildViewMag(rocket,W_RPG);
    float nose=0,rear=0,warheadWidth=0;
    for(const auto& v:tube[VMM_METAL].vertices)rear=std::max(rear,v.pos.z);
    for(const auto& v:rocket.vertices){nose=std::min(nose,v.pos.z);warheadWidth=std::max(warheadWidth,std::fabs(v.pos.x));}
    ck("RPG has long shoulder tube and distinct exposed HEAT warhead",rear>.30f&&nose<-1.f&&warheadWidth>.07f);
    auto savedEnemies=std::move(g.enemies);g.enemies.clear();
    Enemy ally;ally.coopBotId=1;ally.pos={.3f,0,0};ally.alive=true;ally.health=ally.maxHealth=100;
    g.enemies.push_back(ally);
    Grenade friendly;friendly.rocket=friendly.impact=true;friendly.pos={0,1.2f,0};friendly.origin=friendly.pos;
    friendly.vel={c.launchSpeed,0,0};friendly.heading={1,0,0};friendly.radius=c.radius;friendly.dmg=c.enemyDamage;friendly.selfDmg=c.damage;
    const bool ignoresAlly=!g.rpgStepRocket(friendly,.02f,true);
    g.rpgBlast(friendly,{0,1.2f,0});
    ck("friendly zombie teammate neither intercepts rockets nor receives blast launch",ignoresAlly&&g.enemies[0].health==100&&!g.enemies[0].launch.active&&length2(g.enemies[0].vel)<.001f);
    g.enemies=std::move(savedEnemies);

    logLine("[rpg] %d passed, %d failed", passed, failed);
    return failed;
}
int runRpgNetTests(Game& g) {
    int failed = 0;
    g.net.leave();
    const bool ignored = g.rpgRead(0, "RK 1 1 1 5 5 5 0 0 0");      // no session: must be consumed without effect
    g.player.launch = rpg::Launch();
    if (!ignored || g.player.launch.active) { failed++; logLine("[rpg-net] FAIL RK ignored outside a LAN session"); }
    else logLine("[rpg-net] PASS RK ignored outside a LAN session");
    return failed;
}
