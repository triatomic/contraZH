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

// FILE: ThingFactory.cpp /////////////////////////////////////////////////////////////////////////
// Created:   Colin Day, April 2001
// Desc:		This is how we go and make our things, we make our things, we make our things!
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/DrawModule.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/MapObject.h"
#include "Common/ModuleFactory.h"
#include "Common/RandomValue.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/CreateModule.h"
#include "Common/ProductionPrerequisite.h"
#include "GameClient/GameClient.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#if defined(GENONLINE)
#include "GameNetwork/Online/IOnlineGameHooks.h"
#endif


enum { TEMPLATE_HASH_SIZE = 12288 };

// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
ThingFactory *TheThingFactory = nullptr;  ///< Thing manager singleton declaration

// STATIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
// An object read again from a saved file, beside the one in use.
struct EditedObject
{
	const ThingTemplate *running;	///< null for an object the game started without
	const ThingTemplate *source;	///< the object it was copied from before its own lines
	ThingTemplate *edited;
};
typedef std::vector<EditedObject> EditedObjects;

static EditedObjects *TheEditedObjects = nullptr;	///< collects the objects of a saved file while it is read again

//-------------------------------------------------------------------------------------------------
static Bool haveObjectFilesChanged(FilenameList *changed)
{
	static LooseFileWatch watch("Data\\INI\\Object.ini", "Data\\INI\\Object\\");
	return watch.hasChanged(changed);
}

//-------------------------------------------------------------------------------------------------
static void parseEditedObject(INI *ini, const AsciiString &name, const AsciiString &sourceName, Bool extend)
{
	EditedObject object;
	object.running = TheThingFactory->findTemplate(name, FALSE);
	object.source = TheThingFactory->findTemplate(sourceName.isEmpty() ? AsciiString("DefaultThingTemplate") : sourceName, FALSE);
	for (EditedObjects::const_iterator it = TheEditedObjects->begin(); object.source == nullptr && it != TheEditedObjects->end(); ++it)
	{
		if (it->edited->getName() == sourceName)
		{
			object.source = it->edited;
		}
	}
	if (object.source == nullptr)
	{
		throw INI_INVALID_DATA;
	}

	object.edited = newInstance(ThingTemplate);
	*object.edited = *object.source;
	// A map's overrides belong to the source.
	object.edited->setNextOverride(nullptr);
	object.edited->friend_setTemplateName(name);
	if (extend)
	{
		object.edited->setCopiedFromDefaultExtended();
	}
	else
	{
		object.edited->setCopiedFromDefault();
	}
	TheEditedObjects->push_back(object);

	const Bool reskin = !extend && sourceName.isNotEmpty();
	ini->initFromINI(object.edited, reskin ? object.edited->getReskinFieldParse() : object.edited->getFieldParse());
}

//-------------------------------------------------------------------------------------------------
static Bool hasModuleData(const ModuleInfo &modules, const ModuleData *data)
{
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		if (modules.getNthData(i) == data)
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Copies the draw data of an edited object into the one in use. Returns how many modules need a restart instead. */
//-------------------------------------------------------------------------------------------------
static Int copyEditedDraws(const EditedObject &object, std::set<const ModuleData *> &copied)
{
	const ModuleInfo &edited = object.edited->getDrawModuleInfo();
	if (object.running == nullptr)
	{
		return edited.getCount();
	}

	const ModuleInfo &running = object.running->getDrawModuleInfo();
	const ModuleInfo &source = object.source->getDrawModuleInfo();
	Int restarts = 0;
	for (Int i = 0; i < edited.getCount(); ++i)
	{
		const ModuleData *data = nullptr;
		for (Int k = 0; k < running.getCount() && data == nullptr; ++k)
		{
			if (running.getNthTag(k) == edited.getNthTag(i) && running.getNthName(k) == edited.getNthName(i))
			{
				data = running.getNthData(k);
			}
		}

		if (data == edited.getNthData(i))
		{
			continue;
		}
		// Data inherited from the source also draws the source, so it cannot take this object's values.
		if (data == nullptr || hasModuleData(source, data))
		{
			++restarts;
		}
		else if (const_cast<ModuleData *>(data)->copyEdited(edited.getNthData(i)))
		{
			copied.insert(data);
		}
	}
	return restarts;
}
#endif

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE METHODS
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Free all data loaded into this template database */
//-------------------------------------------------------------------------------------------------
void ThingFactory::freeDatabase()
{
	while (m_firstTemplate)
	{
		ThingTemplate* tmpl = m_firstTemplate;
		m_firstTemplate = m_firstTemplate->friend_getNextTemplate();
		deleteInstance(tmpl);
	}

	m_templateHashMap.clear();

}

//-------------------------------------------------------------------------------------------------
/** add the thing template passed in, into the database */
//-------------------------------------------------------------------------------------------------
void ThingFactory::addTemplate( ThingTemplate *tmplate )
{
	ThingTemplateHashMapIt tIt = m_templateHashMap.find(tmplate->getName());

	if (tIt != m_templateHashMap.end()) {
		DEBUG_CRASH(("Duplicate Thing Template name found: %s", tmplate->getName().str()));
	}

	// Link it to the list
	tmplate->friend_setNextTemplate(m_firstTemplate);
	m_firstTemplate = tmplate;

	// Add it to the hash table.
	m_templateHashMap[tmplate->getName()] = tmplate;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC METHODS
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ThingFactory::ThingFactory()
{
	m_firstTemplate = nullptr;
	m_nextTemplateID = 1;	// not zero!

#ifdef USING_STLPORT
	m_templateHashMap.resize( TEMPLATE_HASH_SIZE );
#else
	m_templateHashMap.reserve( TEMPLATE_HASH_SIZE );
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ThingFactory::~ThingFactory()
{

	// free all the template data
	freeDatabase();

}

//-------------------------------------------------------------------------------------------------
/** Create a new template with name 'name' and add to our template list */
//-------------------------------------------------------------------------------------------------
ThingTemplate *ThingFactory::newTemplate( const AsciiString& name )
{
	ThingTemplate *newTemplate;

	// allocate template
	newTemplate = newInstance(ThingTemplate);

	// if the default template is present, get it and copy over any data to the new template
	const ThingTemplate *defaultT = findTemplate( "DefaultThingTemplate", FALSE );
	if( defaultT )
	{

		// copy over static data
		*newTemplate = *defaultT;
		newTemplate->setCopiedFromDefault();

	}

	// give template a unique identifier
	newTemplate->friend_setTemplateID( m_nextTemplateID++ );
	DEBUG_ASSERTCRASH( m_nextTemplateID != 0, ("m_nextTemplateID wrapped to zero") );

	// assign name
	newTemplate->friend_setTemplateName( name );

	// add to list
	addTemplate( newTemplate );

	// return the newly created template
	return newTemplate;

}

//-------------------------------------------------------------------------------------------------
/** Create newTemplate, copy data from final override of 'thingTemplate' to the newly created one,
	* and add newTemplate as the m_override of that final override.  NOTE that newTemplate
	* is *NOT* added to master template list, it is a hidden place to store
	* override values for 'thingTemplate' */
//-------------------------------------------------------------------------------------------------
ThingTemplate* ThingFactory::newOverride( ThingTemplate *thingTemplate )
{

	// sanity
	DEBUG_ASSERTCRASH( thingTemplate, ("newOverride(): null 'parent' thing template") );

	// sanity just for debugging, the weapon must be in the master list to do overrides
	DEBUG_ASSERTCRASH( findTemplate( thingTemplate->getName() ) != nullptr,
										 ("newOverride(): Thing template '%s' not in master list",
										 thingTemplate->getName().str()) );

	// find final override of the 'parent' template
	ThingTemplate *child = (ThingTemplate*) thingTemplate->friend_getFinalOverride();

	// allocate new template
	ThingTemplate *newTemplate = newInstance(ThingTemplate);

	// copy data from final override to 'newTemplate' as a set of initial default values
	*newTemplate = *child;
	newTemplate->setCopiedFromDefault();

	newTemplate->markAsOverride();
	child->setNextOverride(newTemplate);

	// return the newly created override for us to set values with etc
	return newTemplate;

}

//-------------------------------------------------------------------------------------------------
/** Init */
//-------------------------------------------------------------------------------------------------
void ThingFactory::init()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// Noted before the read, so a save during startup still reloads.
	haveObjectFilesChanged(nullptr);
#endif
}

//-------------------------------------------------------------------------------------------------
/** Reset */
//-------------------------------------------------------------------------------------------------
void ThingFactory::reset()
{
	ThingTemplate *t;
	// go through all templates and delete any overrides
	for( t = m_firstTemplate; t; /* empty */ )
	{
		Bool possibleAdjustment = FALSE;
		// t itself can be deleted if it is something created for this map only. Therefore,
		// we need to store what the next item is so that we don't orphan a bunch of templates.
		ThingTemplate *nextT = t->friend_getNextTemplate();
		DEBUG_ASSERTCRASH(!nextT || t->getTemplateID() == nextT->getTemplateID() + 1, ("Next template ID is unexpected"));

		if (t == m_firstTemplate) {
			possibleAdjustment = TRUE;
		}

		// if stillValid is nullptr after we delete the overrides, then this template was created for
		// this map only. If it also happens to be m_firstTemplate, then we need to update m_firstTemplate
		// as well. Finally, if it was only created for this map, we need to remove the name from the
		// hash map, to prevent any crashes.

		AsciiString templateName = t->getName();

		Overridable *stillValid = t->deleteOverrides();
		if (stillValid == nullptr && possibleAdjustment) {
			m_firstTemplate = nextT;
		}

		if (stillValid == nullptr) {
			// Also needs to be removed from the Hash map.
			m_templateHashMap.erase(templateName);
		}

		t = nextT;
	}

	// TheSuperHackers @bugfix Caball009 25/12/2025 Avoid mismatches by making m_nextTemplateID unique for a single match instead of unique since game launch.
	DEBUG_ASSERTCRASH(m_firstTemplate && m_firstTemplate->getTemplateID() == m_templateHashMap.size(), ("Template ID is unexpected after deleting overrides"));
	m_nextTemplateID = static_cast<UnsignedShort>(m_firstTemplate->getTemplateID() + 1);
}

//-------------------------------------------------------------------------------------------------
/** Update */
//-------------------------------------------------------------------------------------------------
void ThingFactory::update()
{

}

//-------------------------------------------------------------------------------------------------
/** Return the template with the matching database name */
//-------------------------------------------------------------------------------------------------
const ThingTemplate *ThingFactory::findByTemplateID( UnsignedShort id )
{
	for (ThingTemplate *tmpl = m_firstTemplate; tmpl; tmpl = tmpl->friend_getNextTemplate())
	{
		if (tmpl->getTemplateID() == id)
			return tmpl;
	}
	DEBUG_CRASH(("template %d not found",(Int)id));
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Return the template with the matching database name */
//-------------------------------------------------------------------------------------------------
ThingTemplate *ThingFactory::findTemplateInternal( const AsciiString& name, Bool check )
{
	ThingTemplateHashMapIt tIt = m_templateHashMap.find(name);

	if (tIt != m_templateHashMap.end()) {
		return tIt->second;
	}

#ifdef LOAD_TEST_ASSETS
	if (!strncmp(name.str(), TEST_STRING, strlen(TEST_STRING)))
	{
		ThingTemplate *tmplate = newTemplate( "Un-namedTemplate" );

		// load the values
		tmplate->initForLTA( name );

		// Kinda lame, but necessary.
		m_templateHashMap.erase("Un-namedTemplate");
		m_templateHashMap[name] = tmplate;

		// add tmplate template to the database
		return findTemplateInternal( name );

	}

#endif

	if( check && name.isNotEmpty() )
	{
		DEBUG_CRASH( ("Failed to find thing template %s (case sensitive) This issue has a chance of crashing after you ignore it!", name.str() ) );
	}
	return nullptr;

}

//=============================================================================
Object *ThingFactory::newObject( const ThingTemplate *tmplate, Team *team, ObjectStatusMaskType statusBits )
{
	if (tmplate == nullptr)
		throw ERROR_BAD_ARG;

	const std::vector<AsciiString>& asv = tmplate->getBuildVariations();
	if (!asv.empty())
	{
		Int which = GameLogicRandomValue(0, asv.size()-1);
		const ThingTemplate* tmp = findTemplate( asv[which] );
		if (tmp != nullptr)
			tmplate = tmp;
	}

	DEBUG_ASSERTCRASH(!tmplate->isKindOf(KINDOF_DRAWABLE_ONLY), ("You may not create Objects with the template %s, only Drawables",tmplate->getName().str()));

	// have the game logic create an object of the correct type.
	// (this will throw an exception on failure.)
	//Added ability to pass in optional statusBits. This is needed to be set prior to
	//the onCreate() calls... in the case of constructing.
	Object *obj = TheGameLogic->friend_createObject( tmplate, statusBits, team );

	// run the create function for the thing
	for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
	{
		CreateModuleInterface* create = (*m)->getCreate();
		if (!create)
			continue;

		create->onCreate();
	}

	//
	// all objects are part of the partition manager system, add it to that
	// system now
	//
	ThePartitionManager->registerObject( obj );

	obj->initObject();

	return obj;

}

//=============================================================================
Drawable *ThingFactory::newDrawable(const ThingTemplate *tmplate, DrawableStatusBits statusBits)
{
	if (tmplate == nullptr)
		throw ERROR_BAD_ARG;

	Drawable *draw = TheGameClient->friend_createDrawable( tmplate, statusBits );

	/** @todo we should keep track of all the drawables we've allocated here
	but we'll wait until we have an drawable storage to do that cause it will
	all be tied together */

	return draw;

}

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
AsciiString TheThingTemplateBeingParsedName;
#endif

//-------------------------------------------------------------------------------------------------
/** Parse Object entry */
//-------------------------------------------------------------------------------------------------
/*static*/ void ThingFactory::parseObjectDefinition( INI* ini, const AsciiString& name, const AsciiString& reskinFrom )
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if (TheEditedObjects != nullptr)
	{
		parseEditedObject(ini, name, reskinFrom, FALSE);
		return;
	}
#endif

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
	TheThingTemplateBeingParsedName = name;
#endif

	// find existing item if present
	ThingTemplate *thingTemplate = TheThingFactory->findTemplateInternal( name, FALSE );
	// The template this block hangs a NEW override off, when it does. Kept so a parse that dies
	// partway can unlink the half-built override again -- see the catch below.
	ThingTemplate *overrideParent = NULL;
	if( !thingTemplate )
	{
		// no item is present, create a new one
		thingTemplate = TheThingFactory->newTemplate( name );
		if ( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
		{
			// This ThingTemplate is actually an override, so we will mark it as such so that it properly
			// gets deleted on ::reset().
			thingTemplate->markAsOverride();
		}
	}
	else if( ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES )
	{
		//Holy crap, this sucks to debug!!!
		//If you have two different objects, the previous code would simply
		//allow you to define multiple objects with the same name, and just
		//nuke the old one with the new one. So, I (KM) have added this
		//assert to notify in case of two same-name objects.
		DEBUG_CRASH(( "[LINE: %d in '%s'] Duplicate factionunit %s found!", ini->getLineNum(), ini->getFilename().str(), name.str() ));
	}
	else
	{
		// newOverride() links the new override into the chain BEFORE a single field is parsed,
		// so from here on the chain is live and getFinalOverride() already resolves to it.
		overrideParent = (ThingTemplate*) thingTemplate->friend_getFinalOverride();
		thingTemplate = TheThingFactory->newOverride( thingTemplate );
	}

	// Parse under a rollback guard. If a field throws (typically INI_UNKNOWN_TOKEN for a field
	// the installed data doesn't define -- what a vanilla map.ini hits on a modded install), the
	// half-built override must come back OFF the chain before the exception leaves this function.
	//
	// Otherwise WorldBuilder's loadWB, which catches the throw and skips to the block's End so one
	// stale field doesn't cost the whole file, leaves that partial override linked and WINNING every
	// getFinalOverride() lookup. Its contents are a copy of the parent (the MOD's template) with the
	// map.ini's vanilla fields applied on top until the throw -- a mixed template that is neither
	// what the mod defines nor what the map asked for, which reads as "the vanilla object loaded as
	// a new object". Unlinking restores exactly the state before this block.
	try
	{
		if (reskinFrom.isNotEmpty())
		{
			const ThingTemplate* reskinTmpl = TheThingFactory->findTemplate(reskinFrom);
			if (reskinTmpl)
			{
				thingTemplate->copyFrom(reskinTmpl);
				thingTemplate->setCopiedFromDefault();
				thingTemplate->setReskinnedFrom(reskinTmpl);
				ini->initFromINI( thingTemplate, thingTemplate->getReskinFieldParse() );
			}
			else
			{
				DEBUG_CRASH(("ObjectReskin must come after the original Object (%s, %s).\n",reskinFrom.str(),name.str()));
				throw INI_INVALID_DATA;
			}
		}
		else
		{
			ini->initFromINI( thingTemplate, thingTemplate->getFieldParse() );
		}
	}
	catch (...)
	{
		if (overrideParent != NULL)
		{
			// Drop the partial override and restore the chain. deleteInstance() on it is safe:
			// nothing else can reference an override that was only just created, and its own
			// m_nextOverride is NULL (it was the tail).
			overrideParent->setNextOverride( NULL );
			deleteInstance(thingTemplate);
		}
		throw;
	}

	thingTemplate->validate();

	if( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
	{
		thingTemplate->resolveNames();
	}

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
	TheThingTemplateBeingParsedName.clear();
#endif
}

void ThingFactory::parseObjectExtendDefinition(INI* ini, const AsciiString& name, const AsciiString& extendFrom)
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if (TheEditedObjects != nullptr)
	{
		parseEditedObject(ini, name, extendFrom, TRUE);
		return;
	}
#endif

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
	TheThingTemplateBeingParsedName = name;
#endif

	if (extendFrom.isEmpty()) {
		DEBUG_CRASH(("ObjectExtend must specify an Object to extend from (%s).\n", name.str()));
	}

	// find existing item if present
	ThingTemplate* thingTemplate = TheThingFactory->findTemplateInternal(name, FALSE);
	if (!thingTemplate)
	{
		// no item is present, create a new one
		thingTemplate = TheThingFactory->newTemplate(name);
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
		{
			// This ThingTemplate is actually an override, so we will mark it as such so that it properly
			// gets deleted on ::reset().
			thingTemplate->markAsOverride();
		}
	}
	else if (ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES)
	{
		//Holy crap, this sucks to debug!!!
		//If you have two different objects, the previous code would simply 
		//allow you to define multiple objects with the same name, and just 
		//nuke the old one with the new one. So, I (KM) have added this 
		//assert to notify in case of two same-name objects.
		DEBUG_CRASH(("[LINE: %d in '%s'] Duplicate factionunit %s found!", ini->getLineNum(), ini->getFilename().str(), name.str()));
	}
	else
	{
		thingTemplate = TheThingFactory->newOverride(thingTemplate);
	}


	const ThingTemplate* extendTmpl = TheThingFactory->findTemplate(extendFrom);
	if (extendTmpl)
	{
		thingTemplate->copyFrom(extendTmpl);
		thingTemplate->setCopiedFromDefaultExtended();
		//thingTemplate->setReskinnedFrom(extendTmpl);
		
		ini->initFromINI(thingTemplate, thingTemplate->getFieldParse());
	}
	else
	{
		DEBUG_CRASH(("ObjectExtend must come after the original Object (%s, %s).\n", extendFrom.str(), name.str()));
		throw INI_INVALID_DATA;
	}


	thingTemplate->validate();

	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
	{
		thingTemplate->resolveNames();
	}

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
	TheThingTemplateBeingParsedName.clear();
#endif
}

//-------------------------------------------------------------------------------------------------
/** Only the draw data changes, because the other modules keep state that was set up from theirs */
//-------------------------------------------------------------------------------------------------
void ThingFactory::reloadEditedIni()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
#if defined(GENONLINE)
	// The service takes the INI checksum once, at the sign-in.
	if (GetOnlineGameHooks()->isLoggedIn())
	{
		return;
	}
#endif

	// Weapons fire from the model's bones, so the models stay fixed during a multiplayer match.
	static FilenameList files;	///< includes the files of refused reloads, which never loaded
	if (TheGameLogic->isInMultiplayerGame() || !haveObjectFilesChanged(&files))
	{
		return;
	}

	EditedObjects objects;
	const size_t firstData = TheModuleFactory->getModuleDataCount();
	AsciiString error;
	TheEditedObjects = &objects;
	try
	{
		for (FilenameList::const_iterator file = files.begin(); file != files.end(); ++file)
		{
			// A deleted file leaves the archived one, if there is any.
			if (TheFileSystem->doesFileExist(file->str()))
			{
				INI ini;
				ini.load(*file, INI_LOAD_OVERWRITE, nullptr);
			}
		}
	}
	catch (const INIException &e)
	{
		error = e.mFailureMessage;
	}
	catch (...)
	{
		error = "The object INI files could not be read";
	}
	TheEditedObjects = nullptr;

	std::set<const ModuleData *> copied;
	Int restarts = 0;
	if (error.isEmpty())
	{
		for (EditedObjects::const_iterator it = objects.begin(); it != objects.end(); ++it)
		{
			restarts += copyEditedDraws(*it, copied);
		}

		for (Int rebuild = 0; rebuild < 2; ++rebuild)
		{
			for (Drawable *draw = TheGameClient->firstDrawable(); draw != nullptr; draw = draw->getNextDrawable())
			{
				for (DrawModule **module = draw->getDrawModulesNonDirty(); module != nullptr && *module != nullptr; ++module)
				{
					(*module)->onModuleDataEdited(copied, rebuild != 0);
				}
				draw->refreshClipStatusSlots();
			}
		}
	}

	for (EditedObjects::iterator it = objects.begin(); it != objects.end(); ++it)
	{
		deleteInstance(it->edited);
	}
	TheModuleFactory->deleteModuleDataFrom(firstData);

	if (error.isNotEmpty())
	{
		RENDER_LOG(("Object draw modules not reloaded: %s", error.str()));
		TheInGameUI->messageNoFormat( TheGameText->FETCH_OR_SUBSTITUTE("GUI:DebugObjectDrawsError", L"Object INI error, nothing changed. See d3d9render.txt") );
		return;
	}
	files.clear();

	if (!copied.empty())
	{
		// Online lobbies compare this checksum. The time keeps two edited games from matching each other.
		TheWritableGlobalData->m_iniCRC += timeGetTime();
	}

	RENDER_LOG(("Object draw modules reloaded: %d changed, %d need a restart", (Int)copied.size(), restarts));
	TheInGameUI->messageNoFormat( TheGameText->FETCH_OR_SUBSTITUTE("GUI:DebugObjectDrawsReloaded", L"Object draw modules reloaded") );
#endif
}

//#define CHECK_THING_NAMES
#ifdef CHECK_THING_NAMES

#include "Common/STLTypedefs.h"

const char *outFilenameINI				= "thing.txt";
const char *outFilenameStringFile	= "thingString.txt";

void resetReportFile()
{
	FILE *fp = fopen(outFilenameINI, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate INI Report --\n\n");
		fclose(fp);
	}

	fp = fopen(outFilenameStringFile, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate String File Report --\n\n");
		fclose(fp);
	}
}

AsciiStringList missingStrings;
void reportMissingNameInStringFile( AsciiString templateName )
{
	// see if we've seen it before
	AsciiStringListConstIterator cit = std::find(missingStrings.begin(), missingStrings.end(), templateName);
	if (cit != missingStrings.end())
		return;

	missingStrings.push_back(templateName);
}

void dumpMissingStringNames()
{
	missingStrings.sort();
	FILE *fp = fopen(outFilenameStringFile, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate String File Report --\n\n");
		for (AsciiStringListConstIterator cit = missingStrings.begin(); cit!=missingStrings.end(); cit++)
		{
			fprintf(fp, "OBJECT:%s\n\"%s\"\nEND\n\n", cit->str(), cit->str());
		}
		fclose(fp);
	}
}

AsciiStringList missingNames;
void reportMissingNameInTemplate( AsciiString templateName )
{
	// see if we've seen it before
	AsciiStringListConstIterator cit = std::find(missingNames.begin(), missingNames.end(), templateName);
	if (cit != missingNames.end())
		return;

	missingNames.push_back(templateName);

	FILE *fp = fopen(outFilenameINI, "a+");
	if (fp)
	{
		fprintf(fp, "  DisplayName      = OBJECT:%s\n", templateName.str());
		fclose(fp);
	}

	//reportMissingNameInStringFile( templateName );
}

#endif

//-------------------------------------------------------------------------------------------------
/** Post process phase after loading the database files */
//-------------------------------------------------------------------------------------------------
void ThingFactory::postProcessLoad()
{
#ifdef CHECK_THING_NAMES
	//resetReportFile();
#endif

	// go through all thing templates
	for( ThingTemplate *thingTemplate = m_firstTemplate;
			 thingTemplate;
			 thingTemplate = thingTemplate->friend_getNextTemplate() )
	{

		// resolve the prerequisite names
		thingTemplate->resolveNames();

#ifdef CHECK_THING_NAMES
		if (thingTemplate->getDisplayName().isEmpty())
		{
			reportMissingNameInTemplate( thingTemplate->getName() );
		}
		else if (wcsstr(thingTemplate->getDisplayName().str(), L"MISSING:"))
		{
			AsciiString asciiName;
			asciiName.translate(thingTemplate->getDisplayName());
			asciiName.removeLastChar();
			asciiName = asciiName.str() + 17;
			reportMissingNameInStringFile( asciiName );
		}
#endif

	}

#ifdef CHECK_THING_NAMES
	dumpMissingStringNames();
	exit(0);
#endif
}
