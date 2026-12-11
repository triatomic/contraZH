#include "GameNetwork/GenOnline/GenOnlineSlots.h"
#include "GameNetwork/GameInfo.h"
#include "Common/FileSystem.h"
#include "Common/MultiplayerSettings.h"

static int s_networkSlotCount = GENONLINE_RETAIL_SLOTS;

int GenOnlineNetworkSlotCount()
{
	return s_networkSlotCount;
}

void GenOnlineSetNetworkSlotCount(int slots)
{
	s_networkSlotCount = GenOnlineIsSlotCount(slots) ? slots : GENONLINE_RETAIL_SLOTS;
}

// Every online game runs 12 slots, the rows past the retail eight show only once one of them is used.
Int GenOnlineShownSlotCount(const GameInfo *game)
{
	if (game == nullptr || !GenOnlineIsWideSlotCount(game->getSlotCount()))
		return GENONLINE_RETAIL_SLOTS;
	for (Int i = GENONLINE_RETAIL_SLOTS; i < game->getSlotCount(); ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot != nullptr && slot->getState() != SLOT_CLOSED)
			return game->getSlotCount();
	}
	return GENONLINE_RETAIL_SLOTS;
}

AsciiString GenOnlineLayoutForGame(const char *layout, const GameInfo *game)
{
	return GenOnlineLayoutForSlots(layout, GenOnlineShownSlotCount(game));
}

AsciiString GenOnlineLayoutForSlots(const char *layout, Int slots)
{
	char name[_MAX_PATH];
	if (!GenOnlineSlotLayoutName(name, sizeof(name), layout, slots) || strcmp(name, layout) == 0)
		return AsciiString(layout);

	// A screen without a 12 row variant keeps its layout and shows the rows it has.
	char path[_MAX_PATH + 8];
	snprintf(path, sizeof(path), "Window\\%s", name);
	for (char *c = path; *c != '\0'; ++c)
	{
		if (*c == '/')
			*c = '\\';
	}
	if (TheFileSystem == nullptr || !TheFileSystem->doesFileExist(path))
		return AsciiString(layout);
	return AsciiString(name);
}

Int GenOnlineColorCount(const GameInfo *game, Bool afterClose)
{
	// The colours are the mod's own, and every game offers them all.
	return TheMultiplayerSettings->getNumColors();
}
