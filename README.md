# Gunmod launcher resource branch

This branch keeps launcher game-resource metadata and project-maintained integration files separate from APK/Native artifacts.

## Links
- Branch: https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/tree/launcher-resources
- Archive: https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/archive/refs/heads/launcher-resources.zip
- Inventory: manifest/resource-manifest.json

## Runtime layout
```
<game-data-root>/
  valve/       # user's own legitimate Half-Life installation
  gunmod/
    models/
    sound/
    sprites/
    cfg/gunmod/
```

The pinned Gunmod upstream snapshot contains 103 binary assets (9.43 MiB). The full path/size/blob inventory and current required-file list are in the manifest.

**Upstream binary assets are not copied into this public branch.** The repository's asset audit found no per-file redistribution grants, and some files may derive from Valve content. GPL coverage of source code does not establish permission to republish these binaries. Obtain them from the original distribution or a legitimately acquired installation. Valve base-game files are also not mirrored.

Project-maintained text configuration and HUD metadata are included in the manifest. The Build Block sprite is generated deterministically by the project script. The gravcannon texture companion is extracted from an upstream model during build.

No APK, Native SO or game binary resource pack is stored in this branch.
