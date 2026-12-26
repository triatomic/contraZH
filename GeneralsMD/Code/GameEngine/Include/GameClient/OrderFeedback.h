#pragma once

namespace OrderFeedback
{
// Order-hint materials use these colors as emissive values to avoid map lighting shifts.
const unsigned int RANGE_RGB = 0x00FFFFFF;
const unsigned int MOVE_RGB = 0x0000B600;
const unsigned int ATTACK_RGB = 0x00B60000;
const unsigned int NO_FRAME = ~0u;
const unsigned int FLAG_FRAMES = 30;
const unsigned int FADE_FRAMES = 8;

inline float clickOpacity(float age)
{
    if (age < 0.0f || age >= 45.0f)
    {
        return 0.0f;
    }
    if (age <= 21.0f)
    {
        return 1.0f;
    }
    const float t = (45.0f - age) / 24.0f;
    return t * t * (3.0f - 2.0f * t);
}

// Rotation survives repeated orders; only the disappearance timer is refreshed.
class ClickClock
{
public:
	ClickClock() : m_valid(false), m_slot(-1), m_frame(0), m_refreshed(0), m_phase(0) {}
	void touch(int slot, unsigned int frame, unsigned int now)
	{
		if (!m_valid || slot != m_slot || frame != m_frame)
		{
			m_phase = visible(now) ? rotation(now) : 0.0f;
			while (m_phase >= 6.283185307f)
			{
				m_phase -= 6.283185307f;
			}
			m_valid = true;
			m_slot = slot;
			m_frame = frame;
			m_refreshed = now;
		}
	}
	float age(unsigned int now) const { return (now - m_refreshed) * 0.03f; }
	float rotation(unsigned int now) const
	{
		float t = (now - m_refreshed) * 0.001f;
		if (t > 1.5f)
		{
			t = 1.5f;
		}
		return m_phase + t + 13.0f * (t - t * t / 1.5f + t * t * t / 6.75f);
	}
	bool visible(unsigned int now) const { return m_valid && now - m_refreshed < 1500; }
private:
	bool m_valid;
	int m_slot;
	unsigned int m_frame, m_refreshed;
	float m_phase;
};

}
