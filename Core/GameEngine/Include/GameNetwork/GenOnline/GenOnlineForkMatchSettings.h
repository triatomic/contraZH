#pragma once

// GenOnline's render and camera settings hold during an online match only; outside one the fork's values rule.

// TRUE while a GenOnline match is loaded or played.
Bool GenOnlineForkIsOnlineMatch();

// Keeps the fork's values for the restore, once per match. Call before GenOnline overwrites them.
void GenOnlineForkSaveMatchSettings();

// Applies GenOnline's frame rate limit during an online match and restores the fork's values after it. Runs every engine update.
void GenOnlineForkUpdateMatchSettings();

// How much GenOnline raises a lobby camera height on this screen. 1 at 4:3.
Real GenOnlineForkCameraAspectScale();

// The real camera height a lobby height gives on this screen, to the nearest ten. A lobby height of 0 is the default.
Int GenOnlineForkShownCameraHeight(Int lobbyHeight);

// The lobby height that gives a real camera height on this screen, within the range of the service.
Int GenOnlineForkLobbyCameraHeight(Int shownHeight);
