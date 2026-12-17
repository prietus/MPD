// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalTagScanner.hxx"
#include "tag/Builder.hxx"
#include "tag/Tag.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

using std::string_view_literals::operator""sv;

static void
AddString(TagBuilder &b, TagType type,
	  const nlohmann::json &j, std::string_view name)
{
	if (const auto i = j.find(name); i != j.end() && i->is_string())
		b.AddItem(type, i->get<std::string_view>());
}

static void
AddNumber(TagBuilder &b, TagType type,
	  const nlohmann::json &j, std::string_view name)
{
	if (const auto i = j.find(name); i != j.end() && i->is_number_unsigned())
		b.AddItem(type, fmt::format_int{i->get<unsigned>()}.c_str());
}

Tag
ParseTidalTrack(std::string_view json)
{
	const auto j = nlohmann::json::parse(json);

	TagBuilder b;

	if (const auto i = j.find("duration"sv);
	    i != j.end() && i->is_number_unsigned())
		b.SetDuration(SignedSongTime::FromS(i->get<unsigned>()));

	AddString(b, TAG_TITLE, j, "title"sv);

	if (const auto a = j.find("artists"sv);
	    a != j.end() && a->is_array() && !a->empty()) {
		for (const auto &i : *a)
			AddString(b, TAG_ARTIST, i, "name"sv);
	} else if (const auto i = j.find("artist"sv);
		   i != j.end() && i->is_object())
		AddString(b, TAG_ARTIST, *i, "name"sv);

	if (const auto i = j.find("album"sv); i != j.end() && i->is_object())
		AddString(b, TAG_ALBUM, *i, "title"sv);

	AddNumber(b, TAG_TRACK, j, "trackNumber"sv);
	AddNumber(b, TAG_DISC, j, "volumeNumber"sv);

	return b.Commit();
}

TidalTagScanner::TidalTagScanner(TidalClient &client,
				 std::string_view track_id,
				 RemoteTagHandler &_handler) noexcept
	:request(client, fmt::format("/tracks/{}"sv, track_id), *this),
	 handler(_handler)
{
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
