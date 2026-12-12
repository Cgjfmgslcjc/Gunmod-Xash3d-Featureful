# Xash3D FWGS 0.21 / Featureful engine-interface audit

## Scope

This audit compares the pinned Xash3D FWGS 0.21 engine header with the pinned Featureful SDK header:

- Xash3D FWGS: `d6b54aaf6c1d8518e08404a842f3f6ee02cef3cc`
- Featureful: `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`
- Header: `engine/eiface.h`

This is a source-level interface audit. It does not replace linking the game libraries against the runtime or on-device testing. The runtime commit reported by the user's device is `d6b54aaf6c1d8518e08404a842f3f6ee02cef3cc`.

## Confirmed matches

A direct comparison between Xash3D `d6b54aaf` and the previously pinned `3372becf` found byte-for-byte identical `engine/eiface.h` and `engine/cdll_int.h` headers. The commit change aligns the repository's engine source pin with the tested runtime, but does not by itself explain the client-only crash.

- Both headers expose retail `INTERFACE_VERSION 140` (and demo interface version `001`).
- Both define `enginefuncs_t` with 161 function-pointer slots.
- The 161 slots appear in the same order.
- The only slot-name discrepancy is Featureful's legacy `CheckParm` versus Xash3D's `pfnCheckParm`; this is a member-name difference, not a slot-order difference.

The source verification script now checks these properties automatically.

## Declaration differences requiring attention

After ignoring whitespace-only differences, 15 declarations differ:

| Slot | Featureful declaration | Xash3D 0.21 declaration | Assessment |
|---:|---|---|---|
| 30 | `pfnEmitAmbientSound(..., const float *pos, ...)` | `pfnEmitAmbientSound(..., float *pos, ...)` | Pointer constness; same pointer representation |
| 41 | `pfnClientCommand(..., const char *szFmt, ...)` | `pfnClientCommand(..., char *szFmt, ...)` | Pointer constness |
| 61 | `pfnAlertMessage(..., const char *szFmt, ...)` | `pfnAlertMessage(..., char *szFmt, ...)` | Pointer constness |
| 62 | `pfnEngineFprintf(..., const char *szFmt, ...)` | `pfnEngineFprintf(..., char *szFmt, ...)` | Pointer constness |
| 63 | `pfnPvAllocEntPrivateData(..., int cb)` | `pfnPvAllocEntPrivateData(..., long cb)` | Integer-width declaration differs on LP64; inspect actual call sites and target ABI before changing |
| 87 | `pfnCRC32_ProcessBuffer(..., void *p, ...)` | `pfnCRC32_ProcessBuffer(..., const void *p, ...)` | Pointer constness |
| 98 | `pfnCompareFileTime(char *filename1, char *filename2, ...)` | `pfnCompareFileTime(const char *filename1, const char *filename2, ...)` | Pointer constness |
| 107 | `pfnInfoKeyValue` returns `char *`, takes `char *infobuffer` | Returns `const char *`, takes `const char *infobuffer` | Pointer constness / return qualification |
| 108 | `pfnSetKeyValue(..., const char *key, const char *value)` | `pfnSetKeyValue(..., char *key, char *value)` | Pointer constness |
| 109 | `pfnSetClientKeyValue(..., const char *key, const char *value)` | `pfnSetClientKeyValue(..., char *key, char *value)` | Pointer constness |
| 110 | `pfnIsMapValid(const char *filename)` | `pfnIsMapValid(char *filename)` | Pointer constness |
| 123 | `pfnPlaybackEvent(..., const float *origin, const float *angles, ...)` | `pfnPlaybackEvent(..., float *origin, float *angles, ...)` | Pointer constness |
| 129 | `pfnDeltaAddEncoder(const char *name, ...)` | `pfnDeltaAddEncoder(char *name, ...)` | Pointer constness |
| 138 | `pfnForceUnmodified(..., const float *mins, const float *maxs, ...)` | `pfnForceUnmodified(..., float *mins, float *maxs, ...)` | Pointer constness |
| 157 | `CheckParm` | `pfnCheckParm` | Member-name difference only |

Most differences are top-level const qualification on pointer parameters or return values. These do not change the pointer-slot layout, but they do mean the declarations are not textually identical.

The `int` versus `long` parameter on `pfnPvAllocEntPrivateData` is the one width-sensitive declaration. On Android ARM64, `long` is 64-bit while `int` is 32-bit. The value is a byte count and should be small, but this must be checked against the actual engine implementation/call convention before treating the interface as fully type-identical. Do not silently rewrite the upstream SDK header as part of the Gunmod port.

## Build relationship

The Featureful Android project builds the Featureful client/server game libraries and its mod-extension launcher. It does not compile the Xash3D engine APK. The separately pinned Xash3D 0.21 engine is the runtime target. The output libraries must therefore be loaded by an installed, compatible Xash3D FWGS 0.21 Android runtime.

## Remaining validation

1. Run the Android ARM64 build and resolve compiler/linker errors.
2. Inspect unresolved symbols and exported game-DLL entry points.
3. Test loading the libraries in the pinned Xash3D 0.21 runtime.
4. Exercise entity creation, save/restore, weapon registration, client messages and prediction paths.
5. Revisit the width-sensitive callback if runtime evidence or compiler diagnostics indicate a mismatch.
