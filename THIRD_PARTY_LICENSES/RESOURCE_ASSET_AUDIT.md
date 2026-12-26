# Gunmod resource asset audit

## Scope inspected

Upstream repository: https://github.com/nillerusr/gunmod  
Branch: `gravgun`  
Revision: `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`

The upstream tree contains binary game resources under `android/pak/`, including:

- `models/`: weapon view/player/world models, projectiles, props and player models.
- `sound/`: weapon, projectile and effect audio.
- `sprites/`: HUD and weapon sprites, plus weapon HUD layout text files.
- `android/res/drawable/ic_launcher.png`: Android launcher artwork.

## Finding

The inspected Gunmod repository contains `gnu.txt` (GPL version 3), and a number of source files carry explicit GPL notices. However, the repository does not provide a resource-specific license manifest or clear per-asset redistribution grants for the binary files listed above.

A code license does not automatically grant permission to redistribute separately copyrighted models, textures, sprites, sounds, icons or other game assets. The fact that a resource is present in a public Git repository is not, by itself, proof that its author or rights holder authorized redistribution.

Some filenames (for example, `combine_rifle_*` and `ar2grenade.mdl`) suggest a possible relationship to Valve/Source game content, but filenames alone do not establish provenance or permission. The origin and rights for `models/player/nero/nero.mdl` and the other binary resources have likewise not been verified.

## Release handling

Until provenance and redistribution permission are established for each asset:

1. Do not assume the assets are covered by Gunmod's GPL text.
2. Do not bundle or republish these upstream binary assets in a public APK, release archive, or resource pack solely on the basis of the code license.
3. Prefer requiring users to provide files from their own legitimately obtained game installation where that is technically and legally appropriate.
4. Keep a per-file record of creator, source, license/permission, modification status and required attribution before adding any asset to a distributable package.
5. Treat original assets created specifically for Gunmod as unverified too unless the repository, author or other reliable record supplies the relevant permission.

This is a repository-level preliminary audit, not a determination that every asset is unauthorized. A written grant from the relevant rights holder or an asset-specific license may change the result.
