// Runs the mod's own aim assist code (src/aim_assist.cpp) on a stand-in player and enemy, to check that a target is kept
// from one 0.1 s check to the next like HL2's, even when Black Mesa drops or changes its own in between.
// The game's entity list, enemy sizes and logs are replaced below. Build and run: tests\run_tests.cmd
#include "../src/aim_assist.h"
#include "../src/debug_state.h"
#include "../src/hl2_rules.h"
#include "../src/multiplayer.h"
#include "../src/netvars.h"
#include "../src/play_log.h"
#include "../src/target_size.h"

#include <cmath>
#include <cstdio>
#include <cstring>

extern "C" hl2aim::DebugState hl2aim_debug;

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

constexpr uint32_t kNone = 0xFFFFFFFFu, kEnemy = 2, kOther = 3;
constexpr int kOnTarget = 0x10, kTarget = 0x14, kPoint = 0x18, kOrigin = 0x24, kViewOffset = 0x30, kWeapon = 0x3C,
              kVelocity = 0x40, kVehicle = 0x4C;
uint8_t g_player[0x100], g_enemy[0x100], g_other[0x100];
bool g_enemyExists = true;
hl2aim::ClientClass g_playerClass{nullptr, nullptr, "CBlackMesaPlayer"}, g_enemyClass{nullptr, nullptr, "CNPC_Human_Grunt"};

template <typename T>
void Put(uint8_t* at, int offset, T v) { std::memcpy(at + offset, &v, sizeof v); }

constexpr float kFrame = 1.0f / 120.0f;
float g_time;

// One frame: the stick turns the view by `stick` degrees, then the mod does its part. Returns the turn that's left.
float Frame(float stick) {
    g_time += kFrame;
    float before[3] = {}, after[3] = {0.0f, stick, 0.0f};
    hl2aim::AimAssistApply(before, after, g_time, g_time);
    return after[1];
}

// The player strafes at 190 units/s, 200 units from an enemy 5 degrees to the left. One frame passes with it as the target.
void Start() {
    hl2aim::AimAssistReset();
    g_time = 100.0f;
    g_enemyExists = true;
    std::memset(g_player, 0, sizeof g_player);
    const float side = 200.0f * std::tan(5.0f * 3.14159265f / 180.0f);
    Put(g_player, kTarget, kEnemy);
    Put(g_player, kPoint, hl2aim::hl2::Vec3{200.0f, side, 64.0f});
    Put(g_player, kViewOffset, hl2aim::hl2::Vec3{0.0f, 0.0f, 64.0f});
    Put(g_player, kVelocity, hl2aim::hl2::Vec3{0.0f, 190.0f, 0.0f});
    Put(g_player, kWeapon, kNone);
    Put(g_player, kVehicle, kNone);
    Put(g_enemy, kOrigin, hl2aim::hl2::Vec3{200.0f, side, 0.0f});
    Put(g_other, kOrigin, hl2aim::hl2::Vec3{200.0f, -side, 0.0f});
    Frame(0.0f);
}

bool Near(float a, float b) { return std::fabs(a - b) < 0.002f; }

} // namespace

namespace hl2aim {
bool EntitiesInit() { return true; }
uint8_t* EntityByIndex(int index) { return index == 1 ? g_player : nullptr; }
uint8_t* EntityByHandle(uint32_t handle) {
    return handle == kEnemy && g_enemyExists ? g_enemy : handle == kOther ? g_other : nullptr;
}
ClientClass* ClassOf(uint8_t* entity) { return !entity ? nullptr : entity == g_player ? &g_playerClass : &g_enemyClass; }
int NetvarOffset(ClientClass*, const char* name) {
    static const struct { const char* name; int offset; } fields[] = {
        {"m_fOnTarget", kOnTarget}, {"m_hAutoAimTarget", kTarget}, {"m_vecAutoAimPoint", kPoint},
        {"m_vecOrigin", kOrigin}, {"m_vecViewOffset[0]", kViewOffset}, {"m_hActiveWeapon", kWeapon},
        {"m_vecVelocity[0]", kVelocity}, {"m_hVehicle", kVehicle}};
    for (const auto& f : fields) if (!std::strcmp(f.name, name)) return f.offset;
    return -1;
}
float TargetSize(uint8_t*, uint8_t*) { return 48.0f; }
bool TargetFlying(uint8_t*) { return false; }
bool Multiplayer() { return false; }
} // namespace hl2aim

int main() {
    const float full = hl2aim::hl2::PullRate(kFrame) * kFrame;  // full strafe speed; nearly head-on takes off under 2%
    Start();
    const float pull = Frame(0.0f), slowed = Frame(2.0f) - pull;
    Expect(pull > full * 0.97f && pull <= full, "with a target: the view is pulled at HL2's rate");
    Expect(slowed < 1.2f, "with a target: the stick turns the view slower");

    Start();
    Put(g_player, kTarget, kNone);
    Expect(Near(Frame(0.0f), pull), "Black Mesa drops its target: the pull goes on until the next check");
    Expect(Near(Frame(2.0f) - pull, slowed), "Black Mesa drops its target: so does the same slowdown");
    float t = g_time;
    while (hl2aim_debug.gate && g_time < t + 1.0f) Frame(0.0f);
    Expect(g_time - 100.0f > 0.095f && g_time - 100.0f < 0.125f, "the next check, 0.1 s after the first, lets go of it");
    Expect(Frame(0.0f) == 0.0f && Frame(2.0f) == 2.0f, "after that: no pull and no slowdown");

    Start();
    Put(g_player, kTarget, kOther);
    Expect(Near(Frame(0.0f), pull), "Black Mesa picks another target: the pull stays with the first until the next check");

    Start();
    g_enemyExists = false;
    Expect(Frame(0.0f) == 0.0f, "the enemy itself is gone: no pull");

    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL HOLD TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
