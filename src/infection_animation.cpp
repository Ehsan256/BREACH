#include "game.h"
#include "infection_animation.h"
#include "extraction_animation.h"

void infectionAnimateRemoteBody(Enemy& actor,float dt) {
    const float travel=actor.alive?smoothstepf(.05f,.80f,actor.animSpd):0.f;
    extractionAnimate(actor,dt);
    // enemyAnimUpdate publishes an amplitude in [0,1], not metres/second.
    // Its travelled-distance phase is animPhase; walkPhase belongs to AI.
    actor.animReach=travel;
    actor.walkPhase=actor.animPhase;
}
