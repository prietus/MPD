// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "Playlists.hxx"
#include "Catalog.hxx"
#include "Names.hxx"
#include "PlaylistWrite.hxx"
#include "Query.hxx"
#include "input/plugins/TidalInputPlugin.hxx"
#include "lib/curl/Form.hxx"
#include "util/StringCompare.hxx"
#include "PlaylistError.hxx"

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>
#include <stdexcept>

using std::string_view_literals::operator""sv;

static constexpr auto PREFIX = "Tidal: "sv;
static constexpr auto FAVORITES = "Tidal Favorites"sv;

/**
 * The maximum number of playlist items modified by one request.
 */
static constexpr std::size_t MAX_ITEMS_PER_REQUEST = 50;

bool
IsTidalPlaylistName(std::string_view name) noexcept
{
	return name == FAVORITES ||
		(name.starts_with(PREFIX) && name.size() > PREFIX.size());
}

std::vector<std::string>
ListTidalPlaylists(TidalCatalog &catalog)
{
	std::vector<std::string> result{std::string{FAVORITES}};

	const auto playlists = catalog.GetPlaylists();
	for (const auto &i : MakeTidalNames(playlists))
		result.emplace_back(fmt::format("{}{}"sv, PREFIX, i));
	return result;
}

/**
 * @return nullptr if there is no such playlist
 */
static const TidalPlaylist *
FindPlaylist(std::span<const TidalPlaylist> playlists,
	     std::string_view name) noexcept
{
	if (!SkipPrefix(name, PREFIX))
		return nullptr;

	const auto names = MakeTidalNames(playlists);
	const auto i = std::find(names.begin(), names.end(), name);
	return i != names.end()
		? &playlists[std::distance(names.begin(), i)]
		: nullptr;
}

static const TidalPlaylist &
FindOwnPlaylist(std::span<const TidalPlaylist> playlists,
		std::string_view name)
{
	const auto *p = FindPlaylist(playlists, name);
	if (p == nullptr)
		throw PlaylistError::NoSuchList();

	if (!p->own)
		throw PlaylistError{PlaylistResult::DENIED,
			"This Tidal playlist belongs to somebody else"};

	return *p;
}

std::vector<TidalTrack>
LoadTidalPlaylist(TidalCatalog &catalog, std::string_view name)
{
	if (name == FAVORITES)
		return catalog.GetFavoriteTracks();

	const auto playlists = catalog.GetPlaylists();
	const auto *p = FindPlaylist(playlists, name);
	if (p == nullptr)
		throw PlaylistError::NoSuchList();

	return catalog.GetPlaylistTracks(p->id);
}

[[noreturn]]
static void
Submit(TidalCatalog &catalog, TidalPlaylistModified &&modified,
       std::string_view id, std::string_view etag,
       std::vector<TidalWriteStep> &&steps)
{
	auto *client = GetTidalClient();
	if (client == nullptr)
		throw std::runtime_error{"The Tidal input plugin is not configured"};

	if (!ScopeAllowPending::IsAllowed())
		throw std::runtime_error{"Can't modify Tidal playlists now"};

	throw OperationPending{
		std::make_shared<TidalPlaylistWrite>(catalog.GetEventLoop(), *client,
						     catalog.GetCache(),
						     std::move(modified),
						     id, etag, std::move(steps)),
	};
}

static void
CheckNotFavorites(std::string_view name)
{
	if (name == FAVORITES)
		throw PlaylistError{PlaylistResult::DENIED,
			"Not possible with the Tidal favorites"};
}

void
RenameTidalPlaylist(TidalCatalog &catalog,
		    std::string_view from, std::string_view to,
		    TidalPlaylistModified &&modified)
{
	CheckNotFavorites(from);
	CheckNotFavorites(to);

	if (!IsTidalPlaylistName(from) || !IsTidalPlaylistName(to))
		throw PlaylistError{PlaylistResult::BAD_NAME,
			"The names of Tidal playlists must begin with \"Tidal: \""};

	const auto playlists = catalog.GetPlaylists();
	const auto &p = FindOwnPlaylist(playlists, from);
	if (FindPlaylist(playlists, to) != nullptr)
		throw PlaylistError{PlaylistResult::LIST_EXISTS,
			"Playlist already exists"};

	std::vector<TidalWriteStep> steps;
	steps.push_back({
		{
			"POST", "/playlists/{}",
			EncodeForm({
				{"title", std::string{to.substr(PREFIX.size())}},
				/* if this were omitted, it would be
				   cleared */
				{"description", catalog.GetPlaylistDescription(p.id)},
			}),
		},
		TidalWriteStep::Type::PLAYLIST,
	});
	Submit(catalog, std::move(modified), p.id, {}, std::move(steps));
}

void
DeleteTidalPlaylist(TidalCatalog &catalog, std::string_view name,
		    TidalPlaylistModified &&modified)
{
	CheckNotFavorites(name);

	const auto playlists = catalog.GetPlaylists();
	const auto &p = FindOwnPlaylist(playlists, name);
	const auto contents = catalog.GetPlaylistContents(p.id);
	if (!contents.items.empty())
		throw PlaylistError{PlaylistResult::DENIED,
			"The Tidal playlist is not empty; clear it first"};

	std::vector<TidalWriteStep> steps;
	steps.push_back({{"DELETE", "/playlists/{}"}, TidalWriteStep::Type::PLAYLIST});

	/* the ETag makes sure that it is really empty */
	Submit(catalog, std::move(modified), p.id, contents.etag, std::move(steps));
}

static std::vector<std::string>
GetTrackIds(std::span<const TidalPlaylistEdit::Item> items) noexcept
{
	std::vector<std::string> result;
	result.reserve(items.size());
	for (const auto &i : items)
		result.push_back(i.track_id);
	return result;
}

TidalPlaylistSession::TidalPlaylistSession(TidalCatalog &_catalog,
					   std::string_view _name,
					   std::string &&_id, std::string &&_etag,
					   std::vector<TidalPlaylistEdit::Item> &&items,
					   bool _is_favorites) noexcept
	:catalog(_catalog), name(_name),
	 id(std::move(_id)), etag(std::move(_etag)),
	 favorites(_is_favorites ? GetTrackIds(items) : std::vector<std::string>{}),
	 edit(std::move(items)),
	 is_favorites(_is_favorites)
{
}

std::unique_ptr<TidalPlaylistSession>
TidalPlaylistSession::Open(TidalCatalog &catalog, std::string_view name,
			   Mode mode)
{
	using Ptr = std::unique_ptr<TidalPlaylistSession>;

	if (name == FAVORITES) {
		if (mode == Mode::NEW)
			throw PlaylistError{PlaylistResult::LIST_EXISTS,
				"Playlist already exists"};

		std::vector<TidalPlaylistEdit::Item> items;
		for (const auto &i : catalog.GetFavoriteTracks())
			items.push_back({std::string{ParseTidalTrackUri(i.uri)}, true});

		return Ptr{new TidalPlaylistSession(catalog, name, {}, {},
						    std::move(items), true)};
	}

	const auto playlists = catalog.GetPlaylists();
	if (FindPlaylist(playlists, name) == nullptr && mode != Mode::EXISTING)
		return Ptr{new TidalPlaylistSession(catalog, name, {}, {}, {}, false)};

	if (mode == Mode::NEW)
		throw PlaylistError{PlaylistResult::LIST_EXISTS,
			"Playlist already exists"};

	const auto &p = FindOwnPlaylist(playlists, name);
	auto contents = catalog.GetPlaylistContents(p.id);
	return Ptr{new TidalPlaylistSession(catalog, name, std::string{p.id},
					    std::move(contents.etag),
					    std::move(contents.items), false)};
}

void
TidalPlaylistSession::Append(std::span<const std::string> track_ids)
{
	edit.Append(track_ids);
}

void
TidalPlaylistSession::Insert(std::size_t position,
			     std::span<const std::string> track_ids)
{
	CheckNotFavorites(name);
	edit.Insert(position, track_ids);
}

void
TidalPlaylistSession::Remove(std::size_t start, std::size_t end)
{
	edit.Remove(start, end);
}

void
TidalPlaylistSession::Move(std::size_t start, std::size_t end, std::size_t to)
{
	CheckNotFavorites(name);
	edit.Move(start, end, to);
}

void
TidalPlaylistSession::Clear()
{
	/* too dangerous */
	CheckNotFavorites(name);
	edit.Clear();
}

static std::string
JoinIndices(std::span<const std::size_t> indices)
{
	return fmt::format("{}"sv, fmt::join(indices, ","sv));
}

static std::string
JoinIds(std::span<const std::string> ids)
{
	return fmt::format("{}"sv, fmt::join(ids, ","sv));
}

void
TidalPlaylistSession::Commit(TidalPlaylistModified &&modified)
{
	using Type = TidalPlaylistChange::Type;

	const auto changes = edit.GetChanges(MAX_ITEMS_PER_REQUEST);
	std::vector<TidalWriteStep> steps;

	if (is_favorites) {
		if (changes.empty())
			return;

		const auto path = catalog.GetUserPath("/favorites/tracks"sv);

		for (const auto &i : changes) {
			switch (i.type) {
			case Type::REMOVE:
				/* this refers to ids and not to
				   positions, so there is no need to
				   check the version */
				for (const auto index : i.indices)
					steps.push_back({
						{
							"DELETE",
							fmt::format("{}/{}"sv, path,
								    favorites.at(index)),
						},
						TidalWriteStep::Type::SIMPLE,
					});
				break;

			case Type::MOVE:
				/* not reachable, see Move() */
				break;

			case Type::INSERT:
				steps.push_back({
					{
						"POST", std::string{path},
						EncodeForm({{"trackId", JoinIds(i.track_ids)}}),
					},
					TidalWriteStep::Type::SIMPLE,
				});
				break;
			}
		}

		Submit(catalog, std::move(modified), {}, {}, std::move(steps));
	}

	if (id.empty())
		steps.push_back({
			{
				"PUT",
				fmt::format("/v2/my-collection/playlists/folders/create-playlist?{}"sv,
					    EncodeForm({
						    {"name", name.substr(PREFIX.size())},
						    {"description", ""},
						    {"folderId", "root"},
					    })),
			},
			TidalWriteStep::Type::CREATE,
		});

	for (const auto &i : changes) {
		switch (i.type) {
		case Type::REMOVE:
			steps.push_back({
				{"DELETE", "/playlists/{}/items/" + JoinIndices(i.indices)},
				TidalWriteStep::Type::PLAYLIST,
			});
			break;

		case Type::MOVE:
			steps.push_back({
				{
					"POST", "/playlists/{}/items/" + JoinIndices(i.indices),
					EncodeForm({{"toIndex", std::to_string(i.position)}}),
				},
				TidalWriteStep::Type::PLAYLIST,
			});
			break;

		case Type::INSERT:
			steps.push_back({
				{
					"POST", "/playlists/{}/items",
					EncodeForm({
						{"trackIds", JoinIds(i.track_ids)},
						{"toIndex", std::to_string(i.position)},
						/* skipping some would
						   invalidate the
						   following positions */
						{"onArtifactNotFound", "FAIL"},
						{"onDupes", "ADD"},
					}),
				},
				TidalWriteStep::Type::PLAYLIST,
			});
			break;
		}
	}

	if (!steps.empty())
		Submit(catalog, std::move(modified), id, etag, std::move(steps));
}

std::optional<TidalFavoriteType>
ParseTidalFavoriteType(std::string_view s) noexcept
{
	if (s == "album"sv)
		return TidalFavoriteType::ALBUM;
	else if (s == "artist"sv)
		return TidalFavoriteType::ARTIST;
	else if (s == "mix"sv)
		return TidalFavoriteType::MIX;
	else if (s == "track"sv)
		return TidalFavoriteType::TRACK;
	else
		return std::nullopt;
}

TidalRequestSpec
MakeTidalFavoriteRequest(std::string_view user_path, TidalFavoriteType type,
			 std::string_view id, bool add) noexcept
{
	std::string_view list, parameter;

	switch (type) {
	case TidalFavoriteType::ALBUM:
		list = "albums"sv;
		parameter = "albumId"sv;
		break;

	case TidalFavoriteType::ARTIST:
		list = "artists"sv;
		parameter = "artistId"sv;
		break;

	case TidalFavoriteType::MIX:
		/* a newer API which does not need the user id */
		return {
			"PUT",
			fmt::format("/v2/favorites/mixes/{}?mixIds={}&onArtifactNotFound=FAIL"sv,
				    add ? "add"sv : "remove"sv, id),
		};

	case TidalFavoriteType::TRACK:
		list = "tracks"sv;
		parameter = "trackId"sv;
		break;
	}

	if (!add)
		return {
			"DELETE",
			fmt::format("{}/favorites/{}/{}"sv, user_path, list, id),
		};

	return {
		"POST",
		fmt::format("{}/favorites/{}"sv, user_path, list),
		EncodeForm({{std::string{parameter}, std::string{id}}}),
	};
}

std::vector<std::string>
ListTidalFavorites(TidalCatalog &catalog, TidalFavoriteType type)
{
	std::vector<std::string> result;

	switch (type) {
	case TidalFavoriteType::ALBUM:
		for (auto &i : catalog.GetFavoriteAlbums())
			result.emplace_back(std::move(i.id));
		break;

	case TidalFavoriteType::ARTIST:
		for (auto &i : catalog.GetFavoriteArtists())
			result.emplace_back(std::move(i.id));
		break;

	case TidalFavoriteType::MIX:
		for (auto &i : catalog.GetFavoriteMixes())
			result.emplace_back(std::move(i.id));
		break;

	case TidalFavoriteType::TRACK:
		for (const auto &i : catalog.GetFavoriteTracks())
			result.emplace_back(ParseTidalTrackUri(i.uri));
		break;
	}

	return result;
}

void
SetTidalFavorite(TidalCatalog &catalog, TidalFavoriteType type,
		 std::string_view id, bool add,
		 TidalPlaylistModified &&modified)
{
	std::vector<TidalWriteStep> steps;
	steps.push_back({
		MakeTidalFavoriteRequest(catalog.GetUserPath({}), type, id, add),
		TidalWriteStep::Type::SIMPLE,
	});

	Submit(catalog, std::move(modified), {}, {}, std::move(steps));
}
