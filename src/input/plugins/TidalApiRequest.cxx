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
				 const TidalRequestSpec &spec,
				 std::string_view path,
				 TidalApiHandler &_handler)
	:StringResponseHandler(tidal_string_options),
	 request(client.GetCurl(),
		 MakeUrl(client, path).c_str(),
		 *this),
	 handler(_handler),
	 is_image(IsImagePath(path)), is_write(spec.method != nullptr),
	 body(spec.body),
	 access_token(session.access_token)
{
	if (is_image)
		return;

	request_headers.Append(fmt::format("Authorization: Bearer {}"sv,
					   access_token).c_str());

	if (path.starts_with("/v2/home/"sv))
		/* without this, the server rejects requests for the
		   "home" page */
		request_headers.Append("x-tidal-client-version: 2025.7.16");

	if (!spec.if_none_match.empty())
		request_headers.Append(fmt::format("If-None-Match: {}"sv,
						   spec.if_none_match).c_str());

	if (is_write) {
		auto &easy = request.GetEasy();
		easy.SetRequestBody(std::string_view{body});
		easy.SetOption(CURLOPT_CUSTOMREQUEST, spec.method);
	}

	request.GetEasy().SetRequestHeaders(request_headers.Get());
}

void
TidalApiRequest::OnEnd()
{
	const auto &r = GetResponse();
	if (is_image)
		CheckTidalImageResponse(r);
	else if (is_write)
		CheckTidalWriteResponse(r);
	else
		CheckTidalResponse(r);

	if (const auto i = r.headers.find("etag"); i != r.headers.end())
		handler.OnTidalApiEtag(i->second);

	handler.OnTidalApiSuccess(r.body);
}

void
TidalApiRequest::OnError(std::exception_ptr e) noexcept
{
	handler.OnTidalApiError(std::move(e));
}
