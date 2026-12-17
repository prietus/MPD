// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The Music Player Daemon Project

#pragma once

#include "db/Ptr.hxx"

struct DatabasePlugin;
class DatabaseListener;

extern const DatabasePlugin tidal_db_plugin;

/**
 * Create an instance which will be mounted inside another database.
 * If Tidal is not available, then operations on the whole database
 * (e.g. searches) log the error instead of failing, to allow the
 * other database to be used.
 */
DatabasePtr
CreateMountedTidalDatabase(DatabaseListener &listener);
