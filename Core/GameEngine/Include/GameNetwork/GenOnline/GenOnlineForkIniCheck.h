#pragma once

// The host's choice to let players with other INI files join. The lobby list has no field for it, so a tag at the end of the lobby name carries it.

#include <string>

class GameWindow;
class UnicodeString;

// TRUE when the UTF-8 lobby name ends with the tag.
Bool ForkLobbyAllowsIniMismatch(const std::string &lobbyName);

// TRUE when the local client fails the lobby's exe check, or its INI check in a lobby without the tag.
Bool ForkLobbyBuildDiffers(UnsignedInt exeCRC, UnsignedInt iniCRC, const std::string &lobbyName);

// Adds the checkbox under checkAbove in the host popup and moves the two buttons down a row.
void ForkIniCheckPopupInit(GameWindow *popup, GameWindow *nameEntry, GameWindow *checkAbove, GameWindow *buttonLeft, GameWindow *buttonRight);

// Ticks the box as the edited lobby has it and returns the lobby name without the tag.
UnicodeString ForkIniCheckPopupOpenLobbyName(const UnicodeString &lobbyName);

// The typed name with the tag the box asks for.
UnicodeString ForkIniCheckPopupName(const UnicodeString &typedName);

// The name an edit saves. typedName is null when the typed name is unchanged. FALSE when the box is unchanged too.
Bool ForkIniCheckPopupEditedName(const UnicodeString *typedName, UnicodeString &newName);
