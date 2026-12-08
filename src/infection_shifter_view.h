#pragma once
#include <string>

struct PvpMatch;

// A local presentation of the roster. Never feed this into damage, spawning,
// survivor counts used by rules, or the authoritative match snapshot.
struct InfectionShapeIllusion {
    int actor=0,row=0,hiddenRow=0;
    float at=0;
    std::string name;
    explicit operator bool() const {return actor>0;}
    bool replaces(int id) const {return actor>0&&row==id;}
    bool hides(int id) const {return actor>0&&hiddenRow==id;}
};
InfectionShapeIllusion infectionShapeIllusion(const PvpMatch&,int viewer);
