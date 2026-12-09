#pragma once

// The host's choice to let players with other INI files join. The lobby list has no field for it, so the Limit Armies setting carries it: the fork hides that setting and never limits armies online.

class GameWindow;

template <class Lobby>
Bool ForkLobbyAllowsIniMismatch(const Lobby &lobby)
{
	return lobby.vanilla_teams;
}

// TRUE when the local client fails the exe check, or the INI check of a lobby that does not allow INI differences.
Bool ForkBuildDiffers(UnsignedInt exeCRC, UnsignedInt iniCRC, Bool allowsIniMismatch);

template <class Lobby>
Bool ForkLobbyBuildDiffers(const Lobby &lobby)
{
	return ForkBuildDiffers(lobby.exe_crc, lobby.ini_crc, ForkLobbyAllowsIniMismatch(lobby));
}

// Adds the checkbox under checkAbove in the host popup and moves the two buttons down a row.
void ForkIniCheckPopupInit(GameWindow *popup, GameWindow *checkAbove, GameWindow *buttonLeft, GameWindow *buttonRight);

// Shows the edited lobby's choice and locks the box, because unticking cannot remove a player who is already inside.
void ForkIniCheckPopupLock(Bool allows);

Bool ForkIniCheckPopupAllows();
