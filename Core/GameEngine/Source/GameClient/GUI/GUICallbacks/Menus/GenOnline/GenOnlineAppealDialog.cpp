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

#include "PreRTS.h"

#include "GameClient/GenOnlineAppealDialog.h"

#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GenOnlineTextEntryEdit.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/GenOnline/GenOnlineInclude.h"
#include "GameNetwork/GenOnline/GenOnlineAuth.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeAppeals.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeRest.h"

#include <map>
#include <shellapi.h>

using namespace GenOnlineRealtime;

namespace
{
struct Dialog
{
	WindowLayout *layout = nullptr;
	GameWindow *root = nullptr;
	GameWindow *title = nullptr;
	GameWindow *info = nullptr;
	GameWindow *text = nullptr;
	GameWindow *message = nullptr;
	GameWindow *close = nullptr;
	GameWindow *webPage = nullptr;
	GameWindow *send = nullptr;
	std::string token;
	std::string page;
	std::function<void()> closed;
	// The ban the dialog appeals, 0 until the service named one that is open to an appeal.
	int64_t sanctionID = 0;
	bool sending = false;
};

Dialog s_dialog;
GenOnlineWrappedEntry s_text;
// A reply that arrives after its dialog closed is dropped.
unsigned s_generation = 0;

GameWindow *control(const char *name)
{
	return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
}

void setInfo(const std::wstring &text)
{
	GadgetStaticTextSetText(s_dialog.info, UnicodeString(text.c_str()));
}

void setMessage(const std::wstring &text)
{
	GadgetStaticTextSetText(s_dialog.message, UnicodeString(text.c_str()));
}

// The text box and Send show only while the ban is open to an appeal.
void showEntry(bool shown)
{
	s_dialog.text->winHide(!shown);
	s_dialog.send->winHide(!shown);
	if (shown)
	{
		TheWindowManager->winSetFocus(s_dialog.text);
	}
}

// The banned session is signed out in the client, so the request carries its token itself instead of the one CallRest attaches.
void request(bool post, const std::string &path, const std::string &body, std::function<void(const RestOutcome &)> done)
{
	const std::string uri = GenOnlineAuthInterface::ServiceOrigin() + path;
	const std::string authorization = "Bearer " + s_dialog.token;
	GenOnlineRealtimeBridge::SendWithStandbyRetry(std::string(post ? "POST " : "GET ") + path,
		[uri, authorization, body, post](GenOnlineRealtimeBridge::HTTPDoneCallback answer)
		{
			GenOnlineServicesManager *manager = GenOnlineServicesManager::GetInstance();
			if (manager == nullptr || manager->GetHTTPManager() == nullptr)
			{
				answer(false, 0, std::string(), nullptr);
				return;
			}
			std::map<std::string, std::string> headers;
			headers["Content-Type"] = "application/json";
			headers["Authorization"] = authorization;
			if (post)
			{
				manager->GetHTTPManager()->SendPOSTRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, headers, body.c_str(), answer);
			}
			else
			{
				manager->GetHTTPManager()->SendGETRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, headers, answer);
			}
		},
		[done](bool delivered, int status, std::string text, HTTPRequest *)
		{
			done(MakeRestOutcome(delivered, status, text));
		});
}

void finish()
{
	GenOnlineTextEntryReleaseWrapped(s_text);
	if (s_dialog.layout == nullptr)
	{
		return;
	}
	std::function<void()> closed = std::move(s_dialog.closed);
	TheWindowManager->winUnsetModal(s_dialog.root);
	s_dialog.layout->destroyWindows();
	deleteInstance(s_dialog.layout);
	s_dialog = Dialog();
	++s_generation;
	if (closed)
	{
		closed();
	}
}

void showBan(const MySanctionsResponse &response)
{
	const std::optional<MySanction> ban = ActiveBanOf(response);
	if (!ban.has_value())
	{
		setInfo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealNoBan", L"This account has no active ban.").str());
		return;
	}
	if (ban->appeal.has_value())
	{
		setInfo(from_utf8(AppealStateText(*ban->appeal)));
		return;
	}
	if (!ban->can_appeal)
	{
		setInfo(GenOnlineRealtimeBridge::FailureText("appeal.not_allowed", nlohmann::json::object()));
		return;
	}
	s_dialog.sanctionID = ban->id;
	setInfo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealExplain", L"Explain why the ban should be lifted or shortened. A moderator reads the appeal, and the decision is final.").str());
	showEntry(true);
}

void load()
{
	s_dialog.sending = true;
	setInfo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOChecking", L"Checking...").str());
	const unsigned generation = s_generation;
	request(false, RestMySanctionsPath(), std::string(), [generation](const RestOutcome &outcome)
		{
			if (generation != s_generation || s_dialog.layout == nullptr)
			{
				return;
			}
			s_dialog.sending = false;
			MySanctionsResponse response;
			if (outcome.Succeeded() && outcome.Data(response))
			{
				showBan(response);
				return;
			}
			setInfo(GenOnlineRealtimeBridge::FailureText(outcome));
		});
}

void send()
{
	AppealBody body;
	switch (BuildAppealBody(to_utf8(GadgetTextEntryGetText(s_dialog.text).str()), body))
	{
	case AppealInput::Empty:
		setMessage(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealNeedsText", L"Write your appeal first.").str());
		return;
	case AppealInput::TooLong:
		setMessage(TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOAppealTooLong", L"The appeal is too long. It can have up to %d characters.", APPEAL_TEXT_MAX).str());
		return;
	default:
		break;
	}
	s_dialog.sending = true;
	s_dialog.send->winEnable(FALSE);
	setMessage(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSending", L"Sending...").str());
	const unsigned generation = s_generation;
	request(true, RestAppealPath(s_dialog.sanctionID), nlohmann::json(body).dump(), [generation](const RestOutcome &outcome)
		{
			if (generation != s_generation || s_dialog.layout == nullptr)
			{
				return;
			}
			s_dialog.sending = false;
			s_dialog.send->winEnable(TRUE);
			if (outcome.Succeeded())
			{
				showEntry(false);
				setInfo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealSent", L"Your appeal is sent. A moderator reviews it.").str());
				setMessage(std::wstring());
				return;
			}
			// A refusal keeps the text, so the player can send again or copy it to the appeal page.
			setMessage(GenOnlineRealtimeBridge::FailureText(outcome));
		});
}

WindowMsgHandledType dialogSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (s_dialog.layout == nullptr)
	{
		return MSG_IGNORED;
	}
	switch (msg)
	{
	case GWM_INPUT_FOCUS:
		if (mData1 == TRUE)
		{
			*(Bool *)mData2 = TRUE;
		}
		return MSG_HANDLED;
	case GBM_SELECTED:
	{
		GameWindow *source = (GameWindow *)mData1;
		if (source == s_dialog.close)
		{
			finish();
		}
		else if (source == s_dialog.webPage)
		{
			GenOnlineOpenAppealPage(s_dialog.page);
		}
		else if (source == s_dialog.send && !s_dialog.sending && s_dialog.sanctionID > 0)
		{
			send();
		}
		return MSG_HANDLED;
	}
	case GEM_EDIT_DONE:
		// Enter in the text box starts a new line, so an appeal goes out only from the Send button.
		if ((GameWindow *)mData1 == s_dialog.text)
		{
			GenOnlineTextEntryInsertLineBreak(s_dialog.text);
		}
		return MSG_HANDLED;
	}
	return MSG_IGNORED;
}

WindowMsgHandledType dialogInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (s_dialog.layout != nullptr && msg == GWM_CHAR && (UnsignedByte)mData1 == KEY_ESC)
	{
		if (BitIsSet((UnsignedByte)mData2, KEY_STATE_UP))
		{
			finish();
		}
		return MSG_HANDLED;
	}
	return MSG_IGNORED;
}

void drawText(GameWindow *window, WinInstanceData *instData)
{
	GenOnlineTextEntryDrawWrapped(window, s_text);
}
}

void GenOnlineOpenAppealPage(const std::string &page)
{
	if (!page.empty())
	{
		ShellExecuteA(nullptr, "open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
}

void GenOnlineOpenAppealDialog(const std::string &token, const std::string &page, std::function<void()> closed)
{
	finish();
	WindowLayout *layout = TheWindowManager != nullptr ? TheWindowManager->winCreateLayout(AsciiString("Menus/GenOnlineAppealDialog.wnd")) : nullptr;
	if (layout == nullptr)
	{
		GenOnlineOpenAppealPage(page);
		if (closed)
		{
			closed();
		}
		return;
	}
	Dialog d;
	d.layout = layout;
	d.root = control("AppealDialog.wnd:AppealDialogRoot");
	d.title = control("AppealDialog.wnd:StaticTextTitle");
	d.info = control("AppealDialog.wnd:StaticTextInfo");
	d.text = control("AppealDialog.wnd:TextEntryAppeal");
	d.message = control("AppealDialog.wnd:StaticTextMessage");
	d.close = control("AppealDialog.wnd:ButtonClose");
	d.webPage = control("AppealDialog.wnd:ButtonWebPage");
	d.send = control("AppealDialog.wnd:ButtonSend");
	if (!(d.root && d.title && d.info && d.text && d.message && d.close && d.webPage && d.send))
	{
		layout->destroyWindows();
		deleteInstance(layout);
		GenOnlineOpenAppealPage(page);
		if (closed)
		{
			closed();
		}
		return;
	}
	d.token = token;
	d.page = page;
	d.closed = std::move(closed);
	s_dialog = std::move(d);

	GadgetStaticTextSetText(s_dialog.title, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealTitle", L"Appeal the ban"));
	s_text.hint = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealHint", L"Why should the ban be lifted or shortened?");
	s_dialog.text->winSetDrawFunc(drawText);
	GadgetButtonSetText(s_dialog.close, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOClose", L"Close"));
	GadgetButtonSetText(s_dialog.webPage, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealWebPage", L"Web page"));
	GadgetButtonSetText(s_dialog.send, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOAppealSend", L"Send appeal"));
	s_dialog.webPage->winHide(s_dialog.page.empty());
	showEntry(false);
	setMessage(std::wstring());

	s_dialog.root->winSetSystemFunc(dialogSystem);
	s_dialog.root->winSetInputFunc(dialogInput);
	layout->hide(FALSE);
	layout->bringForward();
	s_dialog.root->winBringToTop();
	TheWindowManager->winSetModal(s_dialog.root);
	load();
}
