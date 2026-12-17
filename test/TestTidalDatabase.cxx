// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "MakeTag.hxx"
#include "db/plugins/tidal/Catalog.hxx"
#include "db/plugins/tidal/Names.hxx"
#include "db/plugins/tidal/Query.hxx"
#include "lib/icu/Init.hxx"
#include "song/Filter.hxx"
#include "song/LightSong.hxx"
#include "song/StringFilter.hxx"

#include <gtest/gtest.h>

#include <array>

using std::string_view_literals::operator""sv;

static SongFilter
ParseFilter(std::initializer_list<const char *> args, bool fold_case=false)
{
	SongFilter filter;
	filter.Parse(std::span{args.begin(), args.size()}, fold_case);
	filter.Optimize();
	return filter;
}

class TidalDatabase : public ::testing::Test {
protected:
	void SetUp() override {
		IcuInit();
	}

	void TearDown() override {
		IcuFinish();
	}
};

TEST_F(TidalDatabase, PathSegment)
{
	EXPECT_EQ(MakeTidalPathSegment("Abbey Road"sv), "Abbey Road");
	EXPECT_EQ(MakeTidalPathSegment("AC/DC"sv), "AC\xe2\x88\x95" "DC");
	EXPECT_EQ(MakeTidalPathSegment(" a\nb\t"sv), "a b");
	EXPECT_EQ(MakeTidalPathSegment("Beyonc\xc3\xa9"sv), "Beyonc\xc3\xa9");
	EXPECT_EQ(MakeTidalPathSegment(""sv), "_");
	EXPECT_EQ(MakeTidalPathSegment(" \n "sv), "_");
	EXPECT_EQ(MakeTidalPathSegment("."sv), "_.");
	EXPECT_EQ(MakeTidalPathSegment(".."sv), "_..");
}

TEST_F(TidalDatabase, Names)
{
	const std::array albums{
		TidalAlbum{"1", "X", {"9", "A/B"}, "1976-12-08", false},
		TidalAlbum{"2", "X", {"9", "A/B"}, "1976-12-08", false},
		TidalAlbum{"3", "X", {"9", "A/B"}, "1976-12-08", true},
		TidalAlbum{"4", "Y", {"9", "A/B"}, "", false},
	};

	EXPECT_EQ(MakeTidalNames(albums, true),
		  (std::vector<std::string>{
			  "A\xe2\x88\x95" "B - X (1976) [1]",
			  "A\xe2\x88\x95" "B - X (1976) [2]",
			  "A\xe2\x88\x95" "B - X (1976) [Hi-Res]",
			  "A\xe2\x88\x95" "B - Y",
		  }));

	EXPECT_EQ(MakeTidalNames(albums, false),
		  (std::vector<std::string>{
			  "1976 - X [1]", "1976 - X [2]",
			  "1976 - X [Hi-Res]", "Y",
		  }));
}

TEST_F(TidalDatabase, TrackUri)
{
	EXPECT_EQ(ParseTidalTrackUri("tidal://track/123"sv), "123"sv);
	EXPECT_EQ(ParseTidalTrackUri("tidal://track/"sv), ""sv);
	EXPECT_EQ(ParseTidalTrackUri("tidal://track/12/../3"sv), ""sv);
	EXPECT_EQ(ParseTidalTrackUri("tidal://track/12?a=b"sv), ""sv);
	EXPECT_EQ(ParseTidalTrackUri("tidal://album/123"sv), ""sv);
	EXPECT_EQ(ParseTidalTrackUri("Albums/foo"sv), ""sv);
}

TEST_F(TidalDatabase, Query)
{
	{
		const auto f = ParseFilter({"artist", "Eagles", "album", "Hotel California"});
		const TidalQuery q{f};
		ASSERT_NE(q.artist, nullptr);
		EXPECT_EQ(q.artist->GetValue(), "Eagles");
		ASSERT_NE(q.album, nullptr);
		EXPECT_EQ(q.album->GetValue(), "Hotel California");
		EXPECT_FALSE(q.has_title);
		EXPECT_EQ(q.text, "Eagles Hotel California");
	}

	{
		/* a substring is not an exact artist name */
		const auto f = ParseFilter({"artist", "eagl"}, true);
		const TidalQuery q{f};
		EXPECT_EQ(q.artist, nullptr);
		EXPECT_EQ(q.text, "eagl");
	}

	{
		const auto f = ParseFilter({"((artist == \"A\") AND (albumartist == \"A\") AND (title != \"B\") AND (genre == \"C\"))"});
		const TidalQuery q{f};
		EXPECT_NE(q.artist, nullptr);
		EXPECT_FALSE(q.has_title);
		EXPECT_EQ(q.text, "A");
	}

	{
		const auto f = ParseFilter({"file", "tidal://track/123"});
		EXPECT_EQ(TidalQuery{f}.track_id, "123"sv);
	}

	{
		const auto f = ParseFilter({"genre", "Rock"});
		EXPECT_TRUE(TidalQuery{f}.text.empty());
	}
}

TEST_F(TidalDatabase, Match)
{
	const auto tag = MakeTag(TAG_ARTIST, "Eagles",
				 TAG_TITLE, "Hotel California");
	const LightSong song{"tidal://track/1", tag};

	EXPECT_TRUE(MatchTidalSong(nullptr, song));

	const auto match = [&song](std::initializer_list<const char *> args, bool fold_case){
		const auto f = ParseFilter(args, fold_case);
		return MatchTidalSong(&f, song);
	};

	EXPECT_TRUE(match({"any", "eagles hotel"}, true));
	EXPECT_TRUE(match({"any", "  hotel "}, true));
	EXPECT_FALSE(match({"any", "eagles motel"}, true));

	EXPECT_TRUE(match({"artist", "Eagles"}, false));
	EXPECT_FALSE(match({"artist", "eagles"}, false));
	EXPECT_TRUE(match({"artist", "eagle"}, true));
	EXPECT_FALSE(match({"artist", "Eagles", "title", "Desperado"}, false));

	EXPECT_TRUE(match({"base", "Albums/Foo", "artist", "Eagles"}, false));
	EXPECT_FALSE(match({"base", "Albums/Foo", "artist", "Other"}, false));
}
