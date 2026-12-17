// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "CommandResult.hxx"
#include "client/BackgroundCommand.hxx"
#include "event/PendingOperation.hxx"

#include <memory>
#include <string>
#include <vector>

class Client;
class Request;
class Response;

using CommandHandler = CommandResult (*)(Client &client, Request request,
					 Response &response);

/**
 * May the command be repeated if it throws #OperationPending?  This
 * is only allowed for commands which access the database before they
 * send a response or modify anything.
 *
 * @param in_command_list is this command inside a command list?  Then
 * commands which modify the queue are not allowed, because the
 * following commands may refer to queue positions, which must not be
 * changed by other clients meanwhile.
 */
[[gnu::pure]]
bool
IsSuspendableCommand(const char *name, bool in_command_list) noexcept;

/**
 * A command which waits for a #PendingOperation (while other clients
 * are being handled) and will then be repeated.
 */
class SuspendedCommand final : public BackgroundCommand {
	Client &client;

	/**
	 * The name of the command (a string literal).
	 */
	const char *const name;

	const CommandHandler handler;

	const std::vector<std::string> args;

	/**
	 * This command's index in the command list.
	 */
	const unsigned list_index;

	/**
	 * How often was this command suspended already?
	 */
	const unsigned n_suspended;

	const std::shared_ptr<PendingOperation> operation;

	SuspendedCommand(Client &_client,
			 const char *_name, CommandHandler _handler,
			 Request _args, unsigned _list_index,
			 unsigned _n_suspended,
			 std::shared_ptr<PendingOperation> &&_operation) noexcept;

public:
	/**
	 * Invoke a command handler.  If it throws #OperationPending,
	 * install a #SuspendedCommand and return
	 * CommandResult::BACKGROUND.
	 *
	 * Other exceptions are passed to the caller.
	 */
	static CommandResult Invoke(Client &client, const char *name,
				    CommandHandler handler,
				    Request args, Response &response,
				    unsigned list_index,
				    unsigned n_suspended=0);

	/* virtual methods from class BackgroundCommand */
	void Cancel() noexcept override {
		/* the PendingOperation destructor does everything */
	}

private:
	void OnOperationFinished() noexcept;
};
