# Known limitations

## Platform

- **Windows is only partly verified on real hardware.** The automated tests, playback and hardware
  decoding ran on one Windows 11 laptop (Intel Iris Xe). Drag-and-drop and file associations still
  need the manual checklist.
- **Windows hardware decoding copies frames back to system memory** (`d3d11va-copy`), because
  mpv's OpenGL render API has no zero-copy D3D11 interop without ANGLE. A D3D11 render-API
  surface is planned once mpv 0.42 is released (see the ADR). Expect higher CPU use for 4K on
  Windows until then.
- **Wayland and minimize:** Backspace asks the compositor to minimize the window. GNOME and KDE
  honour this; some compositors (e.g. Sway, tiling setups) ignore minimize requests. Playback is
  still paused first, and the app never quits on Backspace.
- **Wayland, hidden windows:** while the window is minimized, fully covered or on another
  workspace, video frames are skipped instead of drawn (audio and seeking carry on normally).
  Qt only notices a covered window after about 100 ms, so the first frame or seek right after
  covering it can take up to 200 ms.
- **Keeping the screen on, Linux:** Chobi asks the desktop over D-Bus (GNOME, KDE Plasma, Cinnamon,
  MATE, Xfce, or the desktop portal). Bare compositors such as Sway offer none of these services,
  so there an idle daemon (e.g. swayidle) can still turn the screen off during a video.
- **Keeping the screen on, Windows:** the display and the computer stay on, but Windows doesn't
  promise that this also stops a screen saver, if you have set one.
- One video at a time, in one window. A video opened while Chobi is running replaces the current one in the same window
  (`--new-window` opens another window).
- **Dragging from a maximized file manager:** clicking in the file manager brings it in front of
  Chobi, so there may be nothing of Chobi left to drop onto, and on GNOME Wayland an app can't
  keep itself on top. Double-click the video instead (it plays in the open Chobi window), or drag
  it to the top-left corner and hold it over Chobi's preview until Chobi comes forward.
- **X11 startup feedback:** handing a video to the running Chobi doesn't end the launcher's
  "starting" feedback, so on X11 the busy cursor may show for a few seconds. Wayland is
  unaffected.

## Queue

- It is gone when Chobi closes or restarts into an update. There are no playlist files to save, and those
  of others (`.m3u8`) can't be put in it.
- **Windows:** several videos opened together from the Explorer reach Chobi one by one, so only the last
  one plays. Drop them on the window instead, or choose them with O.
- A folder is searched six levels deep, without hidden files, and a queue holds up to 5000 videos.
- Opening one video by itself ends the queue. Videos opened together replace it; "Add videos…" adds.

## Rendering and formats

- Embedded playback uses mpv's legacy `vo_gpu` renderer on every render-API path: **no Dolby
  Vision profile 5 reshaping (colours are wrong) and no HDR passthrough**; HDR10/HLG are
  tone-mapped to SDR.
- No DRM (Widevine, PlayReady, FairPlay, AACS/BD+), no DVD/Blu-ray menus.
- AV1 and VVC are software-decoded on GPUs without those decoders (e.g. AMD Renoir); 4K AV1
  then needs a fast CPU.
- MP4/MOV files whose index (`moov` atom) is at the end cannot play until fully downloaded;
  partial MKV/TS files play up to the downloaded part.
- Video files that refer to other files (MKV ordered chapters with linked segments, MOV reference
  files) play only what they contain themselves. Following such references would let a downloaded
  file open others.
- No youtube-dl/yt-dlp integration (by design: no helper processes).

## Audio language

- Chobi remembers one audio language, the last one picked, for all videos.
- Commentary tracks are recognized by their title ("Commentary", "Commentaire"…), because mpv
  doesn't report the container's commentary flag. An untitled one counts as normal audio.
- Audio tracks without a language tag can't be matched. A picked one stays selected only for
  following files with the same tracks, and until Chobi is closed.

## Subtitles

- Besides the video's own folder, only a `Subs`, `Subtitles` or `Sub` folder in it is searched, and a
  folder with the video's name inside that one.
- Subtitles named only by their language (`English.srt`) are used when the folder holds a single
  video, or when they are in a folder with the video's name.
- Bijoy/SutonnyMJ "ASCII" Bangla is converted in subtitle files (SRT, WebVTT, ASS/SSA), not in tracks
  inside a video. A file with only a few words of it may not be recognized.
- The second subtitle is shown at the top, without the styles of an ASS/SSA file. Picture subtitles
  (Blu-ray PGS, DVD) can't be second.
- Language tags in filenames must be ISO 639-1/639-2 codes or common English names
  (`Movie.en.srt`, `Movie.ben.srt`, `Movie.Bangla.srt`). Other tags are deliberately rejected so an
  unrelated file is never picked.
- Subtitle size in styled (ASS/SSA) files applies to dialogue only. mpv guesses which lines are signs
  placed over the picture (they have a position or move), so an unusual script can be guessed wrong.
- Colour and background apply to subtitles without a style of their own (SRT, WebVTT). Styled ones
  (ASS/SSA) and picture subtitles keep theirs.
- **Going from line to line** needs text subtitles, and a file or stream that can seek. Of subtitles inside
  the video mpv knows only what it has read: right after a jump, the line before may still be unknown, and
  a line more than about 30 seconds ahead isn't found.
- A subtitle loaded by hand from another folder doesn't come back with its video.
- Picture subtitles (Blu-ray PGS, DVD) grow from their middle, so at large sizes they can reach the
  edge of the picture or the control bar, and look soft.
- Inside Flatpak (when available), the sandbox may hide sibling subtitle files unless the
  package grants host read access.

## Sound

- Chobi notices that the chosen audio device is gone when it can't be opened, not while it is being
  unplugged: what happens then is up to the system.
- Linux: Chobi looks for PipeWire once, when it starts. If PipeWire starts later, the sound takes the way
  through PulseAudio or ALSA until Chobi is started again.
- Volume boost without night mode can distort loud scenes.
- Night mode also raises background noise in quiet scenes.
- Chobi can't measure how late wireless headphones are: set the audio delay by ear. It is forgotten
  when Chobi closes.

## Chapters and repeating a section

- With very many chapters the seek bar shows only some of the marks. The Chapters menu lists all.
- A section can't be repeated in streams that can't seek freely, such as live streams. It is at least
  1 second long and is forgotten when another file opens.

## Picture, screenshots and mini player

- On Wayland, programs can't keep themselves on top or choose their place: the mini player opens where
  the desktop puts it, below other windows. Settings → Allow always on top changes both, from the next
  start. Chobi then runs through XWayland. On GNOME its title bar is then as light or dark as the
  desktop's own setting, and with a scaled screen the picture may be less sharp.
- Without a graphics card the picture is scaled with a simple filter, which is a little less sharp.
- The preview over the seek bar shows the last keyframe before that place, which can be some seconds
  earlier in videos with few keyframes. HDR videos look pale in it. Streams and files with an unusual
  extension have none, nor does a window too small for it.
- Going back a frame takes a moment: mpv decodes from the keyframe before.
- Screenshots have the video's own size, turned as you see it, without fill screen or zoom.
- Deinterlacing is off until you turn it on for a video. With hardware decoding it depends on what the
  driver offers.
- Zoom always goes to the middle of the picture.

## Clips

- A clip is encoded again (H.264, stereo AAC), so saving takes a while: longer for 4K. Closing Chobi
  before it is done cancels it, and one clip is saved at a time.
- It has the video's own size and shape, normal speed and volume: fill screen, zoom, another aspect
  ratio, brightness, contrast, night mode and volume boost don't change it. Rotation, deinterlacing and
  the style of the subtitles do.
- HDR videos stay HDR in the clip, but with 8 bits, and look pale where HDR isn't supported.
- Subtitles that are visible become part of the picture. Hide them (S) before pressing V for a clip
  without them.
- If the source stops early, such as a partial download, or its subtitle file is gone, no clip is saved.
- Builds whose FFmpeg has no libx264, such as Fedora's `ffmpeg-free`, can't save clips.

## Media keys and controls

- If another player is active as well, the system decides which one gets the media keys.
- Windows may show "Unknown app" next to the media controls for the portable version, which has no
  Start menu entry.
- On Wayland, bringing Chobi forward from the desktop's media controls may only mark its window as
  wanting attention.
- Media keys have not been tried with real keyboards and headphones on every platform yet.

## Next episode

- Only the video's own folder is searched: seasons in separate folders don't follow each other.
- Names that say too little, such as `03.mkv`, `Show 3.mkv` or `Show Part 3.mkv`, never play by
  themselves, because films are named like that too. N and P still work.
- If an episode is missing in the folder, nothing plays by itself; N opens the next file there is.
- An unfinished download that ends early is not followed by the next episode.

## Packages and updates

- The AppImage needs glibc 2.41+ (it is built on Debian 13). Ubuntu 24.04 LTS and older can't
  run it.
- Packages are large (AppImage about 115 MB, Windows installer of similar size) because they bundle
  Debian's or MSYS2's full FFmpeg (including encoders Chobi never uses). A slim, pinned
  libmpv/FFmpeg build is planned.
- The Windows installer and in-app update have not yet been tested on a real Windows PC (CI
  only). The installer is not code-signed yet, so SmartScreen shows a warning.
- The portable Windows zip and distribution packages don't update themselves; they show a
  download link.

## Sleep timer

- It pauses the video; it doesn't turn the computer off. Once paused, the computer may go to sleep as
  usual. The timer is gone when Chobi closes.

## Resume positions

- Saved positions last 7 days after the video was last watched, then they are removed.
- A renamed or moved video is recognized by its size and a part of its content. Files under 64 KiB
  aren't, nor are videos last watched with 0.7.2 or older until they are played again.
- A deleted video looks the same as a moved one, so its position (without its name or place) is kept
  until the 7 days are over, or until "Forget saved positions".
- A video moved to another folder leaves "Continue watching" until you open it there.
- The start screen lists only videos that are there right now. One on an unplugged drive shows up
  again the next time Chobi starts with the drive connected.
- Videos last watched with 0.6 or older show no progress until they are played again: their length
  wasn't saved.
- If a video's whole folder is missing at start (unplugged USB drive, offline network share),
  its position is kept (it may come back) and only the 7-day expiry applies.

## Resources

- Idle memory is about 130 MB PSS on the reference machine, mostly the GPU driver stack (see
  benchmarks). The original 80 MB target was not met.
