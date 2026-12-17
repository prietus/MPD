// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalDash.hxx"
#include "lib/expat/ExpatParser.hxx"
#include "lib/fmt/RuntimeError.hxx"

#include <fmt/format.h>

#include <charconv>
#include <optional>
#include <stdexcept>

using std::string_view_literals::operator""sv;

/**
 * Refuse manifests with more segments than this.
 */
static constexpr std::size_t MAX_SEGMENTS = 16384;

[[gnu::pure]]
static std::optional<uint_least32_t>
ParseNumber(const char *s) noexcept
{
	if (s == nullptr)
		return std::nullopt;

	const std::string_view sv{s};
	uint_least32_t value;
	const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
	if (ec != std::errc{} || ptr != sv.data() + sv.size())
		return std::nullopt;

	return value;
}

namespace {

/**
 * Collects the interesting parts of the manifest.  The callbacks must
 * not throw, because they are called by a C library.
 */
class ManifestParser final : public CommonExpatParser {
public:
	std::string representation_id, initialization, media;
	std::vector<uint_least32_t> durations;
	uint_least32_t timescale = 1, start_number = 1;

	unsigned n_periods = 0, n_representations = 0, n_templates = 0;

	bool encrypted = false, malformed = false;

private:
	/* virtual methods from CommonExpatParser */
	void StartElement(const XML_Char *name, const XML_Char **atts) noexcept override;
	void EndElement(const XML_Char *) noexcept override {}
	void CharacterData(std::string_view) noexcept override {}

	void OnSegmentTemplate(const XML_Char **atts) noexcept;
	void OnS(const XML_Char **atts) noexcept;
};

void
ManifestParser::OnSegmentTemplate(const XML_Char **atts) noexcept
{
	if (++n_templates > 1)
		/* this belongs to an alternative representation */
		return;

	if (const char *s = GetAttribute(atts, "initialization"))
		initialization = s;

	if (const char *s = GetAttribute(atts, "media"))
		media = s;

	if (const char *s = GetAttribute(atts, "timescale")) {
		if (const auto value = ParseNumber(s); value && *value > 0)
			timescale = *value;
		else
			malformed = true;
	}

	if (const char *s = GetAttribute(atts, "startNumber")) {
		if (const auto value = ParseNumber(s))
			start_number = *value;
		else
			malformed = true;
	}
}

void
ManifestParser::OnS(const XML_Char **atts) noexcept
{
	if (n_templates != 1)
		return;

	const auto duration = ParseNumber(GetAttribute(atts, "d"));

	uint_least32_t repeat = 0;
	if (const char *r = GetAttribute(atts, "r")) {
		/* negative values ("until the end") are not
		   supported */
		if (const auto value = ParseNumber(r))
			repeat = *value;
		else
			malformed = true;
	}

	if (!duration || repeat >= MAX_SEGMENTS ||
	    durations.size() + repeat + 1 > MAX_SEGMENTS) {
		malformed = true;
		return;
	}

	durations.insert(durations.end(), std::size_t{repeat} + 1, *duration);
}

void
ManifestParser::StartElement(const XML_Char *_name, const XML_Char **atts) noexcept
{
	std::string_view name{_name};
	if (const auto colon = name.rfind(':'); colon != name.npos)
		name.remove_prefix(colon + 1);

	if (name == "ContentProtection"sv)
		encrypted = true;
	else if (name == "Period"sv)
		++n_periods;
	else if (name == "Representation"sv) {
		if (n_representations++ == 0)
			if (const char *id = GetAttribute(atts, "id"))
				representation_id = id;
	} else if (name == "SegmentTemplate"sv)
		OnSegmentTemplate(atts);
	else if (name == "S"sv)
		OnS(atts);
}

} // anonymous namespace

static void
Replace(std::string &s, std::string_view from, std::string_view to) noexcept
{
	for (std::size_t i = 0; (i = s.find(from, i)) != s.npos; i += to.size())
		s.replace(i, from.size(), to);
}

TidalDashManifest
ParseTidalDashManifest(std::string_view xml)
{
	ManifestParser parser;
	parser.Parse(xml);
	parser.CompleteParse();

	if (parser.encrypted)
		throw std::runtime_error{"Encrypted Tidal streams are not supported"};

	if (parser.malformed || parser.n_periods != 1 ||
	    parser.n_representations == 0 ||
	    parser.initialization.empty() || parser.media.empty() ||
	    parser.durations.empty())
		throw std::runtime_error{"Unsupported DASH manifest from Tidal"};

	const auto number = "$Number$"sv;
	if (parser.media.find(number) == parser.media.npos)
		throw std::runtime_error{"Unsupported DASH segment template from Tidal"};

	for (auto *i : {&parser.initialization, &parser.media})
		Replace(*i, "$RepresentationID$"sv, parser.representation_id);

	TidalDashManifest manifest;
	manifest.initialization_url = std::move(parser.initialization);
	manifest.timescale = parser.timescale;
	manifest.segments.reserve(parser.durations.size());

	uint_least64_t n = parser.start_number;
	for (const auto duration : parser.durations) {
		auto url = parser.media;
		Replace(url, number, fmt::format_int{n++}.c_str());
		manifest.segments.push_back({std::move(url), duration});
	}

	return manifest;
}
