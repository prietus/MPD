// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalError.hxx"
#include "lib/curl/StringResponse.hxx"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

using std::string_view_literals::operator""sv;

[[gnu::pure]]
static bool
IsJson(const Curl::StringResponse &response) noexcept
{
	const auto i = response.headers.find("content-type");
	return i != response.headers.end() &&
		i->second.find("json") != i->second.npos;
}

static unsigned
GetUnsigned(const nlohmann::json &j, std::string_view name) noexcept
{
	const auto i = j.find(name);
	return i != j.end() && i->is_number_unsigned()
		? i->get<unsigned>()
		: 0U;
}

static std::string_view
GetString(const nlohmann::json &j, std::string_view name) noexcept
{
	const auto i = j.find(name);
	return i != j.end() && i->is_string()
		? i->get<std::string_view>()
		: std::string_view{};
}

[[noreturn]]
static void
ThrowTidalError(const Curl::StringResponse &response)
{
	if (IsJson(response)) {
		const auto j = nlohmann::json::parse(response.body, nullptr, false);
		if (j.is_object()) {
			/* "userMessage" is used by the API server,
			   "error_description" by the OAuth server */
			auto msg = GetString(j, "userMessage"sv);
			if (msg.empty())
				msg = GetString(j, "error_description"sv);
			if (msg.empty())
				msg = GetString(j, "error"sv);

			if (!msg.empty())
				throw TidalError(response.status,
						 GetUnsigned(j, "subStatus"sv),
						 fmt::format("Error from Tidal: {}"sv, msg));
		}
	}

	throw TidalError(response.status, 0,
			 fmt::format("Status {} from Tidal"sv, response.status));
}

void
CheckTidalResponse(const Curl::StringResponse &response)
{
	if (response.status != 200)
		ThrowTidalError(response);

	if (!IsJson(response))
		throw std::runtime_error{"Not a JSON response from Tidal"};
}

void
CheckTidalImageResponse(const Curl::StringResponse &response)
{
	if (response.status != 200)
		ThrowTidalError(response);

	const auto i = response.headers.find("content-type");
	if (i == response.headers.end() || !i->second.starts_with("image/"sv))
		throw std::runtime_error{"Not an image from Tidal"};
}

void
CheckTidalWriteResponse(const Curl::StringResponse &response)
{
	if (response.status < 200 || response.status >= 300)
		ThrowTidalError(response);
}
