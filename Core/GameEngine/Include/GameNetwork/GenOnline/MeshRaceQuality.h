#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MeshRaceQuality
{
// A probe round trip and feedback in both directions are required to compare a link.
constexpr int MinProbes = 10;
constexpr int MinReports = 3;
constexpr int64_t MaxProbeAgeMs = 2500;
constexpr int64_t WindowMs = 30000;
constexpr int64_t StableMs = 3000;

struct Sample
{
	bool present = false;
	bool connected = false;
	bool failed = false;
	bool direct = false;
	int probes = 0;
	int incomingReports = 0;
	int outgoingReports = 0;
	int64_t lastRoundTripMs = 0;
	float predictedStalls = 0;
	float delayMs = 0;
	float lossPercent = -1;
};

enum class Decision { Pending, First, Second, Failed };

inline bool Acceptable(const Sample& s, int64_t nowMs)
{
	return s.present && s.connected && !s.failed && s.probes >= MinProbes
		&& s.incomingReports >= MinReports && s.outgoingReports >= MinReports
		&& s.lastRoundTripMs > 0 && nowMs >= s.lastRoundTripMs && nowMs - s.lastRoundTripMs <= MaxProbeAgeMs
		&& std::isfinite(s.predictedStalls) && s.predictedStalls >= 0 && s.predictedStalls < 6
		&& std::isfinite(s.delayMs) && s.delayMs >= 0 && s.delayMs <= 500
		&& std::isfinite(s.lossPercent) && s.lossPercent >= 0 && s.lossPercent < 20;
}

inline bool QualityWindowExpired(int64_t beganMs, int64_t lastGoodMs, int64_t nowMs)
{
	const int64_t sinceMs = (std::max)(beganMs, lastGoodMs);
	return nowMs >= sinceMs && nowMs - sinceMs >= WindowMs;
}

inline bool FailureReportDue(int64_t beganMs, int64_t nowMs)
{
	return nowMs >= beganMs && nowMs - beganMs >= StableMs;
}

inline bool Dead(const Sample& s) { return !s.present || s.failed; }

// Wait for the other path while it can still produce evidence.
inline Decision Choose(const Sample& a, const Sample& b, int64_t nowMs, int64_t beganMs)
{
	const bool goodA = Acceptable(a, nowMs);
	const bool goodB = Acceptable(b, nowMs);
	if (goodA && goodB)
	{
		if (std::abs(a.predictedStalls - b.predictedStalls) >= 0.5f)
		{
			return a.predictedStalls < b.predictedStalls ? Decision::First : Decision::Second;
		}
		if (std::abs(a.delayMs - b.delayMs) >= 25.0f)
		{
			return a.delayMs < b.delayMs ? Decision::First : Decision::Second;
		}
		return b.direct && !a.direct ? Decision::Second : Decision::First;
	}
	const bool expired = nowMs >= beganMs && nowMs - beganMs >= WindowMs;
	if (goodA && (Dead(b) || expired)) return Decision::First;
	if (goodB && (Dead(a) || expired)) return Decision::Second;
	if ((Dead(a) && Dead(b)) || expired) return Decision::Failed;
	return Decision::Pending;
}

class StableRoute
{
public:
	bool Observe(bool good, int64_t nowMs)
	{
		if (!good || (m_lastMs >= 0 && (nowMs < m_lastMs || nowMs - m_lastMs > StableMs + 1000)))
		{
			m_sinceMs = -1;
		}
		m_lastMs = nowMs;
		if (!good) return false;
		if (m_sinceMs < 0) m_sinceMs = nowMs;
		return nowMs - m_sinceMs >= StableMs;
	}

private:
	int64_t m_sinceMs = -1;
	int64_t m_lastMs = -1;
};
}