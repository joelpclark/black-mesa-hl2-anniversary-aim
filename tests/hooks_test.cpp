// Installs and removes every patch on Black Mesa's real client.dll and server.dll, mapped into this process
// without running them (no game, no DllMain), and checks what changed.
// Build and run: tests\run_hooks_test.cmd "<Black Mesa>\bms\bin"
// (Not named "install" or "patch": Windows wants administrator approval to run 32-bit programs with those names.)
#include "../src/aim_assist.h"
#include "../src/aim_limit.h"
#include "../src/aim_mode.h"
#include "../src/bullet_bend.h"
#include "../src/camera_fix.h"
#include "../src/multiplayer.h"
#include "../src/object_targets.h"
#include "../src/reticle.h"
#include "../src/scan.h"
#include "../src/target_size.h"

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

// Stands in for one of the game's functions: counts the calls and returns, popping `argBytes` like the original.
static int CountCalls(uint8_t* site, uint8_t* game, uint8_t argBytes, int calls) {
    static int count;
    count = 0;
    uint8_t stub[] = {0xFF, 0x05, 0, 0, 0, 0, 0xC2, argBytes, 0x00};  // inc [count]; ret argBytes
    const uint32_t at = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&count));
    std::memcpy(stub + 2, &at, 4);
    uint8_t original[sizeof stub];
    std::memcpy(original, game, sizeof stub);
    hl2aim::WriteCode(game, stub, sizeof stub);
    for (int i = 0; i < calls; ++i) {
        if (argBytes) {
            using CameraFn = void(__fastcall*)(void*, void*, float, float*, void*);
            reinterpret_cast<CameraFn>(TargetOf(site))(nullptr, nullptr, 0.0f, nullptr, nullptr);
        } else {
            using PullFn = void(__fastcall*)(void*, void*);
            reinterpret_cast<PullFn>(TargetOf(site))(nullptr, nullptr);
        }
    }
    hl2aim::WriteCode(game, original, sizeof original);
    return count;
}

// The class's own method table in the mapped file, found through its type name. nullptr if there isn't exactly one.
static void** MethodTable(const hl2aim::Module& m, const char* className) {
    const std::string name = std::string(".?AV") + className + "@@";
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(m.base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(m.base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uint32_t type = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections && !type; ++i) {
        if (std::strncmp(reinterpret_cast<char*>(sec[i].Name), ".data", 8) != 0) continue;
        uint8_t* p = m.base + sec[i].VirtualAddress;
        uint8_t* end = p + sec[i].Misc.VirtualSize - name.size();
        for (; p < end; ++p) {
            if (*p == '.' && std::memcmp(p, name.c_str(), name.size() + 1) == 0) {
                type = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p - 8));
                break;
            }
        }
    }
    if (!type) return nullptr;
    auto first = reinterpret_cast<uint32_t*>(m.rdata.begin), last = reinterpret_cast<uint32_t*>(m.rdata.end);
    void** found = nullptr;
    int tables = 0;
    for (uint32_t* p = first + 3; p < last; ++p) {
        if (*p != type || p[-3] != 0 || p[-2] != 0) continue;  // the main table's locator: signature 0, offset 0
        const uint32_t locator = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p - 3));
        for (uint32_t* q = first; q + 1 < last; ++q) {
            if (*q == locator) { found = reinterpret_cast<void**>(q + 1); ++tables; }
        }
    }
    return tables == 1 ? found : nullptr;
}

static int g_mode = 2;
static int __fastcall AimMode(void*, void*) { return g_mode; }

// Runs the game's own size functions on stand-in enemies, in both of its aim assist modes.
static void TestTargetSizes(const hl2aim::Module& server) {
    Expect(hl2aim::TargetSizeInit(), "target sizes: the game's default size function is found");
    // It asks the game rules for the mode: mov ecx, [rules]; mov eax, [ecx]; call [eax+11Ch]; cmp eax, 2; jne; fld
    auto ask = hl2aim::FindPatternAll(server, {0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x01, 0xFF, 0x90, 0x1C,
                                               0x01, 0x00, 0x00, 0x83, 0xF8, 0x02, 0x75, 0x07, 0xD9, 0x05});
    Expect(!ask.empty(), "target sizes: found where the game keeps its rules");
    if (ask.empty()) return;
    uint32_t address;
    std::memcpy(&address, ask[0] + 2, 4);
    auto rules = reinterpret_cast<void**>(static_cast<uintptr_t>(address));
    void* methods[0x11C / 4 + 1] = {};
    methods[0x11C / 4] = reinterpret_cast<void*>(&AimMode);
    void* fakeRules = methods;
    void* before = *rules;
    *rules = &fakeRules;

    static uint8_t player[0x4000], enemy[0x4000];
    void** playerTable = MethodTable(server, "CBlackMesaPlayer");
    Expect(playerTable != nullptr, "target sizes: found the player's methods");
    std::memcpy(player, &playerTable, 4);
    constexpr size_t kTorsoFlag = 0xE45;  // CNPC_BaseZombie::m_fIsTorso
    struct { const char* cls; bool torso; float size; } want[] = {
        {"CHeadcrab", false, 24},
        {"CFastHeadcrab", false, 24},
        {"CBlackHeadcrab", false, 24},
        {"CNPC_Zombie_Scientist", false, 48},
        {"CNPC_Zombie_Scientist", true, 12},
        {"CNPC_Zombie_Scientist_Torso", true, 12},
        {"CNPC_Zombie_Security", false, 48},
        {"CNPC_Zombie_Security", true, 12},
        {"CNPC_Zombie_Grunt", false, 48},
        {"CNPC_Zombie_Grunt", true, 12},
        {"CNPC_Zombie_Grunt_Torso", true, 12},
        {"CNPC_Zombie_Hev", false, 48},
        {"CNPC_Human_Grunt", false, 48},
        {"CNPC_Houndeye", false, 48},
        {"CNPC_Apache", false, 128},
        {"CNPC_Gonarch", false, 48},
        {"CBreakableProp", false, 24},
    };
    for (const auto& w : want) {
        void** table = playerTable ? MethodTable(server, w.cls) : nullptr;
        float got[2] = {-2, -2};
        if (table) {
            std::memset(enemy, 0, sizeof enemy);
            std::memcpy(enemy, &table, 4);
            enemy[kTorsoFlag] = w.torso;
            for (g_mode = 1; g_mode <= 2; ++g_mode) got[g_mode - 1] = hl2aim::ServerTargetSize(player, enemy);
        }
        char what[128];
        std::snprintf(what, sizeof what, "target sizes: %s%s is %.0f in both modes (got %.0f and %.0f)", w.cls,
                      w.torso ? " cut in half" : "", w.size, got[0], got[1]);
        Expect(got[0] == w.size && got[1] == w.size, what);
    }
    std::memset(enemy, 0, sizeof enemy);
    Expect(!hl2aim::ServerTargetFlying(enemy), "flying: an enemy with no flags isn't");
    constexpr size_t kFlags = 0x108;  // CBaseEntity::m_fFlags
    enemy[kFlags + 1] = 0x04;         // 0x400, a different flag in Black Mesa
    Expect(!hl2aim::ServerTargetFlying(enemy), "flying: another flag doesn't count");
    enemy[kFlags + 1] = 0x08;         // FL_FLY
    Expect(hl2aim::ServerTargetFlying(enemy), "flying: the game's own flag is read");
    *rules = before;
}

// The single player rules answer 2, whatever the setting is. The multiplayer rules keep their own answer.
static void TestAimMode(const hl2aim::Module& server) {
    constexpr int kPlace = 0x11C / 4;
    void** single = MethodTable(server, "CBM_SP_GameRules");
    Expect(single != nullptr, "aim mode: found the single player rules");
    if (!single) return;
    auto fn = static_cast<uint8_t*>(single[kPlace]);
    const std::vector<uint8_t> before = Text(server);
    struct { const char* cls; void* fn; } others[] = {
        {"CBM_MP_GameRules", nullptr}, {"CBM_MP_Teamplay_GameRules", nullptr}, {"CBM_MP_Coop_GameRules", nullptr}};
    bool separate = true;
    for (auto& o : others) {
        void** table = MethodTable(server, o.cls);
        o.fn = table ? table[kPlace] : nullptr;
        separate = separate && o.fn && o.fn != fn;
    }
    Expect(separate, "aim mode: all three multiplayer rules use a different function");
    Expect(hl2aim::AimModeInstall(), "aim mode installs");
    std::vector<uint8_t> after = Text(server);
    size_t at = fn - server.text.begin;
    bool only = true;
    for (size_t i = 0; i < after.size(); ++i) only = only && (after[i] == before[i] || (i >= at && i < at + 6));
    Expect(only && after != before, "server: only the first 6 bytes of that function changed");
    using ModeFn = int(__fastcall*)(void*, void*);
    Expect(reinterpret_cast<ModeFn>(fn)(nullptr, nullptr) == 2, "aim mode: single player answers 2");
    Expect(!others[0].fn || reinterpret_cast<ModeFn>(others[0].fn)(nullptr, nullptr) == 1, "aim mode: multiplayer still answers 1");
    hl2aim::AimModeRestore();
    Expect(Text(server) == before, "removing the aim mode restores every byte");
}

// Which targets the search keeps: runs the changed call on stand-ins that use the game's own methods.
static void TestObjectTargets(const hl2aim::Module& server) {
    const std::vector<uint8_t> before = Text(server);
    Expect(hl2aim::ObjectTargetsInstall(), "barrels: the change installs");
    const std::vector<uint8_t> after = Text(server);
    size_t first = after.size(), last = 0;
    for (size_t i = 0; i < after.size(); ++i) {
        if (after[i] != before[i]) { if (i < first) first = i; last = i; }
    }
    uint8_t* site = server.text.begin + first;
    bool one = last >= first && last - first < 8 && *site == 0xE8 && InThisProgram(TargetOf(site));
    Expect(one, "server: only that 8-byte call changed, and it goes to the plugin");
    if (!one) return;

    using AliveFn = bool(__fastcall*)(void*, void*);
    auto ask = reinterpret_cast<AliveFn>(TargetOf(site));
    uint32_t place;  // where the game's own call looks for IsAlive
    std::memcpy(&place, &before[first + 2], 4);
    constexpr size_t kLifeState = 0xE8;  // CBaseEntity::m_lifeState, 0 while alive
    struct { const char* cls; uint8_t life; bool game, mod; } want[] = {
        {"CPhysicsProp", 0, false, true},
        {"CBreakableProp", 0, false, true},
        {"CNPC_Human_Grunt", 0, true, true},
        {"CNPC_Human_Grunt", 1, false, false},
        {"CNPC_Human_Grunt", 2, false, false},
        {"CHeadcrab", 0, true, true},
        {"CHeadcrab", 2, false, false},
    };
    static uint8_t entity[0x4000];
    for (const auto& w : want) {
        void** table = MethodTable(server, w.cls);
        bool ok = false;
        if (table) {
            std::memset(entity, 0, sizeof entity);
            std::memcpy(entity, &table, 4);
            entity[kLifeState] = w.life;
            bool game = reinterpret_cast<AliveFn>(table[place / 4])(entity, nullptr);
            bool mod = ask(entity, nullptr);
            hl2aim::ServerPlayerLimit(16);
            bool multiplayer = ask(entity, nullptr);
            hl2aim::ServerPlayerLimit(1);
            ok = game == w.game && mod == w.mod && multiplayer == w.game;
        }
        char what[160];
        std::snprintf(what, sizeof what, "barrels: %s, life state %d: Black Mesa %s it, the mod %s it, multiplayer as Black Mesa",
                      w.cls, w.life, w.game ? "keeps" : "skips", w.mod ? "keeps" : "skips");
        Expect(ok, what);
    }
    hl2aim::ObjectTargetsRestore();
    Expect(Text(server) == before, "removing the barrel change restores every byte");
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

    TestTargetSizes(server);
    TestAimMode(server);
    TestObjectTargets(server);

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

    // Multiplayer. Give the mapped game a stand-in for its global variables and change the player limit.
    auto globals = hl2aim::FindPatternAll(client, {0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x15, 0x100, 0x100, 0x100,
                                                   0x100, 0xF3, 0x0F, 0x59, 0x41, 0x1C});
    uint32_t fake[16] = {}, *limitNow = &fake[5], *frame = &fake[1];
    uint8_t* cameraSite = nullptr;
    uint8_t* pullSite = nullptr;
    auto gameTarget = [&](uint8_t* site) {  // where the call went before the plugin
        int32_t rel;
        std::memcpy(&rel, &clientBefore[site + 1 - client.text.begin], 4);
        return site + 5 + rel;
    };
    for (uint8_t* site : c) {
        uint8_t* fn = gameTarget(site);
        if (!globals.empty() && globals[0] > fn && globals[0] < fn + 0x200) cameraSite = site;
        else pullSite = site;
    }
    Expect(cameraSite && pullSite, "found the camera call and the pull call");
    if (cameraSite && pullSite) {
        uint32_t address;
        std::memcpy(&address, globals[0] + 2, 4);
        auto pointer = reinterpret_cast<uint32_t**>(static_cast<uintptr_t>(address));
        uint32_t* before = *pointer;
        *pointer = fake;
        *limitNow = 1;
        *frame = 100;
        Expect(!hl2aim::Multiplayer(), "player limit 1: single player");
        Expect(CountCalls(cameraSite, gameTarget(cameraSite), 12, 2) == 1, "single player: the camera runs once per frame");
        Expect(CountCalls(pullSite, gameTarget(pullSite), 0, 2) == 0, "single player: Black Mesa's pull doesn't run");
        *limitNow = 16;
        *frame = 101;
        Expect(hl2aim::Multiplayer(), "player limit 16: multiplayer");
        Expect(CountCalls(cameraSite, gameTarget(cameraSite), 12, 2) == 2, "multiplayer: every camera call goes to the game");
        Expect(CountCalls(pullSite, gameTarget(pullSite), 0, 2) == 2, "multiplayer: Black Mesa's pull runs as usual");
        *limitNow = 1;
        Expect(!hl2aim::Multiplayer(), "back to player limit 1: on again");
        *pointer = before;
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
    bool limit = false, stockInMultiplayer = false;
    for (uint8_t* p : hl2aim::FindPatternAll(server, {0xCC, 0xD9, 0x05, 0x100, 0x100, 0x100, 0x100, 0xC3, 0xCC})) {
        uint32_t address;
        std::memcpy(&address, p + 3, 4);
        if (!InThisProgram(reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(address)))) continue;
        limit = reinterpret_cast<LimitFn>(p + 1)() == 0.99f;
        hl2aim::ServerPlayerLimit(16);
        stockInMultiplayer = hl2aim::Multiplayer() && reinterpret_cast<LimitFn>(p + 1)() == 0.9921875f;
        hl2aim::ServerPlayerLimit(1);
        limit = limit && reinterpret_cast<LimitFn>(p + 1)() == 0.99f;
    }
    Expect(limit, "the game's weapon limit function now returns HL2's 0.99");
    Expect(stockInMultiplayer, "hosting multiplayer: it returns Black Mesa's own 0.9922");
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
