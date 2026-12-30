# Chobi

**Chobi** (ছবি, Bangla for "picture" and, colloquially, "movie") is a fast, minimal video
player for **Linux and Windows**. It is built on [libmpv](https://mpv.io) and Qt 6 Widgets:
mpv does the decoding, A/V sync and subtitle rendering, and a small native UI stays out of the way.

> Status: **early development**. Linux is built, tested and benchmarked on real hardware.
> Windows builds and runs its tests in CI; real-hardware Windows validation is still pending.
> See [docs/known-limitations.md](docs/known-limitations.md).

## Features

- Plays practically everything FFmpeg can decode: MP4, MKV, WebM, AVI, MOV, TS/M2TS, VOB, FLV,
  WMV, OGV, MXF, 3GP… with H.264, HEVC (8/10-bit), AV1, VP9, MPEG-2/4, ProRes, DNxHD and many
  more. The exact contract is in [docs/formats.md](docs/formats.md).
- Hardware decoding (VA-API on Linux, D3D11VA on Windows) with automatic software fallback.
- **Automatic subtitle discovery** with strict matching: `Movie.mkv` picks up `Movie.srt`,
  `Movie.en.srt`, `Movie.en-US.srt`, `Movie.bn.srt`, `Movie.ass`… and never an unrelated file.
  SRT, ASS/SSA and WebVTT, Unicode (Bangla and English), automatic encoding detection. A `Subs`,
  `Subtitles` or `Sub` folder next to the video is searched too.
- **Two subtitles at once:** a second language at the top of the picture, for example Bangla below and
  English above, to follow a film while learning the language. Remembered for later videos.
- **Old Bangla subtitles just work:** files typed in Bijoy (SutonnyMJ), which other players show as
  `Avgvi †mvbvi evsjv`, are recognized and shown as আমার সোনার বাংলা.
- **Subtitle delay and size**: correct subtitles that are out of sync, and make them as large as
  you like. The delay is for the current video only; the size is remembered.
- **From one subtitle line to the next:** Shift+→ and Shift+← jump to the next and previous line, and R
  repeats the current one until you press it again. Made for learning a language with films.
- **Your subtitle style:** colour, a box behind the text, and how high it sits. Remembered.
- **Each video keeps its own settings:** audio track, subtitle and its delay, aspect ratio, zoom,
  rotation, brightness, contrast and deinterlacing come back with the position.
- **Queue:** drop several videos or a whole folder, or open them together. Arrange, shuffle and repeat
  them in the queue (U).
- **Preview over the seek bar:** point at it and see the picture there before you jump.
- **Chapters:** marks and names on the seek bar, a list in the menu, keys to jump. Any section can be
  repeated.
- **Clips:** cut a minute out of an hour-long film and share it. Mark the section with L and L, press
  V, and it is saved as an MP4 file that plays everywhere, while the film plays on.
- **Fill screen**, other aspect ratios, zoom, **rotation**, brightness, contrast and deinterlacing;
  **screenshots** with subtitles; a **mini player** in
  the corner of the screen, and always on top.
- **Night mode** makes quiet dialogue louder and loud scenes quieter; **volume boost** adds up to
  12 dB for quiet films.
- **Audio delay** for wireless headphones and speakers whose sound comes late; **frame by frame** with
  `,` and `.`.
- **Choose where the sound goes:** speakers, headphones or a screen, in the Audio menu.
- **Sleep timer:** pauses after 15 to 90 minutes, or at the end of the video.
- **Media keys** on keyboards and headphones, and the desktop's media controls (Windows media panel,
  MPRIS on Linux).
- Multiple audio tracks with language, codec and channel layout; switching keeps the position.
- Drag and drop, "Open With", command-line files, paths with spaces and Unicode.
- **One window:** a video you open while Chobi is running (double-click in the file manager,
  "Open With", `chobi file.mkv`) plays in that window, which comes to the front; the position of
  the video it replaces is saved. `chobi --new-window file.mkv` opens a separate window.
- **Resume where you stopped** (on by default): every video continues from where you left it.
  A saved position is kept for 7 days after you last watched that video. Rename the video or move it
  to another folder, and it still continues from there.
- **Continue watching:** the start screen lists the videos you haven't finished, with progress and
  time left; one click goes on.
- **Plays the next episode** (on by default): when `Show S01E03.mkv` ends, `Show S01E04.mkv` from
  the same folder follows after a 5-second countdown you can cancel. N and P open the next and
  previous video of the folder at any time.
- **Remembers your volume** (on by default): set 86 in one video, close the app, and the next
  video starts at 86.
- **Remembers your audio language:** pick Hindi, English or Bangla once, and later videos start with
  an audio track in that language if they have one.
- **English and Bangla interface**, in the language of your system or the one you choose.
- **Updates itself**: a daily check for new releases (signed, can be turned off); the AppImage and
  the Windows installer version install updates with one click.
- **The screen stays on while a video plays**, and only then: paused or at the end, it may turn off
  as usual. With audio files the screen may turn off, but the computer doesn't go to sleep.
- Event-driven: 0% CPU when paused or idle, no polling, no telemetry. The only network access is
  the daily update check and URLs you open yourself.

## Keyboard shortcuts

| Key | Action |
|---|---|
| → / ← | Seek forward / backward 5 seconds |
| ↑ / ↓ | Volume up / down 5 points (0–100) |
| Space | Play / pause |
| Esc | Close the player (with Resume on, the video continues from there next time) |
| Backspace | Pause, leave fullscreen, then minimize |
| F, Enter | Toggle fullscreen (double-click also works) |
| M | Mute |
| W | Fill the screen: cut the picture's edges off instead of showing black bars |
| C | Screenshot, saved in `Pictures/Chobi` |
| V | Save the section marked with L as a clip, in `Videos/Chobi` |
| I | Mini player |
| T | Always on top (on Wayland: first turn on Settings → Allow always on top) |
| D | Night mode on / off |
| [ / ] | Slower / faster (0.5× to 2×) |
| \ | Normal speed |
| Shift+→ / Shift+← | Next / previous subtitle line |
| R | Repeat this subtitle line, and go on |
| Ctrl+→ / Ctrl+← | Next chapter / start of this chapter, then the previous one |
| L | Repeat a section: set its start, set its end, turn it off |
| S | Subtitles on / off |
| A | Next audio track; its language is remembered for later videos |
| N, Page Down | Next video in the queue or, without one, in the folder |
| P, Page Up | Previous video, the same way |
| U | Queue |
| Z / X | Subtitles 0.1 s earlier / later |
| J / K | Sound 0.05 s earlier / later |
| , / . | Previous / next frame (pauses) |
| + / − | Subtitles bigger / smaller (= works like +) |
| O, Ctrl+O | Open a file |
| Media keys | Play / pause, stop (back to the start), next and previous video; also from other windows |
| ?, F1 | This list, inside Chobi |
| Ctrl+Q | Quit |

The mouse wheel changes the volume; right-click opens the full menu (open, fullscreen, audio,
subtitles, speed, chapters, picture, sleep timer, queue, repeat, screenshot, clip, mini player, next and
previous video, shortcuts, settings).
Press and drag anywhere on the picture to move the window.

The control bar shows the time played on the left and the time left and total length on the
right (`−1:19:38 / 1:32:12`). Point at the seek bar to see the time a click there jumps to.

## Several videos in a row

Drop several videos or a folder on the window, mark several in the file dialog, or name them on the
command line: `chobi one.mkv two.mkv` or `chobi "My series"`. They play one after another, sorted by name
and with the videos of subfolders. **U** opens the queue:

- Drag a row, or press Ctrl+↑ and Ctrl+↓, to move it; Delete removes it; a double-click or Enter plays it.
- "Shuffle", "Sort by name", and "Repeat": off, this video, or all.
- "Add videos…" and "Add folder…" put more at the end.

One that can't be played is skipped. A queue ends when you open a single video, and isn't kept after
Chobi closes.

## Settings

Open them with the ⚙ button on the control bar or right-click → **Settings…**

| Option | Default | Effect |
|---|---|---|
| Resume videos from where you stopped | on | A position is saved after 30 s of watching. It is forgotten when the video is watched to the end, or **7 days after you last watched it**. A renamed or moved video keeps its position. What you set for one video, such as its audio track, subtitle delay or rotation, is kept with it for as long. "Forget saved positions" clears them all. |
| Show unfinished videos on the start screen | on | Lists up to 5 of them, newest first. Needs the option above. |
| Play the next episode automatically | on | At the end of an episode, the next one in the same folder starts after 5 seconds. Only when both names show the same series and consecutive episodes, such as `S01E03`, `1x03`, `Episode 3`, `পর্ব ৩` or `Show - 03`; after the last episode of a season, the next season's first. |
| Remember volume level for the next video | on | The last volume is restored for the next video and the next session. |
| Show a preview picture over the seek bar | on | For video files on your computer or network drives, not for streams. |
| Language | As in the system | English or বাংলা. Changes at once. |
| Check for updates automatically | on | At most once a day; "Check now" checks immediately. Shown only in builds that can update. |

The languages of the audio track and the second subtitle you picked last are kept here too
(`audio/language`, `subtitles/secondLanguage`), without an option of their own. So are the audio device
(`audio/device`) and the subtitle style (`subtitles/color`, `subtitles/background`, `subtitles/lift`).

Settings live in `~/.config/Chobi/settings.ini` (Windows: `%LOCALAPPDATA%\Chobi\settings.ini`);
the last subtitle size and night mode are kept there too. Saved positions are in `~/.local/share/Chobi/resume.tsv`
(Windows: `%APPDATA%\Chobi\resume.tsv`).

## Install

Download from **[Releases](https://github.com/dev-taosif-net/chobi/releases/latest)**:

- **Windows 10/11:** `Chobi-x.y.z-windows-x64-setup.exe` (installs for your user only, no
  administrator rights needed, adds "Open with → Chobi"). The `portable.zip` runs from any
  folder but doesn't update itself.
- **Linux (x86_64):** `Chobi-x.y.z-x86_64.AppImage`. Make it executable (`chmod +x`) and run it.
  It needs glibc 2.41 or newer (Debian 13, Ubuntu 25.04+, Fedora 42+, Arch) and your normal
  desktop graphics/audio libraries. The first time, it offers to add Chobi to your app menu and to
  "Open with".

## Updates

Once a day Chobi asks GitHub whether a newer release exists. This downloads a small signed file;
nothing about you or your files is sent. When there is one, a bar at the top of the window offers
**Update now**: the AppImage and the Windows installer version download it, verify the signature
and checksum, install it, and restart into the same video at the same position. Turn the check off,
or check immediately, in Settings. Other installs (portable zip, distro packages) show a download
link instead. Details: [docs/releasing.md](docs/releasing.md).

## Building

Linux (Ubuntu 26.04 or newer; Fedora/Arch equivalents in [docs/building.md](docs/building.md)):

```bash
sudo apt install build-essential cmake ninja-build pkg-config qt6-base-dev libmpv-dev ffmpeg
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/src/chobi video.mkv
```

Windows (MSYS2 UCRT64): see [docs/building.md](docs/building.md#windows-msys2-ucrt64).
CI also uploads a portable Windows development build as an artifact on every push.

## Documentation

- [Architecture decision record](docs/adr/0001-architecture.md): why Qt Widgets + libmpv, how the
  stack was chosen, and the Windows render-path plan
- [Supported formats](docs/formats.md): tiered "all video types" contract
- [Benchmarks](docs/benchmarks.md): measured startup, memory, CPU, with methodology
- [Manual test checklist](docs/testing.md)
- [Known limitations](docs/known-limitations.md)
- [Releasing and updates](docs/releasing.md)
- [Changelog](CHANGELOG.md)

## বাংলায় সংক্ষেপে

Chobi একটি হালকা, দ্রুত ভিডিও প্লেয়ার, যা Linux ও Windows-এ চলে। ভিডিওর ফোল্ডারে একই নামের
সাবটাইটেল (যেমন `Movie.bn.srt`) থাকলে নিজে থেকেই লোড করে, বাংলা লেখা সঠিকভাবে দেখায়, আর একাধিক
অডিও ট্র্যাকের মধ্যে ভিডিও না থামিয়েই বদলানো যায়। বিজয়ে (SutonnyMJ) লেখা পুরোনো সাবটাইটেলও ঠিকভাবে
দেখায়, আর একসঙ্গে দুই ভাষার সাবটাইটেল দেখা যায়। Shift+→ ও Shift+← দিয়ে সাবটাইটেলের এক লাইন থেকে
আরেক লাইনে যাওয়া যায়, আর R চাপলে একই লাইন বারবার চলে। একসঙ্গে কয়েকটি ভিডিও বা একটি ফোল্ডার ছাড়লে
সেগুলো পরপর চলে (U)। মেনু ও সেটিংস বাংলায় দেখতে **সেটিংস → ভাষা** থেকে
বাংলা বেছে নিন। কীবোর্ড শর্টকাট উপরের টেবিলে আছে, আর
Chobi-র ভেতরে ? চাপলেও দেখা যায়।

## License

Chobi is free software under the **GNU General Public License v3.0 or later**; see
[LICENSE](LICENSE). Third-party components and their licenses are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Contributions are welcome:
[CONTRIBUTING.md](CONTRIBUTING.md).
