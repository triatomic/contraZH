#pragma once
// Measures the logic frames per second this machine can run and picks the network frame rate from the reports of all players. Pure logic, no engine types.

#include <algorithm>

class LogicCapacityModel
{
public:
	enum { UNKNOWN = 0, MAX_CAPACITY = 1000 };

	LogicCapacityModel() { reset(); }

	void reset()
	{
		m_frames = 0;
		m_workMs = 0.0;
		m_logicMs = 0.0;
		m_logicFrames = 0;
		m_capacity = UNKNOWN;
	}

	// One drawn frame: the time it worked before the frame limiter waited, and the logic frames it ran within that time.
	void addFrame(double workMs, double logicMs, int logicFrames)
	{
		++m_frames;
		m_workMs += workMs;
		m_logicMs += logicMs;
		m_logicFrames += logicFrames;
	}

	// Ends a window of frames. A drawn frame may run catchUpFrames logic frames, so the drawn frames needed per logic frame shrink by that factor.
	void closeWindow(int catchUpFrames)
	{
		if (m_frames > 0 && m_logicFrames > 0)
		{
			const double logicMsPerFrame = m_logicMs / m_logicFrames;
			const double drawMsPerFrame = std::max(0.0, m_workMs - m_logicMs) / m_frames;
			const double msPerLogicFrame = logicMsPerFrame + drawMsPerFrame / std::max(1, catchUpFrames);
			const int measured = msPerLogicFrame > 0.0 ? (int)std::min<double>(MAX_CAPACITY, 1000.0 / msPerLogicFrame) : (int)MAX_CAPACITY;
			// The mean with the previous window keeps one slow second from moving the network rate on its own.
			m_capacity = m_capacity == UNKNOWN ? std::max(1, measured) : std::max(1, (m_capacity + measured) / 2);
		}
		m_frames = 0;
		m_workMs = 0.0;
		m_logicMs = 0.0;
		m_logicFrames = 0;
	}

	// Logic frames per second, or UNKNOWN before the first window with logic frames.
	int capacity() const { return m_capacity; }

private:
	int m_frames;
	double m_workMs;
	double m_logicMs;
	int m_logicFrames;
	int m_capacity;
};

namespace LogicCapacityRate
{
	// The network frame rate from the lowest capacity any player reported, minCapacity is UNKNOWN when nobody reported one yet.
	inline int choose(int minCapacity, bool hasRemotePlayer, int currentRate, int minRate, int maxRate)
	{
		int rate = minCapacity;
		if (!hasRemotePlayer || rate == LogicCapacityModel::UNKNOWN)
		{
			rate = maxRate;
		}
		// Within 10 percent of the current rate the current rate stays.
		if (rate >= (currentRate * 9) / 10 && rate < currentRate)
		{
			rate = currentRate;
		}
		return std::min(std::max(rate, minRate), maxRate);
	}
}
