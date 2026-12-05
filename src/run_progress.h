#pragma once
#include "math.h"
#include "armory.h"
#include "weapon_roster.h"
#include "upgrade.h"
#include "pve_balance.h"
#include "match_settings.h"
#include <array>
#include <string>
#include <vector>

struct SavedRunWeapon { int mag=0,reserve=0,level=0;armory::WeaponConfig build; };
struct SavedRun {
    int mode=0,map=0,difficulty=1,wave=1,score=0,kills=0,heads=0,tier=0,weapon=W_M4,skin=0;
    float elapsed=0,health=100,armor=0,yaw=0,pitch=0;
    Vec3 position;
    std::array<SavedRunWeapon,WEAPON_COUNT> weapons;
    std::array<int,3> gadgets{{0,1,2}};
    std::array<int,16> charges{};
    pve::State balance;
    std::vector<matchset::BotSlot> bots;
    std::string support,tactics,dshk;
};
struct WaveRecap {
    int wave=0,kills=0,shots=0,hits=0,downs=0,rescues=0,humans=1,score=0;
    float seconds=0,damage=0,taken=0,pressure=1,nextPressure=1;
};
struct RunProgress {
    WaveRecap last;
    float waveDamage=0;
    int waveRescues=0;
    std::map<int,int> startShots,startHits;
    bool checked=false,available=false,autoSaved=false;
    int savedWave=-1,recapSequence=0,recapSeen=0;
    std::string message;
};
std::string runCheckpointPath();
std::string runEncode(const SavedRun& run);
bool runDecode(const std::string& text,SavedRun& run,std::string& why);
std::string recapEncode(const WaveRecap& recap,int sequence);
bool recapDecode(const std::string& text,WaveRecap& recap,int& sequence);
int runProgressTests(class Game&);
