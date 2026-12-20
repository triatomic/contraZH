#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace GenOnlineReferee
{

template<class Eligible>
int FirstEligibleReferee(const std::vector<int>& slots, int removed, Eligible eligible)
{
	for (int slot : slots)
		if (slot != removed && eligible(slot))
			return slot;
	return -1;
}

inline std::vector<int> ResolveFallbackSlots(
	const std::vector<std::pair<int64_t, int>>& players,
	const std::optional<std::vector<int64_t>>& refereeOrder)
{
	std::vector<int> defaultSlots;
	defaultSlots.reserve(players.size());
	for (const auto& player : players)
	{
		defaultSlots.push_back(player.second);
	}
	std::set<int64_t> playerIDs;
	std::set<int> playerSlots;
	for (const auto& player : players)
	{
		if (player.first <= 0 || !playerIDs.insert(player.first).second || !playerSlots.insert(player.second).second)
		{
			return defaultSlots;
		}
	}
	if (!refereeOrder.has_value() || refereeOrder->size() != players.size())
	{
		return defaultSlots;
	}

	std::vector<int> orderedSlots;
	std::set<int64_t> seen;
	orderedSlots.reserve(players.size());
	for (int64_t userID : *refereeOrder)
	{
		if (userID <= 0 || !seen.insert(userID).second)
		{
			return defaultSlots;
		}
		const auto player = std::find_if(players.begin(), players.end(), [userID](const auto& entry) { return entry.first == userID; });
		if (player == players.end())
		{
			return defaultSlots;
		}
		orderedSlots.push_back(player->second);
	}
	return orderedSlots;
}

inline int64_t NowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Only new gameplay frames reset the clock, not keepalives or retransmissions.
class Participation
{
public:
	void Start(int64_t now)
	{
		if (!m_started)
		{
			m_started = true;
			m_lastMs = now;
		}
	}

	void NoteFrame(uint32_t frame)
	{
		m_frames.insert(frame);
		if (m_frames.size() > 256)
			m_frames.erase(m_frames.begin());
	}

	bool Covers(uint32_t frame) const { return m_frames.contains(frame); }

	void ConfirmCurrentFrame(int64_t now) { Start(now); m_lastMs = now; }

	void ObserveFrame(uint32_t frame, int64_t now)
	{
		NoteFrame(frame);
		Start(now);
		if (!m_hasFrame || frame > m_frame)
		{
			m_hasFrame = true;
			m_frame = frame;
			m_lastMs = now;
		}
	}

	int64_t SilentMs(int64_t now) const
	{
		return m_started ? (std::max)(int64_t(0), now - m_lastMs) : 0;
	}

	bool CanRemove(int64_t now) const { return m_started && SilentMs(now) >= 60000; }

private:
	std::set<uint32_t> m_frames;
	bool m_started = false;
	bool m_hasFrame = false;
	uint32_t m_frame = 0;
	int64_t m_lastMs = 0;
};

// A destroy runs on the same frame on every client, so the player it names leaves the lockstep there everywhere.
inline bool DestroyRemovesPlayer(int slot, int localSlot, int maxSlots, bool connected)
{
	return slot >= 0 && slot < maxSlots && slot != localSlot && connected;
}

// The lowest seated connected slot other than the target authors a destroy that removes a player. Every client derives it from frame synchronised state.
template<class SeatedAndConnected>
int DestroyAuthority(int slotCount, int target, SeatedAndConnected seatedAndConnected)
{
	for (int slot = 0; slot < slotCount; ++slot)
		if (slot != target && seatedAndConnected(slot))
			return slot;
	return -1;
}

inline bool AcceptsDestroy(int author, int authority)
{
	return authority >= 0 && author == authority;
}

// A removal that arrived after its frame is owed as a destroy only when it would have applied here in time, and only on a service order while the service answers.
inline bool OwesLateRemoval(int sender, int actingRouter, bool targetOutOfGame, bool serviceAvailable, bool serviceOrdered)
{
	return sender == actingRouter && targetOutOfGame && (!serviceAvailable || serviceOrdered);
}

// The local client sends an owed destroy once per removal epoch and only as the authority of the slot.
inline bool SendsAuthorityDestroy(int slot, int localSlot, int authority, bool owed, int sentEpoch, int epoch)
{
	return slot != localSlot && sentEpoch != epoch && owed && authority == localSlot;
}

// A removal is settled once the slot is gone here and its authority destroy ran, so the destroy is no longer resent.
inline bool RemovalSettled(bool connected, bool destroyAccepted)
{
	return !connected && destroyAccepted;
}

// The service never judges observers, so they keep the local stall timers while it answers.
inline bool ServiceKeepsInGame(bool serviceAvailable, bool observer)
{
	return serviceAvailable && !observer;
}

// Orders survive a service outage, but a missing reply permits the timed fallback.
class OrderBook
{
public:
	void Begin(uint64_t match)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (match != m_match)
		{
			m_match = match;
			m_removed.clear();
			m_replied = false;
		}
	}

	bool Apply(uint64_t match, const std::vector<int64_t>& removed, int64_t now)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (match == 0 || match != m_match || std::any_of(removed.begin(), removed.end(), [](int64_t id) { return id <= 0; }))
		{
			return false;
		}
		m_removed.insert(removed.begin(), removed.end());
		m_replied = true;
		m_replyMs = now;
		return true;
	}

	bool HasOrder(uint64_t match, int64_t user) const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return match != 0 && match == m_match && m_removed.contains(user);
	}

	bool Available(uint64_t match, int64_t now) const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return match != 0 && match == m_match && m_replied && now >= m_replyMs && now - m_replyMs <= 5000;
	}

private:
	mutable std::mutex m_mutex;
	uint64_t m_match = 0;
	bool m_replied = false;
	int64_t m_replyMs = 0;
	std::set<int64_t> m_removed;
};

inline OrderBook& Orders()
{
	static OrderBook orders;
	return orders;
}

}
