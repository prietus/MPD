// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalApiRequest.hxx"
#include "TidalClient.hxx"
#include "TidalError.hxx"
#include "TidalLimits.hxx"

#include <fmt/format.h>

using std::string_view_literals::operator""sv;

static std::string
MakeUrl(const TidalClient &client, std::string_view path)
{
	if (TidalApiRequest::IsImagePath(path))
		return fmt::format("{}{}"sv, client.GetImageUrl(),
				   path.substr("/images"sv.size()));

	std::string_view base = client.GetBaseUrl();
	if (path.starts_with("/v2/"sv) && base.ends_with("/v1"sv))
		base.remove_suffix(3);

	return fmt::format("{}{}"sv, base, path);
}

TidalApiRequest::TidalApiRequest(TidalClient &client,
				 const TidalSession &session,
				 std::string_view path,
				 TidalApiHandler &_handler)
	:StringResponseHandler(tidal_string_options),
	 request(client.GetCurl(),
		 MakeUrl(client, path).c_str(),
		 *this),
	 handler(_handler),
	 is_image(IsImagePath(path)),
	 access_token(session.access_token)
{
	if (is_image)
		return;

	request_headers.Append(fmt::format("Authorization: Bearer {}"sv,
					   access_token).c_str());

	request.GetEasy().SetRequestHeaders(request_headers.Get());
}

void
TidalApiRequest::OnEnd()
{
	const auto &r = GetResponse();
	if (is_image)
		CheckTidalImageResponse(r);
	else
		CheckTidalResponse(r);

	handler.OnTidalApiSuccess(r.body);
}

void
TidalApiRequest::OnError(std::exception_ptr e) noexcept
{
	handler.OnTidalApiError(std::move(e));
}
