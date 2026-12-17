// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include <string>

/**
 * Modifications which are committed after the command has finished; in
 * a command list, modifications made by several consecutive commands
 * are committed at once.  If a command fails, all
 * modifications are discarded.
 */
class PendingEdit {
public:
	virtual ~PendingEdit() noexcept = default;

	/**
	 * Does the given command also belong to this object?  If not,
	 * then Commit() is called before that command is executed.
	 *
	 * @param line the raw command line
	 */
	[[gnu::pure]]
	virtual bool IsContinuedBy(const std::string &line) const noexcept = 0;

	/**
	 * The name of the last command which has modified this object
	 * (a string literal).  Used for error messages.
	 */
	[[gnu::pure]]
	virtual const char *GetCommandName() const noexcept = 0;

	/**
	 * Throws #OperationPending if there is something to do; after
	 * that operation, this method will not be called again.
	 */
	virtual void Commit() = 0;
};
