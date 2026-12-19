// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "Fetch.hxx"
#include "event/Call.hxx"
#include "event/Loop.hxx"
#include "input/plugins/QobuzClient.hxx"
#include "input/plugins/QobuzErrorParser.hxx"
#include "lib/curl/AsyncRequest.hxx"
#include "lib/curl/Global.hxx"
#include "lib/curl/Slist.hxx"
#include "lib/curl/StringHandler.hxx"
#include "lib/fmt/RuntimeError.hxx"
#include "thread/Cond.hxx"
#include "util/ByteSizes.hxx"

#include <fmt/format.h>

#include <cassert>
#include <stdexcept>

using std::string_view_literals::operator""sv;

/**
 * The maximum number of concurrent requests.
 */
static constexpr std::size_t MAX_CONCURRENT = 8;

/**
 * A list of 500 tracks is larger than #qobuz_string_options allows,
 * and so are the largest covers.
 */
static constexpr Curl::StringOptions fetch_string_options{
	.max_size = 8_MiB,
};

static std::exception_ptr
MakeTimeoutError() noexcept
{
	return std::make_exception_ptr(std::runtime_error{"Timeout while waiting for Qobuz"});
}

bool
IsQobuzImageUrl(std::string_view url) noexcept
{
	return url.starts_with("https://static.qobuz.com/images/"sv) &&
		url.find_first_of("?#\\ "sv) == url.npos;
}

static std::string
MakeUrl(const QobuzClient &client, std::string_view path)
{
	return IsQobuzImageUrl(path)
		? std::string{path}
		: fmt::format("{}{}"sv, client.GetBaseUrl(), path);
}

/**
 * One request.  It must be started and destroyed in the I/O thread.
 */
class QobuzFetchItem final : Curl::StringResponseHandler {
	QobuzFetchHandler &handler;
	QobuzFetchResult &result;

	const bool is_image;

	CurlSlist request_headers;
	Curl::AsyncRequest request;

public:
	/**
	 * This may be called in any thread.
	 */
	QobuzFetchItem(QobuzFetchHandler &_handler, QobuzClient &client,
		       const QobuzSession &session,
		       std::string_view path, QobuzFetchResult &_result)
		:StringResponseHandler(fetch_string_options),
		 handler(_handler), result(_result),
		 is_image(IsQobuzImageUrl(path)),
		 request(client.GetCurl(), MakeUrl(client, path).c_str(),
			 *this)
	{
		if (is_image)
			/* images are public; do not send the
			   credentials */
			return;

		request_headers.Append(fmt::format("X-App-Id: {}"sv,
						   client.GetAppId()).c_str());
		request_headers.Append(fmt::format("X-User-Auth-Token: {}"sv,
						   session.user_auth_token).c_str());
		request.GetEasy().SetRequestHeaders(request_headers.Get());
	}

	void Start() noexcept {
		try {
			request.Start();
		} catch (...) {
			OnError(std::current_exception());
		}
	}

private:
	/* virtual methods from CurlResponseHandler */
	void OnEnd() override {
		const auto &r = GetResponse();

		if (r.status == 401 && !is_image)
			throw std::runtime_error{"Qobuz has rejected the session; please log in again"};

		if (r.status != 200) {
			if (is_image)
				throw FmtRuntimeError("Status {} from Qobuz",
						      r.status);

			ThrowQobuzError(r);
		}

		result.body = r.body;
		result.finished = true;
		handler.OnQobuzFetchItem();
	}

	void OnError(std::exception_ptr e) noexcept override {
		result.error = std::move(e);
		handler.OnQobuzFetchItem();
	}
};

using ItemList = std::vector<std::unique_ptr<QobuzFetchItem>>;

static EventLoop &
GetIoEventLoop(QobuzClient &client) noexcept
{
	return client.GetCurl().GetEventLoop();
}

/**
 * Start requests which were not started yet; this is thread-safe.
 */
static void
StartItems(QobuzClient &client,
	   std::span<const std::unique_ptr<QobuzFetchItem>> items)
{
	if (items.empty())
		return;

	BlockingCall(GetIoEventLoop(client), [items]{
		for (const auto &i : items)
			i->Start();
	});
}

/**
 * Cancel all requests; this is thread-safe.  After this function
 * returns, the handler will not be called anymore.  The caller must
 * not hold a mutex which is locked by the handler.
 */
static void
CancelItems(QobuzClient &client, ItemList &items) noexcept
{
	if (items.empty())
		return;

	try {
		BlockingCall(GetIoEventLoop(client), [&items]{
			items.clear();
		});
	} catch (...) {
		/* cannot happen, because the function does not
		   throw */
	}
}

/**
 * Returns the session of a user who is logged in.  Throws if there is
 * none.
 */
static QobuzSession
GetSession(const QobuzClient &client)
{
	auto session = client.PeekSession();
	if (!session.IsDefined())
		throw std::runtime_error{"Not logged in to Qobuz; please configure \"session_file\" in the \"qobuz\" input plugin"};

	return session;
}

namespace {

struct BlockingFetchHandler final : QobuzFetchHandler {
	Mutex mutex;
	Cond cond;

	std::size_t n_finished = 0;

	void OnQobuzFetchItem() noexcept override {
		const std::lock_guard protect{mutex};
		++n_finished;
		cond.notify_one();
	}
};

} // anonymous namespace

std::vector<QobuzFetchResult>
QobuzFetch(QobuzClient &client, std::span<const std::string> paths,
	   std::chrono::steady_clock::duration timeout)
{
	assert(!GetIoEventLoop(client).IsInside());

	const auto session = GetSession(client);
	const auto deadline = std::chrono::steady_clock::now() + timeout;

	/* never resized, because the items have references to its
	   elements */
	std::vector<QobuzFetchResult> results(paths.size());

	BlockingFetchHandler handler;

	ItemList items;
	items.reserve(paths.size());

	struct Cancel {
		QobuzClient &client;
		ItemList &items;

		~Cancel() noexcept {
			CancelItems(client, items);
		}
	} cancel{client, items};

	std::unique_lock lock{handler.mutex};

	while (handler.n_finished < paths.size()) {
		if (items.size() < paths.size() &&
		    items.size() - handler.n_finished < MAX_CONCURRENT) {
			const std::size_t first = items.size();
			std::size_t n = MAX_CONCURRENT - (first - handler.n_finished);
			n = std::min(n, paths.size() - first);

			/* the I/O thread may call the handler
			   meanwhile */
			lock.unlock();

			for (std::size_t i = first; i < first + n; ++i)
				items.push_back(std::make_unique<QobuzFetchItem>(handler, client, session,
										 paths[i], results[i]));

			StartItems(client, std::span{items}.subspan(first));

			lock.lock();
			continue;
		}

		const auto now = std::chrono::steady_clock::now();
		if (now >= deadline) {
			/* the lock must be released before canceling
			   the requests */
			lock.unlock();
			std::rethrow_exception(MakeTimeoutError());
		}

		handler.cond.wait_for(lock, deadline - now);
	}

	lock.unlock();
	return results;
}

QobuzAsyncFetch::QobuzAsyncFetch(EventLoop &event_loop, QobuzClient &_client,
				 std::vector<std::string> &&_paths,
				 Callback _callback) noexcept
	:client(_client), paths(std::move(_paths)), callback(_callback),
	 item_event(event_loop, BIND_THIS_METHOD(OnItemEvent)),
	 timeout_event(event_loop, BIND_THIS_METHOD(OnTimeout)),
	 results(paths.size())
{
	assert(!paths.empty());

	items.reserve(paths.size());
}

QobuzAsyncFetch::~QobuzAsyncFetch() noexcept
{
	CancelItems(client, items);
}

void
QobuzAsyncFetch::Start(Event::Duration timeout) noexcept
{
	assert(items.empty());
	assert(!GetIoEventLoop(client).IsInside());

	timeout_event.Schedule(timeout);
	StartItems(0);
}

void
QobuzAsyncFetch::StartItems(std::size_t _n_finished) noexcept
{
	QobuzFetchHandler &handler = *this;
	const std::size_t first = items.size();

	try {
		const auto session = GetSession(client);

		while (items.size() < paths.size() &&
		       items.size() - _n_finished < MAX_CONCURRENT) {
			const std::size_t i = items.size();
			items.push_back(std::make_unique<QobuzFetchItem>(handler, client, session,
									 paths[i], results[i]));
		}

		::StartItems(client, std::span{items}.subspan(first));
	} catch (...) {
		/* give up: cancel everything, so the results will not
		   be modified anymore, and let OnItemEvent() invoke
		   the callback */
		const auto error = std::current_exception();

		CancelItems(client, items);

		for (auto &i : results)
			if (!i.finished && !i.error)
				i.error = error;

		{
			const std::lock_guard protect{mutex};
			n_finished = paths.size();
		}

		item_event.Schedule();
	}
}

void
QobuzAsyncFetch::OnQobuzFetchItem() noexcept
{
	{
		const std::lock_guard protect{mutex};
		++n_finished;
	}

	item_event.Schedule();
}

void
QobuzAsyncFetch::OnItemEvent() noexcept
{
	std::size_t n;

	{
		const std::lock_guard protect{mutex};
		n = n_finished;
	}

	if (n < paths.size()) {
		StartItems(n);
		return;
	}

	timeout_event.Cancel();
	CancelItems(client, items);

	/* this may destroy this object */
	callback();
}

void
QobuzAsyncFetch::OnTimeout() noexcept
{
	/* cancel all pending requests; after that, the results will
	   not be modified anymore */
	CancelItems(client, items);
	item_event.Cancel();

	for (auto &i : results)
		if (!i.finished && !i.error)
			i.error = MakeTimeoutError();

	/* this may destroy this object */
	callback();
}
