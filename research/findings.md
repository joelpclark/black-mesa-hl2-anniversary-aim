# HL2 Anniversary vs Black Mesa: camera and aim assist (reverse-engineered)

Source: Ghidra 12.2 decompilation of `client.dll` / `server.dll` from both games as installed on 2026-12-20.
Addresses refer to those builds. Values in parentheses are stock defaults.

## HL2 "Enhanced" aim assist (Steam Input, `sc_autoaim_mode 2`)

Two independent effects, both client-side. Both need the server to have picked an auto-aim target
(classic HL2 target selection, radius scaled by `sc_autoaim_scale`).

### 1. Slowdown ("friction") — `hl2_client.dll` 0x10169c10

Applied to each camera axis every frame, multiplied into the look delta.

```
in      = |Camera action delta| × sc_mouse_sensitivity (0.25)
T       = sc_autoaimdampenrange (35) × sc_autoaim_scale (1.0) × sc_sensitivity_scale (1.0)
if not on target, or in ≥ T:  factor = 1            (no slowdown above T)
else:
  distT  = clamp(dist² / 3000², 0, 1)                (0 if no target entity)
  exp    = sc_autoaim_scale (1.0)
         + sc_autoaimdampen_speed_factor (0.35) × in / T
         + sc_autoaimdampen_distance_factor (0.25) × distT
  factor = min(1, sc_autoaimdampen (0.5) ^ exp)
```

Stock results: 0.50 at rest on a near target, about 0.39 near the speed threshold, about 0.42 at
3000+ units, about 0.33 for both. Faster swipes over a target get braked harder, until the
input passes T, when the slowdown switches off completely. The threshold is per frame, so it
depends somewhat on frame rate.

### 2. Magnetism (yaw-only, needs you to be moving) — `hl2_client.dll` 0x10166800

Only in mode 2, only if `sc_autoaim_magnetism` > 0 and a target exists.

```
speedF  = clamp((playerSpeed − 20) / (100 − 20), 0, 1)            units/s
strafeF = remap(|dot(viewFwd, moveDir)|, 0.707→1, 0.975→0)²       full when moving ≥45° off view
alignF  = clamp((dot(viewFwd, dirToTarget) − 0.8) / 0.2, 0, 1)    ≈ within 37° of target
step    = frametime × 300 × alignF × sc_autoaim_scale × speedF × strafeF × sc_autoaim_magnetism (0.03)
yaw     = ApproachAngle(targetYaw, yaw, step)                      pitch untouched
```

Peak pull is 300 × 0.03 = 9°/s for one run of this code, and only while strafing. HL2 runs it once per frame and once per tick, see
"The frame rate" at the end. The aim point follows the target's movement.
Standing still means no pull at all.

## HL2 Basic (mode 1) vs Enhanced (mode 2)

| Feature | Basic | Enhanced | Where |
|---|---|---|---|
| Server picks an auto-aim target | yes | yes | `hl2_server` 0x102e8460 (mode 0 clears it) |
| Shot bending toward target (clamped ±25° pitch, ±12° yaw) | 90% of deflection, plus recoil punch | Same 90% on foot; 100% **only in a vehicle** | `hl2_server` 0x101fff10 (`GetAutoaimVector`). Inherited Source SDK 2013 code: `if (IsInAVehicle() && mode == AUTOAIM_ON_CONSOLE) 100% else 90%`. The vehicle check is inferred from the SDK code and from slot usage in Black Mesa. |
| Look slowdown over target | **yes** | yes | `hl2_client` 0x10169c10 checks `mode > 0` |
| Magnetism (yaw-only strafe pull) | no | **yes** | `hl2_client` 0x10166800 checks `mode == 2` |
| Extra aim targets (`FL_AIMTARGET` added to ~8 entity types) | no | yes | 8 spawn functions, `if mode==2 AddFlag(0x10000)` |
| Larger auto-aim radius: default 24→48 (0x10109f20), headcrabs and scanners 12→24 (0x1037a470) | no | yes | 0x10109f20, 0x1037a470 |
| Buggy gun / a guided weapon aim along the auto-aim vector | no | yes | 0x104078e0, 0x103fb220 |

The mode setting is chosen by input type: `sc_` (Steam Input), `joy_` (plain gamepad), `m_` (mouse); see 0x1024aca0.

## HL2 camera (Steam Input)

Default layout: right stick → **Camera** action (`absolute_mouse`) in Joystick Mouse mode,
Steam sensitivity 606, Wide curve. In game (`hl2_client.dll` 0x1016a050, 0x10169b60):

```
yawDeg = steamDelta × sc_mouse_sensitivity (0.25) × slowdown × sc_yaw_sensitivity_new2 (0.10)
         × sc_sensitivity_scale (1.0) × (zoom/FOV scale)
```

That works out to 0.025° per Steam mouse unit, linear in the game. The curve comes entirely from Steam (Wide).
There is no time-based acceleration anywhere in this path.

## Black Mesa aim assist

### Target selection (server) — `bm_server.dll` 0x10363760
Candidates within the max distance whose direction is inside the difficulty's cone
(`sk_autoaim_consideration_cone1/2/3`: dot ≥ 0.75 / 0.85 / 0.96), scored, line-of-sight traced.
`sk_autoaim_scale1/2/3` are read by the difficulty-select helper at 0x103634d0.

### Magnetism (client) — `bm_client.dll` 0x10264460
```
mag   = sk_autoaim_magnetism<skill>    (Easy 5.0 / Medium 3.75 / Hard 2.81)
view  = QuaternionSlerp(view, anglesToTarget, frametime × mag)    yaw AND pitch
```
Each frame it moves a fixed fraction of the remaining angle toward the target: an exponential
"snap" with a time constant of about 1/mag seconds (Medium: about 0.27 s). It runs whether or not
you're moving or touching the stick.

### Shot redirection — `bm_server.dll` 0x1022d2e0 (`CBasePlayer` vtable slot 0x6D4, shared by `CBlackMesaPlayer`)
The same classic Source `GetAutoaimVector` as HL2's 0x101fff10, with the same constants: deflection clamped to
±25° pitch / ±12° yaw, applied at **90%** plus recoil punch, or **100%** only when the player is in a vehicle
(slot 0x500, very likely `IsInAVehicle`: the target-selection code calls it and then a get-vehicle function) and the
game-rules auto-aim mode == 2. This is inherited Source SDK 2013 code, not something from the HL2 Anniversary Update. Black Mesa's single-player rules hand the mode question to
its auto-aim system object, which very likely returns `sk_autoaim_mode` (the reader at 0x103634b0).
One difference: HL2 multiplies the auto-aim scale by `sc/joy/m_autoaim_scale`; Black Mesa's version skips that step
(its range comes from `sk_autoaim_scale<skill>` elsewhere).

**Correction (2026-12-21): Black Mesa's guns don't use it.** The function exists, but the Glock, MP5 and .357 attack code
(0x10490320) fires along player slot 0x240 (0x104802b0) = eye angles + punch (+0x934) + recoil (+0x14bc). Neither that
nor the bullet simulation (20 functions from 0x1034ee40 / 0x10350310) touches the auto-aim system or target. The only
player weapons found calling it are the tau cannon with scale 0 (returns the plain view direction) and the tripmine.
Hornets pick targets separately (0x10371660). The shotgun's own attack function (0x1048ce70) contains no call to it.
HL2's guns do use it, with scale 1: `CBaseCombatWeapon`, `CHLMachineGun`, `CWeaponAR2`, `CWeapon357`, `CWeaponShotgun`.
So a near miss in HL2 is bent 90% of the way to the target's body and in Black Mesa it isn't. From code, not measured.
v0.4 adds it (see the end of this file).

### No slowdown
Black Mesa has no equivalent of HL2's slowdown. No setting or code path scales look input on target.

## Black Mesa camera

### Joystick Camera action (default) — `bm_client.dll` 0x1016a1d0
```
(x, y)  = stick, clamped to the unit circle
yawRate   = x × cl_yawspeed (210)   × in_joy_look_yaw_sensitivity (0.80)   °/s
pitchRate = y × cl_pitchspeed (225) × in_joy_look_pitch_sensitivity (0.80) °/s
iron sights: × sensitivity_IronSightMultiplier × 0.78
```
**Purely linear.** The two curve hooks on CInput (vtable slots 0xB0/0xB4) return their input
unchanged. There's no curve or acceleration. Full stick is 168°/s at default and 94.5°/s at 0.45.
Small deflections are proportionally fast, which explains why it feels twitchy.

### Camera action (`absolute_mouse`) — `bm_client.dll` 0x10169fa0 (traced)
Handle set up in 0x1016aa00 (`GetAnalogActionHandle("Camera")` → 0x10556f94), and read only here.
Black Mesa treats it as **gyro** input (its debug text says "Gyro input"):
```
yawDeg   = steamDelta × in_gyro_look_yaw_sensitivity (0.85)   × gpGlobals+0x1c
pitchDeg = steamDelta × in_gyro_look_pitch_sensitivity (0.85) × gpGlobals+0x1c
```
`gpGlobals+0x1c` is `interval_per_tick`. **Verified live** (2026-12-21) by reading the running game's memory
(client.dll RVA 0x553a00 → gpGlobals): +0x00 realtime, +0x04 framecount, +0x08 absoluteframetime, +0x0c curtime,
+0x10 frametime, +0x14 maxClients=1, +0x18 tickcount, **+0x1c = 0.015625** (Black Mesa runs 64 tick; check:
tickcount 10599 × 0.015625 = 165.609 = curtime exactly).
It's linear, and it doesn't use `sensitivity`, `m_yaw` or iron-sight scaling. Pitch is clamped by `cl_pitchup/down`.
Result: 0.85 × 0.015625 = **0.01328° per Steam unit**, 53% of HL2's 0.025.

HL2 side, verified in code: yaw = delta × `sc_mouse_sensitivity` 0.25 × `sc_yaw_sensitivity_new2` 0.10 ×
`sc_sensitivity_scale` 1.0 × slowdown × gHUD FOV-sensitivity adjust (gHUD+0xc), passed through CInput slot 0xd4
(identity, verified). The FOV adjust is 1.0 when not zoomed per Valve's public SDK code (not checked live).
Per-input match value: 0.025 / 0.015625 = **1.6**, but see the measurement below: Black Mesa applies input extra times.

### Measured turn rates (2026-12-21, read live from engine `cl.viewangles`, full stick right, same Steam layout: Camera / Joystick Mouse / Wide / 606)

View angles: HL2 `bin\engine.dll`+0x491bac, Black Mesa `bin\engine.dll`+0x4b89f0 (found via `IVEngineClient::GetViewAngles`).
Frame rate from client gpGlobals framecount. Rates are regression slopes over 2–5 s whole-spin stretches.

| Run | fps | turn rate | ÷ (1 + 64/fps) |
|---|---|---|---|
| HL2 (stock) | — | **247°/s** (245–248, 7 spins) | — |
| BM, look 1.6, `+fps_max 60` | 59.3 | ~495°/s (476–509; 2 slower partial spins excluded) | ~240 |
| BM, look 1.6, uncapped | 125–148 | 357–382°/s, 370 avg at 135 fps | **249–251** per spin |
| BM, look 1.6, uncapped (earlier, fps not recorded) | ≈122 implied | 381°/s | — |

Model: **BM rate = 250°/s × (1 + 64/fps)** at look 1.6. Within the uncapped run, lower-fps spins were faster, as the model
predicts. The "once per frame" part (250) equals HL2's 247, which confirms the code-derived 1.6. The extra 64/fps is the
same Steam delta applied again on each 64 Hz tick: `FUN_10169fa0`'s only caller is `FUN_1016ab60`, a CInput vtable function
(data ref 0x1045138c), i.e. the controller-move routine that Source calls both per frame (ExtraMouseSample) and per tick
(CreateMove). HL2's version accounts for time and doesn't double up. The per-tick + per-frame call sites weren't traced directly.

Consequence: no fixed look value matches HL2 at varying frame rates. With a frame cap N: look = 1.6 / (1 + 64/N)
(60 fps → 0.77, 120 → 1.04, 144 → 1.11). The proper fix is a plugin that applies each Steam delta once.

(The mouse path, 0x10169b60, is standard `delta × sensitivity` and is *not* used for the Camera action.)

## Implications for the mod

* **Camera:** bind Black Mesa's right stick to **Camera** (Joystick Mouse, Wide curve, sensitivity 606,
  exactly HL2's layout), then set
  `in_gyro_look_yaw_sensitivity` and `in_gyro_look_pitch_sensitivity` to 0.025 / 0.015625 = **1.6**.
  That makes degrees per Steam unit identical to HL2. (Alternative: leave the game settings alone and use
  Steam sensitivity ≈ 606 × 1.88 ≈ 1140.) These settings also scale gyro aiming, if gyro is used.
  Remaining differences: field of view, and Black Mesa ignores iron-sight scaling on this path.
* **Aim assist:** config can't make Black Mesa's magnetism behave like HL2's. Black Mesa's is an always-on
  yaw+pitch slerp, while HL2's is a yaw-only, strafe-only pull (14 to 19°/s, see "The frame rate") plus slowdown. Closest config approximation:
  lower `sk_autoaim_magnetism2` a lot (for a gentle pull) and narrow the cone. A true match needs code changes.

## Call paths into the controller camera code (traced 2026-12-21, disassembly of installed builds)

Both games use the same CInput structure. Each frame `ExtraMouseSample(frametime)` runs, and each tick
`CreateMove(seq, input_sample_frametime)` runs. Both call one helper with their time value, which runs the Steam
controller code with that value unchanged.

| | Black Mesa `bms\bin\client.dll` | HL2 `hl2_complete\bin\client.dll` |
|---|---|---|
| CInput vtable | 0x104512c4 | 0x1039f674 |
| CreateMove (slot 0xc) | 0x10166740, passes `[ebp+0xc]` | 0x10166610, passes `[ebp+0xc]` at 0x1016672a |
| ExtraMouseSample (slot 0x10) | 0x10166d50, passes `[ebp+0x8]` | 0x10167040, passes `[ebp+0x8]` at 0x10167117 |
| Helper (frametime, cmd) | 0x10166640 | 0x10166520 |
| Steam controller routine | slot 0xc8, 0x1016ab60 | slot 0xdc, 0x1016a390 |
| Camera (mouse-style) function | 0x10169fa0, called at 0x1016affd | 0x10169ea0, called at 0x1016ac26 |
| Joystick Camera function | 0x1016a1d0, called at 0x1016afe7 | inside 0x1016a390 (`joy_*` cvars) |
| How Steam input is read | through the engine's input system (`inputsystem.dll`, iface at 0x10705c20, slot 0xb4) | directly, `SteamInput()->GetAnalogActionData` (ISteamInput slot 0x54) |

So both games run their camera code on both paths. The per-call scale is the same: HL2 `delta × 0.25 × 0.10 = 0.025°`,
Black Mesa at 1.6 `delta × 1.6 × 0.015625 = 0.025°`. The measured difference (HL2 ≈ 250°/s against Black Mesa
250 × (1 + 64/fps)) means the Steam movement value reaches the camera a different number of times per frame.
Leading explanation, **not yet proven**: Black Mesa's input system holds one value for the whole frame, while
HL2's direct Steam read returns the movement only once. HL2 runs at two frame caps will test this.

Other HL2 addresses (client RVAs): gpGlobals pointer 0x478228 (the code reads `gpGlobals->frametime` at +0x10),
gHUD 0x4cdcf8 with the FOV sensitivity factor at +0xc, camera cvar pointer globals 0x4d257c `sc_mouse_sensitivity`,
0x4d218c yaw, 0x4d221c pitch, 0x4d2414 `sc_sensitivity_scale`. HL2 ConVar values are not obfuscated.
In this build HL2's slowdown is at 0x10169f50. It only triggers when the server sets the player's on-target flag
(player+0x149e) and the input is below the dampen range.

`fps_max`: Black Mesa registers it with `FCVAR_NOT_CONNECTED` (0x400000), so it's locked while in a game.
HL2 registers it with no flags, so it can be changed from the console in game.

### Black Mesa's input system keeps one stored copy per poll (traced 2026-12-21, `bin\inputsystem.dll`)

The object behind `InputSystemVersion001` is the static at 0x10024988 (factory 0x10003830), vtable 0x10018654.
* **Slot 0xb4** (what the client's camera code calls, 0x10004a20) makes **no Steam call**. It copies 13 bytes
  (mode, x, y, active) out of a table inside the object: `this + 0x49e0 + controller × 0xe0 + action × 0xd`.
* **0x10005a20** is the only code that fills that table. It calls `SteamInput005->RunFrame(true)` (slot 0xc), then
  `GetConnectedControllers` (0x18), then `GetAnalogActionData` (0x54) for every action, and stores each result.
* Its only caller is **slot 0x30, `PollInputState`** (0x100021a0), which also increments a poll counter at
  `this + 0x2938`.

So within one poll, every camera call in Black Mesa reads the same stored movement value. That's proven in code.
How often `PollInputState` runs is checked live with `tools/pollrate.py` (pending). The measured
250 × (1 + 64/fps) predicts one poll per frame.

HL2's client calls `SteamInput()->GetAnalogActionData` itself on every camera call, with no stored copy, and HL2
measures 248.0°/s at 60 fps and 247.8°/s at 30 fps (`measurements/spin_hl2_60fps.csv`, `spin_hl2_30fps.csv`).
So Steam's repeated reads in one frame add up to one frame's movement. Whether Steam returns the movement only
on the first read, or the reads fall on either side of a Steam update, isn't determined, and doesn't affect the fix.

### HL2 target, measured (2026-12-21, same Steam layout, live settings snapshot: FOV factor 1.0, yaw = pitch = 0.10)

| Stick | 60 fps | 30 fps |
|---|---|---|
| < ~33% | 0 | 0 |
| 50% | 46°/s | – |
| 60% | 69°/s | 68°/s |
| 75% | 129°/s | 132°/s |
| 85% | 180°/s | 181°/s |
| 100% (whole-stretch slope) | 248.0°/s | 247.8°/s |

Up/down matches left/right at the same stick position (measured at 60–70% stick). The 60 fps file includes a mouse
movement at 50.7–51.4 s, which is excluded from analysis.

### Plugin v0.1 verified against HL2 (2026-12-21)

Setup: Black Mesa right stick Camera / Joystick Mouse / 606 / Invert Y (identical to HL2's group in the Steam layout),
`in_gyro_look_*_sensitivity 1.6`, plugin loaded from `bms/addons` without `-insecure` (console: "Camera fix active
... (client+0x169FA0)"). `tools/pollrate.py`: 562 input polls in 562 frames, **1.000 polls per frame**.

Turn speed (°/s) at the exact stick position, from a local linear fit of 6-sample windows with steady stick:

| Stick | HL2 60 fps | HL2 30 fps | BM + plugin, 147 fps | BM + plugin, 58 fps |
|---|---|---|---|---|
| 45% | 34 | – | 30 | 30 |
| 55% | 56 | 55 | 58 | 57 |
| 65% | 84 | 87 | 86 | 87 |
| 75% | 128 | 126 | 126 | 125 |
| 80% | 146 | 149 | 150 | 150 |
| 85% | 177 | 172 | 168 | 169 |
| 100% (whole-stretch slope) | 248.0 | 247.8 | 248.2 | 248.1 |

The dead zone (no movement below about a third of the stick) and up/down also match (BM full stick 251°/s,
65–70% stick 89–100°/s). Without the plugin the same layout gave about 495°/s at 60 fps and 370°/s at 135 fps.
Recordings: `measurements/spin_bm_plugin_uncapped.csv`, `spin_bm_plugin_60fps.csv`. Single 15–22° jumps during
spins are hitch frames (one long frame's movement applied once), not errors.

## v0.2 groundwork: slowdown inputs and the target gate (2026-12-21)

### HL2 slowdown, exact (`hl2_complete` client 0x10169f50, disassembled)
Called per axis per camera call with `in = |Steam delta × sc_mouse_sensitivity|` (10 × that axis's view change in
degrees). Returns 1 unless all hold: `sc_autoaim_mode > 0`, `sc_autoaimdampen > 0`, local player exists,
**player+0x149e (`m_HL2Local.m_bAutoAimTarget`) set**, and `in < T`, where
`T = sc_autoaimdampenrange (35) × scale × sc_sensitivity_scale (1)` and `scale = sc_autoaim_scale` if
`sk_allow_autoaim` and mode are nonzero, else 1. Then
`d = RemapValClamped(|targetOrigin − playerOrigin|², 0, 9,000,000, 0, 1) × sc_autoaimdampen_distance_factor`
(0 if `m_hAutoAimTarget` (+0x148c) doesn't resolve; origins via vfunc 0x24),
`factor = min(1, sc_autoaimdampen ^ (scale + sc_autoaimdampen_speed_factor × in/T + d))`.

### Networked aim-assist fields (RecvProp offsets)
| | HL2 client | BM client | BM server |
|---|---|---|---|
| `m_fOnTarget` (byte) | +0x1060 | +0x1250 | +0xaf4 |
| `m_hAutoAimTarget` | +0x148c | +0x1704 | +0x1530 |
| `m_vecAutoAimPoint` | +0x1490 | +0x1708 | +0x1534 |
| `m_bAutoAimTarget` (byte) | +0x149e | +0x1714 | +0x1540 |

Local player: HL2 `[client+0x4a3a70]`; BM entity 1 of the list at `[client+0x553d08]` (13-bit handle index,
16-byte entries). Black Mesa's magnetism (0x10264460, single call at 0x1026444b) runs only while
`m_hAutoAimTarget` resolves **and** `m_fOnTarget` is clear. In HL2, `m_vecAutoAimPoint` is the crosshair's
hit position when the crosshair is directly on the target (natural hit), else the target's `BodyTarget`.

### HL2's target gate, exact (`hl2_complete\bin\server.dll`, disassembled; matches Source SDK 2013 `player.cpp`)
`CHL2_Player` weapon-posture update (0x102e8880, vtable slot 0x730 of `CHL2_Player` at 0x1055b968) runs
`GetAutoaimVector` **every 0.1 s** (`curtime − next > −0.001`, `next = curtime + 0.1`; field +0x1278) with
`m_fScale = 1.0`, `m_fMaxDist = autoaim_max_dist` (2160), and writes `m_HL2Local` (+0x10e0):
`m_hAutoAimTarget` (+0x10fc), `m_vecAutoAimPoint` (+0x1100), `m_bAutoAimTarget` (+0x110e) =
`assisting || onTargetNatural`. `m_bStickyAutoAim` (+0x110d) is never written and `autoaim_unlock_target` is never
read: **there is no hold/sticky rule**.

`CBasePlayer::GetAutoaimVector` (0x102004b0): `scale ×= GetAutoAimScale()` (gamerules 0x1024adb0: 1 if
`sk_allow_autoaim` is 0, else `sc_autoaim_scale` (default 1.0) when `sc_controller_mode` is on);
`maxDist ×= scale^0.5`; source = `Weapon_ShootPosition()`.

`AutoaimDeflection` (0x101fbd00), in order:
1. **Natural hit:** trace the crosshair ray (MASK_SHOT 0x46004003). If it hits an entity that takes damage, has
   health > 0, isn't across a water boundary, `ShouldAttractAutoAim` (vfunc 0xdc), and (if an NPC and mode > 0)
   the player's default relationship to its class is hate: target = it, point = hit position, flag set.
2. **Search** the aim-target list (`FL_AIMTARGET` 0x10000). Skip: not `ShouldAttractAutoAim`, self, dead NPC,
   gamerules `ShouldAutoAim` false, water boundary, non-hostile NPC, `Length2D(centre − src) > maxDist`, behind
   (dot < 0), and unless `FL_FLY`: `dot < weapon GetMaxAutoAimDeflection()` (0.99, ~8.1° from the crosshair),
   with an exception when pitch is 30–90° (looking down) in mode 2.
3. **Score** (0x10200300): `R = GetAutoAimRadius() × scale × weapon WeaponAutoAimScale()`. `d` = distance from
   `GetAutoAimCenter()` to the nearest point on the crosshair ray (8192 long). If `d ≤ R`, score = `1 − d²/R²`;
   best score wins, after a line-of-sight trace to `WorldSpaceCenter`. Point = `BodyTarget(src)`.

| Value | HL2 |
|---|---|
| `GetAutoAimRadius` default (all NPCs incl. Combine, metrocops, barnacles, manhacks) | **48** in mode 2 (Enhanced), else 24 |
| Headcrabs, scanners | 24 in mode 2, else 12 |
| Zombies | 12 if cut in half (`m_fIsTorso`), else the default |
| Breakable/physics props | 24 |
| Antlion | 36 |
| `WeaponAutoAimScale` | 1.0 (357: 0.6) |
| `GetMaxAutoAimDeflection` | 0.99 |
| `GetAutoAimCenter` | entities: `WorldSpaceCenter()`; NPCs: `BodyTarget(vec3_origin, false)` |

Explosive barrels are aim targets **only in mode 2**: `CBreakableProp` spawn (0x10226d2e) adds `FL_AIMTARGET` when
gamerules mode == 2 and the prop has interaction 6 or 10 (break-explode / ignite at half health).
`sc_autoaim_mode` (server default "2", FCVAR_REPLICATED|ARCHIVE) is the mode while `sc_controller_mode` is on;
otherwise the joystick or mouse mode applies (`m_autoaim_mode`, 0 in this install).

**The barrel mark is set once, at spawn.** `CPhysicsProp::ShouldAttractAutoAim` (0x1005da90) returns the
`FL_AIMTARGET` bit, so without it even a direct hit doesn't flag a prop. Seen live 2026-12-21: with every setting
correct, all three nearby barrels (20 health) had no mark, including one HL2 had targeted earlier that day, and an
80 s sweep was never flagged. Likely cause (not proven): `sc_controller_mode` was off when that level loaded.

**Hard disables aim assist in HL2.** `CBasePlayer::ShouldAutoaim` (0x10207ba0) returns false in multiplayer and
when `IsSkillLevel(3)`; `AutoaimDeflection` and `GetAutoaimVector` then return no target.

### Target gate, measured (`tools/aimgate.py`, slow left/right sweeps)
3D fit of the recordings (crosshair ray from the eye, 64 above the player's origin, to a point at height `h`
above the barrel's origin; flag predicted from a sample 0.05 s earlier):

| Game, barrel recordings | Best-fit radius | Centre height | Agreement |
|---|---|---|---|
| HL2, near (171) + far (445) | **23–25.5** | 20–24 | 97% |
| BM, near (184) + far (387) | 15–18 | 28–36 | 97% |

HL2 matches the code's 24 exactly; the rest is the 0.1 s update. (Speed-corrected *horizontal* offsets of 12–15
units, noted earlier, ignored the vertical miss and were the wrong measure.) Black Mesa's barrel zone is about
two-thirds of HL2's.

Black Mesa, soldier (walking away, 644–1106 units): target/`m_bAutoAimTarget` present out to ~80 units horizontal
(20 crossings, 74–126); `m_fOnTarget` set only near the body (~6 on / ~30 off, raw). In BM barrels set target ⇔
`m_bAutoAimTarget` ⇔ `m_fOnTarget` together, so BM magnetism never acts on barrels. BM's `m_bAutoAimTarget` covers a
far wider zone than HL2's on enemies, so it can't serve as HL2's slowdown gate. Recordings:
`measurements/aimgate_*.csv`.

While BM has a target and `m_fOnTarget` is clear, its `m_vecAutoAimPoint` sits on the target's body: the angle to it
minus the horizontal angle to the soldier's origin is 0.01° median (0.00–0.16° for 80% of 846 samples). So it can
stand in for HL2's `GetAutoAimCenter` when the plugin applies HL2's 48-unit gate.

**v0.2 scope (user, 2026-12-21):** enemies get HL2's exact gate; barrels keep BM's own smaller zone (slowdown
starts late on barrels, which the user accepts).

### Black Mesa client pieces used by v0.2 (verified on disk, 2026-12-21)
- **Magnetism** 0x10264460: the only function that pushes all three `sk_autoaim_magnetism<1-3>` names (ConVarRefs);
  `__thiscall(player)`, no stack arguments, plain `ret`; one call, at 0x1026444b (end of a player think function).
  The skill index comes from the `skill` cvar. It ends with `engine->SetViewAngles` (IVEngineClient slot 0x50).
- **Camera function** 0x10169fa0 (unchanged from v0.1): `viewangles[1] -= dx·yaw·interval_per_tick`,
  `viewangles[0] += dy·pitch·interval_per_tick`, then clamps pitch to `cl_pitchdown`/`-cl_pitchup`. It only edits
  the passed angles, so the wrapper scales each axis's change after it runs.
- **Entity list**: `VClientEntityList003` object at 0x105c667c (inside `CClientEntityList` at 0x105a6668, +0x20014),
  vtable 0x104421e8: slot 3 `GetClientEntity(int)`, slot 4 `GetClientEntityFromHandle(handle)` (13-bit index).
- **Class and netvars**: `IClientNetworkable` at entity+8, slot 2 `GetClientClass` (e.g. 0x10290a60 returns
  `CWeapon_357`'s ClientClass 0x1055f7a8). ClientClass, RecvTable and the 0x3C-byte RecvProp match Source SDK
  2013 (constructors 0x10124ce0, 0x10124a50). Network names: player `CBlackMesaPlayer`, .357 `CWeapon_357`,
  props contain `Prop`.
- **Black Mesa's server aim-assist cvars**, as set by `bms\cfg\skill.cfg` (this overrides the compiled defaults,
  where scale and magnetism are 0 on Hard), Easy / Medium / Hard: `sk_autoaim_scale` 7.5 / 5.625 / 4.21875,
  `sk_autoaim_magnetism` 5.0 / 3.75 / 2.8125, `sk_autoaim_consideration_cone` 0.75 / 0.8496 / 0.9624.
  Compiled: `autoaim_max_dist` 2160, `autoaim_max_deflect` 0.99.

### v0.2 implementation (src/aim_assist.cpp, src/hl2_rules.h)
1. The magnetism call is redirected to an empty function (restored on unload).
2. In the camera wrapper, every 0.1 s of client `curtime` (HL2's server timing), the flag is set if Black Mesa
   networks a candidate (`m_hAutoAimTarget` resolves) **and** either `m_fOnTarget` is set (stands in for HL2's
   natural hit) or HL2's `WithinGate` holds for the candidate's `m_vecAutoAimPoint`: 2D distance ≤ 2160, in front,
   `dot ≥ 0.99` unless pitch is 30–90°, and distance from the crosshair ray ≤ 48 (24 for classes named `*Prop*`; since corrected, see "Target sizes";
   ×0.6 with the .357). Eye = `m_vecOrigin + m_vecViewOffset`.
3. While the flag holds, each axis's change this frame is scaled by HL2's `SlowdownFactor`, with
   `in = 10 × |change in degrees| × (1/60 ÷ frame time)` and the live squared distance between the origins.

Offline checks: `tests/run_tests.cmd` (formula values; `WithinGate` with radius 24 reproduces HL2's recorded
barrel flag in 97.1% / 96.8% of samples, better than radius 12 or 48) and `tools/check_patterns.py` (all
searches land on the call sites above). Dry run on the BM soldier recording: Black Mesa's target was present in
37% of samples; HL2's gate would have been on in 16%.

### v0.2 open questions
1. **Frame-rate normalisation (answered 2026-12-28, see "The frame rate": the mod now follows the real frame rate).** HL2's threshold (`in < 35`) and speed term use one camera call's movement, so
   in HL2 itself they depend on frame rate. v0.2 scales movement to a 60 fps frame (HL2 on Steam Deck). Raw
   per-frame values would make the threshold 515°/s instead of 210°/s at 147 fps.
2. **HL2's two camera calls per frame (answered 2026-12-28, see "The frame rate").** One call carries most of a frame's movement
   and the other a leftover worth 0 to 4 ms of turning. The first answer, "practically the whole frame", came from 60 fps only.
3. **Hard difficulty (answered).** HL2 has no aim assist on Hard. Black Mesa does (`skill.cfg` scale 4.21875), so on
   Hard v0.2 would slow the camera where HL2 wouldn't. The user plays Medium, where both games have it.
4. **Target centre.** v0.2 uses Black Mesa's `BodyTarget` (`m_vecAutoAimPoint`); HL2 uses its own
   `BodyTarget(vec3_origin)`. Heights may differ by NPC.
5. **One candidate (mostly answered 2026-12-21).** Black Mesa's server also scores every enemy and keeps the best
   visible one (0x10363760; score 0x10363590 = 1 - miss^2/(radius x scale)^2, the formula HL2 uses). Between targets
   with the same radius the scale doesn't change the order, so v0.2 should get the enemy HL2 would pick. Mixed radii
   (enemy next to a barrel) can still differ. Read from code, not measured.
6. **Flying NPCs (fixed after beta 1).** HL2 skips the 8° deflection limit for `FL_FLY` targets; v0.2 can't see that flag.

### HL2 slowdown, measured (`tools/slowdown.py`, 2026-12-21)

Spins past a marked explosive barrel at 192 units, 60 fps, Enhanced, player standing still
(`measurements/slowdown_hl2_barrel_60fps.csv`, 16 passes). Share of the unslowed turn speed left while flagged:

| Stick | Flagged frames | Measured | One call carries the frame | Even split |
|---|---|---|---|---|
| 70-80% | 40 | 44% | 42% | 46% |
| 80-90% | 25 | 51% | 48% | 45% |
| 98-100% | 33 | 93% | 97% | 44% |

- At full stick 36 of 41 flagged frames kept their full 3.5-5 deg; the other 5 dropped to 1.0-1.6 deg, matching the
  8% of unflagged frames that fall under 3.5 deg by themselves. Nothing landed between 1.6 and 3.4 deg, which a split
  of 85/15 or more even would fill (22% of frames at 85/15).
- Not exact: seven slowed frames measured 1.41-1.60 deg, where the formula with one call tops out at 1.37. A 3-5% share in the
  second call would explain most of that, but this was not traced.
- The sample is small at full stick (8 passes), because HL2 only re-checks its target every 0.1 s.

`measurements/slowdown_hl2_unflagged_60fps.csv` is the same sweep past an unmarked barrel (never flagged): unslowed
turn speed only.

### v0.2 in Black Mesa, measured (`tools/slowdown.py`, 2026-12-21)

v0.2.0 (build sha1 23ea2978...), Medium, a group of soldiers 420-1010 units away, player standing still, 75-100 fps.
Full spins: `measurements/slowdown_bm_v02_enemy.csv` (7 passes). Left/right sweeps:
`measurements/slowdown_bm_v02_enemy_sweep.csv` (41 passes). Speed kept while the plugin's slowdown was on:

| Stick | Slowed frames | Measured | HL2's formula | Recording |
|---|---|---|---|---|
| 40-50% | 125 | 52% | 48% | sweeps |
| 50-60% | 382 | 47% | 46% | sweeps |
| 60-70% | 78 | 45% | 45% | sweeps |
| 98-100% | 23 | 94% | 97% (HL2 measured 93%) | spins |

- Unslowed full-stick turn rate 248 deg/s, the same as HL2.
- Switching: on in 100% of 833 frames where HL2's 48-unit rule said on for over 0.13 s, off in 99.9% of 1266 where it
  said off (sweeps). This uses Black Mesa's aim point, so it does not test open question 4.
- View pull: 45 frames with the slowdown on and both stick axes at rest, yaw change 0.0.
- Not covered: 70-90% stick has only 35 slowed frames and too few normal ones for a verdict (the 31 at 70-80% average
  0.88 deg per 60 fps frame, as the formula gives). Strafing, barrels and Hard were not measured.

### Black Mesa's auto-aim debug view

Developer post (pinned): https://steamcommunity.com/app/362890/discussions/0/6733519291681971343/
`sk_autoaim_debug` (server, cheat flag, not archived): 1 lists tracked entities and scores, 2 draws the bounding circles,
yellow = valid candidate, gray = not. The circle radius is the enemy's radius (24, or 48 with `sk_autoaim_mode 2`) x
`sk_autoaim_scale<skill>`: 270 units on Medium in mode 2, against the 48 units v0.2 uses. So it shows which enemy
Black Mesa considers, not v0.2's slowdown zone. The scale cvars are saved in config.cfg: don't change them to test.

### Black Mesa Joystick Camera, measured (2026-12-21)

Steam layout: right stick → Joystick Camera, Wide, `in_joy_look_yaw_sensitivity 0.588`, `cl_yawspeed 210`
(read live). 367 full-stick windows (stick at 100%, confirmed via XInput): rate = 117.7 + 5035/fps (R² 0.52),
about 202°/s at 60 fps and 143°/s at 200 fps. The per-tick call's time value scales with frame time, so this mode is
frame-rate dependent too. Recording: `measurements/spin_bmjoy.csv` (columns now include `stick_x`, `stick_y`).

### HL2's strafe pull, measured (`tools/strafe.py`, 2026-12-21)

Function: hl2_complete client 0x10166b30, called from the Steam Input function 0x1016a390 (at 0x1016ad0e), which runs both
per frame and per tick. For one call:

    step = frametime x 300 x 0.03 x speedF x strafeF x alignF        (9 deg/s at most, yaw only)
    speedF  = speed 20..100 units/s -> 0..1
    strafeF = (|dot(view, move direction)| 0.707..0.975 -> 1..0) squared
    alignF  = |dot(view, direction to aim point)| 0.8..1 -> 0..1

The aim point is `m_vecAutoAimPoint` plus the target's movement since the previous call. On a direct hit that point is where
the crosshair hits, otherwise the target's body. Not applied in vehicles.

The open question was whether one or both calls count. `measurements/strafe_hl2_barrel_60fps.csv`: 60 s of strafing past
an explosive barrel 207-328 units away at 60 fps, right stick never touched (0 of 3600 frames).

| Speed (units/s) | Frames | One-call formula | Measured | Ratio |
|---|---|---|---|---|
| 60-100 | 22 | 6.36 deg/s | 14.49 | 2.07 |
| 100-150 | 32 | 8.83 | 19.14 | 2.16 |
| 150-400 | 867 | 8.91 | 18.12 | 2.02 |

Result: 2.03 (+/- 0.02) times the formula, so both calls count and the pull peaks at about 18 deg/s here. That is not a constant:
it depends on the frame rate, see "The frame rate". Single frames
scatter because ticks and frames don't line up. The plugin applies the doubled step once per frame;
`tests/rules_test.cpp` replays the recording through the plugin's own function: 1.009 over 1076 frames.

### v0.4: bending Black Mesa's shots

- Every gun shot goes through one server function, 0x1034eda0 `(shooter, position, angles, type, mode, extra)`, called
  from 5 places: the shared gun attack 0x10490320 (twice), the shotgun 0x1048ca00, and two calls for weapons held by
  other characters (0x10490e70, 0x1048ce80). The plugin redirects those 5 calls and only acts when the shooter is
  `CBlackMesaPlayer` and Black Mesa's Steam Input camera code ran in the last 0.5 s (a controller is active).
- It asks the game's own `GetAutoaimVector` (0x1022d2e0) for the shot direction, then keeps the answer only if the target
  passes HL2's rule: 48 units (24 for props), x0.6 for the .357, 2160 units, 0.99.
- Black Mesa's target picker 0x10363760 follows HL2's 0x101fbd00: same score, line-of-sight test, friend test,
  flying exception and 30-90 deg look-down exception. Differences: its angle limit is 0.9921875 (7.2 deg) where
  HL2's is 0.99 (8.1 deg), so v0.2-v0.4 all miss HL2's outer 0.9 deg on targets nearer than about 380 units; and
  its direct-hit test leaves out Black Mesa's separate recoil (+0x14bc).
- Not traced: whether Black Mesa's client draws the player's tracer from the server's direction or its own.
- `tests/hooks_test.cpp` installs and removes every patch on the real client.dll and server.dll without running them.

### v0.3 and v0.4 in Black Mesa, measured (`tools/strafe.py record <pid> bm`, 2026-12-21)

v0.4.0 (build sha1 4078e4a4...), one enemy, 60 s at about 106 fps. `measurements/strafe_bm_v04_enemy.csv` and `..._shots.csv`.

Strafe pull: 2.00 (+/- 0.01) times the one-call formula over 1583 frames, against HL2's 2.03 (+/- 0.02). At full speed 17.7 deg/s
(HL2 18.1). Standing still near the target: 408 frames, largest turn 0.021 deg.

A first analysis gave 1.90. On a direct hit the aim point is reset to the crosshair every 0.1 s, so the pull has nothing
to do in that frame; the player's position then moves on and the recorder saw about 0.5 deg "left". HL2's recording has
the same frames (its aim point wandered 27 units across a fixed barrel). The analysis now also looks from the old position.

Shots, 22 recorded:

| Crosshair | Shots | Result |
|---|---|---|
| On the enemy | 7 | not bent |
| Near miss, 22-37 units from the body's middle (limit 48) | 7 | all bent, 3.1-6.2 deg |
| No target found | 8 | not bent |

Of those 8, the enemy's last known position was 8.2-12.7 deg off for 7, outside HL2's 8.1 deg limit too. For the eighth
(t=50.10) it was 5 deg off, but the game's separate 0.1 s check lost the enemy at the same moment and found it 6 deg further on 0.5 s
later, so it had probably moved behind something; not confirmed. No shot landed between 7.2 and 8.1 deg, where the two games
differ. Not recorded: whether each shot did damage, bursts, props, the other guns.

### v0.4 in normal play: Surface Tension (2026-12-21)

Five minutes of ordinary play with soldiers, same v0.4.0 build, 60 fps, 16019 of 16034 frames, 30 different targets, 21 seen dying.
`measurements/play_bm_v04_surface_tension.csv`, `..._shots.csv`, `..._health.csv`. "Hurt" = the watched target lost health within
0.12 s, each loss counted for one shot; other damage sources can't be told apart.

| Gun | Straight at an enemy | hurt | Near miss, bent | hurt |
|---|---|---|---|---|
| Glock | 33 | 24 (73%) | 40 | 33 (82%) |
| MP5 | 42 | 22 (52%) | 45 | 20 (44%) |
| .357 | 4 | 4 | 4 | 4 |

- 291 shots, all following the rule: 89 bent, 79 straight at a target (untouched), 43 near an enemy but outside HL2's limits (untouched),
  80 with no target. The .357 used its smaller 28.8-unit limit.
- Bent Glock shots went from 25 units off the body's middle to 5 (medians). Bent MP5 shots went from 30 to 23, because its recoil
  (2.3 deg at the median shot) stays in: Black Mesa's function adds recoil back after bending. HL2's formula doesn't remove view punch either.
  MP5 shots aimed straight at an enemy suffer the same way (52% hurt), so this is the gun, not the bending.
- Strafe pull: 1.87 (+/- 0.13) times the one-call formula over 143 usable frames, consistent with 2.
- Seven view steps over 1 deg with the stick at rest: all in the frame the stick was let go, none near a target, most in slow
  frames. The largest (61 deg) was a 0.42 s freeze while turning. Not the plugin's aim assist.
- The slowdown can't be read from this recording: too few frames with a steady stick near a target (25 at 50-60%, almost none above). The
  controlled v0.2 recordings remain the evidence for it.
- Not covered: the shotgun, barrels.

### View jumps in normal play: frame stalls, not the plugin (2026-12-21)

The user felt the view jump during the Surface Tension run. Same fight, 2019 laptop (RTX 2080 Max-Q, i7-8750H), max settings, launched with
`-disabledxvk`. Reloads and loading left out. `python tools/frametimes.py report <csv>...`

| Run | Plugin | Play | Stalls >= 50 ms | >= 100 ms | View moved > 8 deg in one stalled frame |
|---|---|---|---|---|---|
| 4K, no cap (`play_bm_v04_surface_tension`) | yes | 4.5 min | 20.0/min | 4.4/min | 11 |
| 4K, `+fps_max 60` (`frametimes_bm_v04_cap60`) | yes | 2.8 min | 14.8/min | 4.0/min | 1 |
| 1080p, `+fps_max 60` (`frametimes_bm_v04_cap60_1080p`) | yes | 3.0 min | 6.0/min | 0.7/min | 2 |
| 1080p, `+fps_max 60` (`frametimes_bm_nomod_cap60_1080p`) | **no** | 2.9 min | 8.5/min | 1.0/min | 2 |

- The jumps are ordinary turning during a stalled frame: the view never turned faster than about 250 deg/s, the normal full-stick speed.
- Stalls and jumps are as common without the plugin, so it isn't what causes them. One run each: too few stalls to rule out a small effect.
- Resolution made the biggest difference. The cap alone went with fewer jumps, but these are small counts.
- Many of the stalls with the plugin at 1080p sit on a 2.0 s beat (12 of 18, chance about 2). Without it the sign is weaker
  (9 of 25). Its cause is unknown; nothing in the plugin runs every 2 s.

### v0.5: HL2's turn speed built in, and HL2's angle limit

- **Turn speed.** HL2 turns 0.025 deg per unit of Steam camera movement, Black Mesa 0.85 x 0.015625 = 0.01328 at its default
  setting. The camera hook multiplies each movement by 0.025 / 0.01328 = 1.882 before the aim assist sees it. Before, players
  had to set the game's sensitivity to 1.6. Without the plugin that setting is twice as fast at 60 fps, because stock applies the
  movement per frame and per tick: the run without the plugin (`frametimes_bm_nomod_cap60_1080p`) reached 508 deg/s, against
  about 250 with it. So that run says little about how stock Black Mesa feels at its default (about 270 deg/s at 60 fps).
- The function (client 0x10169fa0) is linear, doesn't fold yaw at 180, and stops pitch at `cl_pitchup/down` (89) at the end, so
  the hook stops pitch at 89 again after scaling.
- **Angle limit.** Black Mesa's target search 0x10363760 asks the held weapon (vtable slot 0x4f0) for the limit. All 21 weapon classes
  in server.dll share one function, 0x10105170, which returns 0.9921875 (7.2 deg). HL2 has the same function at 0x100fd520,
  returning 0.99 (8.1 deg). With no weapon, the search uses the same constant itself (0x10363ab2). Those two instructions are
  the only users of the constant, and both now read 0.99. The wider `sk_autoaim_consideration_cone` test before it doesn't
  get in the way: 0.75 / 0.85 / 0.96 by difficulty in the config used here (0.25-0.75 are the defaults in the code). This applies to the slowdown, the pull and the bullets.
- `tests/hooks_test.cpp` calls the game's own weapon function after the patch and gets 0.99.

### v0.5 in Black Mesa, measured (2026-12-22)

One minute of normal play at the default sensitivity (0.85), v0.5.0 build sha1 ae5325d8..., about 60 fps, all 3485 frames.
`measurements/play_bm_v05_check.csv`, `..._shots.csv`, `..._health.csv`.

- **Turn speed: 248 deg/s** with the stick held fully to one side for 5.7 s, the same as HL2 (247) and as v0.4 at 1.6.
- Strafe pull: 1.98 (+/- 0.07) times the one-call formula, 82 usable frames.
- 101 shots, all MP5, all following the rule: 28 straight at a target, 26 bent, 4 near but outside HL2's limits, 43 with no target.
- **Angle limit:** in the first frame after each target update, v0.5 had targets at 7.7 and 7.9 deg with the slowdown on (2 of 48
  updates). In the v0.4 recordings none of 219 was above 7.23. That fits the wider limit, but the view can move a little
  within a frame (one v0.5 update read 9.8), so two cases aren't proof. `tests/hooks_test.cpp` is the direct check.

### The shotgun, measured with v0.5 (2026-12-22)

Another minute of normal play, same build. `measurements/play_bm_v05_shotgun.csv`, `..._shots.csv`, `..._health.csv`. 16 shotgun blasts
and 14 MP5 shots, all following the rule. One blast is one call to the firing function, so all its pellets are turned together.

| Shotgun blasts | Count | Watched target hurt |
|---|---|---|
| Straight at a target, not bent | 8 | 8 |
| Near miss (21-44 units), bent 3.2-5.8 deg | 5 | 4 |
| Passed 56 units away, outside the limit, not bent | 1 | 0 |
| No target | 2 | 0 |

- The fifth bent blast (t=27.27): two enemies stood close together. The server bent it toward the one nearer the aim, and the fired
  line passes 2 units from that one's middle, but the recorder was watching the other, so its damage isn't known.
- Turn speed again 248 deg/s (4.6 s at full stick).
- Angle limit: two more targets past 7.2 deg (7.6 and 7.7) with the slowdown on. Both v0.5 runs together: 5 of 97 target updates
  above 7.23 deg (one of them the 9.8 deg outlier), against 0 of 219 in v0.4.
- Too few frames of strafing without steering to measure the pull here.

### Zoom and the crossbow (2026-12-22, HL2's side from code, Black Mesa's measured)

- Bending: HL2's .357 asks for its shot direction with scale 1.0 (`fld1`, 0x1040e600) and its crossbow with scale 0 (`fldz`,
  0x10413100), both through player slot 414. So HL2 doesn't bend crossbow bolts. Black Mesa's crossbow (0x10486250,
  0x104864e0) launches its bolt without the firing function the plugin redirects, so its bolts aren't bent either.
- Turn speed: Black Mesa's Camera action (0x10169fa0) has no zoom or iron-sight factor; its Joystick Camera action
  (0x1016a1d0) uses `sensitivity_IronSightMultiplier` (0.50) x 0.78.
- HL2's factor (client 0x101cb9c0) = current FOV / `default_fov` (75) x `zoom_sensitivity_ratio` (1.0), both FOVs cut to
  whole degrees. The Steam Input code (0x10169ea0) works out the enemy slowdown from the raw stick movement first, then
  multiplies by this.
- Black Mesa has the same function (0x101e75d0) with `zoom_sensitivity_ratio` 1.4, but only its mouse code uses the
  result. It also divides by a fixed 75, so a player with a normal FOV of 90 gets a factor other than 1 unzoomed.
- Black Mesa's crossbow scope and iron sights share one function (server 0x10492130), which sets the player's FOV
  (0x1012e410). So `m_iFOV` covers both. The client eases into it (0x100ac3d0): `m_iFOVStart` to `m_iFOV` over
  `m_flFOVRate` seconds from `m_flFOVTime`, 3t^2 - 2t^3; `m_iFOV` 0 means `m_iDefaultFOV`.
- v0.6.0-alpha.2 applies HL2's rule with the player's own `m_iDefaultFOV` as the normal FOV.
- Black Mesa's weapon files give a zoomed FOV of 10 for the crossbow and 55 for the .357. HL2's crossbow uses 20 (server 0x10413b85).
- Measured in Black Mesa with the plugin, full stick, normal FOV 90 (`tools/zoom.py`, `measurements/zoom_bm_v06.csv`):

  | | FOV | Measured | HL2's rule |
  |---|---|---|---|
  | No zoom | 90 | 247.6 deg/s | 247.0 |
  | .357 sights | 55 | 152.7 deg/s | 150.9 |
  | Crossbow scope | 10 | 27.7 deg/s | 27.4 |

### HL2's reticle (2026-12-22, from code and fonts)

**HL2** (`hl2_complete` client.dll and `hl2/resource`):

- Two separate parts. The dots are letter `Q` of the "Crosshairs" font (40 px tall below 1600 lines, 80 from 1600, 120 from 3200),
  drawn by the weapon (0x100ae7d0) in the normal color at full alpha. Every weapon script checked names the same `Q`.
- The curves are `CHUDQuickInfo` (Paint 0x102220e0, OnThink 0x10221fb0), letters `[ ] { }` of the "QuickInfo" font, 28/480 of the
  screen height, or 36/480 under the scheme's `$DECK` condition. That condition (vgui2.dll 0x1004d910) is true when the environment
  has `SteamDeck` or `SteamTenFoot` set to nonzero, or with `-gamepadui`. The mod reads the same two variables and logs them. In Gaming
  Mode a Steam Machine sets only `SteamTenFoot`. `$DECK` also doubles the dots from 1440 lines instead of 1600. Left at center - 2 widths, right at center + 1 width. `sprites/qi_center` is drawn too, but its used corner is black.
- Colors: Normal 255 208 64, Caution 255 48 0. Curve alpha 0x8A; when low, 256 - |sin(8t)| x 128.
- The top (1 - fraction) of a curve is the outline letter, the rest the filled one. Health / 100; clip / max clip; no clip = full.
- Low: health <= 25, or clip <= 25% if the clip holds more than one. On getting low, the whole curve flashes in Caution, counting 255
  down at 200/s and ending where the pulse is under 40.
- Dimming: alpha 64/255 over 2 s once nothing changed for 1 s, back to 255 over 0.5 s. HL2 also hides the curves in suit zoom.
- Fonts are drawn with `$translucent` + `$additive`, and the glyph sits in both color and alpha. So a pixel adds
  color x coverage x (alpha x coverage).
- Windows picks a font size of floor((tall - 0.43) / 0.573) for this font, or round(tall / 0.573) from 148 px up, so the curves are up to a pixel shorter than their box.

**Black Mesa:**

- `CHudCrosshair::Paint` (0x10277710) calls the held weapon's slot 0x5C4, which all 17 weapon classes share (0x10096b00). It ends in
  `jmp [eax+5CCh]`, the weapon's own drawing. The plugin replaces that jump, so all of Black Mesa's show/hide checks still run.
- Clip = weapon slot 0x580, max clip = slot 0x520 (weapon data +0x2D8).
- `VGUI_Surface030`: 14 set color, 34 set texture pixels, 35 set texture, 39 *delete* texture, 40 create texture (two arguments),
  44 screen size, 106 draw part of a texture, 176 texture's material. Texture edges are pulled in by half a pixel (0x10048440);
  the plugin asks for (p - 0.5) / (size - 1) to cancel that.
- A texture made this way has the same material settings as HL2's font page except `$additive`. Material slot 31 sets flag 1 << 7 and
  recomputes the material.

- Dots of two pixels and up are smoothed, so some columns or rows are dimmer (140, 189 or 225 of 255). The mod uses the same values, and
  the test requires every dot pixel to match.

**The mod's version** is drawn from circles (`src/reticle_rules.h`); no Valve file is used or shipped. `tests/reticle_test.cpp` draws both
at five screen sizes. At 1080p with full curves the average difference is 3.5 of 255 per lit pixel, and total light is within 1% at all sizes.
The worst case, 4K with thin red outlines, is 9.3 of 255: edges about a tenth of a pixel apart.

In the game on Windows at 1080p, the log showed curves of 22x63 from the normal Steam window and 28x81 from Big Picture (`SteamTenFoot` 1),
as in HL2. The player compared the low warning with HL2 side by side: the whole curve flashes red, then drops to its level, in both.
Not checked yet: SteamOS, and HL2's Linux version, which may draw its fonts differently.

### Staying out of multiplayer (2026-12-22)

- Both sides use `gpGlobals->maxClients` (+0x14), which read 1 in single player. Black Mesa's client compares it with 1 in 18 places the same way.
- Joining a server: the client's value. Hosting: the player limit the engine hands to the plugin's `ServerActivate`.
- With a limit above 1, the camera, view pull, firing and crosshair hooks pass every call to the game, and the angle limit goes back to
  0.9921875. `tests/hooks_test.cpp` checks this on the real game files for all but the crosshair and firing hooks.
- In the game on Windows, the mod stayed on through four loads in single player (2026-12-23). In a hosted match on dm_crossfire (4 player limit), it turned off as the match loaded and came back on after disconnecting. Joining someone else's server hasn't been tried.

### Alpha 2 on a Steam Machine (2026-12-22, from the mod's log)

- Proton 11.0, Gaming Mode, 1920x1080. All parts loaded without warnings in both logged sessions.
- Reticle: `SteamDeck` 0, `SteamTenFoot` 1, so HL2's Big Picture size: curves 28x81.
- Fastest stick turn 249 deg/s at 120 fps (HL2 247). The log averages over 0.25 s, so this isn't a full spin test.
- About 6 minutes of `bm_c2a2a` (On A Rail) and a short visit to `bm_c1a3a`: 145 shots, 38 bent, 68 already on target.
- Frame rate 108 to 122 fps. The minutes with a frame over 100 ms all started at a level load.
- Not in these logs: zoom, and the rest of the playthrough. The mod keeps only the last two logs.

### Reticle screenshots from a Steam Machine (2026-12-22)

Gaming Mode, HL2 at 3840x2160 and Black Mesa with alpha 2 at 1920x1080, Steam screenshots (JPEG). The mod's own shapes were fitted to the
pixels, trying heights within 5 px and shifts within 4 px of the rule.

- Black Mesa: the best fit is exactly the rule, no shift: 28x81, ammo 14 of 17 with 14 empty rows. The dots are single pixels where expected.
- HL2: the best heights are 162 (left) and 161 (right); the rule says 162, twice Black Mesa's 81.
- HL2's parts sit slightly off the Windows rule: left curve 2 px right, right curve 1 px left and 1 px down, dots 1 px lower and about
  half a pixel further right, with a softer edge. These are 4K pixels, most likely from the native Linux version.
- Compared on the same TV (Black Mesa's pixels count double), the parts are at most about 2 pixels apart at 4K, or 1 at 1080p.
- Curve strength, blended in linear light: 0.52 to 0.56 in both games; 0x8A / 255 is 0.54.

### Beta 1 on a Steam Machine (2026-12-23, from the mod's log and screenshots)

Proton 11.0, Gaming Mode, one session at 1920x1080 and one at 3840x2160. No warnings in either log.

| | 1080p, `bm_c2a3a` | 4K, `bm_c2a5a` and `bm_c2a5b` |
|---|---|---|
| Frame rate, per minute of play | 118 to 120 fps | 61 to 99 fps |
| Fastest stick turn (HL2 247) | 250 deg/s | 250 deg/s |
| Shots: all / bent / already on target | 94 / 6 / 31 | 322 / 81 / 54 |
| Reticle curves | 28x81 | 57x162 |

- The top turn was still 248 deg/s in the slowest minute (61 fps), so the once-per-frame camera holds there too.
- The first low ammo beep came at 4 of 17 rounds in both sessions. Zoom was used in both. Its turn speed wasn't measured.
- Most minutes at 4K had 2 to 10 frames over 50 ms, against almost none at 1080p. Not compared with a run without the mod.

Reticle, fitted the same way as in the alpha 2 screenshots:

- Black Mesa at 4K: the best fit is exactly the rule, no shift, 57x162. The dots are where expected.
- HL2 at 1080p, with Proton forced: both curves fit the rule exactly, no shift, 28x81. All five dots are 1 px lower than the rule (since corrected, see below).
- Curve strength, blended in linear light: 0.53 to 0.55 in Black Mesa, 0.52 to 0.53 in HL2; the rule is 0.54.
- HL2's 4K curves were 1 to 2 px off in the earlier screenshot. The resolution differs, and so may the version (Proton or native), so the
  reason isn't known.

**The dots at 1 px (2026-12-28).** Exact captures of HL2 on Windows: at 1080p all five dots are 1 px lower than the mod drew them, as on the
Steam Machine. At 4K they are where the mod draws them. HL2 asks for a 40 px font below 1600 lines, Windows makes one 39 px tall
(`tmHeight`), and HL2 centers by the real height: 540 - 39/2 = 521, not 520. The 80 and 120 px fonts and every curve height from 16 to 420 come
out as asked. The test used the asked height too, so it had the same mistake. It now uses the real one.
At 4K on Windows the left dot's two side columns are equally bright; the mod draws them 189 and 140.

### Low ammo beep (2026-12-23, from code and files)

- HL2's `CHUDQuickInfo::Paint` (client.dll 0x102220e0) plays `HUDQuickInfo.LowAmmo` when the clip changes to a quarter or less and holds
  more than one round. It plays once until the clip is no longer low. The red flash starts at the same moment.
- The sound is `common/warning.wav`, volume 0.8, no distance falloff.
- Every level starts over (0x10221f70): last health 100, last clip 0, no warnings. So the curves flash again after loading a save with low
  health or ammo. The mod's reticle now does this too.
- Black Mesa ships `hev_vox/ammowarning.wav`, which none of its scripts use: the same three pulses, 0.240 s against 0.278 s. Its RMS
  is 0.375 against 0.246, so 0.525 plays it as loud as HL2's.
- Black Mesa's engine command `playvol <file> <volume>` has no flags (no cheat needed) and plays with no distance falloff (0x1006d9b0).
- When a gun is out of ammo, both games' suits say "ammunition depleted" (`!HEV_AMO0`), so the beep doesn't clash with it.
- Checked in the game on Windows: the beep came at 4 of 17 pistol rounds, and sounded right next to HL2's.

### Black Mesa's crosshair doesn't turn red on enemies (2026-12-23, from code)

Its check (0x10277590) needs a player under the crosshair, so in single player it never fires.

### Target sizes (2026-12-26, from code)

Up to beta 1 the mod used 48 for every enemy. That was too big for headcrabs and half zombies and too small for the Apache.

`GetAutoAimRadius` is slot 56 in HL2 (`hl2_complete`) and slot 62 in Black Mesa. Both games were read function by function:

| Target | HL2 | Black Mesa |
|---|---|---|
| Default (48 in mode 2, else 24) | 0x1010a450 | 0x101138f0 |
| Zombies: 12 if cut in half, else jump to the default | 0x10338e10 | 0x1039aca0, flag at +0xE45 |
| Headcrabs (24 in mode 2, else 12) | 0x10332ca0 | 0x103e0cb0 |
| Props: 24 | | 0x10254ec0 |
| Apache: 128 | not in HL2 | 0x103bd460 |
| Gonarch: 2000 | not in HL2 | 0x10400440 |

- The client's network classes don't tell a headcrab from a zombie, so the mod asks the server's object. `VSERVERTOOLS003` slot 1
  (0x1050dbe0) turns a client entity into it, by handle.
- Black Mesa's answer follows its own `sk_autoaim_mode`. The mod works out the mode 2 answer from either one, so the setting doesn't matter.
- The Gonarch stays at 48. With 2000 the slowdown would be on almost whenever it is in front of you.
- `tests/run_hooks_test.cmd` runs Black Mesa's own functions on stand-in objects of 14 classes, in both modes.
- Not checked in a running game yet.

### The frame rate (2026-12-28, code and recordings)

Up to beta 1 the mod pulled at a flat 18 deg/s and slowed as if every frame were 1/60 s. Both came from recordings at 60 fps only. HL2 was
recorded again at 117, 88, 69 and 59 fps with one metrocop, Enhanced, Medium.

**Strafe pull.** The pull runs in every frame and again in every 15 ms tick. Each run turns 9 deg/s x frametime, where the first tick of a
frame uses the frame's time and any further ones the tick's. So for a frame of F seconds the peak is 9 x (1 + F/0.015) deg/s below 15 ms and
9 x (3 - 0.015/F) above.

| fps | Rule | Measured | Frames |
|---|---|---|---|
| 117.6 | 14.1 | 13.9 | 506 |
| 88.5 | 15.6 | 15.7 | 574 |
| 69.2 | 17.6 | 17.6 | 732 |

`tests/rules_test.cpp` replays these and the older 60 fps barrel recording through `PullStep`: 1.001, 1.016, 0.992 and 0.991 (over the
frames at least 1.5 deg from the aim point; closer than that HL2 arrives before using the full step).

**Slowdown.** `pieces_hl2_enemy_*.csv` poll the view angle every 0.01 ms, so each camera run in a frame is visible.

- HL2 refreshes Steam's movement before each frame (inputsystem 0x10005b90) and once in each tick, after that tick's camera run (engine
  0x100e7310). A frame's turn therefore comes in two pieces: a leftover worth 0 to 4 ms of turning, and the rest.
- The rule (factor 1 at 3.5 deg and up) applies to each piece. Over the enemy, 206 frames at 69 and 59 fps: the largest piece was 1.37 deg or
  less, or 3.5 deg or more, never between. 1.37 is what the rule makes of 3.5.
- Turn speed kept at full stick (248 deg/s): 44% at 117 fps, 43% at 88, 50% and 59% at 69, 90% and 93% at 59. At 69 fps the rule applied to
  the recorded pieces gives 50.0%, against 50.1% measured in the same recording.

The mod turns once per frame. `SlowdownForFrame` averages the rule over leftovers from 0 to 3 ms. Against HL2's pieces, scaled to nine turn
speeds from 74 to 347 deg/s, it is typically within 1.3 points at 117 fps, 5.5 at 69 and 5.9 at 59. The 0 to 3 ms range comes from one Windows PC.

HL2 only pulls and slows while it is in controller mode. After typing in the console, the left stick alone doesn't switch it back.

Black Mesa's own movement, with the mod's camera fix, arrives evenly: in 4852 full-stick frames at 97 fps none were near zero.

**Flying targets.** Both games' target searches skip the angle limit for `FL_FLY` (HL2 0x400, Black Mesa 0x800 in `m_fFlags`, server +0x108;
the check is at 0x10363a8b). The mod reads the same flag from the server's object. Confirmed in game, see below.

**Black Mesa's mode.** `CBreakableProp::Spawn` (0x1025a6f0) marks explosive barrels as targets only if the game rules' `GetAutoAimMode`
(slot 71) returns 2, and `sk_autoaim_mode` is 1 by default. Mode 2 also allows wide targets while looking down 30 to 90 degrees
(0x10363ae6). The single player rules' function is 0x10280920; the multiplayer rules have their own (0x101aae10, always 1). The mod replaces
the first with `return 2`, so nothing is saved to the player's settings. The mark (0x20000 in `m_fFlags`) is part of a save. Barrels are targets
in game, see below.

**Zombies.** HL2 aims lower on a zombie that is flinching hard or in an "act busy" animation (0x10337640), Black Mesa only on a flinching one
(0x103994a0). None of Black Mesa's 110 maps has an act busy goal for a zombie, so this can't come up.

### In the running game: the strafe pull stopped early (2026-12-28)

Black Mesa with the mod, `bm_c2a5a`, one soldier, about 40 s per recording:

- **Slowdown at full stick:** 50% of the turn speed kept at 103 fps (95% range 46 to 55, the rule gives 51 for those frames) and 85% at
  58 fps (81 to 89, the rule gives 83).
- **Strafe pull at 109 fps:** exactly the rule's strength in 59% of the frames where it should act, and no pull at all in the other 41%.

HL2 picks its target every 0.1 s and keeps it until the next check: in the 70, 90 and 120 fps recordings no flagged frame is without a target.
Black Mesa's `m_hAutoAimTarget` changes on any tick. The mod checked it every 0.1 s, but also needed it to be there in every frame, so the pull
stopped as soon as Black Mesa let go: 37% of the flagged frames. `tools/strafe.py` leaves out frames without a target, which is why the v0.4
recording didn't show this. `AimAssistApply` now uses the target from the last check. `tests/hold_test.cpp` covers it.

With the fix, the same strafe at 117 fps gives 14.2 deg/s at the peak, against 14.1 by the rule (692 frames at least 1.5 deg from the aim point).
It is at full strength in the frames after Black Mesa has let go, too. After a check that finds the crosshair on the enemy, the pull starts one frame
later than in HL2: the aim point is then the crosshair itself, and the mod runs before the player moves in that frame. That is 37 of 779 frames,
about 5%, and accounts for every frame without a pull.

### In the running game: target sizes, barrels and flying enemies (2026-12-28)

Slow sweeps for 30 s each, standing still. Distance between the crosshair ray and the aim point when the slowdown starts:

| Target | Limit | Passes | Largest | Within the limit |
|---|---|---|---|---|
| Explosive barrel, `bm_c2a5a` (proves nothing, see below) | 24 | 21 | 35 | 20 |
| Zombie cut in half, `bm_c1a1b` | 12 | 21 | 11.3 | 21 |
| Headcrab, `bm_c1a1b` | 24 | 23 | 21.3 | 23 |
| Alien Controller (flying), `bm_c4a3a` | 48 | 19 | 44.5 | 19 |
| Apache, `bm_c2a5a` | 128 | 19 | 130.0, crosshair on its body | 19 |
| Gonarch, `bm_c4a2a`, about 1250 units away | 48 | 21 | 256.1, crosshair on her body | 21 |

- **The barrel row is wrong as evidence.** On a direct hit the aim point is the spot under the crosshair, so its distance says nothing about near
  misses, and Black Mesa never found a barrel any other way (next section).
- 10 of the 19 starts on the flying enemy were 8.5 to 12.0 deg off, past the normal 8.1 deg limit, with the view less than 30 deg down.
- A start with the crosshair directly on the body counts at any size, as in HL2. The Apache had four starts off its body, 65 to 104 units
  from the middle. The Gonarch had none: all 21 were on her body, and the slowdown ended within one 0.1 s check of leaving it.
- With `sk_autoaim_mode 1`, Black Mesa's default, all 18 explosive barrels in `bm_c2a5a` were marked as targets.

### Near misses at barrels never counted (2026-12-28)

Beta 2, one explosive barrel in `bm_c2a5a`, 340 units away, single Glock shots from one spot. Its health was raised so it survived, and it was
fixed in place. The rule was worked out from the eye, the aim and the barrel's position, not from the mod's own numbers.

| Aim | Shots | Rule | Bent | Barrel lost health |
|---|---|---|---|---|
| On the barrel | 4 | leave alone | 0 | 32 in total, 8 per shot |
| 18.6 and 18.9 units from its middle | 8 | bend (limit 24) | **0** | 0 |
| 28.9 to 57.5 units | 16 | leave alone | 0 | 0 |

For the 8 near misses the game's own `GetAutoaimVector` returned no target. The barrel was in the search's list, with its mark. The cause is one check:

- HL2's search (0x101fbd00) skips a target if `IsNPC()` and not `IsAlive()` (0x101fc123).
- Black Mesa's (0x10363760) skips it if not `IsAlive()` (0x10363889), whatever it is. Props always answer false (0x10222830), in both games.

A direct hit takes a separate path without that check, so barrels were targets only with the crosshair right on them. It also explains why the first
barrel recordings fitted a radius of 15 to 18 instead of 24: the barrel itself is 29 wide.

The mod now asks HL2's question at that call (`src/object_targets.cpp`), and leaves it alone in multiplayer.
With that change, same barrel, distance and gun:

| Aim | Shots | Rule | Bent | Hit the barrel | Camera slowdown on |
|---|---|---|---|---|---|
| 18.7 and 20.4 units from its middle | 12 | bend | 12 | 12 | 12 |
| 49.2 units | 4 | leave alone | 0 | 0 | 0 |

The bent shots went 1.9 to 2.0 units from its middle. The slowdown wasn't recorded in the run without the change.

The rest of the two searches was compared check by check. One difference is left: Black Mesa also refuses anything outside
`sk_autoaim_consideration_cone` (41, 32 and 16 deg by difficulty), where HL2 only refuses what is behind the player. It matters for the two cases with
no 8.1 deg limit, flying targets and looking down 30 to 90 deg, and only within 73, 91 and 177 units for a 48 unit target.

The room for a near miss is small in both games. The explosive barrel is the same model, 29 wide and 46 tall, so the 24 units reach about 9 past each
side and 1 past the top. Closer than about 100 units, the 8.1 deg limit is inside the barrel. The ordinary barrels are never targets.

### Beta 2 on a Steam Machine (2026-12-28, from the mod's log and screenshots)

Proton 11.0, no warnings.

| | 4K, `bm_c2a5a` | 1080p, `bm_c1a2a` to `bm_c1a2c` |
|---|---|---|
| Play time | 11 min | 21 min |
| Frame rate, per minute of play | mostly 62 to 97 fps | about 120 fps |
| Shots: all / bent / already on target | 563 / 194 / 95 | 279 / 68 / 136 |

At 1080p all five dots are on the same pixels as HL2's. At 4K they are unchanged from beta 1.
