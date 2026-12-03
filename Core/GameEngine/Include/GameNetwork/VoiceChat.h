#pragma once

// Peer to peer voice chat for LAN and GenOnline games. A client sends Opus frames straight to the players who may hear it.

#include "Lib/BaseType.h"

struct VoiceChatState;

typedef long long VoicePeerID;	///< the IP on LAN, the user id online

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

private:
	VoiceChatState *m_state;
};

extern VoiceChat *TheVoiceChat;
