#include "log.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>

namespace hl2aim {
namespace {

using MsgFn = void(__cdecl*)(const char* fmt, ...);
MsgFn g_msg = nullptr;
MsgFn g_warn = nullptr;

void Emit(MsgFn fn, const char* fmt, va_list args) {
    char buf[1024];
    int n = std::snprintf(buf, sizeof(buf), "[HL2 Aim] ");
    std::vsnprintf(buf + n, sizeof(buf) - n, fmt, args);
    if (fn) {
        fn("%s\n", buf);
    } else {
        OutputDebugStringA(buf);
        OutputDebugStringA("\n");
    }
}

} // namespace

void LogInit() {
    if (HMODULE tier0 = GetModuleHandleA("tier0.dll")) {
        g_msg = reinterpret_cast<MsgFn>(GetProcAddress(tier0, "Msg"));
        g_warn = reinterpret_cast<MsgFn>(GetProcAddress(tier0, "Warning"));
    }
    if (!g_warn) g_warn = g_msg;
}

void Log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Emit(g_msg, fmt, args);
    va_end(args);
}

void LogWarn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Emit(g_warn, fmt, args);
    va_end(args);
}

} // namespace hl2aim
