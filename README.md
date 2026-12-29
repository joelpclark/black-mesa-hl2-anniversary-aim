# HL2 Anniversary Aim for Black Mesa

Makes playing Black Mesa with a controller feel like **Half-Life 2's 20th Anniversary Update**, with its aim assist on "Enhanced".

> **AI disclosure:** this mod was built with AI. [Read how it was used](#ai-use).

## What you get

- **HL2's camera.** The same turn speed as HL2, at any frame rate.
- **HL2's aim assist.** The camera slows down near enemies instead of being dragged toward them, and near misses still hit.
- **Slower turning when you zoom** with the crossbow or the .357.
- **HL2's reticle**, with your health and ammo beside it. [Optional](#options).
- **HL2's low ammo beep.** [Optional](#options).
- **HL2's weapon cross** on the D-pad. [Optional](#options).

It doesn't change any of Black Mesa's files, and removing it is as easy as deleting the files you added.

## What you need

- Black Mesa on Steam, on Windows or SteamOS/Linux
- A controller, with Steam Input turned on for Black Mesa

The mod is for **single player**. It turns itself off in multiplayer games.

## Install

**On a Steam Machine, Steam Deck or Linux PC, do this first:** in Steam, open Black Mesa > Properties > Compatibility, turn on "Force the
use of a specific Steam Play compatibility tool" and pick the newest Proton. The mod can't load in Black Mesa's Linux version. Then switch
to Desktop Mode for the steps below.

1. Close Black Mesa.
2. Download `hl2aim.zip` from the newest [release](https://github.com/joelpclark/black-mesa-hl2-anniversary-aim/releases).
3. In Steam, right-click Black Mesa and choose Manage > Browse local files. This opens the `Black Mesa` folder.
4. Unpack the zip there, so its `bms` folder merges with the one that's already there. If you're updating, replace the old files.
5. Set up your controller, as shown below.

## Set up your controller

With Steam running, paste this into your browser's address bar to get the layout made for this mod:

```
steam://controllerconfig/362890/3861349686
```

If Steam does nothing or shows your current layout, close that window and try the link again. You can also find the layout under Black Mesa's
Community Layouts as **HL2 Anniversary Aim (requires mod)**. It's made for the new Steam Controller:

- **Sprint:** click the left stick once to sprint until you let go of it. LB/L1 also sprints, like HL2.
- **Quick save and load:** the touch menu on the left trackpad.
- **Inverted aim:** off. If you play inverted, turn it on for the right stick.

**Using another controller?** If Steam doesn't offer the layout, set the right stick yourself: **Camera** action, **Joystick Mouse**,
sensitivity **606**, **Wide** response curve.

Leave Black Mesa's own aim assist turned on. The mod builds on it.

## Options

**Turn speed.** Leave Steam's sensitivity at 606. In Black Mesa's options, change **Gyro horizontal sensitivity** and **Gyro vertical
sensitivity**. Black Mesa treats this stick as a gyro, so those are the right settings even if you don't use one. 0.85 is the default and
matches HL2.

**Reticle.** Five dots on every gun, health in the left curve and ammo in the right one. A curve turns red when you're running low.
- To make it bigger, open `bms/cfg/hl2aim_reticle.cfg` in a text editor and change `size 1.0` to `1.5` or `2.0`. It updates as soon as you
  save, even while you play.
- To go back to Black Mesa's crosshairs, delete that file.

**Low ammo beep.** It plays once when your magazine is down to a quarter.
- To change how loud it is, open `bms/cfg/hl2aim_beeps.cfg` and change `volume 1.0`. It also updates as soon as you save.
- To turn it off, delete that file.

**Weapon cross.** To keep Black Mesa's own weapon menu, delete `bms/cfg/hl2aim.cfg` before you first start the game with the mod. Black Mesa
remembers this setting. To undo it later, enter `hud_fastswitch 1` in the console.

## Something not working?

Look for `bms/addons/hl2aim.log` in the `Black Mesa` folder. The mod starts a new one every time the game
starts, and keeps the older ones in `bms/addons/hl2aim_logs`.

- **There's no log:** the mod didn't load. Check that the files are in the right place and, on SteamOS/Linux, that Proton is forced.
- **The log has a warning:** a Black Mesa update may have changed something the mod needs. It leaves that part of the game as it was.
- **The aim feels wrong:** check the right stick settings above, and that both gyro sensitivities are 0.85.

To report a problem, [open an issue](https://github.com/joelpclark/black-mesa-hl2-anniversary-aim/issues) and attach the log. It has no
names or folder paths in it.

## Uninstall

Delete these files from the `Black Mesa` folder:

- everything starting with `hl2aim` in `bms/addons`
- everything starting with `hl2aim` in `bms/cfg`

Then switch your controller layout back in Steam. If you used the weapon cross, see [Options](#options) to turn it off.

## More about the mod

- [How it works](docs/how-it-works.md): what changes in the game, how it was measured against HL2, and where it differs
- [Building and testing](docs/building.md)
- [Research notes](research/findings.md)

Not affiliated with Valve or Crowbar Collective. Half-Life 2 and Black Mesa belong to their owners. No game files are included.

## AI use

I want to be 100% transparent about the use of AI on this project so that anyone who considers using it is fully informed and has all the
context. I know this can be a sensitive topic for some folks. I am a professional backend software engineer with 12 years of experience, so
this is not a case of vibe coding or doing things without understanding, it is simply that I don't have the spare time outside of work to do
what it would require to research and code all of this by hand.

All code in this project was generated by Claude Code. None of it was hand-written. I guided the entire design, made decisions based on
research findings, and reviewed all of the code thoroughly. The Half-Life 2 and Black Mesa DLLs were decompiled with Ghidra and Claude
helped parse through that output so I could review existing aim assist logic and figure out how it could hook into the Black Mesa code
without recompiling it, since I obviously did not have the raw source code to do so.

Claude also assisted with writing scripts and tooling that could capture game data while I ran tests, so that along with real world gameplay
feel, I could back up that with actual data.

## License

[MIT](LICENSE)
