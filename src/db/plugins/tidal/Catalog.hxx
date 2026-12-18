// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "PlaylistEdit.hxx"
#include "tag/Tag.hxx"

#include <nlohmann/json_fwd.hpp>

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class EventLoop;
class TidalResponseCache;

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

/**
 * A playlist or a mix.
 */
struct TidalPlaylist {
	std::string id, title;

	/**
	 * Was this playlist created by the user, i.e. can it be
	 * modified?
	 */
	bool own = false;
};

struct TidalTrack {
	std::string uri;
	Tag tag;
};

/**
 * The contents of a playlist, with everything needed to modify it.
 */
struct TidalPlaylistContents {
	/**
	 * Identifies this version of the playlist.
	 */
	std::string etag;

	std::vector<TidalPlaylistEdit::Item> items;
};

/**
 * Provides access to the Tidal catalog and to the user's collection.
 * All methods block until the server has responded, but responses are
 * cached.  If #ScopeAllowPending allows it, they throw
 * #OperationPending instead of blocking.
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

	EventLoop &event_loop;

	const std::shared_ptr<TidalResponseCache> cache;

	/**
	 * A separate cache, so images do not evict everything else.
	 */
	const std::shared_ptr<TidalResponseCache> image_cache;

public:
	/**
	 * @param _event_loop the main #EventLoop
	 */
	explicit TidalCatalog(EventLoop &_event_loop) noexcept;

	~TidalCatalog() noexcept;

	/**
	 * Discard all cached responses.
	 */
	void Clear() noexcept;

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

	/**
	 * Returns an automatically generated list of songs by this
	 * artist and similar ones.
	 */
	std::vector<TidalTrack> GetArtistRadio(std::string_view artist_id);

	std::vector<TidalArtist> GetSimilarArtists(std::string_view artist_id);

	/**
	 * Returns an automatically generated list of songs similar to
	 * the given one.
	 */
	std::vector<TidalTrack> GetTrackRadio(std::string_view track_id);

	std::vector<TidalTrack> GetPlaylistTracks(std::string_view playlist_id);

	/**
	 * Like GetPlaylistTracks(), but includes invisible items.
	 * Throws if the list is incomplete.
	 */
	TidalPlaylistContents GetPlaylistContents(std::string_view playlist_id);

	std::string GetPlaylistDescription(std::string_view playlist_id);

	/**
	 * Returns the mixes which Tidal has generated for the user.
	 */
	std::vector<TidalPlaylist> GetMixes();

	std::vector<TidalTrack> GetMixTracks(std::string_view mix_id);

	/**
	 * Returns new albums of the user's favorite artists, newest
	 * first.
	 */
	std::vector<TidalAlbum> GetNewReleases();

	/**
	 * Returns the tracks of all specified albums.  Albums which
	 * fail to load are skipped, unless all of them fail.
	 */
	std::vector<TidalTrack> GetAlbumTracks(std::span<const TidalAlbum> albums);

	/**
	 * Look up an album by its numeric id.
	 */
	TidalAlbum GetAlbum(std::string_view album_id);

	std::vector<TidalArtist> SearchArtists(std::string_view query);
	std::vector<TidalAlbum> SearchAlbums(std::string_view query);
	std::vector<TidalTrack> SearchTracks(std::string_view query);

	/**
	 * Look up a track by its numeric id.
	 */
	TidalTrack GetTrack(std::string_view track_id);

	/**
	 * Load the cover image of a track.
	 *
	 * @return the image data or an empty string if there is no
	 * cover; it is valid until the next method call
	 */
	std::string_view GetCover(std::string_view track_id);

	EventLoop &GetEventLoop() const noexcept {
		return event_loop;
	}

	const std::shared_ptr<TidalResponseCache> &GetCache() const noexcept {
		return cache;
	}

	/**
	 * Build a path for the current user.
	 */
	std::string GetUserPath(std::string_view suffix);

private:
	std::string GetCoverId(std::string_view track_id);

	/**
	 * Load an image.
	 *
	 * @param path see #TidalApiRequest
	 */
	std::string_view LoadImage(const std::string &path);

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
};
