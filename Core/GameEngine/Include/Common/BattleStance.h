/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 Electronic Arts Inc.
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

/// How a player's idle unit treats the enemies around it. A direct order always comes first.
enum BattleStance CPP_11(: Int)
{
	BattleStance_Unset = -1,			///< never ordered, so the player's default stance applies

	BattleStance_Standard = 0,		///< fires at what comes in range and answers attacks as the Retaliation option says
	BattleStance_Aggressive,			///< goes after any enemy it can see nearby
	BattleStance_Defensive,				///< fights enemies near its post and returns to the post
	BattleStance_StandGround,			///< fires at what comes in range and never moves
	BattleStance_NoAttack,				///< fires only when ordered to, the Hold Fire command

	BattleStance_Count,
	BattleStance_Default = BattleStance_Standard
};
