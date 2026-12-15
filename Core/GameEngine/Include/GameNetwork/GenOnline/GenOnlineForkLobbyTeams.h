#pragma once

// The online service has no random team. A slot on Random has no team there, the players share the choice over the peer mesh,
// and the host draws the teams when the match starts. The service then holds every drawn team, so all clients play the same ones.

#include "GameNetwork/NetworkDefs.h"

class GameInfo;
struct LobbyMemberEntry;

// The next value after the fork's colour channel.
#define GENONLINE_FORK_TEAM_CHANNEL 0xC9

// Keeps and shares a Random choice, and returns the team to send to the service.
Int ForkLobbyTeamPick(Int slot, Int team);

// The team the lobby shows for a member: SLOT_TEAM_RANDOM, -1 for none, or a team below teamCount.
Int ForkLobbyTeamOf(const LobbyMemberEntry &member, Int teamCount);

// Draws the teams of the slots on Random. TRUE when there are any, and the update then sends the start request.
Bool ForkLobbyTeamsHoldStart();

// Repeats the local choice every second and finishes a held start. Runs every lobby menu update. TRUE when a held start gave up.
Bool ForkLobbyTeamsUpdate();

// Gives the slots the teams the service holds, for the launch.
void ForkLobbyTeamsApply(GameInfo *game);

// A frame of the team channel arrived from the user.
void ForkLobbyTeamsReceive(int64_t userID, const UnsignedByte *data, Int len);
