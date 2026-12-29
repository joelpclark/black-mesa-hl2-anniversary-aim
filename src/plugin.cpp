// Source engine server plugin entry point. The engine loads us from bms/addons/hl2aim.vdf.
//
// We don't use the Source SDK: the engine only needs CreateInterface to hand back an object whose
// vtable matches IServerPluginCallbacks (version 3, as in Source SDK 2013). Every method must keep the
// exact parameter list, because __thiscall callees pop their own arguments.

#include "aim_assist.h"
#include "aim_limit.h"
#include "aim_mode.h"
#include "beeps.h"
#include "bullet_bend.h"
#include "camera_fix.h"
#include "log.h"
#include "multiplayer.h"
#include "object_targets.h"
#include "play_log.h"
#include "reticle.h"
#include "user_config.h"
#include "version.h"

#include <windows.h>
#include <cstring>

namespace {

using hl2aim::CreateInterfaceFn;
enum PluginResult { PLUGIN_CONTINUE = 0, PLUGIN_OVERRIDE, PLUGIN_STOP };

struct edict_t;
class CCommand;

void TryInstall() {
    if (!hl2aim::CameraFixInstalled()) hl2aim::CameraFixInstall();
    if (!hl2aim::MagnetismRemoved()) hl2aim::MagnetismRemoveInstall();
    if (!hl2aim::BulletBendInstalled()) hl2aim::BulletBendInstall();
    if (!hl2aim::AimLimitInstalled()) hl2aim::AimLimitInstall();
    if (!hl2aim::AimModeInstalled()) hl2aim::AimModeInstall();
    if (!hl2aim::ObjectTargetsInstalled()) hl2aim::ObjectTargetsInstall();
    if (!hl2aim::ReticleInstalled()) hl2aim::ReticleInstall();
}

void RemoveAll() {
    hl2aim::ReticleRestore();
    hl2aim::ObjectTargetsRestore();
    hl2aim::AimModeRestore();
    hl2aim::AimLimitRestore();
    hl2aim::BulletBendRestore();
    hl2aim::MagnetismRestore();
    hl2aim::CameraFixRemove();
}

class Plugin {
public:
    virtual bool Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn /*gameServerFactory*/) {
        hl2aim::LogInit();
        hl2aim::Log("%s v%s loading.", HL2AIM_NAME, HL2AIM_VERSION);
        hl2aim::LogSystem();
        hl2aim::UserConfigInit(interfaceFactory);
        TryInstall();  // client.dll may not be loaded yet; LevelInit retries
        hl2aim::BeepsStart();
        return true;
    }
    virtual void Unload() {
        hl2aim::PlayLogFlush();
        RemoveAll();
    }
    virtual void Pause() { RemoveAll(); }
    virtual void UnPause() { TryInstall(); }
    virtual const char* GetPluginDescription() { return HL2AIM_NAME " v" HL2AIM_VERSION; }
    virtual void LevelInit(const char* mapName) {
        TryInstall();
        if (!m_levelSeen) {
            for (const char* name : {"engine.dll", "client.dll", "server.dll"}) hl2aim::LogModule(name);
            m_levelSeen = true;
        }
        hl2aim::LogFileOnly("Level %s.", mapName ? mapName : "?");
        hl2aim::UserConfigRunOnce();
        hl2aim::ReticleNewLevel();
        hl2aim::BeepsNewLevel();
    }
    virtual void ServerActivate(edict_t* /*edicts*/, int /*edictCount*/, int clientMax) {
        hl2aim::ServerPlayerLimit(clientMax);
    }
    virtual void GameFrame(bool simulating) {
        if (simulating) hl2aim::BeepsFrame();  // not while paused
    }
    virtual void LevelShutdown() { hl2aim::PlayLogFlush(); }
    virtual void ClientActive(edict_t* /*entity*/) {}
    virtual void ClientDisconnect(edict_t* /*entity*/) {}
    virtual void ClientPutInServer(edict_t* /*entity*/, const char* /*playerName*/) {}
    virtual void SetCommandClient(int /*index*/) {}
    virtual void ClientSettingsChanged(edict_t* /*edict*/) {}
    virtual PluginResult ClientConnect(bool* /*allow*/, edict_t* /*entity*/, const char* /*name*/,
                                       const char* /*address*/, char* /*reject*/, int /*maxRejectLen*/) {
        return PLUGIN_CONTINUE;
    }
    virtual PluginResult ClientCommand(edict_t* /*entity*/, const CCommand& /*args*/) { return PLUGIN_CONTINUE; }
    virtual PluginResult NetworkIDValidated(const char* /*userName*/, const char* /*networkId*/) {
        return PLUGIN_CONTINUE;
    }
    virtual void OnQueryCvarValueFinished(int /*cookie*/, edict_t* /*player*/, int /*status*/,
                                          const char* /*cvarName*/, const char* /*cvarValue*/) {}
    virtual void OnEdictAllocated(edict_t* /*edict*/) {}
    virtual void OnEdictFreed(const edict_t* /*edict*/) {}

private:
    bool m_levelSeen = false;
};

Plugin g_plugin;

} // namespace

extern "C" __declspec(dllexport) void* __cdecl CreateInterface(const char* name, int* returnCode) {
    if (name && (std::strcmp(name, "ISERVERPLUGINCALLBACKS003") == 0)) {
        if (returnCode) *returnCode = 0;  // IFACE_OK
        return &g_plugin;
    }
    if (returnCode) *returnCode = 1;  // IFACE_FAILED
    return nullptr;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
