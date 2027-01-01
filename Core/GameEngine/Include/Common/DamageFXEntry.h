/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

class FXList;

//-------------------------------------------------------------------------------------------------
/** The fx of one damage type or status at one veterancy level. */
//-------------------------------------------------------------------------------------------------
struct DamageFXEntry
{
	enum
	{
		AMOUNT_FOR_MAJOR_FX	= 1 << 0,
		MAJOR_FX						= 1 << 1,
		MINOR_FX						= 1 << 2,
		THROTTLE_TIME				= 1 << 3
	};

	float									m_amountForMajorFX;				///< if damage done is >= this, use major fx
	const FXList*					m_majorDamageFXList;			///< fx to make
	const FXList*					m_minorDamageFXList;			///< fx to make
	unsigned int					m_damageFXThrottleTime;
	unsigned int					m_setFields;							///< fields set for this damage type or status

	DamageFXEntry()
	{
		clear();
	}

	void clear()
	{
		m_amountForMajorFX = 0.0f;
		m_majorDamageFXList = nullptr;
		m_minorDamageFXList = nullptr;
		m_damageFXThrottleTime = 0;
		m_setFields = 0;
	}

	void setAmountForMajorFX(float amount)
	{
		m_amountForMajorFX = amount;
		m_setFields |= AMOUNT_FOR_MAJOR_FX;
	}

	void setMajorFX(const FXList* fx)
	{
		m_majorDamageFXList = fx;
		m_setFields |= MAJOR_FX;
	}

	void setMinorFX(const FXList* fx)
	{
		m_minorDamageFXList = fx;
		m_setFields |= MINOR_FX;
	}

	void setThrottleTime(unsigned int time)
	{
		m_damageFXThrottleTime = time;
		m_setFields |= THROTTLE_TIME;
	}

	void applyDefault(const DamageFXEntry& fields, bool preserveOverrides)
	{
		DamageFXEntry defaults = fields;
		if (preserveOverrides)
		{
			defaults.m_setFields &= ~m_setFields;
		}
		applySetFields(defaults);
		m_setFields &= ~defaults.m_setFields;
	}

	/// Takes over the fields that the other entry sets and keeps the rest.
	void applySetFields(const DamageFXEntry& other)
	{
		if (other.m_setFields & AMOUNT_FOR_MAJOR_FX)
		{
			setAmountForMajorFX(other.m_amountForMajorFX);
		}
		if (other.m_setFields & MAJOR_FX)
		{
			setMajorFX(other.m_majorDamageFXList);
		}
		if (other.m_setFields & MINOR_FX)
		{
			setMinorFX(other.m_minorDamageFXList);
		}
		if (other.m_setFields & THROTTLE_TIME)
		{
			setThrottleTime(other.m_damageFXThrottleTime);
		}
	}
};
