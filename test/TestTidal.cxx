// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "input/plugins/TidalManifest.hxx"
#include "input/plugins/TidalSession.hxx"
#include "input/plugins/TidalTagScanner.hxx"
#include "tag/Tag.hxx"

#include <gtest/gtest.h>

using std::string_view_literals::operator""sv;

static constexpr std::chrono::system_clock::time_point now{std::chrono::seconds{1000000}};

TEST(Tidal, SessionRoundTrip)
{
	const auto a = ParseTidalSession(R"({
"client_id":"id", "client_secret":"secret", "access_token":"at",
"refresh_token":"rt", "country_code":"ES", "expires_at":1000100})"sv);
	const auto b = ParseTidalSession(SerializeTidalSession(a));

	EXPECT_EQ(b.client_id, "id");
	EXPECT_EQ(b.client_secret, "secret");
	EXPECT_EQ(b.access_token, "at");
	EXPECT_EQ(b.refresh_token, "rt");
	EXPECT_EQ(b.country_code, "ES");
	EXPECT_EQ(b.expires, now + std::chrono::seconds{100});
}

TEST(Tidal, SessionFresh)
{
	TidalSession s;
	s.expires = now + std::chrono::hours{1};
	EXPECT_FALSE(s.IsFresh(now));

	s.access_token = "at";
	EXPECT_TRUE(s.IsFresh(now));
	EXPECT_FALSE(s.IsFresh(now + std::chrono::minutes{59}));
	EXPECT_FALSE(s.IsFresh(now + std::chrono::hours{2}));
}

TEST(Tidal, SessionIncomplete)
{
	EXPECT_ANY_THROW(ParseTidalSession("{}"sv));
	EXPECT_ANY_THROW(ParseTidalSession("garbage"sv));
	EXPECT_ANY_THROW(ParseTidalSession(R"({"client_id":"id","client_secret":"","refresh_token":""})"sv));
}

TEST(Tidal, Refresh)
{
	TidalSession s;
	s.access_token = "at1";
	s.refresh_token = "rt1";

	/* no new refresh token: keep the old one */
	s.ApplyRefreshResponse(R"({"access_token":"at2","expires_in":60})"sv, now);
	EXPECT_EQ(s.access_token, "at2");
	EXPECT_EQ(s.refresh_token, "rt1");
	EXPECT_EQ(s.expires, now + std::chrono::seconds{60});

	/* rotated */
	s.ApplyRefreshResponse(R"({"access_token":"at3","expires_in":60,"refresh_token":"rt2"})"sv, now);
	EXPECT_EQ(s.refresh_token, "rt2");

	/* errors leave the session unmodified */
	EXPECT_ANY_THROW(s.ApplyRefreshResponse(R"({"refresh_token":"rt3"})"sv, now));
	EXPECT_EQ(s.access_token, "at3");
	EXPECT_EQ(s.refresh_token, "rt2");
}

TEST(Tidal, PlaybackInfo)
{
	/* {"encryptionType":"NONE","urls":["https://example.com/a.m4a"]} */
	EXPECT_EQ(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik5PTkUiLCJ1cmxzIjpbImh0dHBzOi8vZXhhbXBsZS5jb20vYS5tNGEiXX0="})"sv),
		  "https://example.com/a.m4a");

	/* {"encryptionType":"OLD_AES","urls":["https://example.com/a.m4a"]} */
	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik9MRF9BRVMiLCJ1cmxzIjpbImh0dHBzOi8vZXhhbXBsZS5jb20vYS5tNGEiXX0="})"sv));

	/* {"encryptionType":"NONE","urls":["file:///etc/passwd"]} */
	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik5PTkUiLCJ1cmxzIjpbImZpbGU6Ly8vZXRjL3Bhc3N3ZCJdfQ=="})"sv));

	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/dash+xml","manifest":""})"sv));
}

TEST(Tidal, Track)
{
	const auto tag = ParseTidalTrack(R"({"title":"T","duration":196,
"trackNumber":3,"volumeNumber":1,"artist":{"name":"A"},
"artists":[{"name":"A"},{"name":"B"}],"album":{"title":"L"},"version":null})"sv);

	EXPECT_EQ(tag.duration, SignedSongTime::FromS(196));
	EXPECT_STREQ(tag.GetValue(TAG_TITLE), "T");
	EXPECT_STREQ(tag.GetValue(TAG_ARTIST), "A");
	EXPECT_STREQ(tag.GetValue(TAG_ALBUM), "L");
	EXPECT_STREQ(tag.GetValue(TAG_TRACK), "3");
	EXPECT_STREQ(tag.GetValue(TAG_DISC), "1");
}
