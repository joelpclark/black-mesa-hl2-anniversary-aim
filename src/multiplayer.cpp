#include "multiplayer.h"

#include "aim_limit.h"
#include "camera_fix.h"
#include "log.h"

namespace hl2aim {
namespace {

int g_serverLimit = 1;
bool g_wasMultiplayer = false;

} // namespace

bool Multiplayer() {
    bool now = g_serverLimit > 1 || ClientPlayerLimit() > 1;
    if (now != g_wasMultiplayer) {
        g_wasMultiplayer = now;
        Log(now ? "Multiplayer: the mod is off." : "Single player: the mod is on again.");
    }
    return now;
}

void ServerPlayerLimit(int players) {
    g_serverLimit = players;
    AimLimitUseHl2(players <= 1);
    Multiplayer();
}

} // namespace hl2aim
