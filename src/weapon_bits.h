#pragma once
#include <array>
#include <cstdint>

// Storage capacity is independent of the currently registered, append-only roster.
constexpr int WEAPON_STORAGE_CAP=128;
struct WeaponBits {
    std::array<uint32_t,4> words;
    constexpr WeaponBits(uint32_t low=0):words{{low,0,0,0}} {}
    constexpr bool test(int weapon) const {
        return weapon>=0&&weapon<WEAPON_STORAGE_CAP&&(words[weapon/32]&(uint32_t(1)<<(weapon%32)))!=0;
    }
    constexpr void set(int weapon,bool value=true) {
        if(weapon<0||weapon>=WEAPON_STORAGE_CAP)return;
        const uint32_t mask=uint32_t(1)<<(weapon%32);
        if(value)words[weapon/32]|=mask;else words[weapon/32]&=~mask;
    }
    constexpr explicit operator bool() const {return words[0]||words[1]||words[2]||words[3];}
    constexpr WeaponBits& operator|=(const WeaponBits& b) {for(int i=0;i<4;i++)words[i]|=b.words[i];return *this;}
    constexpr WeaponBits& operator&=(const WeaponBits& b) {for(int i=0;i<4;i++)words[i]&=b.words[i];return *this;}
};
constexpr WeaponBits weaponBit(int weapon) {WeaponBits bits;bits.set(weapon);return bits;}
constexpr WeaponBits operator|(WeaponBits a,const WeaponBits& b){return a|=b;}
constexpr WeaponBits operator&(WeaponBits a,const WeaponBits& b){return a&=b;}
constexpr WeaponBits operator~(WeaponBits a){for(auto& word:a.words)word=~word;return a;}
constexpr bool operator==(const WeaponBits& a,const WeaponBits& b){return a.words[0]==b.words[0]&&a.words[1]==b.words[1]&&a.words[2]==b.words[2]&&a.words[3]==b.words[3];}
constexpr bool operator!=(const WeaponBits& a,const WeaponBits& b){return !(a==b);}
constexpr WeaponBits weaponBitsBelow(int count){WeaponBits bits;for(int w=0;w<count&&w<WEAPON_STORAGE_CAP;w++)bits.set(w);return bits;}
