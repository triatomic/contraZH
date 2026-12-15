#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineForkLobbyTeams.h"

#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GenOnline/GenOnlineForkLobbyColors.h"
#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineSlotValidation.h"

enum
{
	FRAME_CHOICES = 0,
	FRAME_DRAW = 1,
	SEND_INTERVAL_MS = 1000,
	READY_WAIT_MS = 3000,
	START_WAIT_MS = 10000,
	NO_TEAM = 0xFF,
};

static std::set<int64_t> s_randomPlayers;
static Bool s_randomAI[MAX_SLOTS];
static int64_t s_teamsLobbyID = -1;
static UnsignedInt s_lastSendTime = 0;

// One seed per lobby, so a second Start with the same players keeps the drawn teams and nobody has to accept again
static UnsignedInt s_drawSeed = 0;
static Int s_draw[MAX_SLOTS];
static Bool s_startHeld = FALSE;
static UnsignedInt s_startHeldTime = 0;

// The drawn team of a local player who was ready, or -1
static Int s_readyTeam = -1;

// The lobby the choices belong to, with those of an earlier lobby cleared; null outside a lobby
static GenOnlineLobbyInterface *teamLobby()
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || !lobby->IsInLobby())
	{
		s_teamsLobbyID = -1;
		return nullptr;
	}

	const int64_t lobbyID = lobby->GetCurrentLobby().lobbyID;
	if (lobbyID != s_teamsLobbyID)
	{
		s_randomPlayers.clear();
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			s_randomAI[i] = FALSE;
		}
		s_startHeld = FALSE;
		s_readyTeam = -1;
		s_drawSeed = timeGetTime();
		s_teamsLobbyID = lobbyID;
	}
	return lobby;
}

static Bool isAI(const LobbyMemberEntry &member)
{
	return member.m_SlotState == SlotState::SLOT_EASY_AI || member.m_SlotState == SlotState::SLOT_MED_AI || member.m_SlotState == SlotState::SLOT_BRUTAL_AI;
}

static Bool isRandom(const LobbyMemberEntry &member)
{
	if (member.IsHuman())
	{
		return s_randomPlayers.find(member.user_id) != s_randomPlayers.end();
	}
	return isAI(member) && s_randomAI[member.m_SlotIndex];
}

static Bool isPlaying(const LobbyMemberEntry &member)
{
	return member.HasValidSlot() && (member.IsHuman() || isAI(member)) && member.side != PLAYERTEMPLATE_OBSERVER;
}

static Bool setRandomPlayer(int64_t userID, Bool random)
{
	if (random)
	{
		return s_randomPlayers.insert(userID).second;
	}
	return s_randomPlayers.erase(userID) > 0;
}

// One byte for the sender's own choice. The host adds one per slot for the AI players.
static void sendChoices(GenOnlineLobbyInterface *lobby)
{
	s_lastSendTime = timeGetTime();

	uint8_t frame[3 + MAX_SLOTS];
	size_t length = 3;
	frame[0] = GENONLINE_FORK_TEAM_CHANNEL;
	frame[1] = FRAME_CHOICES;
	frame[2] = s_randomPlayers.find(ForkLobbyLocalUserID()) != s_randomPlayers.end() ? 1 : 0;
	if (lobby->IsHost())
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			frame[length++] = s_randomAI[i] ? 1 : 0;
		}
	}
	ForkLobbySendToPeers(frame, length);
}

// A player can only change the own slot on the service, so each takes the drawn team from this frame. The host sets the AI players.
static void sendDraw(GenOnlineLobbyInterface *lobby)
{
	uint8_t frame[2 + MAX_SLOTS];
	frame[0] = GENONLINE_FORK_TEAM_CHANNEL;
	frame[1] = FRAME_DRAW;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		frame[2 + i] = s_draw[i] >= 0 ? (uint8_t)s_draw[i] : (uint8_t)NO_TEAM;
	}
	ForkLobbySendToPeers(frame, sizeof(frame));

	Int aiTeams[MAX_SLOTS];
	std::fill(aiTeams, aiTeams + MAX_SLOTS, -1);
	const std::vector<LobbyMemberEntry> &members = lobby->GetCurrentLobby().members;
	for (size_t i = 0; i < members.size(); ++i)
	{
		const LobbyMemberEntry &member = members[i];
		if (!isPlaying(member) || !isRandom(member) || member.team == s_draw[member.m_SlotIndex])
		{
			continue;
		}

		if (isAI(member))
		{
			aiTeams[member.m_SlotIndex] = s_draw[member.m_SlotIndex];
		}
		else if (member.user_id == ForkLobbyLocalUserID())
		{
			lobby->UpdateCurrentLobby_MyTeam(s_draw[member.m_SlotIndex]);
		}
	}
	lobby->UpdateCurrentLobby_AITeams(aiTeams);
}

// Returns FALSE when no playing slot is on Random.
static Bool drawTeams(GenOnlineLobbyInterface *lobby, Int teams[MAX_SLOTS])
{
	Bool playing[MAX_SLOTS];
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		teams[i] = -1;
		playing[i] = FALSE;
	}

	Bool anyRandom = FALSE;
	const LobbyEntry &entry = lobby->GetCurrentLobby();
	for (size_t i = 0; i < entry.members.size(); ++i)
	{
		const LobbyMemberEntry &member = entry.members[i];
		if (isPlaying(member))
		{
			playing[member.m_SlotIndex] = TRUE;
			teams[member.m_SlotIndex] = ForkLobbyTeamOf(member, entry.slot_count / 2);
			anyRandom = anyRandom || isRandom(member);
		}
	}
	AssignRandomTeams(teams, playing, s_drawSeed);
	return anyRandom;
}

Int ForkLobbyTeamPick(Int slot, Int team)
{
	const Bool random = team == SLOT_TEAM_RANDOM;
	const Int serviceTeam = random ? -1 : team;
	GenOnlineLobbyInterface *lobby = teamLobby();
	if (lobby == nullptr)
	{
		return serviceTeam;
	}

	const std::vector<LobbyMemberEntry> &members = lobby->GetCurrentLobby().members;
	for (size_t i = 0; i < members.size(); ++i)
	{
		const LobbyMemberEntry &member = members[i];
		if (!member.HasValidSlot() || member.m_SlotIndex != slot)
		{
			continue;
		}

		if (member.IsHuman())
		{
			setRandomPlayer(member.user_id, random);
			s_readyTeam = -1;
		}
		else
		{
			s_randomAI[slot] = random;
		}
		sendChoices(lobby);

		// The service may report no change here, so the lobby redraws by itself.
		if (member.team == serviceTeam)
		{
			lobby->RequestRestoreFromCurrentLobby();
		}
		break;
	}
	return serviceTeam;
}

Int ForkLobbyTeamOf(const LobbyMemberEntry &member, Int teamCount)
{
	if (member.HasValidSlot() && teamLobby() != nullptr && isRandom(member))
	{
		return SLOT_TEAM_RANDOM;
	}
	return GenOnlineSlotValueOrUnset(member.team, teamCount);
}

Bool ForkLobbyTeamsHoldStart()
{
	GenOnlineLobbyInterface *lobby = teamLobby();
	if (lobby == nullptr || !drawTeams(lobby, s_draw))
	{
		return FALSE;
	}

	s_startHeld = TRUE;
	s_startHeldTime = timeGetTime();

	// A repeat right after this draw could change a team on the service during the countdown, which cancels the start.
	s_lastSendTime = s_startHeldTime;
	sendDraw(lobby);
	return TRUE;
}

// TRUE once the service holds every drawn team. A player whose ready state fell with the team change gets a moment to send it again.
static Bool isDrawConfirmed(GenOnlineLobbyInterface *lobby)
{
	const Bool waitForReady = timeGetTime() - s_startHeldTime < READY_WAIT_MS;
	const LobbyEntry &entry = lobby->GetCurrentLobby();
	for (size_t i = 0; i < entry.members.size(); ++i)
	{
		const LobbyMemberEntry &member = entry.members[i];
		if (!isPlaying(member) || !isRandom(member))
		{
			continue;
		}
		if (member.team != s_draw[member.m_SlotIndex])
		{
			return FALSE;
		}
		if (waitForReady && member.IsHuman() && member.user_id != entry.owner && !member.m_bIsReady)
		{
			return FALSE;
		}
	}
	return TRUE;
}

static void restoreReady(GenOnlineLobbyInterface *lobby)
{
	if (s_readyTeam < 0)
	{
		return;
	}

	const int64_t userID = ForkLobbyLocalUserID();
	const std::vector<LobbyMemberEntry> &members = lobby->GetCurrentLobby().members;
	for (size_t i = 0; i < members.size(); ++i)
	{
		const LobbyMemberEntry &member = members[i];
		if (!member.IsHuman() || member.user_id != userID || member.team != s_readyTeam)
		{
			continue;
		}

		s_readyTeam = -1;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[LOBBY] The drawn team %s the ready state", member.m_bIsReady ? "kept" : "cleared");
		std::shared_ptr<WebSocket> socket = GenOnlineServicesManager::GetWebSocket();
		if (!member.m_bIsReady && socket != nullptr)
		{
			socket->SendData_MarkReady(true);
		}
		return;
	}
}

Bool ForkLobbyTeamsUpdate()
{
	GenOnlineLobbyInterface *lobby = teamLobby();
	if (lobby == nullptr || TheGenOnlineGame == nullptr)
	{
		return FALSE;
	}

	restoreReady(lobby);

	const Bool sendDue = timeGetTime() - s_lastSendTime >= SEND_INTERVAL_MS;
	if (sendDue)
	{
		// A slot without an AI gives up its choice, or the next AI in it would inherit that.
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = TheGenOnlineGame->getConstSlot(i);
			if (slot == nullptr || !slot->isAI())
			{
				s_randomAI[i] = FALSE;
			}
		}
		sendChoices(lobby);
	}

	if (!s_startHeld)
	{
		return FALSE;
	}

	const EStartPhase phase = TheGenOnlineGame->GetStartPhase();
	if (phase == EStartPhase::Countdown || phase == EStartPhase::Starting)
	{
		s_startHeld = FALSE;
		return FALSE;
	}

	// A changed roster draws other teams, so the start ends and the host presses Start again.
	Int teams[MAX_SLOTS];
	std::shared_ptr<WebSocket> socket = GenOnlineServicesManager::GetWebSocket();
	if (socket == nullptr || !lobby->IsHost() || !drawTeams(lobby, teams) || memcmp(teams, s_draw, sizeof(teams)) != 0
		|| timeGetTime() - s_startHeldTime > START_WAIT_MS)
	{
		s_startHeld = FALSE;
		TheGenOnlineGame->AbortStart();
		return TRUE;
	}

	if (isDrawConfirmed(lobby))
	{
		s_startHeld = FALSE;
		socket->SendData_StartGame();
	}
	else if (sendDue)
	{
		sendDraw(lobby);
	}
	return FALSE;
}

void ForkLobbyTeamsApply(GameInfo *game)
{
	GenOnlineLobbyInterface *lobby = teamLobby();
	if (lobby == nullptr || game == nullptr)
	{
		return;
	}

	const std::vector<LobbyMemberEntry> &members = lobby->GetCurrentLobby().members;
	for (size_t i = 0; i < members.size(); ++i)
	{
		const LobbyMemberEntry &member = members[i];
		const Bool occupied = member.HasValidSlot() && (member.IsHuman() || isAI(member));
		GameSlot *slot = occupied ? game->getSlot(member.m_SlotIndex) : nullptr;
		if (slot != nullptr)
		{
			slot->setTeamNumber(GenOnlineSlotValueOrUnset(member.team, game->getSlotCount() / 2));
		}
	}
}

static void takeDrawnTeam(GenOnlineLobbyInterface *lobby, const UnsignedByte *draw)
{
	const int64_t userID = ForkLobbyLocalUserID();
	const LobbyEntry &entry = lobby->GetCurrentLobby();
	for (size_t i = 0; i < entry.members.size(); ++i)
	{
		const LobbyMemberEntry &member = entry.members[i];
		if (!isPlaying(member) || !member.IsHuman() || member.user_id != userID)
		{
			continue;
		}

		const Int team = GenOnlineSlotValueOrUnset(draw[member.m_SlotIndex], entry.slot_count / 2);
		if (team >= 0 && member.team != team && isRandom(member))
		{
			if (member.m_bIsReady)
			{
				s_readyTeam = team;
			}
			lobby->UpdateCurrentLobby_MyTeam(team);
		}
		return;
	}
}

void ForkLobbyTeamsReceive(int64_t userID, const UnsignedByte *data, Int len)
{
	GenOnlineLobbyInterface *lobby = teamLobby();
	if (lobby == nullptr || len < 2 || TheGenOnlineGame == nullptr || TheGenOnlineGame->isGameInProgress())
	{
		return;
	}

	const Bool fromHost = userID == lobby->GetCurrentLobby().owner;
	if (data[0] == FRAME_DRAW)
	{
		if (fromHost && len == 1 + MAX_SLOTS)
		{
			takeDrawnTeam(lobby, data + 1);
		}
		return;
	}
	if (data[0] != FRAME_CHOICES)
	{
		return;
	}

	Bool changed = setRandomPlayer(userID, data[1] != 0);
	if (fromHost && len == 2 + MAX_SLOTS)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const Bool random = data[2 + i] != 0;
			if (s_randomAI[i] != random)
			{
				s_randomAI[i] = random;
				changed = TRUE;
			}
		}
	}

	if (changed)
	{
		lobby->RequestRestoreFromCurrentLobby();
	}
}
