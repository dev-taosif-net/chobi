#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Generates the test-media corpus with ffmpeg (nothing binary is committed).
# Usage: generate.sh OUTDIR
#
# Every clip is tiny (160x90 or 320x180, a few seconds) so the corpus builds in seconds.
# A clip whose encoder is missing from the local ffmpeg is skipped, and the test that needs
# it reports SKIP instead of failing.
set -uo pipefail

out="${1:?usage: generate.sh OUTDIR}"
mkdir -p "$out"
cd "$out" || exit 1

stamp=".generated-v11"
[[ -f "$stamp" ]] && exit 0

ff() { ffmpeg -nostdin -hide_banner -loglevel error -y "$@"; }
try() {  # try NAME ffmpeg-args...: keep going if this encoder/muxer isn't available
  local name="$1"; shift
  if ! ff "$@" 2>"$name.log"; then
    echo "skip $name: $(head -c 200 "$name.log")" >&2
    rm -f "$name"
  fi
  rm -f "$name.log"
}

SRC_V=(-f lavfi -i "testsrc2=size=320x180:rate=25")
SMALL_V=(-f lavfi -i "testsrc2=size=160x90:rate=25")
SRC_A=(-f lavfi -i "sine=frequency=440:sample_rate=48000")

# --- Tier 1: main playback clip (keyframe every second for seek tests) ---------------------
try h264_aac.mp4 "${SRC_V[@]}" "${SRC_A[@]}" -t 12 -c:v libx264 -preset veryfast \
  -pix_fmt yuv420p -g 25 -c:a aac -b:a 96k -shortest h264_aac.mp4

# --- Keyframes only at 0, 10 and 20 s, like a downloaded movie (arrow-key seek tests) -------
try long_gop.mp4 "${SRC_V[@]}" "${SRC_A[@]}" -t 30 -c:v libx264 -preset veryfast \
  -pix_fmt yuv420p -x264-params keyint=250:scenecut=0 -c:a aac -b:a 96k -shortest long_gop.mp4

# --- Chapters: a Bangla title, one without a title, one with characters menus treat specially ---
printf ';FFMETADATA1\n' > chapters.txt
chapter() {  # chapter START_MS END_MS [TITLE]
  printf '[CHAPTER]\nTIMEBASE=1/1000\nSTART=%s\nEND=%s\n' "$1" "$2" >> chapters.txt
  if [[ $# -gt 2 ]]; then printf 'title=%s\n' "$3" >> chapters.txt; fi
}
chapter 0 3000 "Intro"
chapter 3000 6500 "সোনার বাংলা"
chapter 6500 9000
chapter 9000 12000 "Q&A <b>end</b>"
if [[ -f h264_aac.mp4 ]]; then
  for ext in mkv mp4; do
    try "chapters.$ext" -i h264_aac.mp4 -i chapters.txt -map 0 -map_chapters 1 -c copy "chapters.$ext"
  done
fi

# --- Multiple audio tracks: eng stereo AAC, ben 5.1 AC-3 (titled), untagged mono Opus ------
try multi_audio.mkv "${SRC_V[@]}" \
  -f lavfi -i "sine=frequency=440:sample_rate=48000" \
  -f lavfi -i "aevalsrc=sin(330*2*PI*t)|sin(440*2*PI*t)|sin(550*2*PI*t)|0.1*sin(60*2*PI*t)|sin(660*2*PI*t)|sin(770*2*PI*t):channel_layout=5.1:sample_rate=48000" \
  -f lavfi -i "sine=frequency=880:sample_rate=48000" \
  -t 12 -map 0:v -map 1:a -map 2:a -map 3:a \
  -c:v libx264 -preset veryfast -pix_fmt yuv420p -g 25 \
  -c:a:0 aac -ac:a:0 2 -c:a:1 ac3 -c:a:2 libopus -ac:a:2 1 \
  -metadata:s:a:0 language=eng -metadata:s:a:1 language=ben -metadata:s:a:1 "title=Bangla dub" \
  -shortest multi_audio.mkv

# --- Remembered audio language: English first and default, Hindi in different roles -----------
dub() {  # dub NAME "LANGUAGE|TITLE|CHANNELS"...: a short clip with these audio tracks
  local name="$1" args=() maps=(-map 0:v) meta=() i=0 language title channels spec; shift
  for spec in "$@"; do
    IFS='|' read -r language title channels <<<"$spec"
    args+=("${SRC_A[@]}"); maps+=(-map "$((i + 1)):a")
    meta+=("-metadata:s:a:$i" "language=$language" "-metadata:s:a:$i" "title=$title" "-ac:a:$i" "$channels")
    i=$((i + 1))
  done
  try "$name" "${SMALL_V[@]}" "${args[@]}" -t 4 "${maps[@]}" -c:v libx264 -preset veryfast \
    -pix_fmt yuv420p -c:a aac "${meta[@]}" -shortest "$name"
}
dub dubs.mkv "eng||2" "hin|Director's Commentary|2" "hin|Stereo|2" "hin|Surround|6"
dub dub_region.mkv "eng||2" "hi-IN||2"
dub commentary_only.mkv "eng||2" "hin|Commentary|2"

# --- Format coverage (one small clip per container/codec family) ---------------------------
try hevc.mkv "${SMALL_V[@]}" -t 2 -c:v libx265 -x265-params log-level=error -pix_fmt yuv420p hevc.mkv
try hevc10.mkv "${SMALL_V[@]}" -t 2 -c:v libx265 -x265-params log-level=error -pix_fmt yuv420p10le hevc10.mkv
try vp9.webm "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -c:a libopus -shortest vp9.webm
try av1.mkv "${SMALL_V[@]}" -t 2 -c:v libsvtav1 -preset 12 av1.mkv
try mpeg2.ts "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v mpeg2video -c:a ac3 -shortest mpeg2.ts
try mpeg2.vob "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v mpeg2video -c:a ac3 -shortest -f vob mpeg2.vob
try mpeg4.avi "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v mpeg4 -c:a libmp3lame -shortest mpeg4.avi
try wmv2.wmv "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v wmv2 -c:a wmav2 -shortest wmv2.wmv
try flv1.flv "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v flv -c:a libmp3lame -ar 44100 -shortest flv1.flv
try theora.ogv "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v libtheora -c:a libvorbis -shortest theora.ogv
try prores.mov "${SMALL_V[@]}" "${SRC_A[@]}" -t 2 -c:v prores_ks -c:a pcm_s16le -shortest prores.mov
try h263.3gp -f lavfi -i "testsrc2=size=176x144:rate=15" "${SRC_A[@]}" -t 2 -c:v h263 -c:a aac -ar 16000 -ac 1 -shortest h263.3gp
try mjpeg.avi "${SMALL_V[@]}" -t 2 -c:v mjpeg mjpeg.avi
try ffv1.nut "${SMALL_V[@]}" -t 2 -c:v ffv1 ffv1.nut
try dnxhd.mxf -f lavfi -i "testsrc2=size=1920x1080:rate=25" -t 1 -c:v dnxhd -b:v 36M -pix_fmt yuv422p dnxhd.mxf

# --- Interlaced, as from television: a box that moves between the two halves of each frame ----
try interlaced.mkv -f lavfi -i "color=black:size=320x180:rate=50,format=yuv420p" \
  -f lavfi -i "color=white:size=60x120:rate=50,format=yuv420p" \
  -filter_complex "[0][1]overlay=x='mod(n*6,260)':y=30,tinterlace=interleave_top,setfield=tff" -t 4 \
  -c:v mpeg2video -q:v 2 -flags +ildct+ilme interlaced.mkv

# --- Clips: filmed with the phone held upright; 10 bits and an odd size ---------------------------
if [[ -f h264_aac.mp4 ]]; then
  try turned.mp4 -display_rotation 90 -i h264_aac.mp4 -t 3 -c copy turned.mp4
fi
try rgb.mkv -f lavfi -i "testsrc2=size=1280x720:rate=25" -t 1.5 -c:v ffv1 -pix_fmt gbrp rgb.mkv
if [[ -f h264_aac.mp4 ]]; then  # 12 s of pictures, 5 s of sound
  try short_sound.mkv -i h264_aac.mp4 -t 5 -i h264_aac.mp4 -map 0:v -map 1:a -c copy short_sound.mkv
fi
try odd10.mkv -f lavfi -i "testsrc2=size=161x91:rate=25" -t 2 -c:v ffv1 -pix_fmt yuv444p10le odd10.mkv

# --- Night mode: 5 s of quiet "speech" (noise in syllables), 5 s of loud, 5 s of quiet ---------
quiet_loud() {  # quiet_loud NAME AUDIO-FILTER
  try "$1" "${SMALL_V[@]}" -f lavfi -i "anoisesrc=color=pink:sample_rate=48000:seed=1:amplitude=0.5" \
    -t 15 -c:v libx264 -preset veryfast -pix_fmt yuv420p -g 25 -c:a pcm_f32le -shortest \
    -af "highpass=f=150,lowpass=f=5000,tremolo=f=4:d=0.8,volume='if(between(t,5,10),6,0.4)':eval=frame,$2" "$1"
}
quiet_loud quiet_loud.mkv "aformat=channel_layouts=stereo"
quiet_loud quiet_loud_51.mkv "pan=5.1|c0=c0|c1=c0|c2=c0|c3=0.5*c0|c4=0.5*c0|c5=0.5*c0,adelay=0|37|71|0|113|151"

# --- Sound only: a song with its album cover, which FFmpeg presents as a video track ----------
try cover.jpg "${SMALL_V[@]}" -frames:v 1 -update 1 -pix_fmt yuvj420p cover.jpg
try cover.mp3 "${SRC_A[@]}" -i cover.jpg -map 0:a -map 1:v -t 4 -c:a libmp3lame -c:v copy \
  -disposition:v attached_pic cover.mp3

# --- Subtitles next to a video with a Unicode + spaces name ---------------------------------
base="ছবি টেস্ট ✓ Movie"
if [[ -f h264_aac.mp4 ]]; then
  cp h264_aac.mp4 "$base.mp4"
fi
printf '1\n00:00:00,500 --> 00:00:04,000\nআমার সোনার বাংলা\n\n2\n00:00:05,000 --> 00:00:09,000\nআমি তোমায় ভালোবাসি\n' > "$base.bn.srt"
printf '1\n00:00:00,500 --> 00:00:04,000\nMy golden Bengal\n' > "$base.en.srt"
cat > "$base.ass" <<'EOF'
[Script Info]
ScriptType: v4.00+
PlayResX: 320
PlayResY: 180

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Default,Noto Sans Bengali,20,&H00FFFFFF,&H000000FF,&H00000000,&H00000000,0,0,0,0,100,100,0,0,1,1,0,2,10,10,10,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: 0,0:00:00.50,0:00:04.00,Default,,0,0,0,,{\b1}বাংলা{\b0} and English
EOF
printf 'WEBVTT\n\n00:00.500 --> 00:04.000\nHello\n' > "$base.vtt"
# Embedded subtitles.
if [[ -f h264_aac.mp4 ]]; then
  try two_subs.mkv -i h264_aac.mp4 -i "$base.en.srt" -i "$base.bn.srt" -map 0 -map 1 -map 2 -c copy -c:s srt \
    -metadata:s:s:0 language=eng -metadata:s:s:1 language=ben two_subs.mkv
  try one_sub.mkv -i h264_aac.mp4 -i "$base.bn.srt" -map 0 -map 1 -c copy -c:s srt \
    -metadata:s:s:0 language=ben one_sub.mkv
fi

# Lines with pauses between them, one of 13 s; also inside a video, where mpv knows only what it has read.
: > lines.srt
line() { printf '%s\n00:00:%s --> 00:00:%s\n%s\n\n' "$1" "$2" "$3" "$4" >> lines.srt; }
line 1 01,000 02,000 "One"
line 2 03,000 04,000 "Two"
line 3 05,000 05,600 "Three"
line 4 06,000 07,000 "Four"
line 5 20,000 21,000 "Five"
line 6 25,000 26,000 "Six"
if [[ -f long_gop.mp4 ]]; then
  try lines.mkv -i long_gop.mp4 -i lines.srt -map 0 -map 1 -c copy -c:s srt -metadata:s:s:0 language=eng lines.mkv
fi

printf '1\n00:00:00,500 --> 00:00:04,000\nunrelated\n' > "Unrelated.srt"
printf '1\n00:00:00,500 --> 00:00:04,000\nunrelated\n' > "$base Part2.srt"
# Legacy encoding: Windows-1252 "Café" (0xE9).
printf '1\n00:00:00,500 --> 00:00:04,000\nCaf\xe9 cr\xe8me\n' > cp1252.srt

# --- Broken / unusual inputs ----------------------------------------------------------------
head -c 65536 /dev/urandom > garbage.mkv
: > empty.mp4
if [[ -f h264_aac.mp4 ]]; then
  size=$(wc -c < h264_aac.mp4)
  head -c $((size * 40 / 100)) h264_aac.mp4 > truncated.mp4  # moov atom is at the end: unplayable
fi
if [[ -f multi_audio.mkv ]]; then
  size=$(wc -c < multi_audio.mkv)
  head -c $((size * 60 / 100)) multi_audio.mkv > truncated.mkv  # partial download: plays what exists
fi

touch "$stamp"
echo "fixtures ready in $out"
