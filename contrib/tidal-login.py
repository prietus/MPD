#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright The Music Player Daemon Project

"""Log in to Tidal and create a session file for MPD's "tidal" input plugin.

Requires the Python package "tidalapi".
"""

import argparse
import datetime
import json
import os
import sys
import tempfile

import tidalapi


def write_private(path: str, data: dict) -> None:
    """Atomically write a JSON file only accessible by the current user."""
    directory = os.path.dirname(path)
    os.makedirs(directory, mode=0o700, exist_ok=True)

    # mkstemp() creates files with mode 0600
    fd, tmp = tempfile.mkstemp(dir=directory, prefix='.tidal-')
    try:
        with os.fdopen(fd, 'w') as f:
            json.dump(data, f, indent='\t')
            f.write('\n')
        os.replace(tmp, path)
    except BaseException:
        os.unlink(tmp)
        raise


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('session_file', help='the file to be created')
    args = parser.parse_args()

    session = tidalapi.Session()
    login, future = session.login_oauth()

    url = login.verification_uri_complete
    if not url.startswith('https://'):
        url = f'https://{url}'
    print(f'Open this URL to authorize MPD (expires in {login.expires_in:.0f} s):\n{url}',
          flush=True)

    try:
        future.result()
    except Exception as e:
        # don't print the message, it may contain credentials
        sys.exit(f'Login failed: {type(e).__name__}')

    if not session.access_token or not session.refresh_token:
        sys.exit('Login failed')

    expires = session.expiry_time
    if expires.tzinfo is None:
        # older tidalapi versions use naive UTC timestamps
        expires = expires.replace(tzinfo=datetime.timezone.utc)

    path = os.path.abspath(os.path.expanduser(args.session_file))
    write_private(path, {
        'client_id': session.config.client_id,
        'client_secret': session.config.client_secret,
        'access_token': session.access_token,
        'refresh_token': session.refresh_token,
        'country_code': session.country_code or 'US',
        'expires_at': int(expires.timestamp()),
    })
    print(f'Session saved to {path}')


if __name__ == '__main__':
    main()
