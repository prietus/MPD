// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "QobuzInputPlugin.hxx"
#include "QobuzClient.hxx"
#include "QobuzTrackRequest.hxx"
#include "QobuzTagScanner.hxx"
#include "CurlInputPlugin.hxx"
#include "PluginUnavailable.hxx"
#include "input/ProxyInputStream.hxx"
#include "input/FailingInputStream.hxx"
#include "input/InputPlugin.hxx"
#include "config/Block.hxx"
#include "fs/AllocatedPath.hxx"
#include "io/FileReader.hxx"
#include "lib/crypto/MD5.hxx"
#include "lib/fmt/PathFormatter.hxx"
#include "lib/fmt/RuntimeError.hxx"
#include "thread/Mutex.hxx"
#include "util/SpanCast.hxx"
#include "util/StringCompare.hxx"

#include <nlohmann/json.hpp>

#include <array>
#include <memory>
#include <stdexcept>
#include <string>

using std::string_view_literals::operator""sv;

static QobuzClient *qobuz_client;

QobuzClient *
GetQobuzClient() noexcept
{
	return qobuz_client;
}

class QobuzInputStream final
	: public ProxyInputStream, QobuzSessionHandler, QobuzTrackHandler {

	const std::string track_id;

	std::unique_ptr<QobuzTrackRequest> track_request;

	std::exception_ptr error;

public:
	QobuzInputStream(std::string_view _uri, std::string_view _track_id,
			 Mutex &_mutex) noexcept
		:ProxyInputStream(_uri, _mutex),
		 track_id(_track_id)
	{
		qobuz_client->AddLoginHandler(*this);
	}

	~QobuzInputStream() override {
		qobuz_client->RemoveLoginHandler(*this);
	}

	QobuzInputStream(const QobuzInputStream &) = delete;
	QobuzInputStream &operator=(const QobuzInputStream &) = delete;

	/* virtual methods from InputStream */

	void Check() override {
		if (error)
			std::rethrow_exception(error);

		/* this throws the error of a failed login or of a
		   track which Qobuz refused */
		ProxyInputStream::Check();
	}

private:
	void Failed(const std::exception_ptr& e) {
		SetInput(std::make_unique<FailingInputStream>(GetURI(), e,
							      mutex));
	}

	/* virtual methods from QobuzSessionHandler */
	void OnQobuzSession() noexcept override;

	/* virtual methods from QobuzTrackHandler */
	void OnQobuzTrackSuccess(std::string url) noexcept override;
	void OnQobuzTrackError(std::exception_ptr error) noexcept override;
};

void
QobuzInputStream::OnQobuzSession() noexcept
{
	const std::lock_guard protect{mutex};

	try {
		const auto session = qobuz_client->GetSession();

		QobuzTrackHandler &h = *this;
		track_request = std::make_unique<QobuzTrackRequest>(*qobuz_client,
								    session,
								    track_id.c_str(),
								    h);
		track_request->Start();
	} catch (...) {
		Failed(std::current_exception());
	}
}

void
QobuzInputStream::OnQobuzTrackSuccess(std::string url) noexcept
{
	const std::lock_guard protect{mutex};
	track_request.reset();

	try {
		/* don't let the Qobuz server make us open local files
		   or other protocols */
		// TODO use CURLOPT_PROTOCOLS instead
		if (!StringStartsWithIgnoreCase(url, "http://"sv) &&
		    !StringStartsWithIgnoreCase(url, "https://"sv))
			throw std::runtime_error{"Unsupported URL scheme in Qobuz response"};

		SetInput(OpenCurlInputStream(url.c_str(), {},
					     mutex));
	} catch (...) {
		Failed(std::current_exception());
	}
}

void
QobuzInputStream::OnQobuzTrackError(std::exception_ptr e) noexcept
{
	const std::lock_guard protect{mutex};
	track_request.reset();

	Failed(e);
}

/**
 * A session which was created outside of MPD, by somebody who logged
 * in on Qobuz's web site: Qobuz does not let applications log in
 * with a password any more.
 */
struct QobuzSessionFile {
	std::string app_id, app_secret, user_auth_token;
};

/**
 * The contents of the configured "session_file".  #QobuzClient
 * refers to these strings, therefore they live as long as the plugin
 * does.
 */
static QobuzSessionFile qobuz_session_file;

/**
 * Throws on error.
 */
static QobuzSessionFile
LoadQobuzSessionFile(Path path)
{
	std::string json;

	try {
		FileReader reader{path};

		while (true) {
			std::array<std::byte, 4096> buffer;
			const auto nbytes = reader.Read(buffer);
			if (nbytes == 0)
				break;

			json.append(ToStringView(std::span{buffer}.first(nbytes)));

			/* a session file is tiny; do not read some
			   other file into memory */
			if (json.size() > 65536)
				throw std::runtime_error("File is too large");
		}

		const auto j = nlohmann::json::parse(json);

		QobuzSessionFile s;
		j.at("user_auth_token"sv).get_to(s.user_auth_token);
		if (s.user_auth_token.empty())
			throw std::runtime_error("user_auth_token is empty");

		/* the application may as well be configured in
		   mpd.conf */
		if (const auto i = j.find("app_id"sv); i != j.end())
			i->get_to(s.app_id);
		if (const auto i = j.find("app_secret"sv); i != j.end())
			i->get_to(s.app_secret);

		return s;
	} catch (...) {
		std::throw_with_nested(FmtRuntimeError("Failed to load Qobuz session file {:?}",
						       path));
	}
}

static void
InitQobuzInput(EventLoop &event_loop, const ConfigBlock &block)
{
	GlobalInitMD5();

	const char *base_url = block.GetBlockValue("base_url",
						   "https://www.qobuz.com/api.json/0.2/");

	const auto session_path = block.GetPath("session_file");
	if (!session_path.IsNull())
		qobuz_session_file = LoadQobuzSessionFile(session_path);

	const char *app_id = block.GetBlockValue("app_id");
	if (app_id == nullptr && !qobuz_session_file.app_id.empty())
		app_id = qobuz_session_file.app_id.c_str();
	if (app_id == nullptr)
		throw PluginUnconfigured("No Qobuz app_id configured");

	const char *app_secret = block.GetBlockValue("app_secret");
	if (app_secret == nullptr && !qobuz_session_file.app_secret.empty())
		app_secret = qobuz_session_file.app_secret.c_str();
	if (app_secret == nullptr)
		throw PluginUnconfigured("No Qobuz app_secret configured");

	const char *device_manufacturer_id = block.GetBlockValue("device_manufacturer_id",
								 "df691fdc-fa36-11e7-9718-635337d7df8f");

	const char *username = block.GetBlockValue("username");
	const char *email = block.GetBlockValue("email");
	const char *password = block.GetBlockValue("password");

	if (session_path.IsNull()) {
		if (username == nullptr && email == nullptr)
			throw PluginUnconfigured("No Qobuz session_file or username configured");

		if (password == nullptr)
			throw PluginUnconfigured("No Qobuz password configured");
	}

	const char *format_id = block.GetBlockValue("format_id", "5");

	qobuz_client = new QobuzClient(event_loop, base_url,
				       app_id, app_secret,
				       device_manufacturer_id,
				       username, email, password,
				       format_id,
				       QobuzSession{qobuz_session_file.user_auth_token});
}

static void
FinishQobuzInput() noexcept
{
	delete qobuz_client;
	qobuz_client = nullptr;
}

[[gnu::pure]]
static std::string_view 
ExtractQobuzTrackId(std::string_view uri) noexcept
{
	// TODO: what's the standard "qobuz://" URI syntax?
	if (SkipPrefix(uri, "qobuz://track/"sv))
		return uri;

	return {};
}

static InputStreamPtr
OpenQobuzInput(std::string_view uri, Mutex &mutex)
{
	assert(qobuz_client != nullptr);

	const auto track_id = ExtractQobuzTrackId(uri);
	if (track_id.empty())
		return nullptr;

	// TODO: validate track_id

	return std::make_unique<QobuzInputStream>(uri, track_id, mutex);
}

static std::unique_ptr<RemoteTagScanner>
ScanQobuzTags(std::string_view uri, RemoteTagHandler &handler)
{
	assert(qobuz_client != nullptr);

	const auto track_id = ExtractQobuzTrackId(uri);
	if (track_id.empty())
		return nullptr;

	return std::make_unique<QobuzTagScanner>(*qobuz_client, track_id,
						 handler);
}

static constexpr const char *qobuz_prefixes[] = {
	"qobuz://",
	nullptr
};

const InputPlugin qobuz_input_plugin = {
	"qobuz",
	qobuz_prefixes,
	InitQobuzInput,
	FinishQobuzInput,
	OpenQobuzInput,
	nullptr,
	ScanQobuzTags,
};
