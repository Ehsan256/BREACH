// Headless tests for interactive glass + doors (pure registry/state logic).
#include "game.h"
#include "interactive_world.h"
#include <cmath>
#include <cstdio>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* name) {
    if (ok) { g_pass++; logLine("[interactive-world] PASS %s", name); }
    else { g_fail++; logLine("[interactive-world] FAIL %s", name); }
}
int runInteractiveWorldTests(Game& g) {
    (void)g; g_pass = 0; g_fail = 0;
    iwReset();
    int pane = iwAddWindow(Vec3(0, 1.0f, 0), 0, 1.6f, 1.4f, Vec3(0.8f,0.9f,0.95f), -1);
    int door = iwAddDoor(Vec3(5, 0, 0), 90, 1.8f, 2.4f, Vec3(0.5f,0.4f,0.3f), MAT_WOOD, -1);
    check(pane == 0 && door == 0, "registry adds pane and door");
    // ray hits pane front, misses above it
    float t; Vec3 hit;
    check(iwRayPane(Vec3(0, 1.7f, -5), Vec3(0,0,1), 20, t, hit) == 0 && std::fabs(t - 5.0f) < 0.01f, "ray hits glass pane");
    check(iwRayPane(Vec3(0, 3.2f, -5), Vec3(0,0,1), 20, t, hit) == -1, "ray above pane misses");
    // weak hit cracks, strong hit breaks, broken pane no longer blocks ray
    IwPane& p = iwPanes()[0];
    check(!iwDamagePane(p, 5.0f, hit) && p.crack > 0 && !p.broken, "weak hit cracks glass");
    check(iwDamagePane(p, 60.0f, hit) && p.broken, "strong hit breaks glass");
    check(iwRayPane(Vec3(0, 1.7f, -5), Vec3(0,0,1), 20, t, hit) == -1, "broken pane is shootable-through");
    AABB pb = iwPaneBox(p);
    check(pb.mx.y - pb.mn.y > 1.3f && pb.mx.x - pb.mn.x > 1.5f, "pane collider box spans opening");
    // door: closed box blocks doorway, opens away from opener, animates, closes
    IwDoor& d = iwDoors()[0];
    AABB closed = iwDoorBox(d);
    check(closed.mx.z - closed.mn.z > 1.7f, "closed door collider spans doorway");
    iwSetDoor(d, true, Vec3(3.5f, 0, 0));   // opener west of door (yaw 90: dir=+z, nrm=-x... side check only)
    for (int i = 0; i < 120; i++) iwStepDoor(d, 1.0f / 60.0f);
    check(d.open && d.angle > 1.6f, "door animates fully open");
    AABB open = iwDoorBox(d);
    check((open.mx.x - open.mn.x) > 1.2f, "open leaf collider follows the leaf");
    iwSetDoor(d, false, Vec3(3.5f, 0, 0));
    for (int i = 0; i < 180; i++) iwStepDoor(d, 1.0f / 60.0f);
    check(!d.open && d.angle < 0.01f, "door closes fully");
    check(iwNearestDoor(Vec3(4.2f, 0, 0), 2.6f) == 0, "nearest door found in interact range");
    check(iwNearestDoor(Vec3(20, 0, 20), 2.6f) == -1, "no door out of range");
    iwReset();
    check(iwPanes().empty() && iwDoors().empty(), "reset clears registry");
    logLine("[interactive-world] %d pass, %d fail", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
