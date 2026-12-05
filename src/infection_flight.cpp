#include "game.h"

bool Game::infectionFlying(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    return p&&p->alive&&p->connected&&p->team==INFECTION_INFECTED&&
        p->infection.kind==INFECTION_HARPY&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE;
}

// Flight changes traversal only. All damage requires the normal melee input.
