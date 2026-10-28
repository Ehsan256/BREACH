#pragma once

// The original number keys stay stable. Each operator owns one additional slot.
static const int STANDARD_WEAPON_COUNT = 10;
static const int SIGNATURE_COUNT = 4;
static const int WEAPON_COUNT = STANDARD_WEAPON_COUNT + SIGNATURE_COUNT;
enum SignatureWeapon { W_SPECTRE = 10, W_BASTION, W_THUNDER, W_SANDSTORM };
inline int signatureWeapon(int skin) { return STANDARD_WEAPON_COUNT + (skin >= 0 && skin < SIGNATURE_COUNT ? skin : 0); }
inline bool isSignatureWeapon(int w) { return w >= STANDARD_WEAPON_COUNT && w < WEAPON_COUNT; }
inline bool operatorCanUseWeapon(int w, int skin) {
    return w >= 0 && w < WEAPON_COUNT && (w < STANDARD_WEAPON_COUNT || w == signatureWeapon(skin));
}
inline int nextOperatorWeapon(int w, int dir, int skin) {
    for (int n = 0; n < WEAPON_COUNT; ++n) {
        w = (w + (dir < 0 ? -1 : 1) + WEAPON_COUNT) % WEAPON_COUNT;
        if (operatorCanUseWeapon(w, skin)) return w;
    }
    return 0;
}
inline int operatorWeaponRow(int row, int skin) { return row < STANDARD_WEAPON_COUNT ? row : signatureWeapon(skin); }
