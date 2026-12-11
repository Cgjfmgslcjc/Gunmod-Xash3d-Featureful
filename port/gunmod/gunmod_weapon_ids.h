#pragma once

// Gunmod-owned weapon IDs. These occupy unused Featureful slots and are
// intentionally kept in the extension layer rather than upstream headers.
#define WEAPON_GRAVGUN 31
#define WEAPON_AR2 32
#define WEAPON_BIG_COCK 33
#define WEAPON_GATEOFBABYLON 34

// Gunmod AR2-only damage classification. Featureful's existing damage bits
// are left untouched; this private bit is consumed only by Gunmod extension
// code and does not claim native SDK semantics.
#ifndef DMG_DISINTEGRATE
#define DMG_DISINTEGRATE (1 << 11)
#endif
