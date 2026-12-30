# Testing

## Automated (run on every push, Linux + Windows)

```bash
ctest --test-dir build --output-on-failure        # everything
ctest --test-dir build -L unit                    # core logic only, < 1 s
ctest --test-dir build -L integration             # real libmpv on generated media
```

| Suite | What it proves |
|---|---|
| `test_keymap` | The exact shortcut table (Esc quits); Backspace never maps to quit; unlisted modifiers do nothing |
| `test_playback_controller` | ±5 s seeks clamped to [0, duration], repeated keys accumulate, ±5 volume clamped to 0–100, Backspace = pause → leave fullscreen → minimize, audio cycling, subtitle toggle, subtitle delay and size steps and limits |
| `test_play_queue`, `test_queue` | The order of a queue, moving, removing, shuffling and repeating; in the window: dropping files and folders, the dialog by mouse and keyboard, broken videos, the end of the queue, the sleep timer, and what ends a queue |
| `test_video_choices`, `test_shortcuts`, `test_audio_device` | What is kept for one video, and garbage in it; every shortcut is in the list, with keys that really do it; which audio devices are offered |
| `test_subtitle_finder` | Spec examples, deterministic order, unrelated files rejected, Unicode/spaces, flags (`forced`, `sdh`), case handling |
| `test_bijoy` | Bijoy to Unicode: conjuncts, reph, vowel signs, SRT/VTT/ASS markup kept, other languages never taken for Bijoy |
| `test_subtitle_choice` | Which track becomes the second subtitle |
| `test_text` | Every text of the interface has a Bangla translation with the same placeholders |
| `test_language`, `test_track_label` | Language-tag parsing and comparison (`hi`, `hin`, `hi-IN`), labels with missing metadata |
| `test_audio_choice` | Remembered audio language: which picks count, when a pick may carry over to the next file, never a commentary |
| `test_resume_store`, `test_time_format` | Resume policy, 7-day expiry boundary and refresh, v1/v2→v3 file migration, file format, time display, time left (played + left = total) |
| `test_main_window` | Real window (offscreen) + fake engine: keys, Backspace/minimize, Esc and Ctrl+Q close (position saved), time-left label, the time shown over the seek bar is the one a click seeks to (four window sizes, stays inside, hides with the bar), a later launch plays in this window and un-minimizes it, drag-and-drop of a Bangla/space/`%` path, subtitle discovery, file switching, error display, resume on/off, position saved on switch, forget positions, 7-day expiry (fake clock), deleted / replaced / unplugged-drive videos, deleted-while-playing, volume remembered on close (and not when off), audio language remembered when picked (key and menu) and kept by untagged tracks, commentaries and other windows, the screen kept on only while playing, settings file round trip, settings dialog, next/previous video, next-episode countdown and everything that stops it, subtitle delay and size keys and menu, size remembered |
| `test_continue_watching` | Start screen list: order, limit, missing/replaced/unplugged videos, click opens at the position, × forgets one, forget all, the setting, never shown when a video is given, stuck drives, errors, every window size from 360x220, wheel/keys/drop |
| `test_start_screen` | The start screen: the button opens one dialog and plays what is picked, nothing overlaps or is cut off at any size, in both languages and with or without unfinished videos, it waits for the list but not for a stuck drive, never shown when a video is given, what a held file changes, wheel/double-click, no repainting while idle |
| `test_chapter`, `test_now_playing` | Which chapter comes next or before; what the desktop is told about the video, and when |
| `test_media_controls` | Linux: MPRIS through a client's own connection on a private bus (properties, methods, signals, name taken, slow or no bus). Windows: the controls come and go safely |
| `test_media_session` | Media keys and controls with the real window and a fake desktop; no key press counts twice |
| `test_mini_player`, `test_picture_fit`, `test_screenshot_name` | Where the mini player goes and how large it is; aspect ratios and what fill screen and zoom cut off; file names that are safe everywhere |
| `test_seek_slider` | A click seeks exactly once, a drag scrubs by keyframe, the time under the mouse is what a click there seeks to |
| `test_awake` | When the screen or the computer must stay on: only while playing; sound (also with an album cover) needs only the computer |
| `test_wake_lock` | Linux: requests and releases against fake desktop services on a private D-Bus session bus (skipped without `dbus-run-session`): service order and fallback, paused before the reply, no bus, no service. Windows: the real execution state of the thread |
| `test_single_instance` | Hand-off to the running Chobi over a real local socket: Unicode path and activation token round trip, no server fails fast (< 1 s), a second server never takes over, a crash's leftover socket is replaced, silent connections are dropped |
| `test_mpv_engine` | Real libmpv headless: 16-clip format matrix, 3 audio tracks with metadata, switching without reload, start in the remembered language, no stale track or silence after a file switch, exact seeks, end-of-file, resume start, external subtitles on a Unicode path, subtitle delay reset with the next file and size kept, no subtitle leak across rapid switches, two subtitles at once, going from subtitle line to line (inside the video and from a file, playing and paused, with a delay, pressed quickly), subtitle style, rotation in screenshots, clips and previews, deinterlacing, an audio device that is gone, frame steps, audio delay, preview pictures, legacy encoding, broken files, partial download, 100-switch memory growth |
| `test_episodes` | Natural file order (Bangla digits too), episode numbers read from names, films/years/resolutions/codecs not mistaken for episodes, what plays next (copies, seasons, gaps) |
| `test_app_entry` | Linux: the AppImage's own entry in the app menu: awkward paths, a moved file, entries of others left alone, asked once and never over a video, the switch in the settings |
| `test_pipewire` | Linux: mpv is kept from asking for a PipeWire that doesn't run, which can hang it; one that runs is found for the user, for the system and in a folder of its own; a socket file left by a crash; real libmpv lists the other devices 100 times |
| `test_next_episode` | Real window + real libmpv headless: the end of an episode offers and plays the next one, Space replays, ← goes back; a queue plays on by itself, R and Shift+→ on real subtitles, what was set for a video comes back |
| `test_release` | Linux: `scripts/release.sh` against a local stand-in for GitHub: the pull request, the tag only after the merge, and everything it must refuse |
| `test_setup_release_key` | Linux: the signing key goes to the protected environment, is never printed, and is never replaced by accident |

CI also runs the suite under AddressSanitizer + UndefinedBehaviorSanitizer on Linux.

### On a real Linux desktop

`tests/desktop/test_desktop.py` starts a GNOME Shell without a screen and uses Chobi in it with a real
mouse pointer, touch and keyboard. Offscreen tests can't see what a desktop does differently from
Windows: they all passed while menus stayed open, shortcuts were dead and windows stayed behind. CI runs
it on Ubuntu 26.04 and Debian 13 (Qt 6.10 and 6.8), and keeps a picture of every failure.

It proves that a menu closes on a click anywhere (quick, slow, on a busy Chobi, by touch), submenus open
and stay, shortcuts work with Bangla and Russian layouts, a video opened from the desktop brings the
window forward, several videos make a queue whose rows can be dragged, a folder opens in the running window, the
list of shortcuts opens on US, German and Bangla layouts, a turned video stands upright and so does its
screenshot, files are chosen in the desktop's own dialog, the AppImage's entry in the app menu
works, the title bar is dark, also on a slow desktop, the picture shows without a graphics card, and
always on top works through XWayland.

It needs root, so run it in a container; `.github/workflows/ci.yml` (job `desktop`) lists the packages:

```bash
python3 tests/desktop/test_desktop.py build/src/chobi          # everything, about 2 minutes
python3 tests/desktop/test_desktop.py build/src/chobi menu     # only the tests with "menu" in the name
```

**A new feature that touches windows, menus, the mouse, keys, files or the desktop gets a test there
too.** Working on Windows says nothing about Linux.

`packaging/linux/check-appimage.sh` looks whether an AppImage has everything a desktop needs. The release
workflow stops if it doesn't.

## Manual checklist (per platform, per release)

Record OS, desktop/compositor, GPU and driver. Use your own clips or `tests/fixtures` output.

**Opening**
- [ ] Double-click a video in the file manager / "Open With → Chobi" plays it
- [ ] With Chobi playing (also minimized, or behind a maximized file manager), double-click
      another video: it plays in the same window, which comes to the front; no second window;
      the first video resumes where it was when reopened
- [ ] Open Chobi from the app menu while it is running: the existing window comes forward
- [ ] `chobi --new-window file.mkv` opens a second window
- [ ] `chobi "path with spaces/ছবি ✓.mkv"` plays
- [ ] Drag a video from the file manager onto the window: it plays
- [ ] Drag a second video while playing: switches cleanly, old position remembered
- [ ] Drag a `.srt` onto a playing video: it loads as subtitle
- [ ] Hold a video over the start screen: an empty frame and "Drop to play"; move it away again: the
      pictures are back. A `.srt` or a folder changes nothing
- [ ] Resize the start screen slowly and quickly: the pictures follow smoothly, also at 150 % scaling
- [ ] O, Ctrl+O and the button on the start screen open the file dialog; cancelling does nothing

**Keys** (with no menu open)
- [ ] →/← seek exactly 5 s; at the start/end they stop at the boundary
- [ ] ↑/↓ change volume by 5; never above 100 or below 0
- [ ] Space toggles play/pause; holding it does not flicker
- [ ] Backspace while playing fullscreen: pauses, leaves fullscreen, minimizes; app still running
- [ ] Esc closes the player; reopening the video continues from the same spot
- [ ] F and Enter toggle fullscreen; M mutes; S toggles subtitles; A cycles audio tracks (OSD shows the name)
- [ ] Ctrl+Q quits; plain Q does nothing
- [ ] With the audio or subtitle menu open, arrow keys move in the menu, not the video
- [ ] Right-click, then rest the mouse on Audio, Subtitles, Speed and Picture: each submenu opens and
      stays open, in a window and in fullscreen, also near the right edge (GNOME Wayland above all)

**Queue**
- [ ] Drop five videos, then a folder with subfolders: they play in order; U shows them
- [ ] In the queue: drag rows up and down, also beyond the visible ones; shuffle, sort, remove, repeat;
      add videos and a folder
- [ ] Linux: mark several videos in the file manager and "Open With → Chobi": they make a queue

**Subtitle lines and style**
- [ ] A film with embedded and one with separate subtitles: Shift+→, Shift+← several times quickly; R, then
      Shift+→: the next line repeats
- [ ] Subtitles → Style: each colour and background, with Bangla text; as high as it goes, with the control
      bar shown

**Sound device and sleep timer**
- [ ] Audio → Audio device: headphones, speakers, HDMI; restart Chobi: still the same. Unplug it and open a
      video: there is sound, and a message
- [ ] Sleep timer: 15 minutes, and at the end of an episode: it pauses, nothing follows, and the computer
      goes to sleep when it is set to

**Next episode** (a folder with `Show S01E01.mkv`, `Show S01E02.mkv` and an unrelated video)
- [ ] N/Page Down and P/Page Up walk through the folder; at either end a message shows and the
      video keeps playing
- [ ] Play S01E01 to the end: the notice counts down over the blurred picture, then S01E02 plays,
      windowed and in fullscreen
- [ ] Again, with Cancel, ←, Space, a click on the seek bar, and minimizing: S01E02 doesn't start
- [ ] In the smallest window the notice fits above the controls
- [ ] On a slow network share, the window stays responsive while N looks for the next video

**Continue watching**
- [ ] Watch two videos for over 30 s each, close, open Chobi from the app menu: both are listed, newest
      first; a click continues at the right place
- [ ] The × removes one; "Forget saved positions" empties the list at once
- [ ] Double-click a video in the file manager: the list never flashes up
- [ ] With an unfinished video on an offline network share: the window opens and closes at once, and
      the other videos are listed

**Media keys** (GNOME, KDE Plasma, Windows 10/11)
- [ ] Play/pause key with Chobi in front: exactly one toggle. The same with another window in front,
      and with Chobi minimized
- [ ] Next, previous and stop keys; headphone buttons
- [ ] The desktop's media panel shows title, status and position; pause, skip and seek there work
- [ ] At the end of a video the panel shows it paused, and play starts it over
- [ ] Closing Chobi removes it from the panel

**Chapters and repeating a section**
- [ ] A film with chapters: marks, names over the seek bar and the Chapters menu match the film
- [ ] Ctrl+→ three times quickly lands three chapters on; Ctrl+← goes to the start of the chapter,
      again to the one before
- [ ] L, wait, L: the section repeats and shows on the seek bar. Click past it: playback goes on
- [ ] L, wait, L, V: a clip of just that section is in Videos/Chobi, playback doesn't stutter while it
      is saved, and it plays on a phone and in a messenger. Right-click while saving: it can be cancelled
- [ ] L near the end of an episode and again during the countdown: it repeats, no next episode

**Picture and window** (Windows first)
- [ ] T in a normal, a maximized and a fullscreen window: no black flash, Chobi stays above others; T
      again ends it
- [ ] I from a normal, a maximized and a fullscreen window: the mini player sits in the corner above
      the taskbar; I, F and a double-click each bring back what was before
- [ ] In the mini player: minimize and restore, next video of another shape, close. Again on a second
      monitor with different scaling
- [ ] W with a 21:9 film on a 16:9 screen and the other way round, with SRT, ASS and PGS subtitles,
      in and out of fullscreen
- [ ] Aspect ratio, zoom, rotation, brightness, contrast and deinterlacing go back to normal with the next
      video and come back with this one; fill screen stays
- [ ] A turned video with hardware decoding: upright on the screen, in C, in V and over the seek bar
- [ ] C several times quickly, on a film with a Bangla name, on a 10-bit film and on a stream; quit
      right after C
- [ ] With `Pictures/Chobi` read-only, C says that it could not save

**Sound and speed**
- [ ] A 5.1 film on stereo speakers: D during dialogue and during an explosion makes no gap, jump or
      distortion, also with +12 dB
- [ ] Restart Chobi: night mode is still on, the boost is off
- [ ] `[`, `]` and `\` on your keyboard layout

**Tracks and subtitles**
- [ ] A film with a `Subs` folder, and an episode with `Subs/<episode>/`, also from a network share
- [ ] Multi-audio MKV: menu lists language, codec, channels; switching keeps position
- [ ] Dual-audio film: pick the second language, open another dual-audio film: it starts in that
      language. Restart Chobi and open a third: same. A film without that language has sound too
- [ ] Folder with `Movie.srt`, `Movie.en.srt`, `Movie.bn.srt`, `Other.srt`: three listed, `Other` not
- [ ] Bangla subtitle renders with correct conjuncts (e.g. "বাংলা", "ক্ষ")
- [ ] Subtitles → Off, then S: subtitles come back
- [ ] X and Z move the subtitles by 0.1 s, holding repeats; open another video: the delay is gone
- [ ] + and - change the size on your keyboard layout (with and without Shift, and on the numpad);
      restart Chobi: the size is kept
- [ ] Subtitles menu: −, + and the round arrow change delay and size with the menu staying open, by
      mouse (also held down) and by keyboard (left, right, Enter)
- [ ] At 200% with the control bar shown, two-line subtitles stay above it
- [ ] ASS subtitles with signs over the picture: at 150% the dialogue grows, the signs don't move

- [ ] Second subtitle: at the top, below the title bar in fullscreen; S hides both; the next film with
      the same two languages shows both again
- [ ] A subtitle file typed in Bijoy next to the video, and one dropped onto the window: proper Bangla
- [ ] Bluetooth headphones: K or J until lips and sound match; open another video: still right

**Preview and frames**
- [ ] Move along the seek bar of a long film, quickly and slowly: the picture follows, playback doesn't
      stutter; also with 4K HEVC, from a network share, in fullscreen and at 150 % scaling
- [ ] `.` and `,` one by one and held down; Space plays on

**Bangla interface**
- [ ] Settings → Language → বাংলা: menus, tooltips, settings and messages change at once, nothing is
      cut off; back to English
- [ ] With the system in Bangla and a fresh profile, Chobi starts in Bangla

**Robustness**
- [ ] Random/garbage file: clear error, player still usable
- [ ] Partially downloaded MKV: plays the available part
- [ ] Unplug/replug a monitor, or move the window between monitors with different DPI
- [ ] Suspend and resume while paused, then continue playback

**Linux desktops** (what `tests/desktop` doesn't cover)
- [ ] KDE Plasma: the menu and its submenus open, stay, and close on a click in the window, on the title
      bar and on the desktop
- [ ] GNOME and Plasma: Ctrl+O shows the desktop's own file dialog, and the chosen video opens
- [ ] AppImage: "Add" in the bar; Chobi is in the app menu with its icon, and "Open with" opens a video.
      Move the file and start it once: the entry still works. Switch it off in the settings: it is gone
- [ ] Two monitors with different scaling: the menu opens at the mouse on both

**Screen stays on** (set the display to turn off after 1 minute, and sleep after 2 if possible)
- [ ] A video plays for 3 minutes without input: the display stays on. Pause it: the display turns
      off after a minute. Same at the end of a video, and after closing or killing Chobi
- [ ] An audio file plays for 3 minutes: the display turns off, the music goes on
- [ ] Windows: `powercfg /requests` (as administrator) lists `chobi.exe` under DISPLAY and SYSTEM
      only while a video plays; also try it with a screen saver switched on
- [ ] KDE Plasma: the battery icon's popup says Chobi blocks sleep and screen locking only while a
      video plays. GNOME: `gdbus call --session --dest org.gnome.SessionManager --object-path
      /org/gnome/SessionManager --method org.gnome.SessionManager.IsInhibited 8` is true only then
      (for an audio file, ask for 4)

**Settings** (⚙ button or right-click → Settings…)
- [ ] Watch a video past 30 s, close the app, reopen the same video: continues from there
- [ ] Turn "Resume…" off: the same video now starts from 0:00, and new positions aren't saved
- [ ] "Forget saved positions" clears them (reopen a resumed video: starts at 0:00)
- [ ] Rename a half-watched video, and move another to a different folder: both continue where they
      were
- [ ] A position not watched for more than 7 days is gone (edit the timestamp in `resume.tsv` to test)
- [ ] Set volume to 86 (slider), close the app, open another video: volume is 86
- [ ] Turn "Remember volume" off, restart: volume starts at 100

**UI**
- [ ] Controls auto-hide after about 2.5 s of playback without mouse movement, cursor hides; any mouse
      movement brings them back. Paused: the same in fullscreen, always visible in a window
- [ ] Click the fullscreen button and leave the mouse there: the bars hide within 5 s and stay away
- [ ] "Loading…" only appears for slow opens (network/slow disk), never as a flash
- [ ] Press and drag on the picture moves the window (windowed and maximized); a click or a
      double-click (fullscreen) does not move it; dragging on the control bar does not move it
- [ ] Control bar icons (play/pause, volume, audio, subtitles, fullscreen, settings) are clearly
      visible with both light and dark desktop themes, and sharp at 100 % and 200 % scaling
- [ ] Time left counts down, and played + left always equals the total
- [ ] Moving along the seek bar shows the time above it, also while dragging and in fullscreen, at
      100 % and 125 % scaling; it goes when the mouse leaves, and a click lands on the time shown
