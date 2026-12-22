// Log lines go to the game's console (through tier0's exported Msg/Warning, no Source SDK needed) and to
// hl2aim.log next to the plugin. The log never contains names or folder paths.
#pragma once

#include <string>

namespace hl2aim {

void LogInit();                    // finds the console functions and starts a new hl2aim.log
void LogSystem();                  // date, and whether this is Windows or Proton
void LogModule(const char* name);  // which build of a game file is running
void Log(const char* fmt, ...);
void LogWarn(const char* fmt, ...);
void LogFileOnly(const char* fmt, ...);  // hl2aim.log but not the console

std::string PluginFolder();  // the folder this DLL is in, with a trailing backslash; "" if unknown

} // namespace hl2aim
