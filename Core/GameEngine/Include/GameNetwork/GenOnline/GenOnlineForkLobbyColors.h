#pragma once

// The online service holds only the first 12 colours of multiplayer.ini. It keeps a slot with a later colour on random, and the players share that colour over the peer mesh.

#include "GameNetwork/NetworkDefs.h"

class GameInfo;
struct LobbyMemberEntry;

// Far above the channels GenOnline uses, so a channel it adds later cannot collide.
#define GENONLINE_FORK_COLOR_CHANNEL 0xC8

// Keeps a colour the service cannot hold, shares it, and returns the colour to send to the service.
Int ForkLobbyColorPick(Int slot, Int color);

// The colour the lobby shows for a member, -1 for random.
Int ForkLobbyColorOf(const LobbyMemberEntry &member);

// Repeats the local picks every second, which covers newcomers and lost packets. Runs every lobby menu update.
void ForkLobbyColorsUpdate();

// The signed-in user, or -1.
int64_t ForkLobbyLocalUserID();

// Sends a fork frame, channel byte first, to every connected lobby player.
void ForkLobbySendToPeers(const uint8_t *frame, size_t length);

// A frame of the colour channel arrived from the user.
void ForkLobbyColorsReceive(int64_t userID, const UnsignedByte *data, Int len);

// TRUE for an online match and for a replay of one.
Bool ForkLobbyColorsApply(const GameInfo *game);

// The shared colours stay out of the random draw, so a client that missed one still draws the same logic random values.
void ForkLobbyColorsHold(Int colors[MAX_SLOTS], Int held[MAX_SLOTS]);

// Hands the held colours out after the draw. A slot that drew one of them takes the colour its owner drew.
void ForkLobbyColorsRestore(Int colors[MAX_SLOTS], const Int held[MAX_SLOTS]);
