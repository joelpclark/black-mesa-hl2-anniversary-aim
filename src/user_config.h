// Optional settings: runs bms\cfg\hl2aim.cfg once per game start, when the first map loads (after the game has read
// its own config.cfg). Players who don't want those settings delete the file.
#pragma once

namespace hl2aim {

using CreateInterfaceFn = void*(__cdecl*)(const char* name, int* returnCode);

void UserConfigInit(CreateInterfaceFn engineFactory);
void UserConfigRunOnce();

// Runs a console command. False if the engine's function for that wasn't recognized.
bool EngineCommand(const char* command);

} // namespace hl2aim
