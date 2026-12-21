#!/usr/bin/env bash
# A video of the whole game played on the PC simulator: its autopilot (main.cpp's play mode)
# walks the island and the cathedral by the keys, through the story, the fights and the credits,
# and every frame is encoded at the calculator's 30 fps.
#
#   sim/demo.sh [OUT.mp4]        (from cg50; `make demo` runs it)
#
# OUT defaults to build/demo.mp4. Needs ffmpeg with libx264. The video is the 396 x 224 view
# doubled (nearest neighbour), at CRF 26: under 30 MB for the four minutes or so.
set -euo pipefail
cd "$(dirname "$0")/.."

out=${1:-build/demo.mp4}
B=build
make -s $B/cg50_sim $B/island_le.bin $B/island_hulls_le.bin $B/cathedral_le.bin $B/cathedral_hulls_le.bin $B/resources_le.res

frames=$B/demo
rm -rf "$frames" && mkdir -p "$frames"
SIM_EVERY_FRAME=1 SIM_LOG_EVERY=10 $B/cg50_sim $B/island_le.bin $B/island_hulls_le.bin \
	$B/cathedral_le.bin $B/cathedral_hulls_le.bin $B/resources_le.res "$frames" play > $B/demo.txt
tail -1 $B/demo.txt # how many frames, and when the cathedral was entered

ffmpeg -loglevel error -y -framerate 30 -i "$frames/video%05d.ppm" -vf "scale=792:448:flags=neighbor" \
	-c:v libx264 -preset slow -pix_fmt yuv420p -crf 26 "$out"
rm -rf "$frames"
echo "wrote $out ($(( $(wc -c < "$out") / 1048576 )) MB); the run's log is $B/demo.txt"
