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
