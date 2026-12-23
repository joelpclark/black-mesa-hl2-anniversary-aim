#include "user_config.h"

#include "log.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>

namespace hl2aim {
namespace {

// IVEngineServer::ServerCommand(const char*), slot 36 in Black Mesa's engine.dll as in Source SDK 2013.
constexpr int kServerCommandSlot = 36;
constexpr uint8_t kServerCommandStart[] = {0x55, 0x8B, 0xEC, 0x56, 0x8B, 0x75, 0x08, 0x85, 0xF6, 0x75};
using ServerCommandFn = void(__thiscall*)(void* self, const char* command);

void* g_engine = nullptr;
bool g_done = false;

bool ConfigExists() {
    std::string dir = PluginFolder();
    return !dir.empty() && GetFileAttributesA((dir + "..\\cfg\\hl2aim.cfg").c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace

void UserConfigInit(CreateInterfaceFn engineFactory) {
    if (!engineFactory) return;
    for (const char* name : {"VEngineServer023", "VEngineServer022", "VEngineServer021"}) {
        g_engine = engineFactory(name, nullptr);
        if (g_engine) return;
    }
}

bool EngineCommand(const char* command) {
    void* fn = g_engine ? (*reinterpret_cast<void***>(g_engine))[kServerCommandSlot] : nullptr;
    if (!fn || std::memcmp(fn, kServerCommandStart, sizeof kServerCommandStart) != 0) return false;
    reinterpret_cast<ServerCommandFn>(fn)(g_engine, command);
    return true;
}

void UserConfigRunOnce() {
    if (g_done) return;
    g_done = true;
    if (!ConfigExists()) {
        Log("Settings: no cfg\\hl2aim.cfg, nothing to run.");
        return;
    }
    if (!EngineCommand("exec hl2aim.cfg\n")) {
        LogWarn("Settings: the engine's command function wasn't recognized. cfg\\hl2aim.cfg not run.");
        return;
    }
    Log("Settings: running cfg\\hl2aim.cfg.");
}

} // namespace hl2aim
