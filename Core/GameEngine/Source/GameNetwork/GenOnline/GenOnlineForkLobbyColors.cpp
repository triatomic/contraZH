#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineForkLobbyColors.h"

#include "Common/MultiplayerSettings.h"
#include "Common/Recorder.h"
#include "GameLogic/GameMode.h"
#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineSlotValidation.h"
#include "GameNetwork/GenOnline/NetworkMesh.h"

enum
{
	ONLINE_SERVICE_COLOR_COUNT = 12,
	SEND_INTERVAL_MS = 1000,
	NO_COLOR = 0xFF,
};

static std::map<int64_t, Int> s_playerColors;
static Int s_aiColors[MAX_SLOTS];
static int64_t s_colorsLobbyID = -1;
static UnsignedInt s_lastSendTime = 0;

int64_t ForkLobbyLocalUserID()
{
	GenOnlineAuthInterface *auth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	return auth != nullptr ? auth->GetUserID() : -1;
}

// The lobby the colours belong to, with the colours of an earlier lobby cleared; null outside a lobby
static GenOnlineLobbyInterface *colorLobby()
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || !lobby->IsInLobby())
	{
		// Rejoining the same lobby starts with no colours.
		s_colorsLobbyID = -1;
		return nullptr;
	}

	const int64_t lobbyID = lobby->GetCurrentLobby().lobbyID;
	if (lobbyID != s_colorsLobbyID)
	{
		s_playerColors.clear();
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			s_aiColors[i] = -1;
		}
		s_colorsLobbyID = lobbyID;
	}
	return lobby;
}

static Int playerColor(int64_t userID)
{
	std::map<int64_t, Int>::const_iterator it = s_playerColors.find(userID);
	return it != s_playerColors.end() ? it->second : -1;
}

static UnsignedByte colorToByte(Int color)
{
	return color >= 0 ? (UnsignedByte)color : (UnsignedByte)NO_COLOR;
}

static Int byteToColor(UnsignedByte value)
{
	return value >= ONLINE_SERVICE_COLOR_COUNT && value < TheMultiplayerSettings->getNumColors() ? value : -1;
}

void ForkLobbySendToPeers(const uint8_t *frame, size_t length)
{
	NetworkMesh *mesh = GenOnlineServicesManager::GetNetworkMesh();
	if (mesh == nullptr)
	{
		return;
	}

	std::map<int64_t, PlayerConnection> &connections = mesh->GetAllConnections();
	for (std::map<int64_t, PlayerConnection>::iterator it = connections.begin(); it != connections.end(); ++it)
	{
		if (it->second.m_State == EConnectionState::CONNECTED_DIRECT && it->second.CanSend())
		{
			it->second.SendFramed(frame, length, k_nSteamNetworkingSend_ReliableNoNagle);
		}
	}
}

// Byte 0 is the sender's own colour. The host adds one byte per slot for the AI players.
static void sendColors(GenOnlineLobbyInterface *lobby)
{
	s_lastSendTime = timeGetTime();

	uint8_t frame[2 + MAX_SLOTS];
	size_t length = 2;
	frame[0] = GENONLINE_FORK_COLOR_CHANNEL;
	frame[1] = colorToByte(playerColor(ForkLobbyLocalUserID()));
	if (lobby->IsHost())
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			frame[length++] = colorToByte(s_aiColors[i]);
		}
	}
	ForkLobbySendToPeers(frame, length);
}

Int ForkLobbyColorPick(Int slot, Int color)
{
	GenOnlineLobbyInterface *lobby = colorLobby();
	if (lobby == nullptr)
	{
		return color;
	}

	const std::vector<LobbyMemberEntry> &members = lobby->GetCurrentLobby().members;
	for (size_t i = 0; i < members.size(); ++i)
	{
		const LobbyMemberEntry &member = members[i];
		if (!member.HasValidSlot() || member.m_SlotIndex != slot)
		{
			continue;
		}

		const Int shared = color >= ONLINE_SERVICE_COLOR_COUNT ? color : -1;
		const Int serviceColor = shared >= 0 ? -1 : color;
		if (member.IsHuman())
		{
			s_playerColors[member.user_id] = shared;
		}
		else
		{
			s_aiColors[slot] = shared;
		}
		sendColors(lobby);

		// The service may report no change here, so the lobby redraws by itself.
		if (member.color == serviceColor)
		{
			lobby->RequestRestoreFromCurrentLobby();
		}
		return serviceColor;
	}
	return color;
}

Int ForkLobbyColorOf(const LobbyMemberEntry &member)
{
	const Int color = GenOnlineSlotValueOrUnset(member.color, TheMultiplayerSettings->getNumColors());
	if (color >= 0 || !member.HasValidSlot() || colorLobby() == nullptr)
	{
		return color;
	}
	return member.IsHuman() ? playerColor(member.user_id) : s_aiColors[member.m_SlotIndex];
}

void ForkLobbyColorsUpdate()
{
	GenOnlineLobbyInterface *lobby = colorLobby();
	if (lobby == nullptr || TheGenOnlineGame == nullptr || timeGetTime() - s_lastSendTime < SEND_INTERVAL_MS)
	{
		return;
	}

	// A slot without an AI gives up its colour, or the next AI in it would inherit that.
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGenOnlineGame->getConstSlot(i);
		if (slot == nullptr || !slot->isAI())
		{
			s_aiColors[i] = -1;
		}
	}
	sendColors(lobby);
}

void ForkLobbyColorsReceive(int64_t userID, const UnsignedByte *data, Int len)
{
	GenOnlineLobbyInterface *lobby = colorLobby();
	if (lobby == nullptr || len < 1 || TheGenOnlineGame == nullptr || TheGenOnlineGame->isGameInProgress())
	{
		return;
	}

	Bool changed = FALSE;
	const Int ownColor = byteToColor(data[0]);
	if (playerColor(userID) != ownColor)
	{
		s_playerColors[userID] = ownColor;
		changed = TRUE;
	}

	if (len == 1 + MAX_SLOTS && userID == lobby->GetCurrentLobby().owner)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const Int aiColor = byteToColor(data[1 + i]);
			if (s_aiColors[i] != aiColor)
			{
				s_aiColors[i] = aiColor;
				changed = TRUE;
			}
		}
	}

	if (changed)
	{
		lobby->RequestRestoreFromCurrentLobby();
	}
}

Bool ForkLobbyColorsApply(const GameInfo *game)
{
	if (game == nullptr)
	{
		return FALSE;
	}
	if (TheRecorder != nullptr && TheRecorder->isPlaybackMode())
	{
		return TheRecorder->getGameMode() == GAME_INTERNET;
	}
	return game == TheGenOnlineGame;
}

void ForkLobbyColorsHold(Int colors[MAX_SLOTS], Int held[MAX_SLOTS])
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		held[i] = -1;
		if (colors[i] >= ONLINE_SERVICE_COLOR_COUNT)
		{
			held[i] = colors[i];
			colors[i] = -1;
		}
	}
}

void ForkLobbyColorsRestore(Int colors[MAX_SLOTS], const Int held[MAX_SLOTS])
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		// An empty slot drew nothing.
		if (held[i] < 0 || colors[i] < 0)
		{
			continue;
		}

		for (Int j = 0; j < MAX_SLOTS; ++j)
		{
			if (colors[j] == held[i])
			{
				colors[j] = colors[i];
				break;
			}
		}
		colors[i] = held[i];
	}
}
