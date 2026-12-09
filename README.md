# MicroRadio

A minimalist internet radio player for Windows that lives in the notification area
(next to the clock). One click to listen, one click to stop.

- A single `MicroRadio.exe` of about 1.5 MB, no installer, no dependencies.
- Portable: leaves no trace in the registry or anywhere else on the system; everything stays in its folder.
- Formats: MP3, AAC, Ogg (Vorbis, Opus, FLAC), HLS (`.m3u8`), `.pls` / `.m3u` playlists.
- Current title in the tooltip, history of the last 10 songs, one-click YouTube search.
- Audio-only YouTube videos (with `yt-dlp.exe`, downloadable from the menu).
- Reconnects automatically after a network drop or sleep, follows the default audio
  output (headphones plugged in…).

The user interface is in French. *Version française : [LISEZMOI.md](LISEZMOI.md).*

## Installation

1. Put `MicroRadio.exe` in a folder **you can write to** (for example
   `C:\Users\<you>\Applications\MicroRadio`, or a USB stick), not in `C:\Program Files`:
   MicroRadio stores **everything** next to the exe (see "No trace on the system").
2. Run it. On first launch, `MicroRadio.ini` is created with three FIP stations and
   playback starts.

Requires Windows 10 or 11 (64-bit). Only one instance runs at a time.

To start it when you log in, put a shortcut to the exe in the folder opened by
`Win+R` → `shell:startup` (that shortcut, which you create yourself, then lives outside
the MicroRadio folder).

## Usage

| Action | Effect |
|---|---|
| **Left click** on the icon | Play / stop (orange icon: playing, grey: stopped) |
| **Hover** | Station name, status (connecting, reconnecting with the error) and current title |
| **Right click** | Menu (see below) |

The right-click menu contains:

- **the current title**, in bold (*♪ …*): opens a YouTube search for it in the browser;
- **Derniers titres** (recent titles): the last 10 songs with the time they played (time
  only for today, otherwise `dd/mm hh:mm`); clicking one also searches YouTube;
- **Vidéos YouTube**: see below;
- **the station list**, if there are several; the chosen station is remembered for next time;
- **Afficher les vidéos YouTube** (show YouTube videos): hides or shows the video submenu;
- **Quitter** (quit).

Sound is played at 80 % of its level, without touching the Windows volume. To adjust the
volume, use the Windows mixer; MicroRadio doesn't ask Windows to remember that setting, so
it is back to 100 % the next time you start it.

If a station cannot start at all, the tooltip says so ("Lecture impossible", with the
error). After a drop, MicroRadio reconnects on its own (after 2 s, then 5 s, then every
10 s), and immediately when the PC wakes up.

MicroRadio never shows Windows notifications (balloons): one-off messages (INI created,
yt-dlp installed, save error) appear for one minute in the icon's tooltip.

## Configuration: `MicroRadio.ini`

The file sits next to the exe. Edit it with a text editor, then restart MicroRadio. UTF-8,
UTF-16 and Windows-1252 are accepted.

One section per station, **10 at most**, in menu order. Section names are free, except
`[Video1]`, `[Video2]`… which are reserved for YouTube videos, and `[MicroRadio]`, where
MicroRadio keeps the last station chosen, whether the video submenu is shown and the last
10 titles. MicroRadio rewrites these sections, always at the end of the file; the rest of
the file is never changed.

```ini
[Radio1]
Name=FIP
Url=https://icecast.radiofrance.fr/fip-hifi.aac
MetadataUrl=https://api.radiofrance.fr/livemeta/live/7/transistor_musical_player
MetadataField=now.secondLine

[SomaFM]
Name=SomaFM Groove Salad
Url=https://ice6.somafm.com/groovesalad-256-mp3
```

| Key | Meaning |
|---|---|
| `Url` | **Required.** Stream address (MP3, AAC, Ogg, HLS) or a `.pls` / `.m3u` playlist. A YouTube link works too (e.g. `https://www.youtube.com/@LofiGirl/live`). |
| `Name` | Displayed name. Empty: the name sent by the station, or else the server name. |
| `MetadataUrl` | Optional. JSON API giving the current title, for stations that don't send it in the stream. |
| `MetadataField` | Path of the title in the JSON response (see below). |

Lines starting with `;` or `#` are comments.

### Current title

Without `MetadataUrl`, the title is read from the stream itself (ICY metadata from
Icecast/Shoutcast servers, Ogg comments, HLS ID3 tags).

Some stations put nothing useful there (a slogan, an internal code). In that case, point
to a JSON API and give the path of the title in its response:

- field names are separated by dots: `now.secondLine`;
- a number selects an array element, starting at 0: `0.playlist.0.song.title`;
- several paths separated by `|` are joined with " - ": `song.artist|song.title`
  gives "Artist - Title".

The API is queried every 15 s, or at the pace given by its `delayToRefresh` field if
present (Radio France API). The `MicroRadio.ini` created on first launch uses it for its
three FIP stations, and lists the streams and API numbers of the other FIP stations in
comments.

## Title history

Only **songs** go into the history, not slogans, jingles, shows or ads. A title is kept
if it reads "Artist - Title" (or with `•`, `–`, `—`) and the iTunes search knows that
title by that artist. If iTunes doesn't answer, any title with an artist is accepted.
For a YouTube video, the video title is kept as is.

Rejected titles are still shown in the tooltip and at the top of the menu.

## YouTube videos

MicroRadio plays the audio of YouTube videos (regular videos or live streams) using
[yt-dlp](https://github.com/yt-dlp/yt-dlp), placed next to the exe as `yt-dlp.exe`.

- **Without yt-dlp**, the "Vidéos YouTube" submenu offers to download it in one click:
  the latest official release is fetched from GitHub, and kept only if its SHA-256 hash
  matches the one published with the release.
- **Copy a YouTube link** to the clipboard: it shows up at the top of the submenu with
  the video title. Click it to listen.
- The **last 5 videos** you played stay in the submenu. They are saved in the
  `[Video1]`…`[Video5]` sections of the INI, leaving the rest of the file untouched.
- A regular video stops at the end ("terminée" in the tooltip); a live stream reconnects
  like a radio station.

YouTube changes often: if videos stop playing, delete `yt-dlp.exe` and download it again
from the menu.

## No trace on the system

MicroRadio writes **nothing** to the registry or anywhere else on the system: everything
stays in its folder.

| File, next to the exe | Content |
|---|---|
| `MicroRadio.ini` | Stations, the last 5 videos and, in the `[MicroRadio]` section, the last station chosen, whether the video submenu is shown and the last 10 titles |
| `yt-dlp.exe` | If you installed it |
| `MicroRadio.tmp\` | Only while a video is starting: yt-dlp's working folder, deleted afterwards |

How:

- the Windows volume is never changed, and Windows does not store MicroRadio's volume in
  the mixer;
- downloads (yt-dlp, titles) don't go through the Windows Internet cache;
- yt-dlp runs without a cache (`--no-cache-dir`), without reading any configuration file
  (`--ignore-config`), with its temporary folder next to the exe; if it is interrupted,
  it is stopped along with its child processes and its folder is deleted;
- no notifications (balloons): Windows would register the app in the registry
  (`NotifyIconGeneratedAumid`) and copy its icon into `%TEMP%`.

What Windows records on its own, as for any program, and MicroRadio cannot prevent:

- **Explorer** remembers every icon that has appeared in the notification area (registry,
  `HKCU\Control Panel\NotifyIconSettings`), for the taskbar settings;
- the usual execution traces of an exe (Prefetch, Program Compatibility Assistant,
  Explorer launch statistics, app name in `MuiCache`…);
- shared Windows caches used during HTTPS connections (certificate checks).

## Privacy

Network connections made by MicroRadio, besides the stream itself:

- the station's **`MetadataUrl`**, if set;
- **iTunes (Apple)**: every "Artist - Title" is sent to the iTunes search, to tell
  whether it is a song;
- **YouTube (oEmbed)**: when a YouTube link is copied (and yt-dlp is present), to show
  the video title;
- **GitHub**: only when you ask to download yt-dlp;
- **yt-dlp** contacts YouTube for each video you play.

## Uninstall

Quit MicroRadio and delete its folder: that's all.

Earlier versions kept their settings in the registry. To erase them:

```bat
reg delete HKCU\Software\MicroRadio /f
```

## Building

MicroRadio is built with [MSYS2](https://www.msys2.org/) (**UCRT64** environment) and a
minimal, statically linked FFmpeg.

1. Install MSYS2 in `C:\msys64`, then, in the **MSYS2 UCRT64** terminal:

   ```sh
   pacman -S --needed make diffutils curl tar xz \
       mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf
   ```

2. Build FFmpeg (once, a few minutes):

   ```sh
   ./build/build_ffmpeg.sh
   ```

   The script downloads the FFmpeg 9.0.2 sources from ffmpeg.org, checks their SHA-256
   hash, extracts them to `third_party/ffmpeg-src`, then installs the library into
   `third_party/ffmpeg`. The `third_party/` folder is not under version control.

3. Build MicroRadio:

   ```sh
   ./build/build.sh
   ```

   or, from Windows, double-click `build\build.bat`. The result is `dist/MicroRadio.exe`.

4. Run the unit tests (JSON, YouTube links, `.pls` / `.m3u` playlists, INI):

   ```sh
   ./build/build_tests.sh
   ```

### Source layout

| File | Role |
|---|---|
| `src/main.cpp` | Hidden window, tray icon, menus, history |
| `src/player.cpp` | Playback thread (FFmpeg → WASAPI), reconnection, titles |
| `src/audio_out.cpp` | WASAPI output, 2 s buffer, follows the default device |
| `src/config.cpp` | Reading and writing `MicroRadio.ini` (stations, videos, state) |
| `src/youtube.cpp` | YouTube links, yt-dlp, oEmbed title, yt-dlp download |
| `src/song_check.cpp` | Song filtering via the iTunes search |
| `src/json_path.cpp` | Reads a JSON value by its path |
| `src/playlist.cpp` | Text download, `.pls` / `.m3u` playlists |
| `src/tray.cpp` | Notification area icon and its tooltip |
| `src/util.h` | UTF-8 / UTF-16 text conversions |
| `src/no_exceptions.cpp` | Replaces libstdc++ exception support (smaller exe) |
| `tools/unit_test.cpp` | Unit tests |
| `tools/player_test.cpp`, `tools/probe.c` | Manual console tests of a stream |
| `tools/make_icons.py` | Generates the `src/icons/*.ico` icons |

Implemented features are listed in [FEATURES.md](FEATURES.md) and planned ideas in
[TODO.md](TODO.md) (both in French).

## Third-party components

- [FFmpeg](https://ffmpeg.org/) 9.0.2, licensed under the LGPL 2.1 or later, built
  without GPL components and linked statically. Its sources and how to rebuild it are
  given above (`build/build_ffmpeg.sh`).
- [yt-dlp](https://github.com/yt-dlp/yt-dlp), not bundled: downloaded on request,
  released under the Unlicense.

## License

MicroRadio is released under the MIT License: see [LICENSE](LICENSE).
