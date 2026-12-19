// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "QobuzTrackRequest.hxx"
#include "QobuzLimits.hxx"
#include "QobuzErrorParser.hxx"
#include "QobuzClient.hxx"
#include "lib/fmt/RuntimeError.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

using std::string_view_literals::operator""sv;

static std::string
MakeTrackUrl(QobuzClient &client, const char *track_id)
{
	return client.MakeSignedUrl("track", "getFileUrl",
				    {
					    {"track_id", track_id},
					    {"format_id", client.GetFormatId()},
				    });
}

QobuzTrackRequest::QobuzTrackRequest(QobuzClient &client,
				     const QobuzSession &session,
				     const char *track_id,
				     QobuzTrackHandler &_handler)
	:StringResponseHandler(qobuz_string_options),
	 request(client.GetCurl(),
		 MakeTrackUrl(client, track_id).c_str(),
		 *this),
	 handler(_handler)
{
	request_headers.Append(fmt::format("X-User-Auth-Token:{}"sv,
					   session.user_auth_token).c_str());
	request.GetEasy().SetRequestHeaders(request_headers.Get());
}

QobuzTrackRequest::~QobuzTrackRequest() noexcept
{
	request.StopIndirect();
}

void
QobuzTrackRequest::OnEnd()
{
	const auto &r = GetResponse();
	if (r.status != 200)
		ThrowQobuzError(r);

	if (auto i = r.headers.find("content-type");
	    i == r.headers.end() || i->second.find("/json") == i->second.npos)
		throw std::runtime_error("Not a JSON response from Qobuz");

	const auto j = nlohmann::json::parse(r.body);

	const auto url = j.find("url"sv);
	if (url == j.end() || !url->is_string()) {
		/* no address, but the reason why: the track is not
		   available in this country, not in this
		   subscription, ... */
		if (const auto i = j.find("restrictions"sv);
		    i != j.end() && i->is_array() && !i->empty())
			if (const auto code = i->front().find("code"sv);
			    code != i->front().end() && code->is_string())
				throw FmtRuntimeError("Qobuz does not let this account play this track: {}",
						      code->get<std::string_view>());

		throw std::runtime_error("Qobuz gave no address for this track");
	}

	handler.OnQobuzTrackSuccess(url->get<std::string>());
}

void
QobuzTrackRequest::OnError(std::exception_ptr e) noexcept
{
	handler.OnQobuzTrackError(e);
}
