// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalRefreshRequest.hxx"
#include "TidalError.hxx"
#include "TidalLimits.hxx"
#include "TidalSession.hxx"
#include "lib/curl/Form.hxx"

static std::string
MakeRefreshForm(const TidalSession &session)
{
	return EncodeForm({
		{"grant_type", "refresh_token"},
		{"refresh_token", session.refresh_token},
		{"client_id", session.client_id},
		{"client_secret", session.client_secret},
	});
}

TidalRefreshRequest::TidalRefreshRequest(CurlGlobal &curl, const char *auth_url,
					 const TidalSession &session,
					 TidalRefreshHandler &_handler)
	:StringResponseHandler(tidal_string_options),
	 request(curl, auth_url, *this),
	 handler(_handler)
{
	request.GetEasy().CopyRequestBody(MakeRefreshForm(session));
}

void
TidalRefreshRequest::OnEnd()
{
	const auto &r = GetResponse();
	CheckTidalResponse(r);
	handler.OnTidalRefreshSuccess(r.body);
}

void
TidalRefreshRequest::OnError(std::exception_ptr e) noexcept
{
	handler.OnTidalRefreshError(std::move(e));
}
