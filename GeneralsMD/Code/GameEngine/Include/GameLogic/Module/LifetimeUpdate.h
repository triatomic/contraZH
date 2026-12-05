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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: LifetimeUpdate.h /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Update that will count down a lifetime and destroy object when it reaches zero
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/UpdateModule.h"

class UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class LifetimeUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_minFrames;
	UnsignedInt m_maxFrames;
	enum ProgressBarAudience
	{
		PROGRESS_BAR_ENEMIES = 1 << ENEMIES,
		PROGRESS_BAR_NEUTRAL = 1 << NEUTRAL,
		PROGRESS_BAR_ALLIES = 1 << ALLIES,
		PROGRESS_BAR_OWNER = 1 << RELATIONSHIP_COUNT,
		PROGRESS_BAR_OBSERVERS = PROGRESS_BAR_OWNER << 1,
		PROGRESS_BAR_ALL = PROGRESS_BAR_ENEMIES | PROGRESS_BAR_NEUTRAL | PROGRESS_BAR_ALLIES |
			PROGRESS_BAR_OWNER | PROGRESS_BAR_OBSERVERS
	};

	Bool m_showProgressBar;
	UnsignedInt m_progressBarVisibility;
	const UpgradeTemplate *m_progressBarUpgrade;

	LifetimeUpdateModuleData()
	{
		m_minFrames = 0.0f;
		m_maxFrames = 0.0f;
		m_showProgressBar = FALSE;
		m_progressBarVisibility = PROGRESS_BAR_ALL;
		m_progressBarUpgrade = nullptr;
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
    UpdateModuleData::buildFieldParse(p);
		static const char* const visibilityNames[] =
		{
			"ENEMIES", "NEUTRAL", "ALLIES", "OWNER", "OBSERVERS", nullptr
		};
		static const FieldParse dataFieldParse[] =
		{
			{ "MinLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_minFrames ) },
			{ "MaxLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_maxFrames ) },
			{ "ShowProgressBar",					INI::parseBool,		NULL, offsetof( LifetimeUpdateModuleData, m_showProgressBar ) },
			{ "ProgressBarVisibility", INI::parseBitString32, visibilityNames, offsetof( LifetimeUpdateModuleData, m_progressBarVisibility ) },
			{ "ProgressBarUpgrade", INI::parseUpgradeTemplate, nullptr, offsetof( LifetimeUpdateModuleData, m_progressBarUpgrade ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
    p.add(dataFieldParse);
	}
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class LifetimeUpdate : public UpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( LifetimeUpdate, "LifetimeUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( LifetimeUpdate, LifetimeUpdateModuleData )

public:

	LifetimeUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	void setLifetimeRange( UnsignedInt minFrames, UnsignedInt maxFrames );
	void resetLifetime(void);
	UnsignedInt getDieFrame() const { return m_dieFrame; }

	virtual UpdateSleepTime update() override;

	Real getProgress();
	Bool showProgressBar(void) const;

private:

	UnsignedInt calcSleepDelay(UnsignedInt minFrames, UnsignedInt maxFrames);

	UnsignedInt m_dieFrame;
	UnsignedInt m_startDieFrame;  ///< for progress bar; When the countdown starts
};
