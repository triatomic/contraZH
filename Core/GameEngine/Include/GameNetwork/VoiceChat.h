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

private:
	VoiceChatState *m_state;
};

extern VoiceChat *TheVoiceChat;
