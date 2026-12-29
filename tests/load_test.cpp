// Loads the built hl2aim.dll the way the game does, with a stand-in engine, and checks the log file and that
// cfg\hl2aim.cfg is run once. No game files needed. Build and run: tests\run_load_test.cmd
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static int g_failures = 0;
static std::vector<std::string> g_commands;
static void* g_slots[64];
static void** g_engine = g_slots;

static void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

static void __cdecl Record(const char* command) { g_commands.push_back(command); }

static void* __cdecl EngineFactory(const char* name, int*) {
    return std::strcmp(name, "VEngineServer022") == 0 ? &g_engine : nullptr;
}

static std::string ReadAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

static void WriteOld(const std::string& path, const char* text) {  // a log from 2026-01-02 03:04:05
    { std::ofstream(path, std::ios::binary) << text; }
    SYSTEMTIME t{2026, 1, 0, 2, 3, 4, 5, 0};
    FILETIME local, utc;
    SystemTimeToFileTime(&t, &local);
    LocalFileTimeToFileTime(&local, &utc);
    HANDLE f = CreateFileA(path.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, 0, nullptr);
    SetFileTime(f, nullptr, nullptr, &utc);
    CloseHandle(f);
}

struct Plugin {  // the first methods of IServerPluginCallbacks, in order
    virtual bool Load(void* engineFactory, void* gameFactory) = 0;
    virtual void Unload() = 0;
    virtual void Pause() = 0;
    virtual void UnPause() = 0;
    virtual const char* GetPluginDescription() = 0;
    virtual void LevelInit(const char* map) = 0;
    virtual void ServerActivate(void* edicts, int edictCount, int playerLimit) = 0;
    virtual void GameFrame(bool simulating) = 0;
};

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string root = argv[1];  // a scratch copy of bms, with addons\hl2aim.dll and cfg\hl2aim.cfg
    const std::string log = root + "\\addons\\hl2aim.log";

    // The start of the engine's own ServerCommand, then: push esi; mov eax, Record; call eax; add esp, 4; return.
    auto code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!code) return 1;
    uint8_t body[] = {0x55, 0x8B, 0xEC, 0x56, 0x8B, 0x75, 0x08, 0x85, 0xF6, 0x75, 0x00, 0x56, 0xB8, 0, 0, 0, 0,
                      0xFF, 0xD0, 0x83, 0xC4, 0x04, 0x5E, 0x5D, 0xC2, 0x04, 0x00};
    uint32_t record = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&Record));
    std::memcpy(body + 13, &record, 4);
    std::memcpy(code, body, sizeof body);
    g_slots[36] = code;

    // Two old logs with the same time, and one already kept under that name.
    const std::string kept = root + "\\addons\\hl2aim_logs\\hl2aim_2026-01-02_03-04-05";
    CreateDirectoryA((root + "\\addons\\hl2aim_logs").c_str(), nullptr);
    for (const char* end : {"_2.log", "_3.log"}) DeleteFileA((kept + end).c_str());
    WriteOld(kept + ".log", "kept before");
    WriteOld(root + "\\addons\\hl2aim_previous.log", "the one before");
    WriteOld(log, "the last one");

    HMODULE dll = LoadLibraryA((root + "\\addons\\hl2aim.dll").c_str());
    Expect(dll != nullptr, "the plugin loads");
    if (!dll) return 1;
    using Factory = void*(__cdecl*)(const char*, int*);
    auto create = reinterpret_cast<Factory>(GetProcAddress(dll, "CreateInterface"));
    auto plugin = create ? static_cast<Plugin*>(create("ISERVERPLUGINCALLBACKS003", nullptr)) : nullptr;
    Expect(plugin != nullptr, "the game's plugin interface is there");
    if (!plugin) return 1;
    Expect(plugin->Load(reinterpret_cast<void*>(&EngineFactory), nullptr), "Load succeeds");
    Expect(g_commands.empty(), "no command is run at startup");
    Expect(ReadAll(kept + ".log") == "kept before", "a log that was already kept isn't replaced");
    Expect(ReadAll(kept + "_2.log") == "the one before" && ReadAll(kept + "_3.log") == "the last one",
           "both old logs are kept, named after their time");
    Expect(ReadAll(root + "\\addons\\hl2aim_previous.log").empty() && ReadAll(log).find("the last one") == std::string::npos,
           "and the new log starts empty");
    plugin->LevelInit("test");
    plugin->ServerActivate(nullptr, 0, 1);
    Expect(ReadAll(log).find("the mod is off") == std::string::npos, "single player: the mod stays on");
    plugin->ServerActivate(nullptr, 0, 16);
    Expect(ReadAll(log).find("Multiplayer: the mod is off.") != std::string::npos, "a 16-player game: the mod is off");
    plugin->ServerActivate(nullptr, 0, 1);
    Expect(ReadAll(log).find("Single player: the mod is on again.") != std::string::npos, "back in single player: on again");
    plugin->LevelInit("test2");
    for (int i = 0; i < 3; ++i) plugin->GameFrame(true);  // no player yet: nothing to warn about
    Expect(g_commands.size() == 1 && g_commands[0] == "exec hl2aim.cfg\n", "hl2aim.cfg is run once, on the first map");

    std::string text = ReadAll(log);
    std::printf("--- hl2aim.log\n%s---\n", text.c_str());
    Expect(text.find("loading") != std::string::npos && text.find("Running on") != std::string::npos, "the log is written");
    Expect(text.find("Reticle: HL2's desktop size x 1.00") != std::string::npos, "the reticle settings are read");
    Expect(text.find("Beeps: on for low ammo, HL2's volume x 1.00") != std::string::npos, "the beep's settings are read");
    Expect(text.find("Level test2.") != std::string::npos, "each level is noted");
    Expect(text.find(":\\") == std::string::npos && text.find("Users") == std::string::npos, "the log has no folder paths");
    plugin->Unload();
    FreeLibrary(dll);

    // Another program holds the log so it can't be moved: the next session must add to it, not replace it.
    text = ReadAll(log);
    HANDLE held = CreateFileA(log.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    dll = LoadLibraryA((root + "\\addons\\hl2aim.dll").c_str());
    create = dll ? reinterpret_cast<Factory>(GetProcAddress(dll, "CreateInterface")) : nullptr;
    plugin = create ? static_cast<Plugin*>(create("ISERVERPLUGINCALLBACKS003", nullptr)) : nullptr;
    bool again = held != INVALID_HANDLE_VALUE && plugin && plugin->Load(reinterpret_cast<void*>(&EngineFactory), nullptr);
    std::string both = ReadAll(log);
    Expect(again && both.size() > text.size() && both.compare(0, text.size(), text) == 0, "a log that can't be moved is added to, not lost");
    if (plugin) plugin->Unload();
    CloseHandle(held);
    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
