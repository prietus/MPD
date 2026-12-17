// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalSession.hxx"
#include "io/FileOutputStream.hxx"
#include "io/FileReader.hxx"
#include "fs/Path.hxx"
#include "util/SpanCast.hxx"

#include <nlohmann/json.hpp>

#include <array>
#include <stdexcept>

using std::string_view_literals::operator""sv;

void
TidalSession::ApplyRefreshResponse(std::string_view json,
				   std::chrono::system_clock::time_point now)
{
	const auto j = nlohmann::json::parse(json);

	auto new_access_token = j.at("access_token"sv).get<std::string>();
	if (new_access_token.empty())
		throw std::runtime_error{"No access_token in Tidal response"};

	const std::chrono::seconds expires_in{j.at("expires_in"sv).get<int_least32_t>()};

	/* Tidal may "rotate" the refresh token, which invalidates the
	   old one; if there is none in the response, then the old one
	   remains valid */
	if (const auto i = j.find("refresh_token"sv);
	    i != j.end() && i->is_string() &&
	    !i->get<std::string_view>().empty())
		refresh_token = i->get<std::string>();

	access_token = std::move(new_access_token);
	expires = now + expires_in;
}

TidalSession
ParseTidalSession(std::string_view json)
{
	const auto j = nlohmann::json::parse(json);

	TidalSession session;
	j.at("client_id"sv).get_to(session.client_id);
	j.at("client_secret"sv).get_to(session.client_secret);
	j.at("refresh_token"sv).get_to(session.refresh_token);

	if (const auto i = j.find("access_token"sv); i != j.end())
		i->get_to(session.access_token);

	if (const auto i = j.find("expires_at"sv); i != j.end())
		session.expires = std::chrono::system_clock::time_point{
			std::chrono::seconds{i->get<int_least64_t>()}
		};

	if (const auto i = j.find("country_code"sv); i != j.end())
		i->get_to(session.country_code);

	if (session.client_id.empty() || session.refresh_token.empty())
		throw std::runtime_error{"Incomplete Tidal session"};

	return session;
}

std::string
SerializeTidalSession(const TidalSession &session)
{
	const auto expires_at =
		std::chrono::duration_cast<std::chrono::seconds>(session.expires.time_since_epoch());

	const nlohmann::json j{
		{"client_id", session.client_id},
		{"client_secret", session.client_secret},
		{"access_token", session.access_token},
		{"refresh_token", session.refresh_token},
		{"country_code", session.country_code},
		{"expires_at", static_cast<int_least64_t>(expires_at.count())},
	};

	return j.dump(1, '\t') + '\n';
}

TidalSession
LoadTidalSession(Path path)
{
	FileReader reader{path};

	std::string json;
	std::array<std::byte, 4096> buffer;
	while (const auto nbytes = reader.Read(buffer)) {
		json.append(ToStringView(std::span{buffer}.first(nbytes)));
		if (json.size() > 65536)
			throw std::runtime_error{"Tidal session file is too large"};
	}

	return ParseTidalSession(json);
}

void
SaveTidalSession(Path path, const TidalSession &session)
{
	const auto json = SerializeTidalSession(session);

	FileOutputStream file{path, FileOutputStream::Access::PRIVATE};
	file.Write(AsBytes(json));
	file.Sync();
	file.Commit();
}
