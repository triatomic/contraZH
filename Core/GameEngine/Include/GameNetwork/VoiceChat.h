#pragma once

// Peer to peer voice chat for LAN and GenOnline games. A client sends Opus frames straight to the players who may hear it.

#include "Lib/BaseType.h"

struct VoiceChatState;
class GameWindow;

typedef long long VoicePeerID;	///< the IP on LAN, the user id online

enum VoicePeerState CPP_11(: Int)
{
	VOICE_PEER_NONE,		///< nobody with voice chat sits in the slot
	VOICE_PEER_SILENT,
	VOICE_PEER_TALKING,
	VOICE_PEER_MUTED
};

class VoiceChat
{
public:
	VoiceChat();
	~VoiceChat();

	void update();	///< Call once per engine tick, in the shell too.
	void draw();		///< Lists the players who talk right now.

	void onPacket(VoicePeerID sender, const UnsignedByte *data, Int len);	///< A voice packet from the online mesh.

	void setLevels(Int receivePercent, Int transmitPercent, Bool micBoost);	///< Takes effect at once and saves nothing.
	void reloadLevels();							///< Reads the levels back from Options.ini.
	void setMicTest(Bool on);					///< Plays the microphone back to the local player and sends nothing. Ends unless set again every second.
	Bool isMicTest() const;
	Real getMicLevel() const;					///< 0 to 1 over the last 60 dB, 0 while the microphone is closed.

	VoicePeerState getPeerState(Int slot) const;
	void setPeerMuted(Int slot, Bool muted);	///< Stays with the player, also in later games, until the game closes.

private:
	VoiceChatState *m_state;
};

extern VoiceChat *TheVoiceChat;

/// A microphone button at the right end of a player's name field that mutes the player's voice. It shows only for a player with voice chat.
GameWindow *CreateVoiceMuteButton(GameWindow *nameField, Int slot);
void SetVoiceMuteButtonSlot(GameWindow *button, Int slot);
