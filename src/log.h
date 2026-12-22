// Console output through tier0's exported Msg/Warning (no Source SDK needed).
#pragma once

namespace hl2aim {

void LogInit();
void Log(const char* fmt, ...);
void LogWarn(const char* fmt, ...);

} // namespace hl2aim
