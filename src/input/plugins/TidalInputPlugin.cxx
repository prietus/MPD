// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "TidalInputPlugin.hxx"
#include "TidalClient.hxx"
#include "TidalManifest.hxx"
#include "TidalRequest.hxx"
#include "TidalSegmentInputStream.hxx"
#include "TidalTagScanner.hxx"
#include "CurlInputPlugin.hxx"
#include "PluginUnavailable.hxx"
#include "config/Block.hxx"
#include "event/Call.hxx"
#include "input/FailingInputStream.hxx"
#include "input/InputPlugin.hxx"
#include "input/ProxyInputStream.hxx"
#include "thread/Mutex.hxx"
#include "util/CharUtil.hxx"
#include "util/StringCompare.hxx"

#include <fmt/format.h>

#include <algorithm>
#include <cassert>
#include <memory>

using std::string_view_literals::operator""sv;

static TidalClient *tidal_client;

TidalClient *
GetTidalClient() noexcept
{
	return tidal_client;
}

static std::string
MakePlaybackInfoPath(std::string_view track_id)
{
	return fmt::format("/tracks/{}/playbackinfopostpaywall"
			   "?audioquality={}&playbackmode=STREAM&assetpresentation=FULL"sv,
			   track_id, tidal_client->GetAudioQuality());
}

class TidalInputStream final
	: public ProxyInputStream, TidalApiHandler {

	/**
	 * Only modified in the event loop thread.
	 */
	std::unique_ptr<TidalRequest> request;

public:
	TidalInputStream(std::string_view _uri, std::string_view track_id,
			 Mutex &_mutex)
		:ProxyInputStream(_uri, _mutex)
	{
		TidalApiHandler &h = *this;
		request = std::make_unique<TidalRequest>(*tidal_client,
							 MakePlaybackInfoPath(track_id),
							 h);
		request->Start();
	}

	~TidalInputStream() noexcept override {
		BlockingCall(tidal_client->GetEventLoop(), [this]{
			request.reset();
		});
	}

	TidalInputStream(const TidalInputStream &) = delete;
	TidalInputStream &operator=(const TidalInputStream &) = delete;

private:
	/* virtual methods from TidalApiHandler */
	void OnTidalApiSuccess(std::string_view json) override;
	void OnTidalApiError(std::exception_ptr error) noexcept override;
};

void
TidalInputStream::OnTidalApiSuccess(std::string_view json)
{
	auto stream = ParseTidalPlaybackInfo(json);

	{
		const std::lock_guard protect{mutex};
		if (const auto *url = std::get_if<std::string>(&stream))
			SetInput(OpenCurlInputStream(*url, {}, mutex));
		else
			SetInput(std::make_unique<TidalSegmentInputStream>(GetUriView(), mutex,
									   tidal_client->GetCurl(),
									   std::get<TidalDashManifest>(std::move(stream))));
	}

	request.reset();
}

void
TidalInputStream::OnTidalApiError(std::exception_ptr e) noexcept
{
	{
		const std::lock_guard protect{mutex};
		SetInput(std::make_unique<FailingInputStream>(GetURI(),
							      std::move(e),
							      mutex));
	}

	request.reset();
}

/**
 * Is this a plain word which can be inserted into a query string?
 */
[[gnu::pure]]
static bool
IsValidAudioQuality(std::string_view s) noexcept
{
	return !s.empty() && std::all_of(s.begin(), s.end(), [](char ch){
		return IsUpperAlphaASCII(ch) || ch == '_';
	});
}

static void
InitTidalInput(EventLoop &event_loop, const ConfigBlock &block)
{
	auto session_path = block.GetPath("session_file");
	if (session_path.IsNull())
		throw PluginUnconfigured("No Tidal session_file configured");

	const std::string_view audio_quality =
		block.GetBlockValue("audioquality", "HIGH");
	if (!IsValidAudioQuality(audio_quality))
		throw std::runtime_error{"Invalid Tidal audioquality"};

	const char *base_url = block.GetBlockValue("base_url",
						   "https://api.tidal.com/v1");
	const char *auth_url = block.GetBlockValue("auth_url",
						   "https://auth.tidal.com/v1/oauth2/token");

	const char *image_url = block.GetBlockValue("image_url",
						    "https://resources.tidal.com/images");

	auto session = LoadTidalSession(session_path);

	tidal_client = new TidalClient(event_loop, base_url, auth_url, image_url,
				       audio_quality,
				       std::move(session_path),
				       std::move(session));
}

static void
FinishTidalInput() noexcept
{
	delete tidal_client;
	tidal_client = nullptr;
}

/**
 * @return the (numeric) track id or an empty string if the URI is not
 * supported
 */
[[gnu::pure]]
static std::string_view
ExtractTidalTrackId(std::string_view uri) noexcept
{
	if (!SkipPrefix(uri, "tidal://track/"sv) ||
	    !std::all_of(uri.begin(), uri.end(), IsDigitASCII))
		return {};

	return uri;
}

static InputStreamPtr
OpenTidalInput(std::string_view uri, Mutex &mutex)
{
	assert(tidal_client != nullptr);

	const auto track_id = ExtractTidalTrackId(uri);
	if (track_id.empty())
		return nullptr;

	return std::make_unique<TidalInputStream>(uri, track_id, mutex);
}

static std::unique_ptr<RemoteTagScanner>
ScanTidalTags(std::string_view uri, RemoteTagHandler &handler)
{
	assert(tidal_client != nullptr);

	const auto track_id = ExtractTidalTrackId(uri);
	if (track_id.empty())
		return nullptr;

	return std::make_unique<TidalTagScanner>(*tidal_client, track_id,
						 handler);
}

static constexpr const char *tidal_prefixes[] = {
	"tidal://",
	nullptr
};

const InputPlugin tidal_input_plugin = {
	"tidal",
	tidal_prefixes,
	InitTidalInput,
	FinishTidalInput,
	OpenTidalInput,
	nullptr,
	ScanTidalTags,
};
