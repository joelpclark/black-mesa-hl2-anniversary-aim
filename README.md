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
| v0.4 | HL2's bullet bending: a near miss (within 48 units of the enemy's middle, less with the .357) is turned 90% of the way toward the enemy. Shots aimed straight at an enemy aren't touched. Black Mesa contains this code, but its guns don't use it. Applies to the pistol, .357, MP5 and shotgun. Checked in normal play with all four. |
| v0.5 | HL2's turn speed is built in: Black Mesa's default look sensitivity now turns as fast as HL2, with nothing to set. Targets are found up to HL2's 8.1° from the crosshair instead of 7.2°, which helps with enemies closer than about 7 m. |
| v0.6 (alpha) | Zooming in (crossbow scope, .357 iron sights) turns slower in step with the field of view, as in HL2. Adds the weapon cross, a log file and, if you want it, [HL2's reticle](#hl2s-reticle-optional). |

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

## Steam Machine / SteamOS (alpha, rough notes)

Tried on a Steam Machine with Proton 11.0: every part of the mod loaded, and about half an hour of play at 1080p and
120 fps felt right. Turn speed hasn't been measured there yet.

1. **Force Proton.** Black Mesa has its own Linux version, and this mod can't load in it. In Steam: Black Mesa > Properties >
   Compatibility > "Force the use of a specific Steam Play compatibility tool" > the newest Proton. Steam then downloads the
   Windows version. If it asks how to launch the game, pick the normal option.
2. Switch to Desktop Mode. In Steam: Black Mesa > Manage > Browse local files. That's the `Black Mesa` folder.
3. Download `hl2aim.zip` from the newest entry under
   [Releases](https://github.com/joelpclark/black-mesa-hl2-anniversary-aim/releases) and unpack it into that folder, so its
   `bms` folder merges with the game's. If you're updating and it asks about files with the same name, replace them. You should end up with:
   - `bms/addons/hl2aim.dll`
   - `bms/addons/hl2aim.vdf`
   - `bms/cfg/hl2aim.cfg` (turns on HL2's weapon cross; delete it if you don't want that)
   - `bms/cfg/hl2aim_reticle.cfg` (turns on [HL2's reticle](#hl2s-reticle-optional); delete it to keep Black Mesa's crosshairs)
4. Set up the controller (see [Controller layout](#controller-layout)).
5. Start the game, load a level and turn the camera.
6. The mod writes `bms/addons/hl2aim.log` every time the game starts. No log means the mod didn't load: check step 1.

The log holds the mod's own messages, the date and time, the Proton version, the level names and a play summary about once a
minute: frame rate, top turn speed, zoom, and how many shots were bent. It has no personal names or folder paths.

## HL2's reticle (optional)

HL2's five dots on every gun, with a curve on each side: health on the left, ammo on the right. The curves empty from the top,
turn red at 25% or less, and dim when nothing has changed for a second.

- **Don't want it?** Delete `bms/cfg/hl2aim_reticle.cfg`. Black Mesa's own crosshairs come back.
- **Same size as HL2.** Like HL2, the curves are larger when you start the game from Big Picture or Gaming Mode.
- **Still too small on your TV?** Open that file and change `size 1.0` to `1.5` or `2.0` (up to 4). It applies within a second of
  saving, even while playing.

Black Mesa still decides when a crosshair shows, so it disappears when Black Mesa's would. It no longer turns red over enemies,
because HL2's doesn't. HL2's low health and ammo beeps aren't included.

## Controller layout

The layout is called **HL2 Anniversary Aim (requires mod)** and is made for the new Steam Controller. Find it under
Black Mesa's Community Layouts, or paste this into a browser's address bar with Steam running:

```
steam://controllerconfig/362890/3861349686
```

- **Sprint:** click the left stick once to sprint until you let go of it. LB/L1 also sprints, like HL2.
- **Quick save and load:** the touch menu on the left trackpad.
- **Inverted players:** turn on invert for the right stick. The layout has it off.

If Steam doesn't offer it for your controller, set the right stick yourself: **Camera** action, **Joystick Mouse**, sensitivity
**606**, **Wide** curve.

To turn faster or slower, leave Steam's sensitivity at 606 and change **Gyro horizontal sensitivity** and **Gyro vertical
sensitivity** in Black Mesa's options. Black Mesa treats this stick as gyro. 0.85 matches HL2.

## Install

1. Unpack `hl2aim.zip` into the `Black Mesa` folder, or copy `hl2aim.dll` and `hl2aim.vdf` into `Black Mesa\bms\addons\`
   (create the `addons` folder if needed).
2. Set up the controller (see [Controller layout](#controller-layout)).
3. Leave Black Mesa's gyro look sensitivity at its default (0.85). That now matches HL2; changing it still makes the
   camera faster or slower. **If you set it to 1.6 for an older version, set it back:**
   `in_gyro_look_yaw_sensitivity 0.85` and `in_gyro_look_pitch_sensitivity 0.85` in the console.
4. Keep Black Mesa's aim assist on (the slowdown follows the enemy Black Mesa's server picks).
5. Start the game. The console shows `[HL2 Aim] Camera fix active` and
   `[HL2 Aim] Aim assist: Black Mesa's view pull removed`, plus one line each for bullet bending and the aim limit. Once you're in a level and turn the camera,
   it also shows `[HL2 Aim] Aim assist: HL2 Enhanced slowdown active`.

Uninstall by deleting the `hl2aim` files. If you used `hl2aim.cfg`, the weapon cross stays on; `hud_fastswitch 1` turns it off.

## Build

Requires Visual Studio 2022 Build Tools with the C++ workload (Black Mesa is 32-bit).

```
build.cmd
```

Output: `build\hl2aim.dll`, and `build\hl2aim.zip` ready to unpack into the `Black Mesa` folder.

Offline tests of HL2's aim-assist rules (including a check against HL2's own target flag, recorded live):

```
tests\run_tests.cmd
```

Compare the reticle with HL2's own, pixel by pixel (needs HL2 installed):

```
tests\run_reticle_test.cmd "<Half-Life 2>"
```

Load the built plugin outside the game and check its log:

```
tests\run_load_test.cmd
```

To check that the plugin's code search matches a Black Mesa install without launching the game:

```
python tools\check_patterns.py "<Black Mesa>\bms\bin\client.dll"
```

## Not affiliated

Not affiliated with Valve or Crowbar Collective. Half-Life 2 and Black Mesa belong to their owners.
This project contains only original code.
