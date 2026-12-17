// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalTrack.hxx"
#include "tag/Builder.hxx"
#include "tag/Tag.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

using std::string_view_literals::operator""sv;

[[gnu::pure]]
static std::string_view
GetString(const nlohmann::json &j, std::string_view name) noexcept
{
	const auto i = j.find(name);
	return i != j.end() && i->is_string()
		? i->get<std::string_view>()
		: std::string_view{};
}

static void
AddString(TagBuilder &b, TagType type, std::string_view value) noexcept
{
	if (!value.empty())
		b.AddItem(type, value);
}

static void
AddNumber(TagBuilder &b, TagType type,
	  const nlohmann::json &j, std::string_view name)
{
	if (const auto i = j.find(name); i != j.end() && i->is_number_unsigned())
		b.AddItem(type, fmt::format_int{i->get<unsigned>()}.c_str());
}

Tag
ParseTidalTrack(const nlohmann::json &j,
		std::string_view album_artist, std::string_view date)
{
	TagBuilder b;

	if (const auto i = j.find("duration"sv);
	    i != j.end() && i->is_number_unsigned())
		b.SetDuration(SignedSongTime::FromS(i->get<unsigned>()));

	/* the "version" is something like "Live" or "2013 Remaster";
	   some titles already contain it */
	const auto title = GetString(j, "title"sv);
	const auto version = GetString(j, "version"sv);
	if (version.empty() || title.find(version) != title.npos)
		AddString(b, TAG_TITLE, title);
	else
		AddString(b, TAG_TITLE, fmt::format("{} ({})"sv, title, version));

	if (const auto a = j.find("artists"sv);
	    a != j.end() && a->is_array() && !a->empty()) {
		for (const auto &i : *a)
			AddString(b, TAG_ARTIST, GetString(i, "name"sv));
	} else if (const auto i = j.find("artist"sv);
		   i != j.end() && i->is_object())
		AddString(b, TAG_ARTIST, GetString(*i, "name"sv));

	AddString(b, TAG_ALBUM_ARTIST, album_artist);

	if (const auto i = j.find("album"sv); i != j.end() && i->is_object())
		AddString(b, TAG_ALBUM, GetString(*i, "title"sv));

	AddString(b, TAG_DATE, date);
	AddNumber(b, TAG_TRACK, j, "trackNumber"sv);
	AddNumber(b, TAG_DISC, j, "volumeNumber"sv);

	return b.Commit();
}

Tag
ParseTidalTrack(std::string_view json)
{
	return ParseTidalTrack(nlohmann::json::parse(json));
}
