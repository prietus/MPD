// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#include "Client.hxx"
#include "Config.hxx"
#include "Partition.hxx"
#include "Instance.hxx"
#include "BackgroundCommand.hxx"
#include "PendingEdit.hxx"
#include "protocol/IdleFlags.hxx"
#include "config.h"

Client::~Client() noexcept
{
	if (FullyBufferedSocket::IsDefined())
		FullyBufferedSocket::Close();

	CancelBackgroundCommand();
}

void
Client::CancelBackgroundCommand() noexcept
{
	if (background_command) {
		background_command->Cancel();
		background_command.reset();
	}
}

void
Client::SetBackgroundCommand(std::unique_ptr<BackgroundCommand> _bc) noexcept
{
	assert(!background_command);
	assert(_bc);

	background_command = std::move(_bc);

	/* disable timeouts while in "idle" */
	timeout_event.Cancel();
}

std::unique_ptr<BackgroundCommand>
Client::TakeFinishedBackgroundCommand() noexcept
{
	assert(background_command);

	return std::move(background_command);
}

void
Client::SetPendingEdit(std::unique_ptr<PendingEdit> &&_edit) noexcept
{
	assert(!pending_edit);

	pending_edit = std::move(_edit);
}

std::unique_ptr<PendingEdit>
Client::TakePendingEdit() noexcept
{
	return std::move(pending_edit);
}

void
Client::OnBackgroundCommandFinished(CommandResult result) noexcept
{
	assert(!background_command);
	assert(result == CommandResult::OK || result == CommandResult::ERROR);

	if (IsExpired())
		/* sending the response has failed */
		return;

	if (result != CommandResult::OK) {
		suspended_list.reset();
		pending_edit.reset();
	} else if (suspended_list) {
		auto progress = std::move(*suspended_list);
		suspended_list.reset();

		if (progress.list_ok && !progress.committing)
			Write("list_OK\n");
		progress.committing = false;

		result = ProcessCommandList(std::move(progress));
	} else
		result = CommitPendingEdit(0);

	if (result == CommandResult::BACKGROUND)
		return;

	if (!HandleCommandResult(result))
		return;

	if (IsExpired())
		return;

	if (result == CommandResult::OK)
		WriteOK();

	timeout_event.Schedule(client_timeout);

	/* just in case OnSocketInput() has returned
	   InputResult::PAUSE meanwhile; this must be the last
	   access to this object, because processing the buffered
	   input may delete it (e.g. with the "close" command) */
	ResumeInput();
}

void
Client::SetPartition(Partition &new_partition) noexcept
{
	if (partition == &new_partition)
		return;

	partition->clients.erase(partition->clients.iterator_to(*this));
	partition = &new_partition;
	partition->clients.push_back(*this);

	/* set idle flags for those subsystems which are specific to
	   the current partition to force the client to reload its
	   state */
	idle_flags |= IDLE_PLAYLIST|IDLE_PLAYER|IDLE_MIXER|IDLE_OUTPUT|IDLE_OPTIONS;
	/* note: we're not using IdleAdd() here because we don't need
	   to notify the client; the method is only used while this
	   client's "partition" command is handled, which means the
	   client is currently active and doesn't need to be woken
	   up */
}

Instance &
Client::GetInstance() const noexcept
{
	return partition->instance;
}

playlist &
Client::GetPlaylist() const noexcept
{
	return partition->playlist;
}

PlayerControl &
Client::GetPlayerControl() const noexcept
{
	return partition->pc;
}

#ifdef ENABLE_DATABASE

const Database *
Client::GetDatabase() const noexcept
{
	return partition->instance.GetDatabase();
}

const Database &
Client::GetDatabaseOrThrow() const
{
	return partition->instance.GetDatabaseOrThrow();
}

Storage *
Client::GetStorage() const noexcept
{
	return partition->instance.storage;
}

#endif
