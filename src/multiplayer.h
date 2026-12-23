// The mod is for single player. In a multiplayer game every part of it steps aside and Black Mesa runs its own code.
//
// Both sides are checked, the way Black Mesa itself does it (player limit 1 means single player): the client's limit
// covers joining someone else's server, the server's covers hosting one.
#pragma once

namespace hl2aim {

// True while the current game allows more than one player. Asked on every call of every hook.
bool Multiplayer();

// The player limit of the server running in this game, reported when a level starts.
void ServerPlayerLimit(int players);

} // namespace hl2aim
