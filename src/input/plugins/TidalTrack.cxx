// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalTrack.hxx"
#include "tag/Builder.hxx"
#include "tag/Tag.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>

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

/**
 * Is this track available with more than CD quality?
 */
[[gnu::pure]]
static bool
IsHiRes(const nlohmann::json &j) noexcept
{
	const auto m = j.find("mediaMetadata"sv);
	if (m == j.end() || !m->is_object())
		return false;

	const auto tags = m->find("tags"sv);
	if (tags == m->end() || !tags->is_array())
		return false;

	return std::any_of(tags->begin(), tags->end(), [](const auto &i){
		return i.is_string() &&
			i.template get<std::string_view>() == "HIRES_LOSSLESS"sv;
	});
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

/**
 * Add the id of an object (an album or an artist).  Like the comment,
 * this is added even if the tag is disabled, because clients depend
 * on it.
 */
static void
AddId(TagBuilder &b, TagType type, const nlohmann::json &j)
{
	if (const auto i = j.find("id"sv); i != j.end() && i->is_number_unsigned())
		b.AddItemUnchecked(type,
				   fmt::format_int{i->get<uint_least64_t>()}.c_str());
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

	/* allows clients to display where this song comes from; this
	   works even if this tag is disabled (which is the default,
	   see "metadata_to_use"), so the user doesn't need to enable
	   comments for all other songs */
	b.AddItemUnchecked(TAG_COMMENT, IsHiRes(j) ? "TIDAL HI-RES"sv : "TIDAL"sv);

	/* the ids allow clients to find exactly this album (there may
	   be several editions with the same title) and this artist;
	   one for each artist, in the same order */
	if (const auto i = j.find("album"sv); i != j.end() && i->is_object())
		AddId(b, TAG_TIDAL_ALBUMID, *i);

	if (const auto a = j.find("artists"sv);
	    a != j.end() && a->is_array() && !a->empty()) {
		for (const auto &i : *a)
			if (i.is_object())
				AddId(b, TAG_TIDAL_ARTISTID, i);
	} else if (const auto i = j.find("artist"sv);
		   i != j.end() && i->is_object())
		AddId(b, TAG_TIDAL_ARTISTID, *i);

	return b.Commit();
}

Tag
ParseTidalTrack(std::string_view json)
{
	return ParseTidalTrack(nlohmann::json::parse(json));
}
