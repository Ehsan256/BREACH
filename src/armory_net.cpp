#include "armory_net.h"
#include "game.h"
#include <algorithm>

std::string netArmoryEncode(const armory::WeaponConfig& input) {
    auto c=input;
    if(armory::normalize(c)!=0)return {};
    const char* hex="0123456789abcdef";
    std::string out;bool fits=true;
    auto byte=[&](int v){if(v<0||v>255){fits=false;return;}out+=hex[(v>>4)&15];out+=hex[v&15];};
    byte(c.weapon);
    for(int a:c.attachments)byte(a);
    byte(c.skin);byte(c.charm+1);
    for(int s:c.stickers)byte(s);
    return fits?out:std::string(); // Future IDs larger than a byte require a protocol revision, never truncation.
}

bool netArmoryDecode(const std::string& token,armory::WeaponConfig& out) {
    if(token.size()!=ARMORY_NET_TOKEN_SIZE)return false;
    int values[ARMORY_NET_TOKEN_SIZE/2]={};
    for(size_t i=0;i<token.size();++i) {
        char c=token[i];int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;
        if(n<0)return false;
        values[i/2]=(values[i/2]<<4)|n;
    }
    armory::WeaponConfig c;int i=0;
    c.weapon=values[i++];for(auto& a:c.attachments)a=values[i++];
    c.skin=values[i++];c.charm=values[i++]-1;for(auto& s:c.stickers)s=values[i++];
    if(armory::normalize(c)!=0)return false;
    out=c;return true;
}

bool netArmoryAllowed(const armory::WeaponConfig& config,ArmoryNetPolicy policy,int op,int team,int evolutionWeapon) {
    auto c=config;if(armory::normalize(c)!=0)return false;
    // Relay shares the complete existing arsenal across operators and factions.
    // Compatibility is still normalized above; clients cannot invent attachments
    // or supply arbitrary damage stats when using an unrestricted weapon.
    if(policy==ARMORY_NET_JUGGERNAUT)return armory::weaponMeta(c.weapon)!=nullptr;
    if(policy==ARMORY_NET_EXTRACTION) {
        if(c.weapon<0||c.weapon>=MODERN_WEAPON_COUNT)return false; // Campaign supply ledger owns its original finite arsenal.
        for(int slot=armory::MUZZLE;slot<armory::SLOT_COUNT;++slot)if(c.attachments[slot]!=armory::ATT_STOCK)return false;
    } else if(policy!=ARMORY_NET_MODERN) {
        for(int a:c.attachments)if(a!=armory::ATT_STOCK)return false;
        if(c.skin!=0||c.charm!=-1)return false;
        for(int s:c.stickers)if(s!=0)return false;
    }
    if(policy==ARMORY_NET_WW2)return (team==0||team==1)&&worldWarCanUseWeapon(c.weapon,team);
    if(policy==ARMORY_NET_ROCKET_RIOT)return c.weapon==RIOT_WEAPON;
    if(policy==ARMORY_NET_EVOLUTION)return c.weapon==evolutionWeapon&&!isWorldWarWeapon(c.weapon);
    return armory::eligible(c.weapon,op);
}

int netArmoryAttach(const armory::WeaponConfig& c) {
    const auto stats=armory::resolve(c);
    return packAttach(stats.optic,stats.suppressed,c.attachments[armory::UNDERBARREL]==armory::FOREGRIP);
}

float netArmoryDamageCeiling(const armory::WeaponConfig& c,bool head,bool cleave) {
    if(c.weapon==4)return head?0.f:cleave?220.f:170.f;
    const auto w=armory::resolveWeapon(c);
    return w.damage*(head?w.headMul:1.5f); // Neck contacts are reported with head=false.
}
