// Installs and removes every patch on Black Mesa's real client.dll and server.dll, mapped into this process
// without running them (no game, no DllMain), and checks what changed.
// Build and run: tests\run_hooks_test.cmd "<Black Mesa>\bms\bin"
// (Not named "install" or "patch": Windows wants administrator approval to run 32-bit programs with those names.)
#include "../src/aim_assist.h"
#include "../src/bullet_bend.h"
#include "../src/camera_fix.h"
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

    hl2aim::BulletBendRestore();
    hl2aim::MagnetismRestore();
    hl2aim::CameraFixRemove();
    Expect(Text(client) == clientBefore && Text(server) == serverBefore, "removing the patches restores every byte");
    Expect(hl2aim::BulletBendInstall(), "bullet bending installs again after removal");
    hl2aim::BulletBendRestore();

    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
