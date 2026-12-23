// Checks src/beeps.cpp and src/settings_file.cpp with a stand-in player and engine: when it beeps, how loud, and that the
// settings file turns it on and off. No game files needed. Build and run: tests\run_beeps_test.cmd
#include "../src/beeps.h"
#include "../src/multiplayer.h"
#include "../src/player_state.h"
#include "../src/user_config.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_clip = 17, g_maxClip = 17;
static bool g_armed = true, g_multiplayer = false;
static std::vector<std::string> g_commands;

namespace hl2aim {
void* PlayerWeapon() { return g_armed ? &g_clip : nullptr; }
void WeaponAmmo(void*, int* clip, int* maxClip) { *clip = g_clip; *maxClip = g_maxClip; }
bool Multiplayer() { return g_multiplayer; }
bool EngineCommand(const char* command) { g_commands.push_back(command); return true; }
} // namespace hl2aim

static void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

// How many beeps the next few ticks give.
static size_t Beeps() {
    g_commands.clear();
    for (int i = 0; i < 5; ++i) hl2aim::BeepsFrame();
    return g_commands.size();
}

static double Volume() {
    const char* start = "playvol hev_vox/ammowarning.wav ";
    const size_t n = std::strlen(start);
    return g_commands.size() == 1 && g_commands[0].compare(0, n, start) == 0 && g_commands[0].back() == '\n'
               ? std::atof(g_commands[0].c_str() + n) : -1;
}

static void WriteSettings(const std::string& path, const char* text) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "w") != 0 || !f) std::exit(2);
    std::fputs(text, f);
    std::fclose(f);
}

// Reload, change the settings file, then run low.
static double VolumeWith(const std::string& path, const char* text) {
    g_clip = 17;
    Beeps();
    WriteSettings(path, text);
    Sleep(1100);  // the file is looked at once a second
    g_clip = 3;
    Beeps();
    return Volume();
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string file = argv[1];  // ..\cfg\hl2aim_beeps.cfg as seen from this program, a copy of the one we ship

    hl2aim::BeepsStart();
    hl2aim::BeepsNewLevel();
    Expect(Beeps() == 0, "a full magazine: no beep");
    g_clip = 5;
    Expect(Beeps() == 0, "5 of 17 rounds: no beep");
    g_clip = 4;
    Expect(Beeps() == 1, "4 of 17 rounds: one beep");
    Expect(Volume() > 0.52 && Volume() < 0.53, "at HL2's loudness");
    g_clip = 0;
    Expect(Beeps() == 0, "down to empty: no second beep");
    g_clip = 17;
    Expect(Beeps() == 0, "reloaded: no beep");
    g_clip = 4;
    Expect(Beeps() == 1, "low again: beeps again");
    g_clip = g_maxClip = -1;
    Expect(Beeps() == 0, "a gun without a magazine: no beep");
    g_clip = g_maxClip = 1;
    Beeps();
    g_clip = 0;
    Expect(Beeps() == 0, "a one-shot gun: no beep");

    g_clip = 2, g_maxClip = 17;
    Expect(Beeps() == 1, "switching to a gun that's already low: one beep");
    hl2aim::BeepsNewLevel();
    Expect(Beeps() == 1, "a new level or loaded save while low: beeps again, as in HL2");
    g_clip = 17;
    Beeps();
    hl2aim::BeepsNewLevel();
    g_clip = 0;
    Expect(Beeps() == 0, "a level that starts with an empty gun: no beep, as in HL2");

    g_clip = 17;
    Beeps();
    g_armed = false, g_clip = 3;
    Expect(Beeps() == 0, "no gun in hand: no beep");
    g_armed = true, g_clip = 17;
    Beeps();
    g_multiplayer = true, g_clip = 3;
    Expect(Beeps() == 0, "multiplayer: no beep");
    g_multiplayer = false;

    const double half = VolumeWith(file, "// a comment about volume\n  volume 0.5\n");
    Expect(half > 0.26 && half < 0.265, "volume 0.5 is half as loud, picked up while playing");
    const double most = VolumeWith(file, "VOLUME = 50\n");
    Expect(most > 0.99 && most <= 1.0, "a huge volume stops at the engine's loudest");
    const double odd = VolumeWith(file, "volume loud\n");
    Expect(odd > 0.52 && odd < 0.53, "a value that isn't a number means HL2's loudness");

    g_clip = 17;
    Beeps();
    DeleteFileA(file.c_str());
    Sleep(1100);
    g_clip = 3;
    Expect(Beeps() == 0, "deleting the file turns the beep off");
    WriteSettings(file, "volume 1.0\n");
    Sleep(1100);
    Expect(Beeps() == 0, "putting it back while low: no late beep");
    g_clip = 17;
    Beeps();
    g_clip = 3;
    Expect(Beeps() == 1, "but the next time it beeps");

    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
