#include "play_log.h"

#include "log.h"
#include "play_stats.h"

namespace hl2aim {
namespace {

constexpr float kEvery = 60.0f;   // seconds of play per line
constexpr float kAtLeast = 5.0f;  // shorter stretches aren't worth a line

PlayStats g_stats;

} // namespace

void PlayLogFrame(float dt, float yaw, bool slowdown, float zoom) {
    g_stats.Frame(dt, yaw, slowdown, zoom);
    if (g_stats.seconds >= kEvery) PlayLogFlush();
}

void PlayLogShot(bool bent, bool onTarget, bool barrel) { g_stats.Shot(bent, onTarget, barrel); }

void PlayLogFlush() {
    if (g_stats.seconds >= kAtLeast) {
        char line[320];
        g_stats.Format(line, sizeof line);
        LogFileOnly("%s.", line);
    }
    g_stats = PlayStats{};
}

} // namespace hl2aim
