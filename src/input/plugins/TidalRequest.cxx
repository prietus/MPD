// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalRequest.hxx"
#include "TidalError.hxx"
#include "event/Call.hxx"

#include <fmt/format.h>

using std::string_view_literals::operator""sv;

TidalRequest::~TidalRequest() noexcept
{
	BlockingCall(client.GetEventLoop(), [this]{
		client.RemoveSessionHandler(*this);
		request.reset();
	});
}

static std::string
MakeFullPath(std::string_view path, std::string_view country_code)
{
	if (TidalApiRequest::IsImagePath(path))
		return std::string{path};

	return fmt::format("{}{}countryCode={}"sv,
			   path,
			   path.find('?') == path.npos ? '?' : '&',
			   country_code);
}

void
TidalRequest::OnTidalSession() noexcept
{
	try {
		const auto &session = client.GetSession();

		TidalApiHandler &h = *this;
		request = std::make_unique<TidalApiRequest>(client, session,
							    spec, MakeFullPath(spec.path, session.country_code),
							    h);
		request->Start();
	} catch (...) {
		/* this may destroy this object */
		handler.OnTidalApiError(std::current_exception());
	}
}

void
TidalRequest::OnTidalApiSuccess(std::string_view json)
{
	handler.OnTidalApiSuccess(json);
}

[[gnu::pure]]
static bool
IsInvalidToken(const std::exception_ptr &e) noexcept
{
	try {
		std::rethrow_exception(e);
	} catch (const TidalError &error) {
		return error.IsInvalidToken();
	} catch (...) {
		return false;
	}
}

void
TidalRequest::OnTidalApiError(std::exception_ptr e) noexcept
{
	if (retry && IsInvalidToken(e)) {
		retry = false;
		client.InvalidateAccessToken(request->GetAccessToken());
		request.reset();
		client.AddSessionHandler(*this);
		return;
	}

	/* this may destroy this object */
	handler.OnTidalApiError(std::move(e));
}
