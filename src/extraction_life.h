#pragma once
#include "math.h"
#include <array>
// Blackwater only. Twenty seconds of unassisted bleed-out; tuning is host-owned.
enum ExLifeStatus { XL_ACTIVE, XL_DOWN, XL_ELIMINATED, XL_ABSENT };
struct ExLifeRules {
    float reviveSeconds=4, reviveHealth=40, protection=.75f, healSeconds=2.5f, healAmount=35;
    int medicalCharges=2, carryLimit=2;
};
struct ExLifeSlot {
    bool present=false;
    int status=XL_ACTIVE, life=1, seen=0, request=0, damageRequest=0, reviver=-1, kits=0;
    float health=100, armor=25, bleed=0, progress=0, recovery=0, age=0, heal=0, shield=0, quiet=0;
    float yaw=0, tilt=0, lift=0, holdLease=0; int holdTarget=-1; bool healHeld=false;
    double deadline=0;
    Vec3 pos, holdOrigin;
};
struct ExLifeState {
    std::array<ExLifeSlot,32> slots{};
    std::array<unsigned long long,32> identities{};
    ExLifeRules rules;
    std::array<int,4> medicine{{2,2,2,2}};
    double clock=0;
    int sequence=0, medSeen=0, request=0, joined=-1, appliedLife=0;
    float sync=0, input=0, heartbeat=0;
    bool dirty=true;
};
extern const Vec3 EX_MEDICINE[4];
// A valid rescue pauses bleed-out. Interruptions resume the remaining time.
int exLifeTick(ExLifeSlot& s,const ExLifeRules& rules,double now,float dt,int rescuer);
