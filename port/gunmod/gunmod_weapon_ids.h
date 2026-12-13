#pragma once

// Runtime weapon-info slots for Gunmod-only weapons.
//
// Keep the original Gunmod entity classnames unchanged:
//   weapon_gravgun, weapon_big_cock, weapon_ar2
//
// The original numeric IDs (17-20) cannot be reused in this combined build:
// Featureful assigns those slots to native weapons (Eagle, Pipewrench, M249,
// and Displacer). Reusing them would alias ItemInfoArray entries and corrupt
// weapon/HUD state for the native Featureful weapons. Slot 31 is also reserved
// for WEAPON_SUIT. Featureful leaves 32-47 available, so these are the first
// safe extension-only slots. Do not add these values to Featureful headers.
#define WEAPON_GRAVGUN 32
#define WEAPON_BIG_COCK 33
#define WEAPON_AR2 34
#define WEAPON_GATEOFBABYLON 35
#define WEAPON_PORTALGUN 36

// Gunmod AR2-only damage classification. Featureful's existing damage bits
// are left untouched; this private bit is consumed only by Gunmod extension
// code and does not claim native SDK semantics.
#ifndef DMG_DISINTEGRATE
#define DMG_DISINTEGRATE (1 << 11)
#endif
