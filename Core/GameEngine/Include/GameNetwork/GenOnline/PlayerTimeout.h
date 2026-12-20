#pragma once

// A player whose timeout ran out and that sent nothing for the length of a timeout stays timed out when the game moves to the next frame.
// The game runs on to the frame of its removal on frames the others pass on, and those are only taken for a player that is out.
inline bool TimedOutPlayerStaysOut(long long now, long long timeoutStart, long long timeoutLength, long long lastHeard)
{
	return (now - timeoutStart) >= timeoutLength && (now - lastHeard) >= timeoutLength;
}
