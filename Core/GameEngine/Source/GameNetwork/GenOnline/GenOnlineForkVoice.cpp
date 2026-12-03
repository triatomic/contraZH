#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineForkVoice.h"

#if defined(RTS_VOICE_CHAT)

#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/NetworkMesh.h"

enum { MAX_VOICE_PACKET = 512 };

GameInfo *GenOnlineForkVoiceGame()
{
	if (GenOnlineServicesManager::GetNetworkMesh() == nullptr)
	{
		return nullptr;
	}
	return TheGenOnlineGame;
}

VoicePeerID GenOnlineForkVoiceUserOfSlot(const GameInfo *game, Int slot)
{
	return static_cast<const GenOnlineGame *>(game)->getUserOfSlot(slot);
}

Bool GenOnlineForkVoiceSend(VoicePeerID userID, const UnsignedByte *data, Int len)
{
	NetworkMesh *mesh = GenOnlineServicesManager::GetNetworkMesh();
	if (mesh == nullptr || len <= 0 || len > MAX_VOICE_PACKET)
	{
		return FALSE;
	}
	std::map<int64_t, PlayerConnection> &connections = mesh->GetAllConnections();
	std::map<int64_t, PlayerConnection>::iterator it = connections.find(userID);
	if (it == connections.end() || it->second.m_State != EConnectionState::CONNECTED_DIRECT || !it->second.CanSend())
	{
		return FALSE;
	}

	uint8_t frame[1 + MAX_VOICE_PACKET];
	frame[0] = GENONLINE_FORK_VOICE_CHANNEL;
	memcpy(frame + 1, data, len);
	return it->second.SendFramed(frame, len + 1, k_nSteamNetworkingSend_UnreliableNoNagle) == k_EResultOK;
}

void GenOnlineForkVoiceReceive(VoicePeerID userID, const UnsignedByte *data, Int len)
{
	if (TheVoiceChat != nullptr)
	{
		TheVoiceChat->onPacket(userID, data, len);
	}
}

#endif // RTS_VOICE_CHAT
