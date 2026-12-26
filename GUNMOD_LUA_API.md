# Gunmod Lua Runtime

## Runtime and build

Gunmod embeds Lua 5.4.9 into the **server game library only**. The source archive is pinned by SHA-256 in `cmake/GunmodProjectInclude.cmake`; it is built as a position-independent static library for the active Android ABI. The Featureful client target does not link Lua or compile any Lua bridge source.

Lua scripts are read through the game VFS. The bootstrap path is:

- `scripts/gunmod/init.lua`
- `scripts/gunmod/<entity script path>`

A dynamic entity's CFG `script` property is relative to `scripts/gunmod/`. For example, `script "entities/crate.lua"` loads `scripts/gunmod/entities/crate.lua`.

The runtime is initialized from the existing server PhysicsAPI adapter after engine callbacks are available and before map entity parsing. Data-only CFG/JSON entities continue to work if a Lua script is missing or fails to load.

## Script sandbox

- Lua runs synchronously on the GoldSrc server thread.
- Entity userdata contains an edict index and serial number, never a retained raw C++ pointer.
- Only the base, table, string, math and UTF-8 libraries are opened. File, OS, package, debug and coroutine libraries are never opened; `require`, `pcall`, `xpcall`, `dofile`, `loadfile`, `load` and `collectgarbage` are removed from the base environment. The Lua-level protected-call functions are disabled so scripts cannot catch and loop around instruction-budget aborts.
- No LuaSocket or network API is linked or exposed.
- Lua memory is capped at 16 MiB; each VFS script source is limited to 1 MiB, paths to 255 bytes, and the runtime to 512 distinct script files.
- Each protected script callback has a 200,000-instruction budget.
- At most 512 behavior classnames, 512 hook/event names, 256 listeners per hook/event, 256 active timers and 256 Lua console commands are accepted.
- Callback errors are logged and isolated from the server DLL.
- There is no arbitrary filesystem access, native FFI, client-side runtime or hot reload.

## Entity behavior scripts

Register behavior by the dynamic classname:

```lua
entity.register_behavior("gm_lua_crate", {
    spawn = function(self)
        self:SetHealth(60)
    end,

    touch = function(self, other)
        if other and other:IsPlayer() then
            Player.PrintMessage(other, "You touched the crate.")
        end
    end,

    remove = function(self)
        print("crate removed")
    end
})
```

Supported behavior callback names:

| Callback | Arguments | Current dispatch |
|---|---|---|
| `spawn` | `self, nil, 0, 0` | Dynamic prop/entity, item, NPC and weapon |
| `think` | `self, nil, 0, 0` | Dynamic prop/entity every 0.05 seconds; dynamic NPC before native monster Think |
| `touch` | `self, other, 0, 0` | Dynamic prop/entity and generic NPC |
| `use` | `self, activator, value, useType` | Dynamic prop/entity and generic NPC |
| `remove` | `self, nil, 0, 0` | All dynamic adapters: prop/entity, item, NPC and weapon |
| `take_damage` | `self, attacker, damage, damageType` | Dynamic prop/entity and NPC; notification before native damage is applied |
| `killed` | `self, attacker, 0, gibMode` | Dynamic prop/entity and NPC |
| `pickup` | `self, player, 0, 0` | Dynamic item, after a successful pickup |
| `primary_attack` | `self, owner, 0, 0` | Dynamic configurable-weapon alias |
| `secondary_attack` | `self, owner, 0, 0` | Dynamic configurable-weapon alias |
| `reload` | `self, owner, 0, 0` | Dynamic configurable-weapon alias |

A registered weapon callback replaces that attack path. If no callback exists, the original Featureful configurable-weapon implementation runs. Dynamic weapon aliases still reuse a registered Featureful weapon ID and cannot create independent client HUD/prediction slots.

Generic NPC scripts currently receive spawn behavior and the shared entity/NPC API. They do not replace the specialized AI implementation of concrete Featureful NPC classes.

## API reference

### Vector

```lua
local a = Vector(1, 2, 3)
local b = Vector(4, 5, 6)
local sum = a + b
local direction = a:Normalize()
local dot = a:Dot(b)
local cross = a:Cross(b)
local length = a:Length()
```

Vector arithmetic supports addition, subtraction, scalar multiplication/division, unary minus and equality. `Normalize()` returns a normalized copy.

### Entity

Static functions:

- `Entity.Create(classname, origin?, angles?, owner?)`
- `Entity.GetByIndex(index)`
- `Entity.FindByClass(classname)`
- `Entity.FindAllByClass(classname)`
- `Entity.FindByTargetname(targetname)`, `Entity.FindAllByTargetname(targetname)`
- `Entity.FindInSphere(center, radius, classname?)` returns entities in the sphere, optionally filtered by classname.
- `Entity.RegisterBehavior(classname, behaviorTable)`, `Entity.RemoveBehavior(classname)`
- `Entity.RegisterDefinition(definitionTable)` registers a validated runtime classname. It returns `true` or `false, errorMessage`.

Entity userdata methods:

- `IsValid()`, `GetIndex()`, `GetClassname()`
- `GetModel()`, `SetModel(path)` (the model must already be precached)
- `GetOrigin()`, `SetOrigin(vector)`
- `GetAngles()`, `SetAngles(vector)`
- `GetMins()`, `GetMaxs()`, `SetSize(mins, maxs)`
- `GetVelocity()`, `SetVelocity(vector)`, `AddVelocity(vector)`
- `GetGravity()`, `SetGravity(value)`, `GetFriction()`, `SetFriction(value)`
- `GetRenderMode()`, `SetRenderMode(value)`, `GetRenderAmount()`, `SetRenderAmount(value)`
- `GetRenderColor()`, `SetRenderColor(vector)`, `GetRenderFx()`, `SetRenderFx(value)`
- `GetSequence()`, `SetSequence(value)`, `GetFrame()`, `SetFrame(value)`
- `GetSkin()`, `SetSkin(value)`, `GetBody()`, `SetBody(value)`, `GetEffects()`, `SetEffects(value)`
- `GetHealth()`, `SetHealth(value)`, `TakeHealth(amount, healer?, healType?)`, `TakeDamage(amount, damageType?, attacker?, inflictor?, options?)`, `GetMaxHealth()`, `SetMaxHealth(value)`
- `GetFlags()`, `SetFlags(value)`, `GetNextThink()`, `SetNextThink(gameTime)` (dynamic props/entities)
- `GetWaterLevel()`, `GetGroundEntity()`
- `TakeDamage` uses Featureful's `DamageInfo` path and returns a result table with damage/death flags.
- `EmitSound(sample, channel?, volume?, attenuation?)`
- `GetTargetname()`, `SetTargetname(name)`
- `GetOwner()`, `SetOwner(entityOrNil)`
- `GetMoveType()`, `SetMoveType(value)`
- `GetSolid()`, `SetSolid(value)`
- `IsPlayer()`, `IsNPC()`, `Remove()`

### Player

- `Player.GetByIndex(index)`, `Player.GetAll()`
- `Player.GetName(player)`
- `Player.GetHealth(player)`, `Player.SetHealth(player, amount)`, `Player.TakeHealth(player, amount)`, `Player.TakeArmor(player, amount)`
- `Player.GetFrags(player)`, `Player.GetDeaths(player)`, `Player.GetTeam(player)` (team name string)
- `Player.GetEyePosition(player)`, `Player.GetViewAngles(player)`, `Player.SetViewAngles(player, vector)`, `Player.GetAimVector(player)`
- `Player.IsAlive(player)`, `Player.GetButtons(player)`, `Player.GetButtonsPressed(player)`, `Player.GetButtonsReleased(player)`
- `Player.GetActiveWeapon(player)`
- `Player.GetAmmo(player, ammoName)`
- `Player.GetArmor(player)`, `Player.SetArmor(player, amount)`, `Player.GetMaxArmor(player)`, `Player.SetMaxArmor(player, amount, clamp?)`
- `Player.Give(player, classname)`
- `Player.GiveAmmo(player, amount, ammoName)`
- `Player.PrintMessage(player, text)`
- `Player.PlaySound(player, soundPath)`

Player values are also available through the shared Entity userdata methods.

### Item, Prop and NPC registration

- `Item.Register(definitionTable)` registers a dynamic item definition.
- `Prop.Register(definitionTable)` registers a dynamic prop definition.
- `NPC.Register(definitionTable)` registers a generic Featureful `CBaseMonster` definition.

Registration tables accept the corresponding CFG fields: `classname`, `type` (optional for typed modules), `base`, `model` (or `model_world`), `script`, `health`, `mins`, `maxs`, item-effect fields and weapon-base references. Unknown fields and incorrect field types are rejected. Bounds are supplied as `Vector` values.

### NPC

- `NPC.Register(definitionTable)`
- `NPC.GetEnemy(npc)`, `NPC.SetEnemy(npc, entityOrNil)`
- `NPC.GetTarget(npc)`, `NPC.SetTarget(npc, entityOrNil)`
- `NPC.GetMoveGoal(npc)`, `NPC.SetMoveGoal(npc, entityOrNil)`
- `NPC.GetState(npc)`, `NPC.SetState(npc, stateNumber)`
- `NPC.GetActivity(npc)`, `NPC.SetActivity(npc, activityNumber)`
- `NPC.SetSchedule(npc, scheduleName)` resolves a Featureful schedule by name and returns whether it exists.

State and activity values are the numeric Featureful/GoldSrc enum values. Not every monster supports every state or activity.

### Weapon

- `Weapon.Register(definitionTable)` registers a dynamic alias backed by an existing Featureful configurable weapon through `weapon_base`.
- `Weapon.GetId(classname)`
- `Weapon.GetClassname(id)`
- `Weapon.GetPlayer(weapon)`
- `Weapon.GetPrimaryAmmoName(weapon)`, `Weapon.GetSecondaryAmmoName(weapon)`
- `Weapon.GetMaxClip(weapon)`, `Weapon.GetWeight(weapon)`, `Weapon.GetSlot(weapon)`
- `Weapon.GetClip(weapon)`, `Weapon.SetClip(weapon, amount)`
- `Weapon.SendAnimation(weapon, animation, body?)`
- `Weapon.GetTimeWeaponIdle(weapon)`, `Weapon.SetTimeWeaponIdle(weapon, gameTime)`
- `Weapon.GetNextPrimaryAttack(weapon)`
- `Weapon.SetNextPrimaryAttack(weapon, gameTime)`
- `Weapon.GetNextSecondaryAttack(weapon)`, `Weapon.SetNextSecondaryAttack(weapon, gameTime)`
- `Weapon.FireBullets(shooter, count, source, direction, spread, distance, damage)`

Lua behavior is attached to a CFG/JSON dynamic weapon alias. Independent weapon implementations and new client weapon IDs are not implemented; `Weapon.Register` creates only a validated alias to an existing parameter-driven Featureful weapon. The packaged `weapon_gm_lua_pulse` example uses `weapon_9mmAR` as its base and implements its primary attack in Lua.

### Damage and UseType

- `Damage.Generic`, `Damage.Bullet`, `Damage.Slash`, `Damage.Blast`, `Damage.Burn`, `Damage.Shock`, healing/armor flags and `Damage.GibNormal` / `GibNever` / `GibAlways` expose Featureful's numeric constants.
- The optional `Entity.TakeDamage` options table accepts boolean flags `nonLethal`, `timedNonLethal`, `ignoreArmor`, `timedIgnoreArmor`, `noPlayerPush`, `noPunch`, `noBlood`, `ignoreTransform`, `ignorePowerShield`, `enforceLightDamage`, `gibCorpse`, `mustSkip`, plus numeric `healthFloor` and `gibPolicy` values.
- `UseType.Off`, `UseType.On`, `UseType.Set`, `UseType.Toggle` expose the engine use modes passed to NPC/entity callbacks.
- `MoveType.None`, `MoveType.Walk`, `MoveType.Step`, `MoveType.Fly`, `MoveType.Toss`, `MoveType.Push`, `MoveType.NoClip`, `MoveType.Bounce`, `MoveType.Follow`, `MoveType.PushStep` and `MoveType.Compound` expose GoldSrc movement modes.
- `Solid.Not`, `Solid.Trigger`, `Solid.BBox`, `Solid.SlideBox`, `Solid.BSP` and `Solid.Custom` expose GoldSrc solidity modes.

### Trace

- `Trace.Line(start, end, ignoreEntity?)`
- `Trace.Hull(start, end, hullNumber, ignoreEntity?)`

Results contain `Hit`, `Fraction`, `StartSolid`, `AllSolid`, `EndPos`, `Normal` and `Entity`.

### Hook and Event

```lua
Hook.Add("OnPlayerSpawn", "my_spawn_hook", function(player)
    print("spawned: " .. Player.GetName(player))
end)

Hook.Remove("OnPlayerSpawn", "my_spawn_hook")

Event.AddListener("my_custom_event", "listener", function(data)
    print(data.message)
end)

Event.Emit("my_custom_event", { message = "hello" })
```

For dynamic entity behavior callbacks, returning `false` allows the native base implementation to run for overridable operations such as weapon attacks, Touch and Use; returning `true` or `nil` means the Lua callback handled the operation. Return values from lifecycle notifications such as `spawn`, `killed` and `remove` are ignored.

For hooks emitted by C++, callbacks receive `self, other, value` (unused arguments are `nil`/zero). `Hook.Run(name, ...)` invokes Lua callbacks with the supplied arguments and returns the first non-`nil` result; C++-emitted event hooks are notifications and currently ignore callback return values.

C++-emitted hooks currently include:

- `OnMapPrecache`, `OnMapStart`, `OnMapEnd`
- `OnEntitySpawn`, `OnEntityThink`, `OnEntityTouch`, `OnEntityUse`, `OnEntityTakeDamage`, `OnEntityRemoved`, `OnEntityKilled`
- `OnPlayerSpawn`, `OnPlayerDeath`
- `OnPlayerPickup` for dynamic items, `OnItemPickup`, `OnWeaponPickup`, `OnAmmoPickup`
- `OnWeaponFire` for dynamic weapon aliases; `value` is `0` for primary and `1` for secondary attack dispatch.

Some player and pickup events are emitted through Gunmod's existing Co-op/server extension callbacks; this is not yet a universal hook into every native Featureful entity. `OnEntityTakeDamage` currently covers dynamic props/entities and dynamic NPCs, not every native Featureful entity. There is not yet a universal `OnPlayerJoin` or `OnPlayerLeave` hook; `OnEntityKilled` currently covers dynamic props/entities and dynamic NPCs.

### Timer

- `Timer.Simple(delay, callback)`
- `Timer.Create(name, interval, repetitions, callback)`
- `Timer.Remove(name)`

Callbacks receive their timer name. A repetition count of `0` repeats indefinitely; `Timer.Simple` is one-shot. Timers are cleared on every map precache, including reloading the same map.

### Command, Config, Resource and Game

- `Command.Register(name, function(args, rawArgs) ... end)` registers a server console command; `Command.Remove(name)` unregisters its Lua callback. Lua command names must start with `gm_` or `gunmod_` to avoid replacing built-in engine commands.
- `Config.Get(cvarName)`, `Config.GetNumber(cvarName)`, `Config.Set(cvarName, value)` access existing engine CVars.
- `Script.Load(relativePath)` loads another Lua file through the VFS under `scripts/gunmod/`; paths cannot escape that directory and each script loads only once.
- `Resource.PrecacheModel(path)`, `Resource.PrecacheSound(path)` use the engine precache system. Call them during `OnMapPrecache` or script initialization before map entities are spawned.
- `Game.GetMapName()`, `Game.GetTime()`, `Game.GetMaxPlayers()`, `Game.IsDedicated()`.

## Physics

`Physics.IsAvailable()` currently returns `false`. The Lua Physics API is intentionally not implemented until Gunmod's existing pseudo-physics system is upgraded. No force, mass, constraint or rigid-body behavior is simulated by this Lua layer.

## Example

The packaged example `gm_lua_crate` is declared in `cfg/gunmod/entities.cfg` and uses `scripts/gunmod/entities/gm_lua_crate.lua`. Spawn it with the normal Xash3D entity tools:

```
ent_create gm_lua_crate
```

The bootstrap also registers `gunmod_lua_status` to report the runtime, current map and connected player count, and registers `weapon_gm_lua_pulse`. The sample weapon can be obtained with `give weapon_gm_lua_pulse`.
