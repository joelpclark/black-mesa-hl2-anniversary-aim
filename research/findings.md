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

Peak pull is 300 × 0.03 = 9°/s, and only while strafing. The aim point follows the target's movement.
Standing still means no pull at all.

## HL2 Basic (mode 1) vs Enhanced (mode 2)

| Feature | Basic | Enhanced | Where |
|---|---|---|---|
| Server picks an auto-aim target | yes | yes | `hl2_server` 0x102e8460 (mode 0 clears it) |
| Shot bending toward target (clamped ±25° pitch, ±12° yaw) | 90% of deflection, plus recoil punch | Same 90% on foot; 100% **only in a vehicle** | `hl2_server` 0x101fff10 (`GetAutoaimVector`). Inherited Source SDK 2013 code: `if (IsInAVehicle() && mode == AUTOAIM_ON_CONSOLE) 100% else 90%`. The vehicle check is inferred from the SDK code and from slot usage in Black Mesa. |
| Look slowdown over target | **yes** | yes | `hl2_client` 0x10169c10 checks `mode > 0` |
| Magnetism (yaw-only strafe pull) | no | **yes** | `hl2_client` 0x10166800 checks `mode == 2` |
| Extra aim targets (`FL_AIMTARGET` added to ~8 entity types) | no | yes | 8 spawn functions, `if mode==2 AddFlag(0x10000)` |
| Larger auto-aim radius on some entities (24→48, 12→24) | no | yes | 0x10109f20, 0x1037a470 |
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
  yaw+pitch slerp, while HL2's is a 9°/s, yaw-only, strafe-only pull plus slowdown. Closest config approximation:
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

### Black Mesa Joystick Camera, measured (2026-12-21)

Steam layout: right stick → Joystick Camera, Wide, `in_joy_look_yaw_sensitivity 0.588`, `cl_yawspeed 210`
(read live). 367 full-stick windows (stick at 100%, confirmed via XInput): rate = 117.7 + 5035/fps (R² 0.52),
about 202°/s at 60 fps and 143°/s at 200 fps. The per-tick call's time value scales with frame time, so this mode is
frame-rate dependent too. Recording: `measurements/spin_bmjoy.csv` (columns now include `stick_x`, `stick_y`).
