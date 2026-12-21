#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace GenOnlineBridge
{

constexpr size_t MaxPacketBytes = 16384;
constexpr size_t MaxPacketsPerPeer = 128;
constexpr size_t MaxPackets = 1024;

inline bool RequiresFrameSignature(bool arrivedThroughBridge, int senderSlot, int authorSlot)
{
	return arrivedThroughBridge || senderSlot != authorSlot;
}

struct Route
{
	int64_t peer;
	int attempt;
};

struct Packet
{
	uint64_t match;
	int64_t peer;
	int attempt;
	std::vector<uint8_t> payload;
};

// The service owns the active pair and attempt; a socket write is not a game ACK.
class BridgeBook
{
public:
	void Begin(uint64_t match)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (match != m_match)
		{
			m_match = match;
			m_revision = -1;
			m_routes.clear();
			m_latest.clear();
			m_incoming.clear();
			m_budgets.clear();
		}
	}

	bool Replace(uint64_t match, int64_t revision, const std::vector<Route>& routes, std::vector<Route>& started, std::vector<Route>& ended)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		started.clear();
		ended.clear();
		if (match == 0 || match != m_match || revision < 0 || revision < m_revision)
			return false;
		std::map<int64_t, int> next;
		for (const Route& route : routes)
		{
			const auto old = m_routes.find(route.peer);
			const auto latest = m_latest.find(route.peer);
			if (route.peer <= 0 || route.attempt <= 0 || !next.emplace(route.peer, route.attempt).second ||
				(latest != m_latest.end() && route.attempt <= latest->second &&
					(old == m_routes.end() || old->second != route.attempt)))
				return false;
		}
		if (revision == m_revision && next != m_routes)
			return false;
		for (const auto& old : m_routes)
			if (!next.contains(old.first) || next.at(old.first) != old.second)
				ended.push_back({ old.first, old.second });
		for (const auto& route : next)
			if (!m_routes.contains(route.first) || m_routes.at(route.first) != route.second)
				started.push_back({ route.first, route.second });
		for (const auto& route : next)
			m_latest[route.first] = route.second;
		for (const Route& route : ended)
			m_budgets.erase(route.peer);
		m_revision = revision;
		m_routes = std::move(next);
		return true;
	}

	int Attempt(uint64_t match, int64_t peer) const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		const auto it = m_routes.find(peer);
		return match == m_match && it != m_routes.end() ? it->second : 0;
	}

	bool Active(uint64_t match) const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return match != 0 && match == m_match && !m_routes.empty();
	}

	// Limit the amount queued to the hub without treating a successful send as a destination ACK.
	bool CanSend(uint64_t match, int64_t peer, int attempt, size_t bytes, int64_t now)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		const auto route = m_routes.find(peer);
		if (match != m_match || route == m_routes.end() || route->second != attempt ||
			bytes == 0 || bytes > MaxPacketBytes)
			return false;
		auto& budget = m_budgets[peer];
		if (!budget.initialized)
		{
			budget = { true, now, 65536.0, 64.0 };
		}
		if (now > budget.time)
		{
			const double elapsed = double(now - budget.time) / 1000.0;
			budget.bytes = (std::min)(65536.0, budget.bytes + elapsed * 196608.0);
			budget.packets = (std::min)(64.0, budget.packets + elapsed * 128.0);
			budget.time = now;
		}
		if (budget.bytes < bytes || budget.packets < 1.0)
			return false;
		budget.bytes -= bytes;
		budget.packets -= 1.0;
		return true;
	}

	bool Receive(uint64_t match, int64_t peer, int attempt, std::vector<uint8_t> payload)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		const auto it = m_routes.find(peer);
		if (match == 0 || match != m_match || it == m_routes.end() || it->second != attempt ||
			payload.empty() || payload.size() > MaxPacketBytes || m_incoming.size() >= MaxPackets)
			return false;
		size_t count = 0;
		for (const Packet& packet : m_incoming)
			if (packet.peer == peer && ++count >= MaxPacketsPerPeer)
				return false;
		m_incoming.push_back({ match, peer, attempt, std::move(payload) });
		return true;
	}

	std::vector<Packet> Take(size_t max)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		std::vector<Packet> packets;
		while (!m_incoming.empty() && packets.size() < max)
		{
			Packet packet = std::move(m_incoming.front());
			m_incoming.pop_front();
			const auto it = m_routes.find(packet.peer);
			if (packet.match == m_match && it != m_routes.end() && it->second == packet.attempt)
				packets.push_back(std::move(packet));
		}
		return packets;
	}

private:
	struct Budget
	{
		bool initialized = false;
		int64_t time = 0;
		double bytes = 0;
		double packets = 0;
	};

	mutable std::mutex m_mutex;
	std::map<int64_t, Budget> m_budgets;
	uint64_t m_match = 0;
	int64_t m_revision = -1;
	std::map<int64_t, int> m_routes;
	std::map<int64_t, int> m_latest;
	std::deque<Packet> m_incoming;
};

inline BridgeBook& Book()
{
	static BridgeBook book;
	return book;
}

constexpr size_t FrameSignatureBytes = 64;

struct FrameProof
{
	uint32_t frame = 0;
	std::vector<uint8_t> signedBytes;
	std::array<uint8_t, FrameSignatureBytes> signature{};
};

// The newest frame the local player signed while a bridge is up, offered once per peer on the next bridged packet.
// It also carries the frames the service asks the local player to prove and the verified proofs that peers sent.
class ProofBook
{
public:
	enum { MaxQueued = 32 };

	void Record(uint64_t match, uint32_t frame, std::vector<uint8_t>& signedBytes, const uint8_t* signature)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		Begin(match);
		if (m_haveProof && frame <= m_proof.frame)
			return;
		m_proof.frame = frame;
		m_proof.signedBytes.swap(signedBytes);
		std::copy(signature, signature + FrameSignatureBytes, m_proof.signature.begin());
		m_haveProof = true;
	}

	// True with the proof to attach to the next bridged packet to peer: a requested proof first, else the newest frame once.
	bool Next(uint64_t match, int64_t peer, FrameProof& out)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (match != m_match)
			return false;
		const auto targeted = m_targeted.find(peer);
		if (targeted != m_targeted.end())
		{
			out = std::move(targeted->second);
			m_targeted.erase(targeted);
			return true;
		}
		if (!m_haveProof)
			return false;
		const auto offered = m_offered.find(peer);
		if (offered != m_offered.end() && offered->second >= m_proof.frame)
			return false;
		m_offered[peer] = m_proof.frame;
		out = m_proof;
		return true;
	}

	// The service asks for a proof of frame to peer, a repeated request is kept once and a full queue drops its oldest.
	void Request(uint64_t match, int64_t peer, uint32_t frame)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		Begin(match);
		const auto request = std::make_pair(peer, frame);
		if (std::find(m_requests.begin(), m_requests.end(), request) != m_requests.end())
			return;
		if (m_requests.size() >= MaxQueued)
			m_requests.erase(m_requests.begin());
		m_requests.push_back(request);
	}

	std::vector<std::pair<int64_t, uint32_t>> TakeRequests(uint64_t match)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		std::vector<std::pair<int64_t, uint32_t>> requests;
		if (match == m_match)
			requests.swap(m_requests);
		return requests;
	}

	void OfferTo(uint64_t match, int64_t peer, FrameProof proof)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		Begin(match);
		m_targeted[peer] = std::move(proof);
	}

	// A frame the accuser itself signed, sent back to show how far the accuser really got.
	void CounterTo(uint64_t match, int64_t peer, FrameProof proof)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		Begin(match);
		m_counters[peer] = std::move(proof);
	}

	bool NextCounter(uint64_t match, int64_t peer, FrameProof& out)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		const auto counter = m_counters.find(peer);
		if (match != m_match || counter == m_counters.end())
			return false;
		out = std::move(counter->second);
		m_counters.erase(counter);
		return true;
	}

	// A proof the service verified, delivered with a bridged packet of peer.
	bool Receive(uint64_t match, int64_t peer, FrameProof proof)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		Begin(match);
		if (m_received.size() >= MaxQueued)
			return false;
		m_received.push_back(std::make_pair(peer, std::move(proof)));
		return true;
	}

	std::vector<std::pair<int64_t, FrameProof>> TakeReceived(uint64_t match)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		std::vector<std::pair<int64_t, FrameProof>> received;
		if (match == m_match)
			received.swap(m_received);
		return received;
	}

private:
	void Begin(uint64_t match)
	{
		if (match != m_match)
		{
			m_match = match;
			m_haveProof = false;
			m_offered.clear();
			m_targeted.clear();
			m_counters.clear();
			m_requests.clear();
			m_received.clear();
		}
	}

	mutable std::mutex m_mutex;
	uint64_t m_match = 0;
	bool m_haveProof = false;
	FrameProof m_proof;
	std::map<int64_t, uint32_t> m_offered;
	std::map<int64_t, FrameProof> m_targeted;
	std::map<int64_t, FrameProof> m_counters;
	std::vector<std::pair<int64_t, uint32_t>> m_requests;
	std::vector<std::pair<int64_t, FrameProof>> m_received;
};

// A proof applies only when it names its sender, this match and a frame from the current one up to the end of the frame window.
inline bool ProofNamesFrame(uint64_t match, int senderSlot, int64_t senderUser, uint64_t proofMatch, int proofSlot, int64_t proofUser,
	uint32_t proofFrame, uint32_t currentFrame, uint32_t window)
{
	return senderSlot >= 0 && proofMatch == match && proofSlot == senderSlot && proofUser == senderUser
		&& proofFrame >= currentFrame && proofFrame < currentFrame + window;
}

enum class FrameProofAction
{
	Reject,	///< it names another sender, match or frame
	Ignore,	///< the frame is complete and settled here
	StoreSignature,	///< the frame is complete with the proven commands and waits for a signature
	Equivocation,	///< the frame is complete with other commands that the author also signed
	Replace,	///< the frame is complete with other commands that carry no valid signature of the author
	Ingest	///< the frame is not complete here
};

// settled means the frame came from its author or its signature already checked out, heldVerifies that the signature held with the frame checks out.
inline FrameProofAction DecideFrameProof(bool namesFrame, bool complete, bool settled, bool sameBytes, bool heldVerifies)
{
	if (!namesFrame)
		return FrameProofAction::Reject;
	if (!complete)
		return FrameProofAction::Ingest;
	if (settled)
		return FrameProofAction::Ignore;
	if (sameBytes)
		return FrameProofAction::StoreSignature;
	return heldVerifies ? FrameProofAction::Equivocation : FrameProofAction::Replace;
}

// The newest frame in [first, last] that pred accepts, or -1.
template<class Pred>
int64_t NewestFrame(uint32_t first, uint32_t last, Pred pred)
{
	for (int64_t frame = last; frame >= static_cast<int64_t>(first); --frame)
		if (pred(static_cast<uint32_t>(frame)))
			return frame;
	return -1;
}

inline ProofBook& Proofs()
{
	static ProofBook proofs;
	return proofs;
}

}
