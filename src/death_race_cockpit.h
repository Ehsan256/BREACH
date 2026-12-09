#pragma once
#include "death_race.h"
struct Shader;
struct DeathRaceInstruments {
    float speed=0,rpm=0,nitro=0,armor=0;
    int gear=0; // -1 reverse, 0 neutral, 1..5 forward
    bool powered=false,boost=false,braking=false,critical=false;
};
DeathRaceInstruments deathRaceInstruments(const DeathRaceCar&,const DeathRaceConfig&);
Mat4 deathRaceSteering(float steer);
Mat4 deathRacePedal(int pedal,float amount);
void drawDeathRaceCockpit(Shader&,const DeathRaceCar&,const DeathRaceConfig&,bool shadow,const Vec3& eye);
