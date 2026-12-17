// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "tag/Tag.hxx"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct TidalArtist {
	std::string id, name;
};

struct TidalAlbum {
	std::string id, title;

	/**
	 * The main artist.
	 */
	TidalArtist artist;

	/**
	 * The release date (YYYY-MM-DD) or empty if unknown.
	 */
	std::string date;

	/**
	 * Is there a version with more than CD quality?
	 */
	bool hires = false;
};

struct TidalPlaylist {
	std::string id, title;
};

struct TidalTrack {
	std::string uri;
	Tag tag;
};

/**
 * Provides access to the Tidal catalog and to the user's collection.
 * All methods block until the server has responded, but responses are
 * cached.
 *
 * This class is not thread-safe.  Unless otherwise noted, all methods
 * throw on error.
 */
class TidalCatalog {
	/**
	 * By default, do not load more than this number of items from
	 * one list.
	 */
	static constexpr std::size_t MAX_ITEMS = 10000;

	/**
	 * The default number of items per request.
	 */
	static constexpr std::size_t PAGE_SIZE = 100;

	struct CacheItem {
		std::string json;
		std::chrono::steady_clock::time_point expires;
	};

	std::map<std::string, CacheItem, std::less<>> cache;

	/**
	 * The total size of all strings in the #cache.
	 */
	std::size_t cache_size = 0;

public:
	/**
	 * Discard all cached responses.
	 */
	void Clear() noexcept {
		cache.clear();
		cache_size = 0;
	}

	std::vector<TidalAlbum> GetFavoriteAlbums();
	std::vector<TidalArtist> GetFavoriteArtists();

	/**
	 * Returns both the user's own playlists and the favorite
	 * ones.
	 */
	std::vector<TidalPlaylist> GetPlaylists();

	std::vector<TidalTrack> GetFavoriteTracks();

	std::vector<TidalAlbum> GetArtistAlbums(std::string_view artist_id);
	std::vector<TidalAlbum> GetArtistSingles(std::string_view artist_id);
	std::vector<TidalTrack> GetArtistTopTracks(std::string_view artist_id);

	std::vector<TidalTrack> GetPlaylistTracks(std::string_view playlist_id);

	/**
	 * Returns the tracks of all specified albums.  Albums which
	 * fail to load are skipped, unless all of them fail.
	 */
	std::vector<TidalTrack> GetAlbumTracks(std::span<const TidalAlbum> albums);

	std::vector<TidalArtist> SearchArtists(std::string_view query);
	std::vector<TidalAlbum> SearchAlbums(std::string_view query);
	std::vector<TidalTrack> SearchTracks(std::string_view query);

	/**
	 * Look up a track by its numeric id.
	 */
	TidalTrack GetTrack(std::string_view track_id);

private:
	/**
	 * Load all paths which are not cached.
	 *
	 * @return the parsed responses; failed ones are "null"
	 */
	std::vector<nlohmann::json> Load(std::span<const std::string> paths);

	nlohmann::json Load(std::string path);

	/**
	 * Load all pages of a list.
	 *
	 * @param max_items do not load more than this number of items
	 */
	std::vector<nlohmann::json> LoadItems(std::string_view path,
					      std::size_t max_items=MAX_ITEMS,
					      std::size_t page_size=PAGE_SIZE);

	std::string GetUserPath(std::string_view suffix);
};
