// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "input/plugins/TidalManifest.hxx"
#include "input/plugins/TidalMp4.hxx"
#include "input/plugins/TidalSession.hxx"
#include "input/plugins/TidalTrack.hxx"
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
	EXPECT_EQ(std::get<std::string>(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik5PTkUiLCJ1cmxzIjpbImh0dHBzOi8vZXhhbXBsZS5jb20vYS5tNGEiXX0="})"sv)),
		  "https://example.com/a.m4a");

	/* {"encryptionType":"OLD_AES","urls":["https://example.com/a.m4a"]} */
	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik9MRF9BRVMiLCJ1cmxzIjpbImh0dHBzOi8vZXhhbXBsZS5jb20vYS5tNGEiXX0="})"sv));

	/* {"encryptionType":"NONE","urls":["file:///etc/passwd"]} */
	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/vnd.tidal.bts",
"manifest":"eyJlbmNyeXB0aW9uVHlwZSI6Ik5PTkUiLCJ1cmxzIjpbImZpbGU6Ly8vZXRjL3Bhc3N3ZCJdfQ=="})"sv));

	/* empty DASH manifest */
	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"application/dash+xml","manifest":""})"sv));

	EXPECT_ANY_THROW(ParseTidalPlaybackInfo(R"({"manifestMimeType":"foo/bar","manifest":""})"sv));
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

	EXPECT_STREQ(tag.GetValue(TAG_COMMENT), "TIDAL");
	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T"})"sv).GetValue(TAG_COMMENT), "TIDAL");
	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T","mediaMetadata":{"tags":["LOSSLESS"]}})"sv).GetValue(TAG_COMMENT), "TIDAL");
	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T","mediaMetadata":{"tags":[null,"HIRES_LOSSLESS"]}})"sv).GetValue(TAG_COMMENT), "TIDAL HI-RES");
	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T","mediaMetadata":{"tags":7}})"sv).GetValue(TAG_COMMENT), "TIDAL");

	/* no ids */
	EXPECT_EQ(tag.GetValue(TAG_TIDAL_ALBUMID), nullptr);
	EXPECT_EQ(tag.GetValue(TAG_TIDAL_ARTISTID), nullptr);

	{
		const auto t = ParseTidalTrack(R"({"title":"T","artist":{"id":7,"name":"A"},
"artists":[{"id":7,"name":"A"},{"id":8,"name":"B"},{"name":"C"}],
"album":{"id":17925106,"title":"L"}})"sv);
		EXPECT_STREQ(t.GetValue(TAG_TIDAL_ALBUMID), "17925106");

		std::vector<std::string> artist_ids;
		for (const auto &i : t)
			if (i.type == TAG_TIDAL_ARTISTID)
				artist_ids.emplace_back(i.value);
		EXPECT_EQ(artist_ids, (std::vector<std::string>{"7", "8"}));
	}

	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T","artist":{"id":7,"name":"A"}})"sv).GetValue(TAG_TIDAL_ARTISTID), "7");
	EXPECT_EQ(ParseTidalTrack(R"({"title":"T","album":{"id":"x"},"artist":{"id":-1}})"sv).GetValue(TAG_TIDAL_ALBUMID), nullptr);

	EXPECT_STREQ(ParseTidalTrack(R"({"title":"T","version":"Live"})"sv).GetValue(TAG_TITLE), "T (Live)");
	EXPECT_STREQ(ParseTidalTrack(R"J({"title":"T (Live)","version":"Live"})J"sv).GetValue(TAG_TITLE), "T (Live)");
}

static constexpr auto dash_begin = R"(<?xml version="1.0"?>
<MPD xmlns="urn:mpeg:dash:schema:mpd:2011"><Period><AdaptationSet>)"sv;

static constexpr auto dash_end = R"(<Representation id="FLAC,44100" codecs="flac">
<SegmentTemplate timescale="44100" startNumber="5"
 initialization="https://example.com/$RepresentationID$/init?a=1&amp;b=2"
 media="https://example.com/$RepresentationID$/$Number$.mp4">
<SegmentTimeline><S d="1000" r="2"/><S d="10"/></SegmentTimeline>
</SegmentTemplate></Representation></AdaptationSet></Period></MPD>)"sv;

static std::string
MakeDash(std::string_view extra={})
{
	return std::string{dash_begin} + std::string{extra} + std::string{dash_end};
}

TEST(Tidal, Dash)
{
	const auto m = ParseTidalDashManifest(MakeDash());
	EXPECT_EQ(m.initialization_url, "https://example.com/FLAC,44100/init?a=1&b=2");
	EXPECT_EQ(m.timescale, 44100U);
	ASSERT_EQ(m.segments.size(), 4U);
	EXPECT_EQ(m.segments[0].url, "https://example.com/FLAC,44100/5.mp4");
	EXPECT_EQ(m.segments[0].duration, 1000U);
	EXPECT_EQ(m.segments[3].url, "https://example.com/FLAC,44100/8.mp4");
	EXPECT_EQ(m.segments[3].duration, 10U);
}

TEST(Tidal, DashUnsupported)
{
	EXPECT_ANY_THROW(ParseTidalDashManifest(MakeDash("<ContentProtection/>"sv)));
	EXPECT_ANY_THROW(ParseTidalDashManifest("<MPD/>"sv));
	EXPECT_ANY_THROW(ParseTidalDashManifest("<MPD>"sv));
	EXPECT_ANY_THROW(ParseTidalDashManifest(""sv));

	auto replace = [](std::string_view from, std::string_view to) {
		auto s = MakeDash();
		s.replace(s.find(from), from.size(), to);
		return s;
	};

	EXPECT_ANY_THROW(ParseTidalDashManifest(replace("r=\"2\""sv, "r=\"-1\""sv)));
	EXPECT_ANY_THROW(ParseTidalDashManifest(replace("r=\"2\""sv, "r=\"4294967295\""sv)));
	EXPECT_ANY_THROW(ParseTidalDashManifest(replace("d=\"10\""sv, "d=\"x\""sv)));
	EXPECT_ANY_THROW(ParseTidalDashManifest(replace("$Number$"sv, "$Time$"sv)));
}

TEST(Tidal, SegmentIndex)
{
	const auto m = ParseTidalDashManifest(MakeDash());

	/* ftyp, moov/trak/tkhd (version 0, track id 7) */
	const auto init = "\0\0\0\x08" "ftyp"
		"\0\0\0\x28" "moov" "\0\0\0\x20" "trak" "\0\0\0\x18" "tkhd"
		"\0\0\0\x07" "\0\0\0\0" "\0\0\0\0" "\0\0\0\x07"sv;

	const auto sidx = MakeTidalSegmentIndex(init, m, 0x1000000);
	ASSERT_EQ(sidx.size(), 32U + 4U * 12U);
	EXPECT_EQ(sidx.substr(0, 16), "\0\0\0\x50" "sidx" "\0\0\0\0" "\0\0\0\x07"sv);
	EXPECT_EQ(sidx.substr(16, 4), "\0\0\xac\x44"sv);
	EXPECT_EQ(sidx.substr(28, 16), "\0\0\0\x04" "\x01\0\0\0" "\0\0\x03\xe8" "\x90\0\0\0"sv);

	EXPECT_ANY_THROW(MakeTidalSegmentIndex(""sv, m, 0x1000000));
	EXPECT_ANY_THROW(MakeTidalSegmentIndex("\0\0\0\xff" "moov"sv, m, 0x1000000));

	EXPECT_EQ(MakeMp4FreeHeader(0x10203), "\0\x01\x02\x03" "free"sv);
}
