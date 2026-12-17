// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "util/BindMethod.hxx"

#include <memory>

/**
 * An asynchronous operation (e.g. a HTTP request) which must be
 * completed before a blocking function can proceed.
 *
 * All methods must be called in the main #EventLoop thread.
 *
 * @see OperationPending
 */
class PendingOperation {
public:
	using Callback = BoundMethod<void() noexcept>;

	/**
	 * The destructor cancels the operation.
	 */
	virtual ~PendingOperation() noexcept = default;

	/**
	 * Start the operation.  This may be called only once.
	 *
	 * @param callback will be invoked in the main #EventLoop
	 * thread after the operation has finished (successfully or
	 * not), but not from inside this method; it is allowed to
	 * destroy this object
	 */
	virtual void Start(Callback callback) noexcept = 0;

	/**
	 * Called after the operation has finished.  Throws if it has
	 * failed and repeating the function makes no sense.
	 *
	 * @return true if everything is done, i.e. the function which
	 * has thrown #OperationPending must not be called again; this
	 * is the case for operations which modify something
	 */
	virtual bool Finish() {
		return false;
	}
};

/**
 * This is thrown instead of waiting for I/O if the caller has allowed
 * it with #ScopeAllowPending.  The caller shall start the operation,
 * and after it has finished, call the function again.
 *
 * Functions throwing this must not have any side effects until then.
 *
 * This is deliberately not derived from std::exception, because it is
 * not an error.
 */
struct OperationPending {
	/**
	 * This is a std::shared_ptr only because exceptions must be
	 * copyable.
	 */
	std::shared_ptr<PendingOperation> operation;
};

/**
 * While an instance of this class exists, functions called by the
 * current thread are allowed (or not allowed) to throw
 * #OperationPending.  The default is "not allowed".
 */
class ScopeAllowPending {
	static inline thread_local bool allowed = false;

	const bool old = allowed;

public:
	explicit ScopeAllowPending(bool _allowed) noexcept {
		allowed = _allowed;
	}

	~ScopeAllowPending() noexcept {
		allowed = old;
	}

	ScopeAllowPending(const ScopeAllowPending &) = delete;
	ScopeAllowPending &operator=(const ScopeAllowPending &) = delete;

	static bool IsAllowed() noexcept {
		return allowed;
	}
};
