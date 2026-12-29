// Totals for one stretch of play, as one line for hl2aim.log. Pure functions, tested in tests/rules_test.cpp.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>

namespace hl2aim {

struct PlayStats {
    static constexpr float kTurnWindow = 0.25f;  // turn speed is averaged over this long, so one odd frame can't set it
    static constexpr float kStall = 0.05f;       // a frame this long is a visible hitch
    static constexpr float kBreak = 1.0f;        // longer gaps are menus and loading, not play

    int frames = 0;
    int stalls = 0;
    float seconds = 0.0f;
    float longest = 0.0f;
    float slowed = 0.0f;   // seconds with the enemy slowdown on
    float topTurn = 0.0f;  // fastest sideways stick turn, deg/s, before slowdown, pull and zoom
    float minZoom = 1.0f;  // lowest zoom factor
    int shots = 0;
    int bent = 0;
    int onTarget = 0;
    int barrelBent = 0;  // how many of those were at explosive barrels
    int barrelOnTarget = 0;
    float windowTime = 0.0f;
    float windowTurn = 0.0f;

    // One camera frame: its length, the yaw the stick asked for, and what the aim assist did.
    void Frame(float dt, float yaw, bool slowdown, float zoom) {
        if (!(dt > 0.0f) || dt > kBreak) {
            windowTime = windowTurn = 0.0f;
            return;
        }
        ++frames;
        seconds += dt;
        if (dt > longest) longest = dt;
        if (dt >= kStall) ++stalls;
        if (slowdown) slowed += dt;
        if (zoom < minZoom) minZoom = zoom;
        windowTime += dt;
        windowTurn += yaw;
        if (windowTime >= kTurnWindow) {
            float speed = std::fabs(windowTurn) / windowTime;
            if (speed > topTurn) topTurn = speed;
            windowTime = windowTurn = 0.0f;
        }
    }

    void Shot(bool wasBent, bool wasOnTarget, bool atBarrel) {
        ++shots;
        if (wasBent) {
            ++bent;
            if (atBarrel) ++barrelBent;
        } else if (wasOnTarget) {
            ++onTarget;
            if (atBarrel) ++barrelOnTarget;
        }
    }

    void Format(char* out, size_t size) const {
        std::snprintf(out, size,
                      "Play %.0f s: %.0f fps, longest frame %.0f ms, %d over 50 ms | top turn %.0f deg/s, zoomed to %.0f%% | "
                      "slowed by enemies %.0f%% of the time | %d shots: %d bent, %d already on target (barrels: %d and %d)",
                      seconds, seconds > 0.0f ? frames / seconds : 0.0f, longest * 1000.0f, stalls, topTurn,
                      minZoom * 100.0f, seconds > 0.0f ? 100.0f * slowed / seconds : 0.0f, shots, bent, onTarget,
                      barrelBent, barrelOnTarget);
    }
};

} // namespace hl2aim
