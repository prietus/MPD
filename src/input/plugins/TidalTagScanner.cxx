// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalTagScanner.hxx"
#include "TidalTrack.hxx"

#include <fmt/format.h>

using std::string_view_literals::operator""sv;

TidalTagScanner::TidalTagScanner(TidalClient &client,
				 std::string_view track_id,
				 RemoteTagHandler &_handler) noexcept
	:request(client, fmt::format("/tracks/{}"sv, track_id), *this),
	 defer_cached(client.GetEventLoop(), BIND_THIS_METHOD(OnDeferredCached)),
	 cached_tag(client.GetTagCache().Get(track_id)),
	 handler(_handler)
{
}

void
TidalTagScanner::OnDeferredCached() noexcept
{
	/* this may destroy this object */
	handler.OnRemoteTag(std::move(*cached_tag));
}

void
TidalTagScanner::OnTidalApiSuccess(std::string_view json)
{
	/* this may destroy this object */
	handler.OnRemoteTag(ParseTidalTrack(json));
}

void
TidalTagScanner::OnTidalApiError(std::exception_ptr e) noexcept
{
	/* this may destroy this object */
	handler.OnRemoteTagError(std::move(e));
}
