#!/usr/bin/env bash
# Side-by-side visual review. Keep the reference and output outside packaged content.
set -euo pipefail
ref="${1:-$HOME/Videos/trailer.mp4}"
take="${2:-Saved/Ashfall-Cinderfall-HQ.mp4}"
out="${3:-Saved/Cinderfall-Review.jpg}"
for path in "$ref" "$take"; do
    if [[ ! -f $path ]]; then echo "Missing input $path" >&2; exit 1; fi
done
font=$(fc-match -f '%{file}' monospace)
samples=(12 27 42 54 60 62 80 100 102)
# Each row uses the same timestamp in both movies. No tracking, cropping or retiming.
{
    for t in "${samples[@]}"; do
        stamp=$(printf '%02d.%02d' "$((t/60))" "$((t%60))")
        ffmpeg -nostdin -loglevel error -threads 3 -ss "$t" -i "$ref" -threads 3 -ss "$t" -i "$take" \
            -filter_complex "[0:v]scale=560:315:flags=lanczos,format=rgb24,setsar=1,pad=564:315:0:0:color=0x10151a[a]; \
              [1:v]scale=560:315:flags=lanczos,format=rgb24,setsar=1[b]; \
              [a][b]hstack,pad=1220:321:72:0:color=0x10151a, \
              drawtext=fontfile='$font':text='$stamp':fontsize=16:x=10:y=149:fontcolor=0xa8b1b3" \
            -frames:v 1 -f rawvideo -pixel_format rgb24 -
    done
} | ffmpeg -nostdin -loglevel error -f rawvideo -pixel_format rgb24 -video_size 1220x321 -i - \
        -vf "tile=1x${#samples[@]},pad=iw:ih+78:0:60:color=0x10151a, \
        drawtext=fontfile='$font':text='REFERENCE    /    TRAILER':fontsize=18:x=72:y=21:fontcolor=0xd7e0e8, \
        drawtext=fontfile='$font':text='ASHFALL    /    CINDERFALL':fontsize=18:x=636:y=21:fontcolor=0xffb353" \
        -frames:v 1 -q:v 2 -y "$out"
echo "Review sheet $out"
