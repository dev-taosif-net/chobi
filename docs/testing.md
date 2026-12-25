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
| `test_subtitle_finder` | Spec examples, deterministic order, unrelated files rejected, Unicode/spaces, flags (`forced`, `sdh`), case handling |
| `test_language`, `test_track_label` | Language-tag parsing and comparison (`hi`, `hin`, `hi-IN`), labels with missing metadata |
| `test_audio_choice` | Remembered audio language: which picks count, when a pick may carry over to the next file, never a commentary |
| `test_resume_store`, `test_time_format` | Resume policy, 7-day expiry boundary and refresh, v1→v2 file migration, file format, time display, time left (played + left = total) |
| `test_main_window` | Real window (offscreen) + fake engine: keys, Backspace/minimize, Esc and Ctrl+Q close (position saved), time-left label, the time shown over the seek bar is the one a click seeks to (four window sizes, stays inside, hides with the bar), a later launch plays in this window and un-minimizes it, drag-and-drop of a Bangla/space/`%` path, subtitle discovery, file switching, error display, resume on/off, position saved on switch, forget positions, 7-day expiry (fake clock), deleted / replaced / unplugged-drive videos, deleted-while-playing, volume remembered on close (and not when off), audio language remembered when picked (key and menu) and kept by untagged tracks, commentaries and other windows, the screen kept on only while playing, settings file round trip, settings dialog, next/previous video, next-episode countdown and everything that stops it, subtitle delay and size keys and menu, size remembered |
| `test_seek_slider` | A click seeks exactly once, a drag scrubs by keyframe, the time under the mouse is what a click there seeks to |
| `test_awake` | When the screen or the computer must stay on: only while playing; sound (also with an album cover) needs only the computer |
| `test_wake_lock` | Linux: requests and releases against fake desktop services on a private D-Bus session bus (skipped without `dbus-run-session`): service order and fallback, paused before the reply, no bus, no service. Windows: the real execution state of the thread |
| `test_single_instance` | Hand-off to the running Chobi over a real local socket: Unicode path and activation token round trip, no server fails fast (< 1 s), a second server never takes over, a crash's leftover socket is replaced, silent connections are dropped |
| `test_mpv_engine` | Real libmpv headless: 16-clip format matrix, 3 audio tracks with metadata, switching without reload, start in the remembered language, no stale track or silence after a file switch, exact seeks, end-of-file, resume start, external subtitles on a Unicode path, subtitle delay reset with the next file and size kept, no subtitle leak across rapid switches, legacy encoding, broken files, partial download, 100-switch memory growth |
| `test_episodes` | Natural file order (Bangla digits too), episode numbers read from names, films/years/resolutions/codecs not mistaken for episodes, what plays next (copies, seasons, gaps) |
| `test_next_episode` | Real window + real libmpv headless: the end of an episode offers and plays the next one, Space replays, ← goes back |

CI also runs the suite under AddressSanitizer + UndefinedBehaviorSanitizer on Linux.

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
- [ ] O and Ctrl+O open the file dialog; cancelling does nothing

**Keys** (with no menu open)
- [ ] →/← seek exactly 5 s; at the start/end they stop at the boundary
- [ ] ↑/↓ change volume by 5; never above 100 or below 0
- [ ] Space toggles play/pause; holding it does not flicker
- [ ] Backspace while playing fullscreen: pauses, leaves fullscreen, minimizes; app still running
- [ ] Esc closes the player; reopening the video continues from the same spot
- [ ] F and Enter toggle fullscreen; M mutes; S toggles subtitles; A cycles audio tracks (OSD shows the name)
- [ ] Ctrl+Q quits; plain Q does nothing
- [ ] With the audio or subtitle menu open, arrow keys move in the menu, not the video

**Next episode** (a folder with `Show S01E01.mkv`, `Show S01E02.mkv` and an unrelated video)
- [ ] N/Page Down and P/Page Up walk through the folder; at either end a message shows and the
      video keeps playing
- [ ] Play S01E01 to the end: the notice counts down over the blurred picture, then S01E02 plays,
      windowed and in fullscreen
- [ ] Again, with Cancel, ←, Space, a click on the seek bar, and minimizing: S01E02 doesn't start
- [ ] In the smallest window the notice fits above the controls
- [ ] On a slow network share, the window stays responsive while N looks for the next video

**Tracks and subtitles**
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

**Robustness**
- [ ] Random/garbage file: clear error, player still usable
- [ ] Partially downloaded MKV: plays the available part
- [ ] Unplug/replug a monitor, or move the window between monitors with different DPI
- [ ] Suspend and resume while paused, then continue playback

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
- [ ] Delete a video that has a saved position, restart Chobi: its line is gone from `resume.tsv`
- [ ] A position not watched for more than 7 days is gone (edit the timestamp in `resume.tsv` to test)
- [ ] Set volume to 86 (slider), close the app, open another video: volume is 86
- [ ] Turn "Remember volume" off, restart: volume starts at 100

**UI**
- [ ] Controls auto-hide after about 2.5 s of playback without mouse movement, cursor hides; any mouse
      movement brings them back; paused = always visible
- [ ] "Loading…" only appears for slow opens (network/slow disk), never as a flash
- [ ] Press and drag on the picture moves the window (windowed and maximized); a click or a
      double-click (fullscreen) does not move it; dragging on the control bar does not move it
- [ ] Control bar icons (play/pause, volume, audio, subtitles, fullscreen, settings) are clearly
      visible with both light and dark desktop themes, and sharp at 100 % and 200 % scaling
- [ ] Time left counts down, and played + left always equals the total
- [ ] Moving along the seek bar shows the time above it, also while dragging and in fullscreen, at
      100 % and 125 % scaling; it goes when the mouse leaves, and a click lands on the time shown
