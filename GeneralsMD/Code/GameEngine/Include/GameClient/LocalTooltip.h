#pragma once

class LocalTooltipHover
{
public:
	LocalTooltipHover() { clear(); }
	void clear()
	{
		m_target = 0;
		m_content = 0;
		m_context = 0;
		m_started = 0;
	}
	Bool update(const void *target, const void *content, UnsignedInt context, UnsignedInt now)
	{
		if (target != m_target || content != m_content || context != m_context)
		{
			m_target = target;
			m_content = content;
			m_context = context;
			m_started = now;
		}
		return ready(now);
	}
	Bool ready(UnsignedInt now) const
	{
		return m_target && (UnsignedInt)(now - m_started) >= 1000;
	}
private:
	const void *m_target;
	const void *m_content;
	UnsignedInt m_context;
	UnsignedInt m_started;
};

Bool drawLocalTooltipSkin(Int x, Int y, Int w, Int h);
