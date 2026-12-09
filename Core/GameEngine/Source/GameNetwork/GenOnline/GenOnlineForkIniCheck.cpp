#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineForkIniCheck.h"

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"

#define FORK_INI_TAG "[any INI]"

static const char INI_TAG[] = FORK_INI_TAG;
static const WideChar INI_TAG_SUFFIX[] = L" " FORK_INI_TAG;
static const Int INI_TAG_LENGTH = sizeof(INI_TAG) - 1;

static GameWindow *s_check = nullptr;

// The layout's length limit of the name entry, the only name length known to pass the service
static Int s_nameLimit = 0;

static Bool s_allowAtOpen = FALSE;
static UnicodeString s_lobbyNameAtOpen;

// The length of the name in front of the tag and its blanks, or -1 without a tag
template <class Char>
static Int nameLengthBeforeIniTag(const Char *name, Int length)
{
	while (length > 0 && name[length - 1] == ' ')
	{
		--length;
	}
	if (length < INI_TAG_LENGTH)
	{
		return -1;
	}
	for (Int i = 0; i < INI_TAG_LENGTH; ++i)
	{
		const Char c = name[length - INI_TAG_LENGTH + i];
		if (c != (Char)tolower(INI_TAG[i]) && c != (Char)toupper(INI_TAG[i]))
		{
			return -1;
		}
	}
	length -= INI_TAG_LENGTH;
	while (length > 0 && name[length - 1] == ' ')
	{
		--length;
	}
	return length;
}

static UnicodeString nameWithoutIniTag(const UnicodeString &name)
{
	const Int length = nameLengthBeforeIniTag(name.str(), name.getLength());
	if (length < 0)
	{
		return name;
	}
	UnicodeString base = name;
	base.truncateTo(length);
	return base;
}

static UnicodeString nameWithIniTag(const UnicodeString &name, Bool allow)
{
	UnicodeString tagged = nameWithoutIniTag(name);
	if (!allow)
	{
		return tagged;
	}
	tagged.trim();
	if (s_nameLimit > INI_TAG_LENGTH + 1)
	{
		tagged.truncateTo(s_nameLimit - (INI_TAG_LENGTH + 1));
		tagged.trimEnd();
	}
	tagged.concat(INI_TAG_SUFFIX);
	return tagged;
}

static Bool popupAllows()
{
	return s_check != nullptr && GadgetCheckBoxIsChecked(s_check);
}

Bool ForkLobbyAllowsIniMismatch(const std::string &lobbyName)
{
	return nameLengthBeforeIniTag(lobbyName.c_str(), (Int)lobbyName.size()) >= 0;
}

Bool ForkLobbyBuildDiffers(UnsignedInt exeCRC, UnsignedInt iniCRC, const std::string &lobbyName)
{
	if (exeCRC != TheGlobalData->m_exeCRC)
	{
		return TRUE;
	}
	return iniCRC != TheGlobalData->m_iniCRC && !ForkLobbyAllowsIniMismatch(lobbyName);
}

void ForkIniCheckPopupInit(GameWindow *popup, GameWindow *nameEntry, GameWindow *checkAbove, GameWindow *buttonLeft, GameWindow *buttonRight)
{
	s_check = nullptr;
	s_nameLimit = 0;
	s_allowAtOpen = FALSE;
	s_lobbyNameAtOpen.clear();
	if (popup == nullptr || nameEntry == nullptr || checkAbove == nullptr || buttonLeft == nullptr || buttonRight == nullptr)
	{
		return;
	}
	s_nameLimit = ((EntryData *)nameEntry->winGetUserData())->maxTextLen;

	const NameKeyType id = TheNameKeyGenerator->nameToKey("PopupHostGame.wnd:CheckBoxAllowIniMismatch");
	s_check = TheWindowManager->winGetWindowFromId(popup, id);
	if (s_check == nullptr)
	{
		Int x, y, width, height, buttonX, buttonY, buttonWidth, buttonHeight;
		checkAbove->winGetPosition(&x, &y);
		checkAbove->winGetSize(&width, &height);
		buttonRight->winGetPosition(&buttonX, &buttonY);
		buttonRight->winGetSize(&buttonWidth, &buttonHeight);

		WinInstanceData data;
		const WinInstanceData *look = checkAbove->winGetInstanceData();
		data.m_id = id;
		data.m_style = look->m_style;
		data.m_enabledText = look->m_enabledText;
		data.m_disabledText = look->m_disabledText;
		data.m_hiliteText = look->m_hiliteText;
		for (Int i = 0; i < MAX_DRAW_DATA; i++)
		{
			data.m_enabledDrawData[i] = look->m_enabledDrawData[i];
			data.m_disabledDrawData[i] = look->m_disabledDrawData[i];
			data.m_hiliteDrawData[i] = look->m_hiliteDrawData[i];
		}

		// The box spans both checkbox columns, up to the right edge of the right button.
		s_check = TheWindowManager->gogoGadgetCheckbox(checkAbove->winGetParent(), checkAbove->winGetStatus() & ~WIN_STATUS_HIDDEN,
			x, y + height, max(width, buttonX + buttonWidth - x), height, &data, checkAbove->winGetFont(), FALSE);
		if (s_check == nullptr)
		{
			return;
		}

		buttonRight->winSetPosition(buttonX, buttonY + height);
		buttonLeft->winGetPosition(&buttonX, &buttonY);
		buttonLeft->winSetPosition(buttonX, buttonY + height);
		popup->winGetSize(&buttonWidth, &buttonHeight);
		popup->winSetSize(buttonWidth, buttonHeight + height);
	}

	GadgetCheckBoxSetText(s_check, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAllowIniMismatch", L"Allow INI differences"));
	GadgetCheckBoxSetChecked(s_check, FALSE);
	s_check->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:GOAllowIniMismatch", L"Players whose INI files differ from yours can join. The match can go out of sync."));
}

UnicodeString ForkIniCheckPopupOpenLobbyName(const UnicodeString &lobbyName)
{
	s_allowAtOpen = nameLengthBeforeIniTag(lobbyName.str(), lobbyName.getLength()) >= 0;
	s_lobbyNameAtOpen = nameWithoutIniTag(lobbyName);
	if (s_check != nullptr)
	{
		GadgetCheckBoxSetChecked(s_check, s_allowAtOpen);
	}
	return s_lobbyNameAtOpen;
}

UnicodeString ForkIniCheckPopupName(const UnicodeString &typedName)
{
	return nameWithIniTag(typedName, popupAllows());
}

Bool ForkIniCheckPopupEditedName(const UnicodeString *typedName, UnicodeString &newName)
{
	const Bool allow = popupAllows();
	if (typedName == nullptr && allow == s_allowAtOpen)
	{
		return FALSE;
	}
	newName = nameWithIniTag(typedName != nullptr ? *typedName : s_lobbyNameAtOpen, allow);
	return TRUE;
}
