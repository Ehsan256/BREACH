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
    if(policy==ARMORY_NET_EVOLUTION)return c.weapon==evolutionWeapon;
    return armory::eligible(c.weapon,op);
}

std::string netLoadoutEncode(const armory::Loadout& l) {
    std::string out=netArmoryEncode(l.build[0]);
    const std::string second=netArmoryEncode(l.build[1]);
    if(out.empty()||second.empty())return {};
    out+=second;
    const char* hex="0123456789abcdef";
    for(int v:{l.melee,l.lethal,l.tactical,l.fieldUpgrade,l.perks[0],l.perks[1],l.perks[2],l.streaks[0],l.streaks[1],l.streaks[2]}) {
        if(v<0||v>255)return {};
        out+=hex[v>>4];out+=hex[v&15];
    }
    return out;
}

bool netLoadoutDecode(const std::string& token,armory::Loadout& out) {
    if(token.size()!=LOADOUT_NET_TOKEN_SIZE)return false;
    armory::Loadout l;
    for(int g=0;g<2;++g)if(!netArmoryDecode(token.substr((size_t)g*ARMORY_NET_TOKEN_SIZE,ARMORY_NET_TOKEN_SIZE),l.build[g]))return false;
    int v[10]={};
    for(int i=0;i<20;++i) {
        const char c=token[ARMORY_NET_TOKEN_SIZE*2+i];const int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;
        if(n<0)return false;
        v[i/2]=(v[i/2]<<4)|n;
    }
    l.melee=v[0];l.lethal=v[1];l.tactical=v[2];l.fieldUpgrade=v[3];
    for(int i=0;i<3;++i){l.perks[i]=v[4+i];l.streaks[i]=v[7+i];}
    out=l;return true;
}

int netLoadoutValidate(armory::Loadout& l,const loadout::LoadoutPolicy& policy,int op,int team) {
    const std::string before=netLoadoutEncode(l);
    armory::normalize(l,prog::Profile(),armory::COMPATIBILITY_ONLY); // roster, slot categories, perk tiers, unique streaks
    int fixes=netLoadoutEncode(l)==before?0:1;
    if(!policy.weaponsEditable())return fixes;
    for(int g=0;g<2;++g) {
        auto& c=l.build[g];
        const bool overkill=std::find(l.perks.begin(),l.perks.end(),(int)PERK_OVERKILL)!=l.perks.end();
        if(netArmoryAllowed(c,policy.net,op,team)&&(g==0||policy.kit!=loadout::KIT_PLAYER||armory::isSidearm(c.weapon)||overkill))continue;
        c=armory::WeaponConfig();
        c.weapon=g==0?(l.build[1].weapon==W_M4?W_DEAGLE:W_M4):(l.build[0].weapon==W_DEAGLE?W_M4:W_DEAGLE);
        ++fixes;
    }
    return fixes;
}

int netArmoryAttach(const armory::WeaponConfig& c) {
    const auto stats=armory::resolve(c);
    return packAttach(stats.optic,stats.suppressed,c.attachments[armory::UNDERBARREL]==armory::FOREGRIP);
}

float netArmoryDamageCeiling(const armory::WeaponConfig& c,bool head,bool cleave) {
    if(c.weapon==W_KATANA)return head?0.f:cleave?220.f:170.f;
    const auto w=armory::resolveWeapon(c);
    return w.damage*(head?w.headMul:1.5f); // Neck contacts are reported with head=false.
}
