// Installs and removes every patch on Black Mesa's real client.dll and server.dll, mapped into this process
// without running them (no game, no DllMain), and checks what changed.
// Build and run: tests\run_hooks_test.cmd "<Black Mesa>\bms\bin"
// (Not named "install" or "patch": Windows wants administrator approval to run 32-bit programs with those names.)
#include "../src/aim_assist.h"
#include "../src/aim_limit.h"
#include "../src/bullet_bend.h"
#include "../src/camera_fix.h"
#include "../src/reticle.h"
#include "../src/scan.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_failures = 0;

static void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

static std::vector<uint8_t> Text(const hl2aim::Module& m) { return {m.text.begin, m.text.end}; }

// Offsets of the calls whose target changed. Any change outside a call's 4 target bytes makes it return false.
static bool ChangedCalls(const hl2aim::Module& m, const std::vector<uint8_t>& before, std::vector<uint8_t*>* sites) {
    std::vector<uint8_t> now = Text(m);
    for (size_t i = 0; i < now.size(); ++i) {
        if (now[i] == before[i]) continue;
        size_t start = 0;
        for (size_t back = 1; back <= 4 && back <= i; ++back) {
            if (before[i - back] == 0xE8) { start = i - back; break; }
        }
        if (!start && before[0] != 0xE8) return false;
        sites->push_back(m.text.begin + start);
        i = start + 4;
    }
    return true;
}

static uint8_t* TargetOf(uint8_t* site) {
    int32_t rel;
    std::memcpy(&rel, site + 1, 4);
    return site + 5 + rel;
}

static bool InThisProgram(uint8_t* p) {
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery(p, &info, sizeof info) && info.AllocationBase == GetModuleHandleA(nullptr);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: hooks_test \"<Black Mesa>\\bms\\bin\"\n");
        return 2;
    }
    std::string dir = argv[1];
    for (const char* name : {"client.dll", "server.dll"}) {
        if (!LoadLibraryExA((dir + "\\" + name).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES)) {
            std::printf("FAIL  could not map %s (error %lu)\n", name, GetLastError());
            return 1;
        }
    }
    hl2aim::Module client = hl2aim::FindModule("client.dll"), server = hl2aim::FindModule("server.dll");
    Expect(client.ok() && server.ok(), "both game files mapped");
    if (g_failures) return 1;
    const std::vector<uint8_t> clientBefore = Text(client), serverBefore = Text(server);

    Expect(hl2aim::CameraFixInstall(), "camera fix installs");
    Expect(hl2aim::MagnetismRemoveInstall(), "Black Mesa's pull is removed");
    Expect(hl2aim::BulletBendInstall(), "bullet bending installs");

    std::vector<uint8_t*> c, s;
    Expect(ChangedCalls(client, clientBefore, &c) && c.size() == 2, "client: exactly 2 calls changed, nothing else");
    Expect(ChangedCalls(server, serverBefore, &s) && s.size() == 5, "server: exactly 5 calls changed, nothing else");
    bool ours = true, same = true;
    for (uint8_t* site : c) ours = ours && InThisProgram(TargetOf(site));
    for (uint8_t* site : s) {
        ours = ours && InThisProgram(TargetOf(site));
        same = same && TargetOf(site) == TargetOf(s[0]);
    }
    Expect(ours, "every changed call goes to the plugin");
    Expect(same, "all 5 gun calls go to the same function");

    if (!s.empty()) {
        // With no shooter the plugin must hand the call straight to the game's function, which returns at once.
        using FireFn = int(__cdecl*)(void*, const float*, const float*, int, int, uint32_t);
        float zero[3] = {0, 0, 0};
        reinterpret_cast<FireFn>(TargetOf(s[0]))(nullptr, zero, zero, 0, 0, 0);
        Expect(true, "a call through the plugin reaches the game's firing function and returns");
    }

    // The angle limit: two 4-byte operands change, and the game's own weapon function then returns HL2's value.
    const std::vector<uint8_t> beforeLimit = Text(server);
    Expect(hl2aim::AimLimitInstall(), "HL2's angle limit installs");
    std::vector<uint8_t> after = Text(server);
    std::vector<size_t> groups;
    for (size_t i = 0; i < after.size(); ++i) {
        if (after[i] != beforeLimit[i] && (groups.empty() || i - groups.back() >= 4)) groups.push_back(i);
    }
    Expect(groups.size() == 2, "server: exactly 2 limit operands changed, nothing else");
    using LimitFn = float(__cdecl*)();
    bool limit = false;
    for (uint8_t* p : hl2aim::FindPatternAll(server, {0xCC, 0xD9, 0x05, 0x100, 0x100, 0x100, 0x100, 0xC3, 0xCC})) {
        uint32_t address;
        std::memcpy(&address, p + 3, 4);
        if (InThisProgram(reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(address))))
            limit = reinterpret_cast<LimitFn>(p + 1)() == 0.99f;
    }
    Expect(limit, "the game's weapon limit function now returns HL2's 0.99");
    hl2aim::AimLimitRestore();
    Expect(Text(server) == beforeLimit, "removing the limit restores every byte");

    // The reticle: one 6-byte jump at the end of the crosshair function now goes to the plugin.
    const std::vector<uint8_t> beforeReticle = Text(client);
    Expect(hl2aim::ReticleInstall(), "the reticle installs");
    std::vector<uint8_t> withReticle = Text(client);
    size_t first = 0, last = 0;
    for (size_t i = 0; i < withReticle.size(); ++i) {
        if (withReticle[i] != beforeReticle[i]) { if (!first) first = i; last = i; }
    }
    Expect(first && last - first <= 5 && withReticle[first] == 0xE9 && InThisProgram(TargetOf(client.text.begin + first)),
           "client: only the crosshair jump changed, and it goes to the plugin");
    hl2aim::ReticleRestore();
    Expect(Text(client) == beforeReticle, "removing the reticle restores every byte");

    hl2aim::BulletBendRestore();
    hl2aim::MagnetismRestore();
    hl2aim::CameraFixRemove();
    Expect(Text(client) == clientBefore && Text(server) == serverBefore, "removing the patches restores every byte");
    Expect(hl2aim::BulletBendInstall(), "bullet bending installs again after removal");
    hl2aim::BulletBendRestore();

    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
