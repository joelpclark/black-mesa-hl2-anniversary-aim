// Log lines go to the game's console (through tier0's exported Msg/Warning, no Source SDK needed) and to
// hl2aim.log next to the plugin. Older logs are kept in hl2aim_logs. The log never contains names or folder paths.
#pragma once

#include <string>

namespace hl2aim {

void LogInit();                    // finds the console functions, files the last log away and starts a new one
void LogSystem();                  // date, and whether this is Windows or Proton
void LogModule(const char* name);  // which build of a game file is running
void Log(const char* fmt, ...);
void LogWarn(const char* fmt, ...);
void LogFileOnly(const char* fmt, ...);  // hl2aim.log but not the console

std::string PluginFolder();  // the folder this DLL is in, with a trailing backslash; "" if unknown

} // namespace hl2aim
