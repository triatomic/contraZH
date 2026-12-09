#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineForkIniCheck.h"

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"

static GameWindow *s_check = nullptr;

Bool ForkLobbyAllowsIniMismatch(const LobbyEntry &lobby)
{
	return lobby.vanilla_teams;
}

Bool ForkLobbyBuildDiffers(const LobbyEntry &lobby)
{
	if (lobby.exe_crc != TheGlobalData->m_exeCRC)
	{
		return TRUE;
	}
	return lobby.ini_crc != TheGlobalData->m_iniCRC && !ForkLobbyAllowsIniMismatch(lobby);
}

void ForkIniCheckPopupInit(GameWindow *popup, GameWindow *checkAbove, GameWindow *buttonLeft, GameWindow *buttonRight)
{
	s_check = nullptr;
	if (popup == nullptr || checkAbove == nullptr || buttonLeft == nullptr || buttonRight == nullptr)
	{
		return;
	}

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

void ForkIniCheckPopupLock(Bool allows)
{
	if (s_check != nullptr)
	{
		GadgetCheckBoxSetChecked(s_check, allows);
		s_check->winEnable(FALSE);
	}
}

Bool ForkIniCheckPopupAllows()
{
	return s_check != nullptr && GadgetCheckBoxIsChecked(s_check);
}
