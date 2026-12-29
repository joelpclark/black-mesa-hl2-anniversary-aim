#include "log.h"

#include <windows.h>
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace hl2aim {
namespace {

using MsgFn = void(__cdecl*)(const char* fmt, ...);
MsgFn g_msg = nullptr;
MsgFn g_warn = nullptr;
FILE* g_file = nullptr;

void Emit(bool console, MsgFn fn, const char* level, const char* fmt, va_list args) {
    char buf[1024];
    int n = std::snprintf(buf, sizeof(buf), "[HL2 Aim] ");
    std::vsnprintf(buf + n, sizeof(buf) - n, fmt, args);
    if (console && fn) {
        fn("%s\n", buf);
    } else if (console) {
        OutputDebugStringA(buf);
        OutputDebugStringA("\n");
    }
    if (g_file) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        std::fprintf(g_file, "%02d:%02d:%02d %s%s\n", t.wHour, t.wMinute, t.wSecond, level, buf + n);
        std::fflush(g_file);  // keep every line even if the game crashes
    }
}

// Moves an old log to hl2aim_logs, named after the time of its last line. Never replaces a file. If the move fails, the
// old log stays where it is.
void KeepLog(const std::string& dir, const char* name) {
    const std::string from = dir + name;
    WIN32_FILE_ATTRIBUTE_DATA info;
    FILETIME local;
    SYSTEMTIME t;
    if (!GetFileAttributesExA(from.c_str(), GetFileExInfoStandard, &info)) return;
    if (!FileTimeToLocalFileTime(&info.ftLastWriteTime, &local) || !FileTimeToSystemTime(&local, &t)) return;

    const std::string folder = dir + "hl2aim_logs";
    CreateDirectoryA(folder.c_str(), nullptr);
    char stamp[64];
    std::snprintf(stamp, sizeof stamp, "\\hl2aim_%04d-%02d-%02d_%02d-%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour,
                  t.wMinute, t.wSecond);
    std::string to = folder + stamp + ".log";
    for (int i = 2; !MoveFileA(from.c_str(), to.c_str()); ++i) {
        if (GetLastError() != ERROR_ALREADY_EXISTS || i > 99) return;
        to = folder + stamp + "_" + std::to_string(i) + ".log";
    }
}

} // namespace

std::string PluginFolder() {
    HMODULE self = nullptr;
    char path[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<const char*>(&PluginFolder), &self)) return "";
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return "";
    char* slash = std::strrchr(path, '\\');
    return slash ? std::string(path, slash + 1) : "";
}

void LogInit() {
    if (HMODULE tier0 = GetModuleHandleA("tier0.dll")) {
        g_msg = reinterpret_cast<MsgFn>(GetProcAddress(tier0, "Msg"));
        g_warn = reinterpret_cast<MsgFn>(GetProcAddress(tier0, "Warning"));
    }
    if (!g_warn) g_warn = g_msg;

    std::string dir = PluginFolder();
    if (g_file || dir.empty()) return;
    KeepLog(dir, "hl2aim_previous.log");  // from versions that only kept one old log
    KeepLog(dir, "hl2aim.log");
    // Appends, so a log that couldn't be moved isn't lost. Other programs can read it while the game runs.
    g_file = _fsopen((dir + "hl2aim.log").c_str(), "a", _SH_DENYNO);
}

void LogSystem() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    Log("Date %04d-%02d-%02d.", t.wYear, t.wMonth, t.wDay);
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    using WineVersionFn = const char*(__cdecl*)();
    auto wine = ntdll ? reinterpret_cast<WineVersionFn>(GetProcAddress(ntdll, "wine_get_version")) : nullptr;
    if (wine) Log("Running on Proton/Wine %s.", wine());
    else Log("Running on Windows.");
}

void LogModule(const char* name) {
    auto base = reinterpret_cast<const unsigned char*>(GetModuleHandleA(name));
    if (!base) {
        Log("%s: not loaded yet.", name);
        return;
    }
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    Log("%s: build %08lX, size %lX.", name, nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
}

void Log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Emit(true, g_msg, "", fmt, args);
    va_end(args);
}

void LogWarn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Emit(true, g_warn, "WARNING ", fmt, args);
    va_end(args);
}

void LogFileOnly(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Emit(false, nullptr, "", fmt, args);
    va_end(args);
}

} // namespace hl2aim
