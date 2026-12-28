#!/usr/bin/env bash
# A video of the whole game played on the GBA, in mGBA, with its sound: the demo ROM
# (build/demo.gba, GBA_DEMO) plays it by the autopilot the PC simulator's `play` mode plays it by
# (../native/wanderyn/autopilot.h), on the GBA's own clock (src/demo_gba.h), and lite-godot's mgba_run.c
# records every screen at the GBA's 59.73 a second and all the sound, as a capture card would.
#
#   tools/demo.sh [OUT.mp4]        (from gba; `make demo` runs it)
#
# OUT defaults to build/demo.mp4. Needs ffmpeg with libx264. The video is the 240 x 160 screen
# tripled (nearest neighbour). The run's log, build/demo.txt, has the autopilot's goal each second,
# and how many frames it made a screen late.
set -euo pipefail
cd "$(dirname "$0")/.."

out=${1:-build/demo.mp4}
B=build
make -s $B/demo.gba $B/mgba_run

rec=$B/demo
rm -rf "$rec" && mkdir -p "$rec"
$B/mgba_run $B/demo.gba "$rec" 1000000 \
	"ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb0 -s 240x160 -framerate 16777216/280896 -i - \
	 -vf scale=720:480:flags=neighbor -c:v libx264 -preset slow -pix_fmt yuv420p -crf 22 $rec/video.mp4" > $B/demo.txt
grep 'frames in\|the autopilot:' $B/demo.txt

ffmpeg -loglevel error -y -i "$rec/video.mp4" -f s16le -ar 48000 -ac 2 -i "$rec/sound.s16" \
	-c:v copy -c:a aac -b:a 160k -shortest "$out"
rm -rf "$rec"
echo "wrote $out ($(( $(wc -c < "$out") / 1048576 )) MB); the run's log is $B/demo.txt"
