# HL2 Anniversary Aim for Black Mesa

A small plugin that makes Black Mesa's controller camera and aim assist behave like
**Half-Life 2 (20th Anniversary Update) with Aim Assist set to "Enhanced"**, played with Steam Input.

> Status: **v0.1 (in testing)**. Camera fix only. Aim assist changes come in later versions.

## Why

Measured with the same Steam Input layout (right stick → Camera, Joystick Mouse, Wide curve, sensitivity 606),
full stick right:

| Game | Turn rate |
|---|---|
| HL2 Anniversary | 247°/s, at any frame rate |
| Black Mesa (look sensitivity 1.6) | 250°/s × (1 + 64 ÷ fps): ~500°/s at 60 fps, ~370°/s at 135 fps |

Black Mesa applies each Steam Input camera movement once per frame **and** again on every game tick, so the
camera gets faster as the frame rate drops. No console setting can fix that. See
[research/findings.md](research/findings.md) for the full analysis.

## What it does

| Version | Change |
|---|---|
| v0.1 | Steam Input camera applies once per frame, so look sensitivity **1.6** matches HL2 at any frame rate. |
| v0.2 (planned) | Replace Black Mesa's view pull with HL2's slowdown near targets. |
| v0.3 (planned) | Add HL2 Enhanced's gentle, strafe-only, left/right pull. |

It doesn't change any game files. The plugin finds the code it needs in memory when the game starts. If a
Black Mesa update changes that code, it prints a warning in the console and leaves the game stock.

**Single player only.** Don't use it on multiplayer servers.

## Install

1. Copy `hl2aim.dll` and `hl2aim.vdf` into `Black Mesa\bms\addons\` (create the `addons` folder if needed).
2. In Steam Input, set Black Mesa's right stick to the **Camera** action (Joystick Mouse, Wide, sensitivity 606).
3. In the console: `in_gyro_look_yaw_sensitivity 1.6` and `in_gyro_look_pitch_sensitivity 1.6`
   (optionally `fov_desired 75` to match HL2's field of view).
4. Start the game. The console shows `[HL2 Aim] Camera fix active`.

Uninstall by deleting the two files.

## Build

Requires Visual Studio 2022 Build Tools with the C++ workload (Black Mesa is 32-bit).

```
build.cmd
```

Output: `build\hl2aim.dll`, plus a ready-to-copy `build\package\bms\addons`.

To check that the plugin's code search matches a Black Mesa install without launching the game:

```
python tools\check_patterns.py "<Black Mesa>\bms\bin\client.dll"
```

## Not affiliated

Not affiliated with Valve or Crowbar Collective. Half-Life 2 and Black Mesa belong to their owners.
This project contains only original code.
