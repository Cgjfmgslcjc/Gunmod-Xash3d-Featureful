# Third-party licenses and notices

This directory records the upstream licensing information for components used by Gunmod Xash3D Featureful. Original project-authored code is licensed under the repository-root GPL-3.0 license. This index documents third-party boundaries; it does not relicense upstream components or assets.

## Components

| Component | Upstream | Notice / handling |
|---|---|---|
| Gunmod | https://github.com/nillerusr/gunmod | The upstream repository includes `gnu.txt` (GNU GPL v3). The copied text is in [Gunmod-GPL-3.0.txt](Gunmod-GPL-3.0.txt). Apply GPL only to files that are actually covered by the upstream license notices; do not assume binary assets are covered. |
| Valve Half-Life 1 SDK | https://github.com/ValveSoftware/halflife | The Valve SDK license is preserved in [Valve-HLSDK-LICENSE.txt](Valve-HLSDK-LICENSE.txt). Its terms include free-of-charge distribution conditions for the SDK and modifications. |
| Half-Life Featureful SDK | https://github.com/FreeSlave/halflife-featureful | See [Featureful-SDK-NOTICE.md](Featureful-SDK-NOTICE.md). The upstream root LICENSE is the Valve Half-Life 1 SDK license; Featureful-specific files may have additional or different file-level notices. |
| Xash3D FWGS | https://github.com/FWGS/xash3d-fwgs | See [Xash3D-FWGS-NOTICE.md](Xash3D-FWGS-NOTICE.md). Preserve individual source-file and dependency notices; the inspected upstream root has no single root LICENSE file. |

## Important scope limits

- The presence of a license text in an upstream repository does not automatically license every file in that repository.
- Binary assets (models, textures, sprites, sounds, maps, icons and similar content) require their own provenance and permission review. See [RESOURCE_ASSET_AUDIT.md](RESOURCE_ASSET_AUDIT.md).
- Keep upstream copyright/license headers intact when copying or modifying source files.
- When distributing covered GPL object code, provide the corresponding source and satisfy the applicable GPL version's conditions.
- When distributing Valve HLSDK-derived material, include the Valve SDK license and comply with its free-distribution conditions.
- Do not add a project-wide `LICENSE` that purports to replace or override these component-specific terms without first completing a file-level license review.

This index is informational and does not grant rights that the upstream authors or other rights holders have not granted.
