# Changelog

All notable changes to Chobi. The format follows [Keep a Changelog](https://keepachangelog.com),
and versions follow [Semantic Versioning](https://semver.org). `scripts/release.sh` turns the
"Unreleased" section into the next release's notes.

## [Unreleased]

## [0.9.0] - 2026-12-30

### Added
- **From one subtitle line to the next.** Shift+→ and Shift+← jump to the next and previous line. R
  repeats the current line until you press it again; go to another line meanwhile, and that one repeats.
- **Each video keeps its own settings.** The audio track, subtitle, subtitle delay, aspect ratio, zoom,
  rotation, brightness, contrast and deinterlacing come back with the video, for as long as its position
  is kept. "Resume videos from where you stopped" turns it off.
- **A queue.** Drop several videos or a folder, choose several in the file dialog, or name them on the
  command line, and they play one after another. U opens the queue: move, remove, add, shuffle, sort and
  repeat. A video that can't be played is skipped.
- **Rotate, brightness, contrast and deinterlace** in the Picture menu. Screenshots, clips and the preview
  over the seek bar are turned too.
- **Subtitle style.** Subtitles → Style: colour, a box behind the text, and how high it sits. Clips have
  it too.
- **Audio device** in the Audio menu. If the chosen one is gone, the sound goes to the system's.
- **Sleep timer** in the right-click menu: pauses after 15 to 90 minutes, or at the end of the video.
- **All shortcuts at a glance** with ? or F1.

### Changed
- **Scroll bars** look like the rest of Chobi.
- **The right-click menu fits on small screens:** its rows move together where there is little room.
- Saved positions are in a new format. 0.8.0 and older can't read it: going back to one of them starts
  with an empty list.

### Fixed
- **A subtitle picked right after opening a video stays.** With several subtitle files, a large one that
  was still loading could take its place.
- **Linux without PipeWire: Chobi no longer hangs now and then** when it opens a video. mpv could get stuck
  looking for PipeWire, on systems whose sound is only PulseAudio or ALSA.

## [0.8.0] - 2026-12-29

### Added
- **Preview over the seek bar.** Point at it and see the picture there before you jump. Settings can
  turn it off.
- **Chobi in Bangla.** Menus, settings and messages follow the system's language; Settings → Language
  chooses between English and Bangla.
- **Old Bangla subtitles.** Files typed in Bijoy (SutonnyMJ) are recognized and shown as proper Bangla
  instead of Latin gibberish. The file itself is not changed.
- **Two subtitles at once.** Subtitles → Second subtitle shows another language at the top of the
  picture. Chobi remembers it for later videos, and clips have both.
- **Audio delay (J and K)** for wireless headphones and speakers whose sound comes late, in steps of
  0.05 s, also in the Audio menu. It stays until Chobi is closed.
- **Frame by frame** with `,` and `.`, also in the Speed menu.
- **Linux: Chobi in the app menu and in "Open with"**, with its icon, also as an AppImage. It asks once;
  Settings can change it later. The entry goes on working after the file is moved or updated.
- **Linux: always on top with Wayland.** Settings → Allow always on top. It also puts the mini player
  in the corner. Chobi then runs through XWayland.

### Changed
- **A new start screen** instead of an empty frame: framed pictures, a button that opens a video, and
  "Continue watching" next to them. Hold a video over the window and it says "Drop to play".
- **A renamed or moved video keeps its position**, and stays in "Continue watching" when it is renamed
  within its folder.

### Fixed
- **A clip always has the audio track and subtitles of the moment you press V**, also right after
  choosing others.
- **Right after changing videos**, the audio and subtitle choices are never those of the video before.
- **Windows: the first screenshots are all saved**, also when C is pressed several times quickly.
- **Linux: a click outside always closes a menu.** On GNOME with Wayland it could stay open after a
  click on Chobi's title bar or, with a maximized window, on the bar at the top of the screen.
- **Shortcuts work with a Bangla keyboard layout**, and with others that have no Latin letters. The key
  counts that has the letter on a US keyboard.
- **Linux: a video opened while Chobi runs** brings the window to the front, also a minimized one.
- **AppImage: the desktop's own file dialog** opens videos and subtitles, instead of a plain one.
- **Linux: the title bar is dark** on GNOME with Wayland, like the rest of Chobi.
- **The picture is no longer black without a graphics card**, for example in a virtual machine.

## [0.7.2] - 2026-12-26

### Changed
- **Fewer things twice.** "Load subtitle file…" is in the Subtitles menu only, "Check for updates" in
  the settings only ("Check now"), and the bar at the top in fullscreen no longer has a button of its
  own to leave fullscreen: the control bar and the right-click menu have one. In the mini player, the
  right-click menu offers the way back once.

### Fixed
- **Submenus of the right-click menu open on GNOME with Wayland.** Audio, Subtitles, Speed, Chapters
  and Picture closed again as soon as the mouse opened them.

## [0.7.1] - 2026-12-26

### Added
- **Continue watching.** Open Chobi without a video and it lists the ones you haven't finished, with
  how much is left. Click one to go on where you stopped, or the × to take it off the list and
  forget its position. Settings can turn the list off.
- **Media keys.** Play/pause, stop, next and previous on keyboards and headphones work, also while
  another window is in front. The desktop's own media controls show what is playing and can pause,
  skip and seek: the media panel on Windows, and GNOME, KDE Plasma and others on Linux.
- **Chapters.** Marks on the seek bar, the chapter's name when you point at it, a Chapters list in
  the right-click menu, and Ctrl+→ and Ctrl+← for the next and previous chapter.
- **Repeat a section.** Press L where it starts and L again where it ends; L once more stops it.
- **Subtitles in a `Subs`, `Subtitles` or `Sub` folder** next to the video are found, including
  `2_English.srt` and a folder for each episode.
- **Fill screen (W)** cuts off the edges of the picture to get rid of black bars, for example with a
  wide film on a wide monitor. Subtitles stay visible.
- **A Picture menu** with other aspect ratios and zoom up to 300%. Both go back to normal with the
  next video.
- **Screenshots (C)** save the picture, with its subtitles, in the Chobi folder in your Pictures.
- **Clips (V):** save a part of a video as a video of its own, ready to share. Press L where it starts
  and L where it ends, watch it repeat, then press V. The clip starts and ends exactly there, has the
  audio track you hear and the subtitles you see, and goes to the Chobi folder in your Videos.
- **Mini player (I):** a small window in the corner of the screen. I, F or a double-click go back.
- **Always on top (T)** keeps Chobi above other windows (not on Wayland, which doesn't allow it).
- **Night mode (D):** quiet dialogue louder, loud scenes quieter. Chobi remembers it.
- **Volume boost** in the audio menu: up to +12 dB for quiet films, until you close Chobi.
- **Speed keys:** `[` slower, `]` faster, `\` normal.

### Changed
- **The bars also go away in fullscreen while a video is paused,** 2.5 seconds after the last mouse
  movement. Move the mouse to bring them back.
- Menus taller than the screen scroll instead of splitting into columns.
- Going back to 0.6 or older after this version forgets the saved positions: older versions can't
  read the new file.

### Fixed
- The bars also hide when the mouse rests on one of them, as it does after a click on the fullscreen
  button. They used to stay until it moved away.
- Closing Chobi, or switching to another video, right after opening one no longer forgets where you
  had stopped.
- Skipping quickly through videos no longer loses or mixes up where you had stopped, and a broken
  file you already left no longer disturbs the next one.
- "Load subtitle file…" stops the countdown to the next episode, so the subtitles go to the right one.
- Subtitle files named after more languages are found, such as `Movie.Croatian.srt`.
- In a live stream the arrow keys no longer stop working after a jump the stream refuses.
- An offline network drive can no longer keep Chobi from opening a video on computers with one
  processor core.
- The icon of a menu entry that is off no longer looks as if it were on.
- The title no longer shows the previous video's name while the next one is opening, and an error of
  the previous video no longer counts as one of the next.

## [0.6.0] - 2026-12-25

### Added
- **See the time before you click.** Point at the seek bar, or drag along it, and a small label
  above it shows the time at that spot.
- **Remembers your audio language.** Pick Hindi, English or Bangla once (A or the audio menu), and
  later videos start in that language when they have it, also after a restart. Videos without it
  start with their own default track. Picking a commentary or a track without a language changes
  nothing for later videos.
- **The screen stays on while a video plays,** and the computer doesn't go to sleep. Paused, at the
  end or without a video, both may turn off as usual. With music only the computer stays awake.
- **The next episode plays by itself.** At the end of an episode a small notice shows its name and
  counts down 5 seconds, with Play now and Cancel. It only happens when the file names show the
  same series and the next episode (`S01E03`, `1x03`, `Episode 3`, `পর্ব ৩`, `Show - 03`), never
  with unrelated films. Seeking back or Space stays with the current video. Settings can turn it
  off.
- **N or Page Down opens the next video in the folder, P or Page Up the previous one.** "Ep 2" comes
  before "Ep 10". Both are in the right-click menu too.
- **Fix subtitles that are out of sync:** Z shows them 0.1 s earlier, X 0.1 s later (up to a
  minute; hold the key to go faster). The next video starts at normal timing again.
- **Subtitle size:** + makes subtitles bigger, - smaller, from 50% to 200%. Chobi remembers the
  size. In styled (ASS) subtitles the dialogue changes size; signs placed over the picture stay as
  they are.
- Both are in the Subtitles menu too, with a button back to normal. The menu stays open while you
  adjust.

### Faster
- **Videos start sooner on Windows:** the first picture came about a quarter earlier on the laptop
  we tested (0.9 instead of 1.25 seconds). Chobi wakes the sound card while its window opens,
  instead of afterwards.
- **Large folders open faster.** Finding the next video or the subtitles among thousands of files
  takes a fraction of the time (3,000 episodes: 11 instead of 56 ms).
- Chobi uses a little less memory and fewer threads: parts of mpv it never used are switched off.
- A drive that doesn't answer (offline network share, sleeping disk) no longer holds up closing
  Chobi.

### Security
- Text inside a video file, such as its title, is always shown as plain text. A prepared title
  could make Chobi load a picture from a network address when you pointed at it.
- A playlist disguised as a video, or a video that refers to other files, no longer makes Chobi open
  those.
- Updates are downloaded into a private folder with a random name before they are installed, and
  downloads that are larger than announced stop right away. They are still signed and checked as
  before.
- On shared Linux computers, only you can read your saved positions.
- On Windows, Chobi doesn't load program libraries lying next to a video. The Linux build has more
  of the compiler's protections switched on.

### Fixed
- **A full disk during an update no longer breaks Chobi.** The incomplete download was installed;
  now the installed version stays and a message says what went wrong.
- Checking for updates during a download no longer disturbs the download. Old downloaded
  installers are removed.
- Memory used by the right-click menus is freed. Each opening kept a little until Chobi closed.
- `&` in the names of audio and subtitle tracks is shown in the menus.
- **The next video always starts playing.** It opened paused when the previous one had ended or was
  paused, for example with Backspace.
- Opening a folder or a missing file stops the video that was playing. It used to keep playing
  behind the "Cannot play" message.
- The mouse wheel changes the volume over the seek bar too.
- The Windows installer offers "Open with → Chobi" for `.h264`, `.hevc`, `.ivf` and `.y4m` too.
- Clicking the audio track that is already playing can no longer make the next video start with the
  wrong track or without sound.
- An audio commentary you picked no longer carries over to the next video.
- Clicking the subtitle that is already shown can no longer leave the next video without its
  subtitles.

## [0.5.0] - 2026-12-25

### Changed
- **A new dark look.** The controls, fullscreen title bar, update notice and messages now float
  over the picture as frosted glass that blurs what is behind them, with new icons and a clean new
  font (Geist). On narrow windows the control bar uses two rows, so nothing gets squeezed.
- **Redesigned right-click menu:** large Open and Fullscreen buttons on top, then Audio, Subtitles
  and Speed with their current choice shown next to them.
- The audio, subtitle and speed menus open above the control bar, and Settings is a dark panel
  with switches.
- Plain-text subtitles use the bundled Anek Bangla font (Bangla and Latin) and move up while the
  control bar is shown, so it doesn't cover them.
- The Windows installer now offers the desktop shortcut switched on.
- **Going in and out of fullscreen is animated on Windows**, like maximizing, whether by Enter, F,
  double-click or a button. The video keeps playing meanwhile. Windows' “Animation effects” setting
  turns it off.
- The start screen is plain, without text or a logo.

### Fixed
- **The Chobi logo shows on Windows:** on `chobi.exe`, the installer, the desktop and Start menu
  shortcuts, the taskbar, the window, "Installed apps" and video files opened with Chobi. They all
  had a blank default icon.
- **The AppImage starts on a default Ubuntu 26.04 desktop.** It needed three small packages
  (`libopengl0`, `libva-x11-2`, `libva-wayland2`) that Ubuntu doesn't install by itself.
- The play button shows Pause as soon as a video starts, not only after the first pause.
- Opening a video while Chobi is running no longer sometimes opens a second Chobi window as well
  (Windows).
- **No more black flash on Windows** just after entering fullscreen, when leaving it or when a menu
  opens over it. The graphics driver took over the whole display each time.

## [0.4.0] - 2026-10-30

### Added
- **A title bar in fullscreen.** Moving the mouse shows a bar at the top with the video's title
  and Minimize, Exit fullscreen and Close buttons. It hides together with the control bar.
- **Enter toggles fullscreen**, like F (the numpad Enter too). Leaving fullscreen returns the
  window to how it was, maximized or not.
- Settings shows who made Chobi next to the version.

### Fixed
- **Control bar buttons no longer vanish on hover.** Windows drew a light box behind the white
  icons; hovered buttons now get a soft highlight instead.

## [0.3.0] - 2026-10-30

### Added
- **Time left** on the control bar, next to the total length: `−1:19:38 / 1:32:12`. Played and
  left always add up to the total.
- **Move the window by dragging the picture**, not only the title bar.
- **Backspace** pauses, leaves fullscreen and minimizes (what Esc used to do).
- **One window for all videos.** A video opened while Chobi is running (double-click in the file
  manager, "Open With", the command line) plays in that window, which comes to the front, even
  from minimized or behind the file manager. `--new-window` opens a separate window.

### Changed
- **5-second skips (← →) are instant, like mpv.** They used to land exactly 5 s away, which
  meant decoding every frame from the previous keyframe first: 110–350 ms per press on movies
  with 10 s keyframe gaps. They now do what mpv's arrow keys do and jump to a nearby keyframe in
  the direction of the key, so a skip can go a few seconds past 5 s. The on-screen time shows
  where playback really landed. Key press to new picture on screen: about 15–28 ms (stock mpv:
  about 35–44 ms). Clicking the seek bar is still exact.
- **Holding ← or → repeats like mpv:** after 200 ms, then 40 skips a second, whatever the
  desktop's key repeat is set to (GNOME waits 500 ms), so holding a key covers about twice the
  ground in the first second it used to.
- **No more frame-late skips on Wayland.** Chobi no longer waits for the compositor inside every
  buffer swap. After a skip, the on-screen time's own repaint could make the new picture wait an
  extra screen refresh, and holding a key kept the app busy waiting. Playback smoothness is
  unchanged; 60 fps video drops fewer frames.
- Opening a second video no longer opens a second window (see "One window" above).
- **Esc now closes the player.** With Resume on, the video continues from there next time.
- **New control bar icons.** Audio and subtitles are icons instead of words, and every button
  uses one drawn icon set that stays sharp at any scaling and readable with dark desktop themes
  (some themes drew the old play, volume and fullscreen icons dark on the dark bar).

### Fixed
- **Dragging the seek bar jumped back** to where the drag started when you let go. A drag now
  stays where you drop it, and a click seeks once instead of twice. Like mpv's controls: click
  for an exact jump, drag to scrub.
- **A covered or minimized window no longer stalls playback.** Every video frame waited 200 ms
  for a repaint that never came, so skips took 250–400 ms and video fell behind until the window
  was visible again.

## [0.2.0] - 2026-10-29

### Added
- **Automatic updates.** Chobi checks GitHub once a day for a new release (can be turned off in
  Settings, or "Check now"). Update information is signed with the project's Ed25519 key and
  every download is checked against it. The Linux AppImage and the Windows installer version update
  themselves and restart into the same video at the same position; other installs get a
  download link.
- **Release packages:** Linux AppImage (x86_64), Windows installer (per user, no administrator
  rights, registers "Open with") and a portable Windows zip.
- **Settings window** (⚙ on the control bar, or right-click → Settings…).
- **Resume where you stopped** can be turned on/off, with "Forget saved positions". A position is
  kept for 7 days after the video was last watched and is removed when the video is deleted.
- **Remember volume** between videos and sessions.

### Fixed
- Windows build: find libmpv correctly in MSYS2 (pkg-config reports MSYS-style paths).
- Build with Qt 6.8 (Debian 13).

## [0.1.0] - 2026-10-29

### Added
- First version: libmpv + Qt 6 Widgets player for Linux and Windows. It plays practically every
  format FFmpeg decodes, with hardware decoding (VA-API zero-copy on Linux), the specified keyboard
  shortcuts, drag and drop, "Open With", strict automatic subtitle matching (Bangla and
  English), multiple audio tracks, and clear errors for broken files.
