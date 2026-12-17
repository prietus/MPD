// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalManifest.hxx"
#include "lib/crypto/Base64.hxx"
#include "lib/fmt/RuntimeError.hxx"
#include "util/AllocatedArray.hxx"
#include "util/SpanCast.hxx"
#include "util/StringCompare.hxx"

#include <nlohmann/json.hpp>

using std::string_view_literals::operator""sv;

std::string
ParseTidalPlaybackInfo(std::string_view json)
{
	const auto info = nlohmann::json::parse(json);

	const auto type = info.at("manifestMimeType"sv).get<std::string_view>();
	if (type != "application/vnd.tidal.bts"sv)
		throw FmtRuntimeError("Unsupported Tidal manifest type: {:?}", type);

	const auto decoded = DecodeBase64(info.at("manifest"sv).get<std::string_view>());
	const auto manifest =
		nlohmann::json::parse(ToStringView(std::span<const std::byte>{decoded}));

	const auto encryption = manifest.at("encryptionType"sv).get<std::string_view>();
	if (encryption != "NONE"sv)
		throw FmtRuntimeError("Encrypted Tidal streams are not supported ({:?})",
				      encryption);

	auto url = manifest.at("urls"sv).at(0).get<std::string>();

	/* don't let the server make us open local files or other
	   protocols */
	if (!StringStartsWithIgnoreCase(url, "http://"sv) &&
	    !StringStartsWithIgnoreCase(url, "https://"sv))
		throw std::runtime_error{"Unsupported URL scheme in Tidal response"};

	return url;
}
