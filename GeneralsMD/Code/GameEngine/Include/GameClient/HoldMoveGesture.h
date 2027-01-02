#pragma once

// The gesture waits before taking ownership of a drag and its release.
class HoldMoveGesture
{
public:
	HoldMoveGesture() { reset(); }
	void reset()
	{
		m_pending = m_active = m_consumeRelease = false;
		m_attack = m_immediate = false;
		m_started = m_lastOrder = 0;
		m_x = m_y = 0;
	}
	void begin(unsigned int now, bool attack = false, bool immediate = false)
	{
		reset();
		m_pending = true;
		m_started = now;
		m_attack = attack;
		m_immediate = immediate;
	}
	void cancel()
	{
		m_pending = m_active = false;
	}
	bool release()
	{
		const bool consumed = m_consumeRelease;
		reset();
		return consumed;
	}
	bool active() const { return m_active; }
	bool ownsDrag() const { return m_consumeRelease; }
	void consumeClick() { m_consumeRelease = true; }
	bool pending() const { return m_pending; }
	bool attack() const { return m_attack; }
	bool update(unsigned int now, bool valid, bool dragged, float x, float y)
	{
		if (!valid || (m_pending && dragged && !m_attack && !m_immediate))
		{
			cancel();
			return false;
		}
		if (m_pending && (m_attack || m_immediate || now - m_started >= 450))
		{
			m_pending = false;
			m_active = m_consumeRelease = true;
			m_lastOrder = now;
			m_x = x;
			m_y = y;
			return true;
		}
		const float dx = x - m_x;
		const float dy = y - m_y;
		if (m_active && now - m_lastOrder >= 120 && dx * dx + dy * dy >= 9.0f)
		{
			m_lastOrder = now;
			m_x = x;
			m_y = y;
			return true;
		}
		return false;
	}

private:
	bool m_pending, m_active, m_consumeRelease, m_attack, m_immediate;
	unsigned int m_started, m_lastOrder;
	float m_x, m_y;
};
