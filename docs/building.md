# Building and testing

## Build

You need Windows and Visual Studio 2022 Build Tools with the C++ workload. Black Mesa is 32-bit, and so is the mod.

```
build.cmd
```

This makes `build\hl2aim.dll`, and `build\hl2aim.zip` ready to unpack into the `Black Mesa` folder.

## Test

None of these start a game. Replace `<Black Mesa>` and `<Half-Life 2>` with your game folders.

| Command | What it checks |
|---|---|
| `tests\run_tests.cmd` | The aim, zoom and reticle rules, including HL2's own target flag from live recordings |
| `tests\run_hooks_test.cmd "<Black Mesa>\bms\bin"` | Every patch goes in and comes out cleanly on the real game files, and stays out of multiplayer |
| `tests\run_beeps_test.cmd` | When the low ammo beep plays, how loud, and its settings file |
| `tests\run_load_test.cmd` | The built plugin loads and writes its log. Run `build.cmd` first |
| `tests\run_reticle_test.cmd "<Half-Life 2>"` | The reticle against HL2's own, pixel by pixel |
| `python tools\check_patterns.py "<Black Mesa>\bms\bin\client.dll"` | The game code the mod looks for is there. Useful after a Black Mesa update |
| `python tests\slowdown_analysis_test.py` | The slowdown measuring script |
| `python tests\strafe_analysis_test.py` | The strafe pull measuring script |

The scripts in `tools` record and analyze live games. They only read the game's memory. Their recordings are in `research\measurements`.
