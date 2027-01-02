# Gunmod Volumetric Light Prototype

This prototype adds an env_volumetric_light server entity. It approximates a light shaft with three nested, soft additive beam layers using Featureful's existing CBeam network path and the stock Half-Life laserbeam sprite.

It does not implement true volumetric scattering, depth-aware occlusion, dynamic shadowing, or illumination of BSP surfaces. It is a compatibility-first visual approximation that requires no Xash3D engine-source changes and no custom client-library code.

## Map setup

Place an env_volumetric_light entity. Its origin and angles define the start point and direction; this is the simplest setup. Alternatively, provide both LightningStart and LightningEnd to reference two info_target entities.

| Key | Example | Meaning |
|---|---|---|
| LightningStart | vl_source | Source point targetname |
| LightningEnd | vl_end | End point targetname |
| width | 48 | Base shaft width in world units |
| brightness | 100 | Overall brightness, 0–255 |
| layers | 3 | Number of soft beam layers, 1–3 |
| color | 255 238 210 | RGB tint |
| length | 512 | Shaft length when using origin/angles |

The entity starts enabled. For a quick in-game prototype, try ent_create env_volumetric_light from the console; it uses the entity's spawn origin and view angles when the engine supplies them. The Use input supports On, Off and Toggle. Its Use input supports On, Off and Toggle. Trigger it with a normal trigger_relay or other map entity.

## Runtime asset

The prototype reuses sprites/laserbeam.spr from the Half-Life base game, so it adds no custom runtime asset. The nested beam widths and brightness levels approximate a soft light shaft.

## Limitations

- Beam shafts are visible through geometry according to the underlying beam renderer; they are not physically clipped by world depth.
- The beam does not illuminate nearby surfaces. It only adds visible light scattering in the air.
- The current test is a static shaft between two map target points.
- Actual visual quality and compatibility must be checked in Xash3D FWGS 0.21 on Android.
