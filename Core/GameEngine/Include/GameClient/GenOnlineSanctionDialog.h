#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeStaffActions.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// Opens the staff dialog that kicks, mutes or bans a player through POST /api/v1/players/:id/sanctions. Kick asks for a
// reason, mute and ban also for a duration, and a ban asks for confirmation. context names where the action was taken, so the
// service posts the public notice there. notify shows the result after the dialog closes.
void GenOnlineOpenSanctionDialog(GenOnlineRealtime::SanctionType type, int64_t userID, const UnicodeString &name,
	std::optional<GenOnlineRealtime::SanctionContext> context, std::function<void(const std::wstring &)> notify);
void GenOnlineCloseSanctionDialog();

// The staff actions the local player may take on the user.
GenOnlineRealtime::StaffMenu GenOnlineStaffMenuFor(int64_t userID);

// The lobby the local player shares with the user, else the room they share, where the service posts the notice of a staff action.
std::optional<GenOnlineRealtime::SanctionContext> GenOnlinePlaceSanctionContext(int64_t userID);

// Opens the sanction dialog for the user at the place the local player shares with them, with the result in a notification box.
void GenOnlineOpenPlaceSanctionDialog(GenOnlineRealtime::SanctionType type, int64_t userID, const UnicodeString &name);

class GameWindow;

// Labels the Warn, Kick, Mute and Ban buttons of a player context menu, named <windowFile>:ButtonWarn, ButtonKick, ButtonMute and ButtonBan, and
// shows each only when GenOnlineStaffMenuFor allows it for the user. With stackRows the shown rows close up and the menu shrinks by the hidden rows.
void GenOnlineShowStaffMenuButtons(GameWindow *menu, const AsciiString &windowFile, int64_t userID, bool stackRows = true);

// The sanction of a Kick, Mute or Ban button of a player context menu, none for any other control.
std::optional<GenOnlineRealtime::SanctionType> GenOnlineStaffMenuButtonType(GameWindow *control);
