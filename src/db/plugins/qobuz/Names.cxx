// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "Names.hxx"
#include "Catalog.hxx"
#include "util/CharUtil.hxx"

#include <fmt/format.h>

#include <map>

using std::string_view_literals::operator""sv;

std::string
MakeQobuzPathSegment(std::string_view name) noexcept
{
	std::string result;
	result.reserve(name.size());

	for (const char ch : name) {
		if (ch == '/')
			/* U+2215 DIVISION SLASH */
			result += "\xe2\x88\x95"sv;
		else if (IsWhitespaceOrNull(ch) || (ch > 0 && ch < 0x20) || ch == 0x7f)
			result.push_back(' ');
		else
			result.push_back(ch);
	}

	while (!result.empty() && result.back() == ' ')
		result.pop_back();

	result.erase(0, std::min(result.find_first_not_of(' '), result.size()));

	if (result.empty() || result == "."sv || result == ".."sv)
		result.insert(result.begin(), '_');

	return result;
}

template<typename T, typename F>
static std::vector<std::string>
MakeNames(std::span<const T> items, F &&f)
{
	std::vector<std::string> names;
	names.reserve(items.size());

	std::map<std::string, unsigned, std::less<>> count;

	for (const auto &i : items) {
		names.emplace_back(MakeQobuzPathSegment(f(i)));
		++count[names.back()];
	}

	for (std::size_t i = 0; i < items.size(); ++i)
		if (count.find(names[i])->second > 1)
			names[i] += fmt::format(" [{}]"sv, items[i].id);

	return names;
}

std::vector<std::string>
MakeQobuzNames(std::span<const QobuzArtist> artists)
{
	return MakeNames(artists, [](const auto &i){ return i.name; });
}

std::vector<std::string>
MakeQobuzNames(std::span<const QobuzPlaylist> playlists)
{
	return MakeNames(playlists, [](const auto &i){ return i.title; });
}

std::vector<std::string>
MakeQobuzNames(std::span<const QobuzAlbum> albums, bool with_artist)
{
	return MakeNames(albums, [with_artist](const auto &i){
		const auto year = std::string_view{i.date}.substr(0, 4);

		std::string name;
		if (with_artist) {
			name = fmt::format("{} - {}"sv, i.artist.name, i.title);
			if (!year.empty())
				name += fmt::format(" ({})"sv, year);
		} else if (!year.empty())
			/* year first, so clients sort chronologically */
			name = fmt::format("{} - {}"sv, year, i.title);
		else
			name = i.title;

		if (i.hires)
			name += " [Hi-Res]"sv;

		return name;
	});
}
