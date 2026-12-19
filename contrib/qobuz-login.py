#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright The Music Player Daemon Project

"""Log in to Qobuz and create a session file for MPD's "qobuz" input plugin.

Qobuz no longer accepts an email address and a password from
applications: the user signs in on Qobuz's own page, in a browser,
which then hands a code to this script.

The application id and the secrets which the Qobuz API demands are
those of Qobuz's web player; they are read from it on each login and
are not part of this script.

Needs nothing but Python 3.10 or newer.
"""

import argparse
import base64
import datetime
import hashlib
import http.server
import json
import os
import re
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser

PLAYER = 'https://play.qobuz.com'
API = 'https://www.qobuz.com/api.json/0.2/'
SIGN_IN = 'https://www.qobuz.com/signin/oauth'
USER_AGENT = 'Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0'

# a track which every subscription may play, to find out which of the
# secrets of the web player signs requests
PROBE_TRACK = 64868955


class Failure(Exception):
    pass


def fetch(url: str, headers: dict = {}) -> bytes:
    request = urllib.request.Request(url, headers={'User-Agent': USER_AGENT, **headers})
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.read()


def api(method: str, params: dict, app_id: str, token: str | None = None) -> dict:
    headers = {'X-App-Id': app_id}
    if token is not None:
        headers['X-User-Auth-Token'] = token
    try:
        return json.loads(fetch(API + method + '?' + urllib.parse.urlencode(params), headers))
    except urllib.error.HTTPError as e:
        try:
            message = json.loads(e.read()).get('message', '')
        except ValueError:
            message = ''
        raise Failure(f'{method}: {e.code} {message or e.reason}') from None


def web_player() -> tuple[str, list[str], str]:
    """The application id, the candidate secrets and the key for the
    exchange of the login code, from the bundle of the web player."""
    page = fetch(PLAYER + '/login').decode('utf-8', 'replace')
    match = re.search(r'<script src="(/resources/[^"]+/bundle\.js)"', page)
    if match is None:
        raise Failure('The web player of Qobuz has changed: its script was not found')
    bundle = fetch(PLAYER + match.group(1)).decode('utf-8', 'replace')

    match = re.search(r'production:\{api:\{appId:"(\d{9})",appSecret:"\w{32}"', bundle)
    if match is None:
        raise Failure('The web player of Qobuz has changed: no application id was found')
    app_id = match.group(1)

    secrets = []
    for seed, timezone in re.findall(r'[a-z]\.initialSeed\("([\w=]+)",window\.utimezone\.([a-z]+)\)', bundle):
        pattern = r'name:"\w+/%s[a-z]?",info:"([\w=]+)",extras:"([\w=]+)"' % timezone.capitalize()
        for info, extras in re.findall(pattern, bundle):
            encoded = (seed + info + extras)[:-44]
            try:
                secret = base64.urlsafe_b64decode(encoded).decode('utf-8')
            except ValueError:
                continue
            if secret and secret not in secrets:
                secrets.append(secret)
    if not secrets:
        raise Failure('The web player of Qobuz has changed: no application secret was found')

    match = re.search(r'privateKey:\s*"([A-Za-z0-9]{6,30})"', bundle)
    if match is None:
        raise Failure('The web player of Qobuz has changed: no key for the login was found')
    return app_id, secrets, match.group(1)


def code_of(text: str) -> str | None:
    """The login code in an address, or in what the user pasted."""
    query = urllib.parse.urlsplit(text.strip()).query or text.strip()
    params = urllib.parse.parse_qs(query)
    for name in ('code_autorisation', 'code'):
        if params.get(name):
            return params[name][0]
    return text.strip() if re.fullmatch(r'[\w.-]{8,}', text.strip()) else None


def wait_for_code(server: http.server.HTTPServer, timeout: float) -> str:
    """Waits until the browser comes back from Qobuz with the code."""
    found: list[str] = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            code = code_of(self.path)
            if code is not None:
                found.append(code)
            body = ('You are logged in. You can close this page.' if code is not None else 'No login code here.').encode()
            self.send_response(200 if code is not None else 404)
            self.send_header('Content-Type', 'text/plain; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            # the request line contains the code
            pass

    server.RequestHandlerClass = Handler
    deadline = time.monotonic() + timeout
    while not found:
        left = deadline - time.monotonic()
        if left <= 0:
            raise Failure('Nobody logged in; gave up waiting')
        server.timeout = min(left, 1.0)
        server.handle_request()
    return found[0]


def signing_secret(secrets: list[str], app_id: str, token: str) -> str:
    """The one of the secrets which signs requests for this user: the
    first which Qobuz accepts for the address of a stream."""
    last = 'no secret'
    for secret in secrets:
        now = str(int(time.time()))
        signature = hashlib.md5(f'trackgetFileUrlformat_id5intentstreamtrack_id{PROBE_TRACK}{now}{secret}'.encode()).hexdigest()
        params = {'request_ts': now, 'request_sig': signature, 'track_id': PROBE_TRACK, 'format_id': 5, 'intent': 'stream'}
        try:
            api('track/getFileUrl', params, app_id, token)
            return secret
        except Failure as e:
            last = str(e)
    raise Failure(f'None of the secrets of the web player was accepted ({last})')


def write_private(path: str, data: dict) -> None:
    """Atomically write a JSON file only accessible by the current user."""
    directory = os.path.dirname(os.path.abspath(path))
    os.makedirs(directory, mode=0o700, exist_ok=True)

    # mkstemp() creates files with mode 0600
    fd, tmp = tempfile.mkstemp(dir=directory, prefix='.qobuz-')
    try:
        with os.fdopen(fd, 'w') as f:
            json.dump(data, f, indent='\t')
            f.write('\n')
        os.replace(tmp, path)
    except BaseException:
        os.unlink(tmp)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('session_file', help='where to write the session, e.g. ~/.config/mpd/qobuz.json')
    parser.add_argument('--paste', action='store_true',
                        help='ask for the address of the page where the browser ends up, '
                        'for when the browser is on another machine')
    parser.add_argument('--port', type=int, default=0, help='the local port the browser comes back to (default: any)')
    args = parser.parse_args()
    path = os.path.expanduser(args.session_file)

    app_id, secrets, key = web_player()

    server = http.server.HTTPServer(('127.0.0.1', args.port), http.server.BaseHTTPRequestHandler)
    try:
        port = server.server_address[1]
        url = SIGN_IN + '?' + urllib.parse.urlencode({'ext_app_id': app_id, 'redirect_url': f'http://localhost:{port}'})
        print('Open this page and log in to Qobuz:\n\n    ' + url + '\n')
        if args.paste:
            print('Then the browser fails to open a page on "localhost"; that is expected.')
            code = code_of(input('Paste the address of that page here: '))
            if code is None:
                raise Failure('There is no login code in that address')
        else:
            webbrowser.open(url)
            print('Waiting for you to log in (--paste if the browser is on another machine) ...')
            code = wait_for_code(server, 600)
    finally:
        server.server_close()

    answer = api('oauth/callback', {'code': code, 'private_key': key}, app_id)
    token = answer.get('token') or answer.get('user_auth_token')
    if not token:
        raise Failure('Qobuz gave no session for that code')

    session = {
        'app_id': app_id,
        'app_secret': signing_secret(secrets, app_id, token),
        'user_auth_token': token,
        'created': datetime.datetime.now(datetime.timezone.utc).isoformat(timespec='seconds'),
    }
    if answer.get('user_id') is not None:
        session['user_id'] = str(answer['user_id'])
    write_private(path, session)
    print(f'Session written to {path}')
    print('It gives access to your account: do not share it.')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Failure as e:
        print(f'{sys.argv[0]}: {e}', file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)
