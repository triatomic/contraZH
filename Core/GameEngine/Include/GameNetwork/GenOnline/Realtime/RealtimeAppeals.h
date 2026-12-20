/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameNetwork/GenOnline/GenOnlineFeedback.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeMessages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace GenOnlineRealtime
{

// The service takes up to 2000 characters, the single line field holds half of that.
constexpr int APPEAL_TEXT_MAX = 1000;

// The appeal of a sanction. status is "open", "upheld", "lifted" or "shortened", and decision_reason is the answer of the moderator.
struct MyAppeal : WireObject
{
	int64_t id = 0;
	std::string status;
	std::string text;
	std::optional<std::string> decision_reason;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("status", status);
		v("text", text);
		v("decision_reason", decision_reason);
	}
};

// A mute or ban of the caller. expires_at is absent for a sanction without an end.
struct MySanction : WireObject
{
	int64_t id = 0;
	std::string type;
	std::optional<std::string> reason;
	std::optional<std::string> expires_at;
	bool active = false;
	bool can_appeal = false;
	std::optional<MyAppeal> appeal;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("type", type);
		v("reason", reason);
		v("expires_at", expires_at);
		v("active", active);
		v("can_appeal", can_appeal);
		v("appeal", appeal);
	}
};

// GET /api/v1/me/sanctions, newest first. A banned session may call it.
struct MySanctionsResponse : WireObject
{
	std::vector<MySanction> sanctions;

	template <class V> void Fields(V& v)
	{
		v("sanctions", sanctions);
	}
};

// POST /api/v1/me/sanctions/:id/appeal. A banned session may call it.
struct AppealBody : WireObject
{
	std::string text;

	template <class V> void Fields(V& v)
	{
		v("text", text);
	}
};

inline std::string RestMySanctionsPath()
{
	return "/api/v1/me/sanctions";
}

inline std::string RestAppealPath(int64_t sanctionID)
{
	return RestMySanctionsPath() + "/" + std::to_string(sanctionID) + "/appeal";
}

// The account page that lists the sanctions and takes appeals, on the host that signs the player in.
inline std::string AppealPageUrl(const std::string& signInIssuer)
{
	return signInIssuer + "/profile/appeals";
}

// The ban the Banned dialog appeals, which is the newest active one.
inline std::optional<MySanction> ActiveBanOf(const MySanctionsResponse& response)
{
	for (const MySanction& sanction : response.sanctions)
	{
		if (sanction.type == "ban" && sanction.active)
		{
			return sanction;
		}
	}
	return std::nullopt;
}

enum class AppealInput
{
	Ok,
	Empty,
	TooLong
};

inline AppealInput BuildAppealBody(const std::string& typed, AppealBody& body)
{
	const std::string text = GenOnlineFeedback::Trimmed(typed);
	if (text.empty())
	{
		return AppealInput::Empty;
	}
	if (GenOnlineFeedback::CharacterCount(text) > static_cast<size_t>(APPEAL_TEXT_MAX))
	{
		return AppealInput::TooLong;
	}
	body.text = text;
	return AppealInput::Ok;
}

// What the appeal dialog says about an appeal, with the answer of the moderator once there is one.
inline std::string AppealStateText(const MyAppeal& appeal)
{
	std::string text;
	if (appeal.status == "open")
	{
		text = "Your appeal is waiting for a moderator.";
	}
	else if (appeal.status == "upheld")
	{
		text = "Your appeal was declined, so the ban stays.";
	}
	else if (appeal.status == "lifted")
	{
		text = "Your appeal was accepted and the ban is lifted. Sign in again to play.";
	}
	else if (appeal.status == "shortened")
	{
		text = "Your appeal was accepted and the ban is shortened.";
	}
	else
	{
		text = "Your appeal has the state " + appeal.status + ".";
	}
	if (appeal.decision_reason.has_value() && !appeal.decision_reason->empty())
	{
		text += "\nAnswer: " + *appeal.decision_reason;
	}
	return text;
}

} // namespace GenOnlineRealtime
