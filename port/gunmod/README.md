# Gunmod gravity gun and prop port

The server-side first gameplay slice consists of:
- `prop.cpp` / `prop.h`: physics prop, impact damage, breakable behavior and the opt-in gravity-gun target hook.
- `gravgun.cpp`: gravity-gun weapon behavior adapted to Featureful's modern weapon registry.

The integration patch extends Featureful's `CBaseEntity` with a default no-op `TouchGravGun` virtual hook and transient `m_fireState`. Only entities that override the hook (currently `CProp`) can be grabbed. This keeps the interaction opt-in and avoids unsafe casts or replacing the Featureful base entity class.

The gravity gun:
- derives directly from Featureful's `CBasePlayerWeapon`;
- supplies `WeaponId()` and `GetDefaultParameters()`;
- uses `LINK_WEAPON_TO_CLASS` for the modern weapon registry;
- uses the modern `ItemInfo`, `bool` deployment and holster interfaces;
- uses the newly allocated weapon ID `WEAPON_GRAVGUN = 31`.

The Android build script enables `GUNMOD_PORT_ENABLE_GRAVGUN`, compiling both source files into the server game library. This source slice still requires an Android compiler run and in-game testing; it is not yet a verified working APK.
