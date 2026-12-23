#include "beeps.h"

#include "log.h"
#include "multiplayer.h"
#include "player_state.h"
#include "settings_file.h"
#include "user_config.h"
#include "warning_rules.h"

#include <cstdio>

namespace hl2aim {
namespace {

// HL2 plays common/warning.wav at volume 0.8. Black Mesa's version of that sound is recorded 1.52 times as loud (RMS 0.375
// against 0.246), so this volume makes it as loud as HL2's.
constexpr double kHl2Volume = 0.8 * 0.246 / 0.375;

SettingsFile g_file("hl2aim_beeps.cfg", "volume", 0.1, 1.9);  // 1.9 is as loud as the engine plays it
LowWarning g_clip{kStartClip};
bool g_noted = false, g_failed = false;

void Report(SettingsFile::Event event) {
    if (event == SettingsFile::Event::Read) {
        Log("Beeps: on for low ammo, HL2's volume x %.2f. Delete cfg\\hl2aim_beeps.cfg to turn them off.", g_file.value());
    } else if (event == SettingsFile::Event::Removed) {
        Log("Beeps: cfg\\hl2aim_beeps.cfg is gone, no more beeps.");
    }
}

void Beep() {
    if (g_failed) return;
    char command[64];
    std::snprintf(command, sizeof command, "playvol hev_vox/ammowarning.wav %.3f\n", kHl2Volume * g_file.value());
    if (!EngineCommand(command)) {
        g_failed = true;
        LogWarn("Beeps: the engine's command function wasn't recognized. No beeps.");
    }
}

} // namespace

void BeepsStart() {
    Report(g_file.Check());
    if (!g_file.there()) Log("Beeps: no cfg\\hl2aim_beeps.cfg, so they're off.");
}

void BeepsNewLevel() { g_clip = {kStartClip}; }

void BeepsFrame() {
    Report(g_file.CheckIfDue());
    if (Multiplayer()) return;
    void* weapon = PlayerWeapon();
    if (!weapon) return;  // HL2 doesn't warn without a gun in hand either
    int clip, maxClip;
    WeaponAmmo(weapon, &clip, &maxClip);
    const bool low = g_clip.Update(clip, LowClip(clip, maxClip));
    if (!low || !g_file.there()) return;
    Beep();
    if (!g_noted) {  // the first one goes in the log, to show that it works
        g_noted = true;
        LogFileOnly("Beeps: first low ammo beep, at %d of %d rounds.", clip, maxClip);
    }
}

} // namespace hl2aim
