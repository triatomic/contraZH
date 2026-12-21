#pragma once

#include <functional>
#include <string>

// Opens the dialog that reads the active ban through GET /api/v1/me/sanctions and appeals it through
// POST /api/v1/me/sanctions/:id/appeal. token is the access token of the banned session, which the service takes on these two
// routes only, so the dialog sends it itself. page is the appeal page of the account site, which the dialog also offers.
// closed runs once when the dialog closes.
void GenOnlineOpenAppealDialog(const std::string &token, const std::string &page, std::function<void()> closed);
// Opens the appeal page in the browser, for a ban whose session can no longer call the service.
void GenOnlineOpenAppealPage(const std::string &page);
