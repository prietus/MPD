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


def login_device(session: tidalapi.Session) -> tuple[str, str]:
    """Log in with a link.  This client only gets lossy streams."""
    login, future = session.login_oauth()

    url = login.verification_uri_complete
    if not url.startswith('https://'):
        url = f'https://{url}'
    print(f'Open this URL to authorize MPD (expires in {login.expires_in:.0f} s):\n{url}',
          flush=True)

    future.result()
    return session.config.client_id, session.config.client_secret


def login_pkce(session: tidalapi.Session) -> tuple[str, str]:
    """Log in with the browser.  This client is allowed to get FLAC."""
    print(f'1. Open this URL and log in:\n\n{session.pkce_login_url()}\n\n'
          '2. You will be redirected to an error page ("Oops"); this is expected.\n'
          '3. Copy the complete URL of that page and paste it here.\n')
    token = session.pkce_get_auth_token(input('URL: ').strip())
    session.process_auth_token(token, is_pkce_token=True)
    return session.config.client_id_pkce, session.config.client_secret_pkce


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--pkce', action='store_true',
                        help='log in with the browser (required for lossless streams)')
    parser.add_argument('session_file', help='the file to be created')
    args = parser.parse_args()

    session = tidalapi.Session()
    login = login_pkce if args.pkce else login_device

    try:
        client_id, client_secret = login(session)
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
        'client_id': client_id,
        'client_secret': client_secret,
        'access_token': session.access_token,
        'refresh_token': session.refresh_token,
        'country_code': session.country_code or 'US',
        'expires_at': int(expires.timestamp()),
    })
    print(f'Session saved to {path}')


if __name__ == '__main__':
    main()
