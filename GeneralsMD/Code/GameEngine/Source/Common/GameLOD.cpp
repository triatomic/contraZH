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

// FILE: GameLOD.cpp ///////////////////////////////////////////////////////////
//
// Used to set detail levels of various game systems.
//
// Author: Mark Wilczynski, Sept 2002
//
//
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameLOD.h"
#if defined(GENONLINE)
#include "AdaptiveQualityLevels.h"
#endif
#include "GameClient/TerrainVisual.h"
#include "GameClient/GameClient.h"
#include "Common/OptionPreferences.h"

#define DEFINE_PARTICLE_SYSTEM_NAMES
#include "GameClient/ParticleSys.h"
#include "WW3D2/ww3d.h"
#if defined(GENONLINE)
#include "GameLogic/GameLogic.h"
#endif


#define PROFILE_ERROR_LIMIT	0.94f	//fraction of profiled result needed to get a match.  Allows some room for error/fluctuation.

//Hack to get access to a static method on the W3DDevice side. -MW
extern Bool testMinimumRequirements(ChipsetType *videoChipType, MemValueType *numRAM);

GameLODManager *TheGameLODManager=nullptr;

static const FieldParse TheStaticGameLODFieldParseTable[] =
{
	{ "MinimumFPS",						INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_minFPS)},
	{ "MinimumProcessorFps",			INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_minProcessorFPS)},
	{ "SampleCount2D",					INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_sampleCount2D ) },
	{ "SampleCount3D",					INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_sampleCount3D ) },
	{ "StreamCount",					INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_streamCount ) },
	{ "MaxParticleCount",				INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_maxParticleCount ) },
	{ "UseShadowVolumes",				INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useShadowVolumes ) },
	{ "UseShadowDecals",				INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useShadowDecals ) },
	{ "UseCloudMap",					INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useCloudMap ) },
	{ "UseLightMap",					INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useLightMap ) },
	{ "ShowSoftWaterEdge",				INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_showSoftWaterEdge ) },
	{ "MaxTankTrackEdges",				INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_maxTankTrackEdges) },
	{ "MaxTankTrackOpaqueEdges",		INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_maxTankTrackOpaqueEdges) },
	{ "MaxTankTrackFadeDelay",			INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_maxTankTrackFadeDelay) },
	{ "UseBuildupScaffolds",			INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useBuildupScaffolds ) },
	{ "UseTreeSway",					INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useTreeSway ) },
	{ "UseEmissiveNightMaterials",		INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useEmissiveNightMaterials ) },
	{ "UseHeatEffects",					INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_useHeatEffects ) },
	{ "SkipTranslucencySort",		INI::parseBool,					nullptr,	offsetof( StaticGameLODInfo, m_skipTranslucencySort ) },
	{ "TextureReductionFactor",		INI::parseInt,					nullptr,	offsetof( StaticGameLODInfo, m_textureReduction ) },
	{ nullptr, nullptr, nullptr, 0 }
};

static const char *const StaticGameLODNames[]=
{
	"Low",
	"Medium",
	"High",
	"VeryHigh",
	"Custom"
};
static_assert(ARRAY_SIZE(StaticGameLODNames) == STATIC_GAME_LOD_COUNT, "Incorrect array size");

StaticGameLODInfo::StaticGameLODInfo()
{
	m_minFPS=0;
	m_minProcessorFPS=0;
	m_sampleCount2D=6;
	m_sampleCount3D=24;
	m_streamCount=2;
	m_maxParticleCount=2500;

	m_useShadowVolumes=TRUE;
	m_useShadowDecals=TRUE;
	m_useCloudMap=TRUE;
	m_useLightMap=TRUE;
	m_showSoftWaterEdge=TRUE;
	m_maxTankTrackEdges=100;
	m_maxTankTrackOpaqueEdges=25;
	m_maxTankTrackFadeDelay=300000;
	m_useBuildupScaffolds=TRUE;
	m_useTreeSway=TRUE;
	m_useEmissiveNightMaterials=TRUE;
	m_useHeatEffects=TRUE;
	m_skipTranslucencySort=FALSE;
	m_textureReduction = 0;	//none
	m_useFpsLimit = TRUE;
	m_enableDynamicLOD = TRUE;
	m_useTrees = TRUE;
}

static const FieldParse TheDynamicGameLODFieldParseTable[] =
{
	{ "MinimumFPS",						INI::parseInt,					nullptr,	offsetof( DynamicGameLODInfo, m_minFPS)},
	{ "ParticleSkipMask",				INI::parseInt,					nullptr,	offsetof( DynamicGameLODInfo, m_dynamicParticleSkipMask)},
	{ "DebrisSkipMask",					INI::parseInt,					nullptr,	offsetof( DynamicGameLODInfo, m_dynamicDebrisSkipMask)},
	{ "SlowDeathScale",					INI::parseReal,					nullptr,	offsetof( DynamicGameLODInfo, m_slowDeathScale)},
	{ "MinParticlePriority",			INI::parseIndexList, ParticlePriorityNames,	offsetof( DynamicGameLODInfo, m_minDynamicParticlePriority)},
	{ "MinParticleSkipPriority",		INI::parseIndexList, ParticlePriorityNames,	offsetof( DynamicGameLODInfo, m_minDynamicParticleSkipPriority)},
	{ nullptr, nullptr, nullptr, 0 }
};

static const char *const DynamicGameLODNames[]=
{
	"Low",
	"Medium",
	"High",
	"VeryHigh"
};
static_assert(ARRAY_SIZE(DynamicGameLODNames) == DYNAMIC_GAME_LOD_COUNT, "Incorrect array size");

DynamicGameLODInfo::DynamicGameLODInfo()
{
	m_minFPS=0;
	m_dynamicParticleSkipMask=0;
	m_dynamicDebrisSkipMask=0;
	m_slowDeathScale=1.0f;
	m_minDynamicParticlePriority = PARTICLE_PRIORITY_LOWEST;
	m_minDynamicParticleSkipPriority = PARTICLE_PRIORITY_LOWEST;
};

//Keep this in sync with enum in GameLOD.h
static const char *const VideoNames[] =
{
	"XX",
	"V2",
	"V3",
	"V4",
	"V5",
	"TNT",
	"TNT2",
	"GF2",
	"R100",
	"PS11",
	"GF3",
	"GF4",
	"PS14",
	"R200",
	"PS20",
	"R300",
	nullptr
};
static_assert(ARRAY_SIZE(VideoNames) == DC_MAX + 1, "Incorrect array size");

// The CPU is not detected, so CPU speed and benchmark lines are read and discarded
void parseReallyLowMHz(INI* ini)
{
	ini->getNextToken();
}

void INI::parseBenchProfile( INI* ini)
{
	for (Int i=0; i<5; ++i)
	{
		ini->getNextToken();
	}
}

/**Parse a description of all the LOD settings for a given detail level*/
void INI::parseLODPreset( INI* ini )
{
	const char *c;
	AsciiString name;

	// read the name
	c = ini->getNextToken();
	name.set( c );	//name of detail level - low, medium, high

	if( TheGameLODManager )
	{
		StaticGameLODLevel index = (StaticGameLODLevel)TheGameLODManager->getStaticGameLODIndex(name);
		if (index != STATIC_GAME_LOD_UNKNOWN)
		{
			LODPresetInfo *preset = TheGameLODManager->newLODPreset(index);

			if (preset)
			{
				// CPU type and MHz
				ini->getNextToken();
				ini->getNextToken();
				INI::parseIndexList(ini,nullptr,&preset->m_videoType,VideoNames);
				INI::parseInt(ini,nullptr,&preset->m_memory,nullptr);
			}
		}
	}
}

GameLODManager::GameLODManager()
{
	m_currentStaticLOD = STATIC_GAME_LOD_UNKNOWN;
	m_currentDynamicLOD = DYNAMIC_GAME_LOD_HIGH;
	m_numParticleGenerations=0;
	m_dynamicParticleSkipMask=0;
	m_numDebrisGenerations=0;
	m_dynamicDebrisSkipMask=0;
	m_videoPassed=false;
	m_cpuPassed=false;
	m_memPassed=false;
	m_slowDeathScale=1.0f;
	m_idealDetailLevel = STATIC_GAME_LOD_UNKNOWN;
	m_videoChipType = DC_MAX;
	m_numRAM=0;
#if defined(GENONLINE)
	m_adaptiveParticleSkipMask = 0;
	m_adaptiveMinParticlePriority = PARTICLE_PRIORITY_LOWEST;
	m_adaptiveMinParticleSkipPriority = PARTICLE_PRIORITY_LOWEST;
	m_effectiveParticleSkipMask = 0;
	m_effectiveMinParticlePriority = PARTICLE_PRIORITY_LOWEST;
	m_effectiveMinParticleSkipPriority = PARTICLE_PRIORITY_LOWEST;
#endif

	for (Int i=0; i<STATIC_GAME_LOD_CUSTOM; i++)
		m_numLevelPresets[i]=0;

	initStaticLODLevels();
};

GameLODManager::~GameLODManager()
{

}

void GameLODManager::initStaticLODLevels()
{
	// TheSuperHackers @info Initialize new system specs in this function when we cannot rely on new edits to GameLOD.ini.

	StaticGameLODInfo& veryhigh = m_staticGameLODInfo[STATIC_GAME_LOD_VERY_HIGH];
	veryhigh.m_minFPS = 55;
	veryhigh.m_minProcessorFPS = 59;
	veryhigh.m_sampleCount2D = 6;
	veryhigh.m_sampleCount3D = 24;
	veryhigh.m_streamCount = 2;
	veryhigh.m_maxParticleCount = 5000;
	veryhigh.m_useShadowVolumes = TRUE;
	veryhigh.m_useShadowDecals = TRUE;
	veryhigh.m_useCloudMap = TRUE;
	veryhigh.m_useLightMap = TRUE;
	veryhigh.m_showSoftWaterEdge = TRUE;
	veryhigh.m_maxTankTrackEdges = 100;
	veryhigh.m_maxTankTrackOpaqueEdges = 25;
	veryhigh.m_maxTankTrackFadeDelay = 60000;
	veryhigh.m_useBuildupScaffolds = TRUE;
	veryhigh.m_useTreeSway = TRUE;
	veryhigh.m_useEmissiveNightMaterials = TRUE;
	veryhigh.m_useHeatEffects = TRUE;
	veryhigh.m_skipTranslucencySort = FALSE;
	veryhigh.m_textureReduction = 0;
	veryhigh.m_useFpsLimit = TRUE;
	veryhigh.m_enableDynamicLOD = TRUE;
	veryhigh.m_useTrees = TRUE;
}

LODPresetInfo *GameLODManager::newLODPreset(StaticGameLODLevel index)
{
	if (index >= 0 && index < STATIC_GAME_LOD_COUNT)
	{
		if (m_numLevelPresets[index] < MAX_LOD_PRESETS_PER_LEVEL)
		{
			m_numLevelPresets[index]++;
			return &m_lodPresets[index][m_numLevelPresets[index]-1];
		}

		DEBUG_CRASH(( "GameLODManager::newLODPreset - Too many presets defined for '%s'", TheGameLODManager->getStaticGameLODLevelName(index)));
	}

	return nullptr;
}

void GameLODManager::init()
{
	INI ini;
	//Get Presets for each LOD level.
	ini.loadFileDirectory( "Data\\INI\\GameLOD", INI_LOAD_OVERWRITE, nullptr );

	//Get presets for each known hardware configuration
	ini.loadFileDirectory( "Data\\INI\\GameLODPresets", INI_LOAD_OVERWRITE, nullptr);

	//Get Presets for custom LOD level by pulling them out of initial globaldata (which should
	//have all settings already applied).
	refreshCustomStaticLODLevel();

	//Override with user preferences
	OptionPreferences optionPref;

	StaticGameLODLevel userSetDetail=(StaticGameLODLevel)optionPref.getStaticGameDetail();

	m_idealDetailLevel=(StaticGameLODLevel)optionPref.getIdealStaticGameDetail();

	//always get this data in case we need it later.
	testMinimumRequirements(nullptr,&m_numRAM);

	if ((Real)(m_numRAM)/(Real)(256*1024*1024) >= PROFILE_ERROR_LIMIT)
		m_memPassed=TRUE;	//check if they have at least 256 MB

	if (TheGlobalData->m_forceBenchmark)
	{
		m_idealDetailLevel = STATIC_GAME_LOD_UNKNOWN;
	}

	if (userSetDetail == STATIC_GAME_LOD_CUSTOM)
	{
		TheWritableGlobalData->m_textureReductionFactor = optionPref.getTextureReduction();
		TheWritableGlobalData->m_useShadowVolumes = optionPref.get3DShadowsEnabled();
		TheWritableGlobalData->m_useShadowDecals = optionPref.get2DShadowsEnabled();
		TheWritableGlobalData->m_enableBehindBuildingMarkers = optionPref.getBuildingOcclusionEnabled();
		TheWritableGlobalData->m_maxParticleCount = optionPref.getParticleCap();
		TheWritableGlobalData->m_enableDynamicLOD = optionPref.getDynamicLODEnabled();
		TheWritableGlobalData->m_useFpsLimit = optionPref.getFPSLimitEnabled();
		TheWritableGlobalData->m_useLightMap = optionPref.getLightmapEnabled();
		TheWritableGlobalData->m_useCloudMap = optionPref.getCloudShadowsEnabled();
		TheWritableGlobalData->m_showSoftWaterEdge = optionPref.getSmoothWaterEnabled();
		TheWritableGlobalData->m_useHeatEffects = optionPref.getUseHeatEffects();
		TheWritableGlobalData->m_useDrawModuleLOD = optionPref.getExtraAnimationsDisabled();
		TheWritableGlobalData->m_useTreeSway = !TheWritableGlobalData->m_useDrawModuleLOD;	//borrow same setting.
		TheWritableGlobalData->m_useTrees = optionPref.getTreesEnabled();
	}

	setStaticLODLevel(userSetDetail);
}

void GameLODManager::refreshCustomStaticLODLevel()
{
	StaticGameLODInfo *lodInfo=&m_staticGameLODInfo[STATIC_GAME_LOD_CUSTOM];

	lodInfo->m_maxParticleCount=TheGlobalData->m_maxParticleCount;
	lodInfo->m_useShadowVolumes=TheGlobalData->m_useShadowVolumes;
	lodInfo->m_useShadowDecals=TheGlobalData->m_useShadowDecals;
	lodInfo->m_useCloudMap=TheGlobalData->m_useCloudMap;
	lodInfo->m_useLightMap=TheGlobalData->m_useLightMap;
	lodInfo->m_showSoftWaterEdge=TheGlobalData->m_showSoftWaterEdge;
	lodInfo->m_maxTankTrackEdges=TheGlobalData->m_maxTankTrackEdges;
	lodInfo->m_maxTankTrackOpaqueEdges=TheGlobalData->m_maxTankTrackOpaqueEdges;
	lodInfo->m_maxTankTrackFadeDelay=TheGlobalData->m_maxTankTrackFadeDelay;
	lodInfo->m_useBuildupScaffolds=!TheGlobalData->m_useDrawModuleLOD;
	lodInfo->m_useHeatEffects = TheGlobalData->m_useHeatEffects;
	lodInfo->m_skipTranslucencySort = TheGlobalData->m_skipTranslucencySort;
	lodInfo->m_useTreeSway=lodInfo->m_useBuildupScaffolds;// Borrow same setting. //TheGlobalData->m_useTreeSway;
	lodInfo->m_textureReduction=TheGlobalData->m_textureReductionFactor;
	lodInfo->m_useFpsLimit = TheGlobalData->m_useFpsLimit;
	lodInfo->m_enableDynamicLOD=TheGlobalData->m_enableDynamicLOD;
	lodInfo->m_useTrees = TheGlobalData->m_useTrees;

}

/**Convert LOD name to an index*/
Int GameLODManager::getStaticGameLODIndex(AsciiString name)
{
	for (Int i=0; i<STATIC_GAME_LOD_COUNT; ++i)
	{
		if (name.compareNoCase(StaticGameLODNames[i]) == 0)
			return i;
	}

	DEBUG_CRASH(( "GameLODManager::getGameLODIndex - Invalid LOD name '%s'", name.str() ));
	return STATIC_GAME_LOD_UNKNOWN;
}

/**Parse a description of all the LOD settings for a given detail level*/
void INI::parseStaticGameLODDefinition( INI* ini )
{
	const char *c;
	AsciiString name;

	// read the name
	c = ini->getNextToken();
	name.set( c );

	if( TheGameLODManager )
	{
		Int index = TheGameLODManager->getStaticGameLODIndex(name);
		if (index != STATIC_GAME_LOD_UNKNOWN)
		{
			StaticGameLODInfo *lodInfo = &(TheGameLODManager->m_staticGameLODInfo[index]);

			// parse the ini definition
			ini->initFromINI( lodInfo, TheStaticGameLODFieldParseTable );
		}
	}
}

/**Parse an LOD level*/
void INI::parseStaticGameLODLevel( INI* ini, void * , void *store, const void*)
{
	const char *tok=ini->getNextToken();
	for (Int i=0; i<STATIC_GAME_LOD_COUNT; i++)
		if( stricmp(tok, StaticGameLODNames[i]) == 0 )
		{	*(StaticGameLODLevel*)store = (StaticGameLODLevel)i;
			return;
		}

	DEBUG_CRASH(("invalid GameLODLevel token %s -- expected LOW/MEDIUM/HIGH",tok));
	throw INI_INVALID_DATA;
}

const char *GameLODManager::getStaticGameLODLevelName(StaticGameLODLevel level)
{
	return StaticGameLODNames[level];
}

/**Function which calculates the recommended LOD level for current hardware
configuration.*/
StaticGameLODLevel GameLODManager::getRecommendedStaticLODLevel()
{
	//Check if we have never done the test on current system
	if (m_idealDetailLevel == STATIC_GAME_LOD_UNKNOWN)
	{
		//search all our presets for matching hardware
		m_idealDetailLevel = STATIC_GAME_LOD_LOW;

		//get system configuration - only need vide chip type, got rest in ::init().
		testMinimumRequirements(&m_videoChipType,nullptr);
		if (m_videoChipType == DC_UNKNOWN)
			m_videoChipType = DC_TNT2;	//presume it's at least TNT2 level

		Int numMBRam=m_numRAM/(1024*1024);

		for (Int i=STATIC_GAME_LOD_LAST; i >= STATIC_GAME_LOD_FIRST; i--)
		{
				LODPresetInfo *preset=&m_lodPresets[i][0];	//pointer to first preset at this LOD level.
				for (Int j=0; j<m_numLevelPresets[i]; j++)
				{
					// Any current CPU outruns every preset, so the CPU type and MHz of a preset are not checked
					if(	m_videoChipType >= preset->m_videoType &&
							((Real)numMBRam/(Real)preset->m_memory >= PROFILE_ERROR_LIMIT)
						)
					{	m_idealDetailLevel = (StaticGameLODLevel)i;
						break;
					}

					preset++;	//skip to next preset

				}
				if (m_idealDetailLevel >= i)
					break;	//we already found a higher level than the remaining presets so no need to keep searching.
		}
		//Save ideal detail level for future usage
		OptionPreferences optionPref;
		optionPref["IdealStaticGameLOD"] = getStaticGameLODLevelName(m_idealDetailLevel);
		if (getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)	//save for future usage.
			optionPref["StaticGameLOD"] = getStaticGameLODLevelName(m_idealDetailLevel);
		optionPref.write();
	}

	return m_idealDetailLevel;
}

/**Set all game systems to match the desired LOD level.*/
Bool GameLODManager::setStaticLODLevel(StaticGameLODLevel level)
{
	if (!TheGlobalData->m_enableStaticLOD)
	{	m_currentStaticLOD = STATIC_GAME_LOD_CUSTOM;
		return FALSE;
	}

	if (level == STATIC_GAME_LOD_UNKNOWN || (level != STATIC_GAME_LOD_CUSTOM && m_currentStaticLOD == level))
		return FALSE;	//level is already applied.  Custom levels are always applied since random options could change.

	applyStaticLODLevel(level);
	m_currentStaticLOD = level;

	return TRUE;
}

void GameLODManager::applyStaticLODLevel(StaticGameLODLevel level)
{
///@todo: Still need to implement these settings:
//	m_sampleCount2D=6;
//	m_sampleCount3D=24;
//	m_streamCount=2;
//	m_useEmissiveNightMaterials=TRUE;

	//save previous info for this level since it may be overwritten by refreshCustomStaticLODLevel().
	StaticGameLODInfo prevLodBackup;
	if (m_currentStaticLOD != STATIC_GAME_LOD_UNKNOWN)
		prevLodBackup=m_staticGameLODInfo[m_currentStaticLOD];

	if (level == STATIC_GAME_LOD_CUSTOM)
		refreshCustomStaticLODLevel();	//store current settings into custom preset

	StaticGameLODInfo *lodInfo=&m_staticGameLODInfo[level];
	StaticGameLODInfo *prevLodInfo=&prevLodBackup;

	Int requestedTextureReduction;
	Bool requestedTrees;
	if (level == STATIC_GAME_LOD_CUSTOM)
	{
		requestedTextureReduction = lodInfo->m_textureReduction;
		requestedTrees = lodInfo->m_useTrees;
	}
	else
	{
		//normal non-custom level gets texture reduction based on recommendation
		StaticGameLODLevel textureLevel = getRecommendedTextureLODLevel();
		if (textureLevel == STATIC_GAME_LOD_UNKNOWN)
			textureLevel = level;
		requestedTextureReduction = getLevelTextureReduction(textureLevel);

		//only use trees if memory requirement passed.
		requestedTrees = m_memPassed;
	}

	if (TheGlobalData)
	{
		GlobalData::setInAllOverrides( &GlobalData::m_maxParticleCount, lodInfo->m_maxParticleCount );
		GlobalData::setInAllOverrides( &GlobalData::m_useShadowVolumes, lodInfo->m_useShadowVolumes );
		GlobalData::setInAllOverrides( &GlobalData::m_useShadowDecals, lodInfo->m_useShadowDecals );

		GlobalData::setInAllOverrides( &GlobalData::m_textureReductionFactor, requestedTextureReduction );

		//Check if shadow state changed
		if (m_currentStaticLOD == STATIC_GAME_LOD_UNKNOWN	||
			lodInfo->m_useShadowVolumes != prevLodInfo->m_useShadowVolumes ||
			lodInfo->m_useShadowDecals != prevLodInfo->m_useShadowDecals)
		{
			if (TheGameClient)
			{
				TheGameClient->releaseShadows();	//free all shadows
				TheGameClient->allocateShadows();	//allocate those shadows that are enabled.
			}
		}

		GlobalData::setInAllOverrides( &GlobalData::m_useCloudMap, lodInfo->m_useCloudMap );
		GlobalData::setInAllOverrides( &GlobalData::m_useLightMap, lodInfo->m_useLightMap );
		GlobalData::setInAllOverrides( &GlobalData::m_showSoftWaterEdge, lodInfo->m_showSoftWaterEdge );
		//Check if shoreline blending mode has changed
		if (m_currentStaticLOD == STATIC_GAME_LOD_UNKNOWN || lodInfo->m_showSoftWaterEdge != prevLodInfo->m_showSoftWaterEdge)
		{
			if (TheTerrainVisual)
				TheTerrainVisual->setShoreLineDetail();
		}

		GlobalData::setInAllOverrides( &GlobalData::m_maxTankTrackEdges, lodInfo->m_maxTankTrackEdges );
		GlobalData::setInAllOverrides( &GlobalData::m_maxTankTrackOpaqueEdges, lodInfo->m_maxTankTrackOpaqueEdges );
		GlobalData::setInAllOverrides( &GlobalData::m_maxTankTrackFadeDelay, lodInfo->m_maxTankTrackFadeDelay );
		GlobalData::setInAllOverrides( &GlobalData::m_useTreeSway, lodInfo->m_useTreeSway );
		GlobalData::setInAllOverrides( &GlobalData::m_useDrawModuleLOD, !lodInfo->m_useBuildupScaffolds );
		GlobalData::setInAllOverrides( &GlobalData::m_useHeatEffects, lodInfo->m_useHeatEffects );
		GlobalData::setInAllOverrides( &GlobalData::m_enableDynamicLOD, lodInfo->m_enableDynamicLOD );
		GlobalData::setInAllOverrides( &GlobalData::m_useFpsLimit, lodInfo->m_useFpsLimit );
		GlobalData::setInAllOverrides( &GlobalData::m_useTrees, requestedTrees );
		// GameData is the baseline a detail level can only add to, and re-enabling costs a mesh cache rebuild
		const Bool skipSort = lodInfo->m_skipTranslucencySort || TheGlobalData->m_skipTranslucencySort;
		if (WW3D::Is_Sorting_Enabled() == skipSort)
		{
			WW3D::Enable_Sorting(!skipSort);
		}

		if (!m_memPassed) {
			TheWritableGlobalData->m_shellMapOn = false;
		}
	}

	if (TheTerrainVisual)
		TheTerrainVisual->setTerrainTracksDetail();

	if (TheGameClient)
		TheGameClient->setTextureLOD(requestedTextureReduction);
}

/**Parse a description of all the LOD settings for a given detail level*/
void INI::parseDynamicGameLODDefinition( INI* ini )
{
	const char *c;
	AsciiString name;

	// read the name
	c = ini->getNextToken();
	name.set( c );

	if( TheGameLODManager )
	{
		Int index = TheGameLODManager->getDynamicGameLODIndex(name);
		if (index != DYNAMIC_GAME_LOD_UNKNOWN)
		{
			DynamicGameLODInfo *lodInfo = &(TheGameLODManager->m_dynamicGameLODInfo[index]);

			// parse the ini weapon definition
			ini->initFromINI( lodInfo, TheDynamicGameLODFieldParseTable );
		}
	}
}

/**Parse an LOD level*/
void INI::parseDynamicGameLODLevel( INI* ini, void * , void *store, const void*)
{
	const char *tok=ini->getNextToken();
	for (Int i=0; i<DYNAMIC_GAME_LOD_COUNT; i++)
		if( stricmp(tok, DynamicGameLODNames[i]) == 0 )
		{	*(DynamicGameLODLevel*)store = (DynamicGameLODLevel)i;
			return;
		}

	DEBUG_CRASH(("invalid GameLODLevel token %s -- expected LOW/MEDIUM/HIGH",tok));
	throw INI_INVALID_DATA;
}

/**Convert LOD name to an index*/
Int GameLODManager::getDynamicGameLODIndex(AsciiString name)
{
	for (Int i=0; i<DYNAMIC_GAME_LOD_COUNT; ++i)
	{
		if (name.compareNoCase(DynamicGameLODNames[i]) == 0)
			return i;
	}

	DEBUG_CRASH(( "GameLODManager::getGameLODIndex - Invalid LOD name '%s'", name.str() ));
	return STATIC_GAME_LOD_UNKNOWN;
}

const char *GameLODManager::getDynamicGameLODLevelName(DynamicGameLODLevel level)
{
	return DynamicGameLODNames[level];
}

/**Given an average fps, return the optimal dynamic LOD level that matches this fps.*/
DynamicGameLODLevel GameLODManager::findDynamicLODLevel(Real averageFPS)
{
	Int ifps=(Int)(averageFPS);	//convert to integer.

	for (Int i=DYNAMIC_GAME_LOD_VERY_HIGH; i>=DYNAMIC_GAME_LOD_LOW; i--)
	{
		//check which of the LOD levels matches our fps
		if (m_dynamicGameLODInfo[i].m_minFPS < ifps)
			return (DynamicGameLODLevel)i;
	}
	return DYNAMIC_GAME_LOD_LOW;	//none of the low levels were slow enough so pick the lowest.
}

/**Set all game systems to match the desired LOD level.*/
Bool GameLODManager::setDynamicLODLevel(DynamicGameLODLevel level)
{
	if (level == DYNAMIC_GAME_LOD_UNKNOWN || m_currentDynamicLOD == level)
		return FALSE;

	m_currentDynamicLOD = level;

	applyDynamicLODLevel(level);

	return TRUE;
}

void GameLODManager::applyDynamicLODLevel(DynamicGameLODLevel level)
{
	m_numParticleGenerations=0;
	m_dynamicParticleSkipMask=m_dynamicGameLODInfo[level].m_dynamicParticleSkipMask;

	m_numDebrisGenerations=0;
	m_dynamicDebrisSkipMask=m_dynamicGameLODInfo[level].m_dynamicDebrisSkipMask;

	m_slowDeathScale=m_dynamicGameLODInfo[level].m_slowDeathScale;
	m_minDynamicParticlePriority=m_dynamicGameLODInfo[level].m_minDynamicParticlePriority;
	m_minDynamicParticleSkipPriority=m_dynamicGameLODInfo[level].m_minDynamicParticleSkipPriority;
#if defined(GENONLINE)

	applyEffectiveParticleLOD();
}

/**Combine the dynamic LOD with the adaptive quality: skip more, drop more priorities.*/
void GameLODManager::applyEffectiveParticleLOD()
{
	m_effectiveParticleSkipMask = m_dynamicParticleSkipMask | m_adaptiveParticleSkipMask;
	m_effectiveMinParticlePriority = max(m_minDynamicParticlePriority, m_adaptiveMinParticlePriority);
	m_effectiveMinParticleSkipPriority = max(m_minDynamicParticleSkipPriority, m_adaptiveMinParticleSkipPriority);
}

void GameLODManager::setAdaptiveParticleLevel(Int adaptiveQualityLevel)
{
	DynamicGameLODLevel source = DYNAMIC_GAME_LOD_UNKNOWN;
	const Int particleLod = AdaptiveQualityLevels::level(adaptiveQualityLevel).particleLod;
	if (particleLod == AdaptiveQualityLevels::PARTICLE_LOD_LOW)
	{
		source = DYNAMIC_GAME_LOD_LOW;
	}
	else if (particleLod == AdaptiveQualityLevels::PARTICLE_LOD_MEDIUM)
	{
		source = DYNAMIC_GAME_LOD_MEDIUM;
	}

	if (source == DYNAMIC_GAME_LOD_UNKNOWN)
	{
		m_adaptiveParticleSkipMask = 0;
		m_adaptiveMinParticlePriority = PARTICLE_PRIORITY_LOWEST;
		m_adaptiveMinParticleSkipPriority = PARTICLE_PRIORITY_LOWEST;
	}
	else
	{
		m_adaptiveParticleSkipMask = m_dynamicGameLODInfo[source].m_dynamicParticleSkipMask;
		m_adaptiveMinParticlePriority = m_dynamicGameLODInfo[source].m_minDynamicParticlePriority;
		m_adaptiveMinParticleSkipPriority = m_dynamicGameLODInfo[source].m_minDynamicParticleSkipPriority;
	}

	m_numParticleGenerations = 0;
	applyEffectiveParticleLOD();
#endif
}

Int GameLODManager::getRecommendedTextureReduction()
{
	StaticGameLODLevel level = getRecommendedTextureLODLevel();

	if (level == STATIC_GAME_LOD_UNKNOWN)
	{
		level = getStaticLODLevel();
	}
	return getLevelTextureReduction(level);
}

StaticGameLODLevel GameLODManager::getRecommendedTextureLODLevel()
{
	// TheSuperHackers @bugfix xezon 24/09/2025 Disables the recommended static LOD level for texture reduction
	// because the benchmark code always generates a low level for it. Can revisit if the benchmarking is changed.
	constexpr const Bool UseRecommendedStaticLODLevel = FALSE;

	StaticGameLODLevel level = STATIC_GAME_LOD_LOW;

	// Force low res textures if user has less than 256 MB.
	if (m_memPassed)
	{
		if constexpr (UseRecommendedStaticLODLevel)
		{
			level = getRecommendedStaticLODLevel();
		}
		else
		{
			level = STATIC_GAME_LOD_UNKNOWN;
		}
	}
	return level;
}

Int GameLODManager::getLevelTextureReduction(StaticGameLODLevel level)
{
	return m_staticGameLODInfo[level].m_textureReduction;
}

Bool GameLODManager::didMemPass()
{
	return m_memPassed;
}
