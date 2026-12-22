# HL2 Anniversary Aim for Black Mesa

A small plugin that makes Black Mesa's controller camera and aim assist behave like
**Half-Life 2 (20th Anniversary Update) with Aim Assist set to "Enhanced"**, played with Steam Input.

> Status: **v0.5**, measured in game. Camera at HL2's turn speed, HL2's slowdown and strafe pull in place of Black Mesa's view pull, and HL2's bullet bending.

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
| v0.1 | Steam Input camera applies once per frame, so the turn speed no longer depends on frame rate. |
| v0.2 | Black Mesa's view pull ("magnetism") is removed. Instead the camera slows down near an enemy using HL2 Enhanced's rules: its target radius (48 units around the enemy's body), its 0.1 s target updates and its slowdown formula. Measured in both games: turn speed near an enemy and at full stick matches. |
| v0.3 | HL2 Enhanced's gentle left/right pull: while you strafe past an enemy, the view turns toward it by up to 18° per second. Nothing happens while standing still. Measured in both games: the strength matches. |
| v0.4 | HL2's bullet bending: a near miss (within 48 units of the enemy's middle, less with the .357) is turned 90% of the way toward the enemy. Shots aimed straight at an enemy aren't touched. Black Mesa contains this code, but its guns don't use it. Applies to the pistol, .357, MP5 and shotgun. Checked in normal play with the pistol, .357 and MP5; the shotgun has been played with but not measured. |
| v0.5 | HL2's turn speed is built in: Black Mesa's default look sensitivity now turns as fast as HL2, with nothing to set. Targets are found up to HL2's 8.1° from the crosshair instead of 7.2°, which helps with enemies closer than about 7 m. |

It doesn't change any game files. The plugin finds the code it needs in memory when the game starts. If a
Black Mesa update changes that code, it prints a warning in the console and leaves the game stock.

### Different from HL2 on purpose

- **Hard difficulty keeps aim assist.** HL2 turns aim assist off completely on Hard. This mod leaves it on at every
  difficulty. To play without it, turn off Black Mesa's aim assist (`sk_autoaim_enabled 0`).
- **The slowdown always acts like HL2 at 60 fps.** In HL2 the slowdown depends on frame rate: turns faster than
  3.5° per frame aren't slowed, which is 210°/s at 60 fps but over 500°/s at 144 fps. This mod uses the 60 fps
  behavior (HL2 on a Steam Deck) whatever frame rate Black Mesa runs at.

### Known small difference

- **Recoil during long bursts.** When deciding whether you're aiming straight at an enemy, Black Mesa's code ignores
  the recoil its own guns add. HL2 has no separate recoil value, so a long burst can be corrected a little differently.

**Single player only.** Don't use it on multiplayer servers.

## Install

1. Copy `hl2aim.dll` and `hl2aim.vdf` into `Black Mesa\bms\addons\` (create the `addons` folder if needed).
2. In Steam Input, set Black Mesa's right stick to the **Camera** action (Joystick Mouse, Wide, sensitivity 606).
3. Leave Black Mesa's gyro look sensitivity at its default (0.85). That now matches HL2; changing it still makes the
   camera faster or slower. **If you set it to 1.6 for an older version, set it back:**
   `in_gyro_look_yaw_sensitivity 0.85` and `in_gyro_look_pitch_sensitivity 0.85` in the console.
4. Keep Black Mesa's aim assist on (the slowdown follows the enemy Black Mesa's server picks).
5. Start the game. The console shows `[HL2 Aim] Camera fix active` and
   `[HL2 Aim] Aim assist: Black Mesa's view pull removed`, plus one line each for bullet bending and the aim limit. Once you're in a level and turn the camera,
   it also shows `[HL2 Aim] Aim assist: HL2 Enhanced slowdown active`.

Uninstall by deleting the two files.

## Build

Requires Visual Studio 2022 Build Tools with the C++ workload (Black Mesa is 32-bit).

```
build.cmd
```

Output: `build\hl2aim.dll`, plus a ready-to-copy `build\package\bms\addons`.

Offline tests of HL2's aim-assist rules (including a check against HL2's own target flag, recorded live):

```
tests\run_tests.cmd
```

To check that the plugin's code search matches a Black Mesa install without launching the game:

```
python tools\check_patterns.py "<Black Mesa>\bms\bin\client.dll"
```

## Not affiliated

Not affiliated with Valve or Crowbar Collective. Half-Life 2 and Black Mesa belong to their owners.
This project contains only original code.
