// Black Mesa's aim assist mode, sk_autoaim_mode: 1 by default, 2 is the counterpart of HL2's Enhanced.
//
// In mode 1 Black Mesa doesn't mark explosive barrels as targets when they are created, gives most enemies half their
// size, and refuses wide targets when you look down. HL2 Enhanced does none of that. The setting itself is left alone,
// because Black Mesa would save it: instead the game's single player rules always answer 2 while the mod is loaded. The
// multiplayer rules have their own function, which always answers 1 and is not touched.
#pragma once

namespace hl2aim {

bool AimModeInstall();  // true once the single player rules answer 2
void AimModeRestore();
bool AimModeInstalled();

} // namespace hl2aim
