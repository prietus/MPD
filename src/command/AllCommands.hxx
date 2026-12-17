// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#ifndef MPD_ALL_COMMANDS_HXX
#define MPD_ALL_COMMANDS_HXX

#include "CommandResult.hxx"

class Client;

void
command_init() noexcept;

/**
 * @param num this command's index in the command list
 * @param in_command_list is this command inside a command list?
 */
CommandResult
command_process(Client &client, unsigned num, char *line,
		bool in_command_list) noexcept;

/**
 * Commit the client's #PendingEdit.
 *
 * @param num the index of the last command in the command list
 */
CommandResult
command_commit_edit(Client &client, unsigned num) noexcept;

#endif
