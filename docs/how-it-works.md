# How it works

A summary of what the mod changes, how closely it matches Half-Life 2's 20th Anniversary Update, and where it differs. The full
analysis, with code addresses and recordings, is in the [research notes](../research/findings.md).

## The problem it fixes

Same Steam Input layout in both games (right stick on Camera, Joystick Mouse, Wide curve, sensitivity 606), stick held fully right:

| Game | Turn speed |
|---|---|
| HL2 Anniversary | 247°/s, at any frame rate |
| Black Mesa (look sensitivity 1.6) | 250°/s × (1 + 64 ÷ fps): about 500°/s at 60 fps, 370°/s at 135 fps |

Black Mesa applies each Steam Input camera movement once per frame **and** again on every game tick, so the camera gets faster as the frame
rate drops. No setting can fix that.

## How it's built

It's a Source engine plugin that the game loads from `bms/addons`. It doesn't change any game files. When the game starts, it finds the code
it needs in memory and checks that it looks exactly as expected. If something doesn't match, it writes a warning to the log and leaves that
part of the game alone.

In a multiplayer game, hosted or joined, every part steps aside and Black Mesa runs its own code.

## What it changes

| Part | Change | Checked against HL2 |
|---|---|---|
| Camera | Steam Input movement is applied once per frame, at HL2's speed with Black Mesa's default sensitivity (0.85). | 248°/s measured, HL2 247°/s |
| View pull | Black Mesa's constant pull toward enemies is removed. | |
| Slowdown | The camera slows down near an enemy by HL2's rules, updated every 0.1 s. How near depends on the enemy, see [target sizes](#target-sizes). It changes with the [frame rate](#frame-rate). | HL2 measured at 59, 69, 88 and 117 fps |
| Strafe pull | While you strafe past an enemy, the view turns toward it by up to 14° per second at 120 fps and 19° at 60. Nothing happens while you stand still. | HL2 measured at 59, 69, 88 and 117 fps, all within 2% |
| Bullet bending | A near miss is turned 90% of the way toward the enemy. Shots aimed straight at an enemy aren't touched. Pistol, .357, MP5 and shotgun. | From HL2's code, checked in play with all four guns |
| Target angle | Targets are found up to 8.1° from the crosshair instead of 7.2°, which helps with close enemies. Flying enemies don't have this limit, as in both games. | From HL2's code |
| Barrels | Explosive barrels are always targets. By default, Black Mesa only makes them targets when `sk_autoaim_mode` is 2. The mod doesn't change that setting. Near misses count for them too. Black Mesa only notices a barrel when the crosshair is right on it. | From both games' code |
| Zoom | Turning slows down in step with the field of view. | 27.7°/s with the crossbow and 152.7°/s with the .357, HL2's rule gives 27.4 and 150.9 |
| Reticle | HL2's size, position, colors and low warnings, drawn from our own shapes. No Valve file is used. | Dots match in every pixel, curves are slightly different at the edges |
| Low ammo beep | Plays when the ammo curve starts to flash red, by HL2's rule. The sound is Black Mesa's own `ammowarning.wav`, turned down to HL2's loudness. | Rule from HL2's code. Both sounds are three quick pulses, 0.24 s against HL2's 0.28 s |

The reticle was built from HL2's Windows version and checked against exact captures of it at 1080p and 4K. In screenshots from a Steam Machine,
it matches HL2 in size and brightness, and at 1080p in position too. At 4K there, HL2's parts are one or two pixels off.

The numbers were measured on Windows. On a Steam Machine (Proton 11.0), the mod's own log showed a top turn speed of 250°/s, both at 1080p
(120 fps) and at 4K (61 to 99 fps).

## Frame rate

HL2's aim assist changes with the frame rate, so the mod's does too. This is a full-speed turn (248° per second) across an enemy, and a
full-speed strafe past one:

| Frame rate | Turn speed HL2 keeps | Turn speed the mod keeps | HL2's strafe pull |
|---|---|---|---|
| 117 fps | 44% | 45% | 14.1°/s |
| 88 fps | 43% | 43% | 15.6°/s |
| 69 fps | 50% and 59% | 48% | 17.6°/s |
| 59 fps | 90% and 93% | 91% | 19.0°/s |

HL2 doesn't slow a turn of 3.5° or more in one step. At 60 fps a full-speed turn is over that, at 90 fps it isn't. In between, HL2 switches
back and forth from frame to frame. The mod uses the average instead, so it slows you by the same amount but more smoothly.

## Target sizes

The slowdown and bullet bending work within a certain distance of the target, in game units. The mod asks Black Mesa for each target's size.
Its numbers are the same as HL2's on Enhanced for everything both games have.

| Target | Size |
|---|---|
| Most enemies, including standing zombies | 48 |
| Headcrabs | 24 |
| Zombies cut in half | 12 |
| Barrels and other objects | 24 |
| Apache | 128, Black Mesa's own number |
| Gonarch | 48, HL2's default. Black Mesa's own number is 2000, which would keep the slowdown on almost all the time |

The .357 uses 60% of these, as in HL2.

## Where it differs from HL2 on purpose

- **Hard keeps aim assist.** HL2 turns aim assist off on Hard. The mod leaves it on at every difficulty. To play without it, set
  `sk_autoaim_enabled 0` in the console.
- **Black Mesa decides when a crosshair shows**, so the reticle disappears when Black Mesa's would. The beep still plays then.

## Known small differences

- **Barrels in old saves.** Black Mesa marks barrels as targets when a level is first loaded, and saves remember it. In a save made without the
  mod, barrels stay unmarked in the levels you've already visited. New levels are fine.
- **Recoil during long bursts.** When deciding whether you're aiming straight at an enemy, Black Mesa's code ignores the recoil its own guns
  add. HL2 has no separate recoil value, so a long burst can be corrected a little differently.
- **Enemies right in front of you.** HL2 has no angle limit for flying enemies, or when you look steeply down. Black Mesa still has a wide one, 32° on
  Medium. It only matters for enemies closer than about 91 units, a little more than the player's height.

## Version history

| Version | Added |
|---|---|
| v0.1 | Camera applied once per frame |
| v0.2 | View pull removed, HL2's slowdown |
| v0.3 | HL2's strafe pull |
| v0.4 | HL2's bullet bending |
| v0.5 | HL2's turn speed built in, HL2's target angle |
| v0.6 | Zoom, reticle, low ammo beep, weapon cross, log file, off in multiplayer |
| v0.6.0-beta.2 | The right target sizes for headcrabs, zombies cut in half and the Apache. They were 48 before. Slowdown and strafe pull follow the frame rate like HL2's. They acted like 60 fps before. The strafe pull lasts until the next target check. It often stopped early before. No angle limit for flying enemies. Barrels are always marked as targets, but only noticed with the crosshair right on them. Below 1600 lines, the reticle's dots sit one pixel lower, like HL2's |
| v0.6.0-beta.3 | Near misses count for explosive barrels: shots bend toward them, and the camera slows down beside them |
| v0.6.0-beta.4 | Keeps the log of every session, and counts shots at barrels |

## What the log holds

`bms/addons/hl2aim.log` has the mod's own messages, the date and time, the Windows or Proton version, level names, and a play summary about
once a minute: frame rate, top turn speed, zoom, and how many shots were bent, with the ones at explosive barrels also counted on their own.
It has no personal names or folder paths. Older logs are kept in `bms/addons/hl2aim_logs`, named after when each session ended. They are small,
about 10 KB for half an hour, and you can delete them any time.
