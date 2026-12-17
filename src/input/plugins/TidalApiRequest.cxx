// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalApiRequest.hxx"
#include "TidalClient.hxx"
#include "TidalError.hxx"
#include "TidalLimits.hxx"

#include <fmt/format.h>

using std::string_view_literals::operator""sv;

TidalApiRequest::TidalApiRequest(TidalClient &client,
				 const TidalSession &session,
				 std::string_view path,
				 TidalApiHandler &_handler)
	:StringResponseHandler(tidal_string_options),
	 request(client.GetCurl(),
		 fmt::format("{}{}"sv, client.GetBaseUrl(), path).c_str(),
		 *this),
	 handler(_handler),
	 access_token(session.access_token)
{
	request_headers.Append(fmt::format("Authorization: Bearer {}"sv,
					   access_token).c_str());
	request.GetEasy().SetRequestHeaders(request_headers.Get());
}

void
TidalApiRequest::OnEnd()
{
	const auto &r = GetResponse();
	CheckTidalResponse(r);
	handler.OnTidalApiSuccess(r.body);
}

void
TidalApiRequest::OnError(std::exception_ptr e) noexcept
{
	handler.OnTidalApiError(std::move(e));
}
