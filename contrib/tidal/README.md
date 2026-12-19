# MPD with Tidal

This fork adds two plugins to MPD:

- an *input* plugin which plays songs from Tidal (up to 24 bit / 192 kHz)
- a *database* plugin which allows any MPD client to browse and search
  Tidal, alone or together with your local music

You need a paid Tidal account.  The plugins use an API which is not
officially documented by Tidal and may stop working at any time.  This
is not affiliated with Tidal or with the MPD project; please check
whether Tidal's terms of use allow this in your case.

The same build also supports Qobuz, see the
[guide for Qobuz](../qobuz/README.md).

## 1. Build

A C++23 compiler is needed, e.g. GCC 14 or clang 19.  Install the
dependencies, e.g. on macOS with Homebrew:

    brew install meson ninja pkg-config fmt ffmpeg flac pcre2 libsndfile libsamplerate

or on Arch Linux:

    sudo pacman -S --needed base-devel git meson ninja fmt nlohmann-json curl expat ffmpeg flac pcre2 libsndfile libsamplerate libid3tag alsa-lib

FFmpeg, libcurl and Expat are required for Tidal (macOS already has the
latter two).  Other libraries are optional, see
[the MPD manual](https://mpd.readthedocs.io/en/latest/user.html#compiling-from-source),
which also lists the packages for Debian.  Then:

    git clone https://github.com/prietus/mpd-streaming.git
    cd mpd-streaming
    meson setup output/release --buildtype=debugoptimized -Db_ndebug=true -Dtidal=enabled -Dqobuz=enabled -Did3tag=enabled
    ninja -C output/release

Missing small libraries (e.g. nlohmann_json and libid3tag) are
downloaded automatically; compiling libid3tag requires `gperf`.

If `fluidsynth.h` is not found (seen on macOS), disable this MIDI
library and run `ninja` again:

    meson configure output/release -Dfluidsynth=disabled

## 2. Log in to Tidal

This is needed only once, **before** MPD is started.  Only this script
needs Python; MPD itself does not.

    python3 -m venv output/venv
    output/venv/bin/pip install tidalapi
    output/venv/bin/python contrib/tidal-login.py --pkce ~/.config/mpd/tidal.json

If your distribution has a package for `tidalapi`, you can use that
instead of the virtual environment (Arch Linux: `python-tidalapi`), and
run the script with `python3`.

Open the printed URL, log in, and paste the address of the error page
where you end up (this is expected).

The file `tidal.json` gives access to your account: do not share it, and
do not use it with two programs at the same time.  MPD renews the
session and updates this file.  If Tidal terminates the session, stop
MPD and run the script again.

## 3. Configure

Copy [mpd.conf](mpd.conf) to `~/.config/mpd/mpd.conf` and adapt it,
especially `music_directory` and `audio_output`:

    mkdir -p ~/.config/mpd/playlists
    cp contrib/tidal/mpd.conf ~/.config/mpd/

If you already have a configuration file, copy only the `input` and
`database` blocks and remove the setting `db_file`.

## 4. Run

    output/release/mpd --no-daemon --stderr ~/.config/mpd/mpd.conf

Then use any MPD client, for example ncmpcpp:

    ncmpcpp -c contrib/tidal/ncmpcpp.conf

Your favorites, mixes and new releases are in the directory `Tidal`;
searches include the whole Tidal catalog.  Your Tidal playlists are in
the playlist editor and can be modified there; add songs to the playlist
`Tidal Favorites` to make them favorites.  After adding favorites in the
Tidal app, use the "update" function of the client to see them
immediately.

More details are in the [plugin reference](../../doc/plugins.rst)
(search for "tidal").
