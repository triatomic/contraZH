#pragma once

// The fork's voice chat over the GenOnline peer mesh. Official clients drop the channel.

#include "GameNetwork/VoiceChat.h"

class GameInfo;

// Far above the channels GenOnline uses, so a channel it adds later cannot collide.
#define GENONLINE_FORK_VOICE_CHANNEL 0xC7

// The lobby or match game while its mesh exists, else null.
GameInfo *GenOnlineForkVoiceGame();

// The user id of the human in the slot, -1 for any other slot.
VoicePeerID GenOnlineForkVoiceUserOfSlot(const GameInfo *game, Int slot);

// Sends one unreliable voice packet over the pair connection. FALSE while the pair is not connected.
Bool GenOnlineForkVoiceSend(VoicePeerID userID, const UnsignedByte *data, Int len);

// A frame of the voice channel arrived from the user.
void GenOnlineForkVoiceReceive(VoicePeerID userID, const UnsignedByte *data, Int len);
