// What the plugin is doing right now, exported so tools\*.py can measure it in a running game (read-only).
// The plugin itself never reads this. Keep the layout in step with tools\plugin_state.py.
#pragma once

#include <cstdint>

namespace hl2aim {

struct DebugState {
    uint32_t version;     // 1
    uint32_t gate;        // 1 while HL2's rule flags a target
    float aimPoint[3];    // what the strafe pull turns toward
    uint32_t shots;       // gun shots fired by the player (written last, after the fields below)
    uint32_t bent;        // how many of them were bent
    uint32_t onTarget;    // last shot: the crosshair was on a target
    uint32_t candidate;   // last shot: Black Mesa's function found a near miss
    float miss;           // last shot: units between the crosshair ray and the target's center, or -1
    float radius;         // last shot: HL2's radius for that target, or -1
    float aimed[2];       // last shot: pitch, yaw before
    float fired[2];       // last shot: pitch, yaw after
};
static_assert(sizeof(DebugState) == 60, "layout shared with tools/plugin_state.py");

} // namespace hl2aim

extern "C" __declspec(dllexport) hl2aim::DebugState hl2aim_debug;
