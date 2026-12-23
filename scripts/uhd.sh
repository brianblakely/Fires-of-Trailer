#!/usr/bin/env bash
# Native 2160p frame readback from the packaged game, at 30 simulation ticks per second.
set -euo pipefail
stage=Saved/Releases/Linux
raw="$stage/FiresOfTrailer/Saved"
out=Saved/Ashfall-Cinderfall-4K.mp4
python scripts/audio.py --check
if [[ ${1:-} != --encode-only ]]; then
    if [[ ! -x "$stage/FiresOfTrailer.sh" ]]; then
        echo "Build the standalone game with scripts/package.sh first." >&2
        exit 1
    fi
    "$stage/FiresOfTrailer.sh" -unattended -nop4 -nosplash -RenderOffscreen -nosound \
        -windowed -ResX=3840 -ResY=2160 -ForceRes -NoVSync -usefixedtimestep -fps=30 \
        -AshCapture -stdout -FullStdOutLogOutput
fi
if [[ $(stat -c %s "$raw/Reel.bgra") != "$((3840*2160*4*3210))" || $(stat -c %s "$raw/Reel.pcm") -lt 10272000 ]]; then
    echo "The 4K capture is incomplete." >&2
    exit 1
fi
codec=(-c:v libx265 -crf 16 -preset fast -x265-params pools=10)
if [[ ${NVENC:-0} == 1 ]]; then
    codec=(-c:v hevc_nvenc -preset p6 -tune hq -rc vbr -cq 16 -b:v 0 -maxrate 96M -bufsize 192M)
fi
ffmpeg -nostdin -v warning -y -f rawvideo -pixel_format bgra -video_size 3840x2160 -framerate 30 \
    -i "$raw/Reel.bgra" -f s16le -ar 24000 -ac 2 -i "$raw/Reel.pcm" \
    -map 0:v -map 1:a -af 'aresample=48000,alimiter=limit=.87:level=0:latency=1,afade=t=out:st=105.8:d=1.2' \
    -vf 'fade=in:0:12,fade=out:3180:30,scale=out_color_matrix=bt709,format=yuv420p' \
    "${codec[@]}" -tag:v hvc1 -colorspace bt709 -color_primaries bt709 -color_trc bt709 \
    -c:a aac -b:a 256k -t 107 -movflags +faststart -metadata title='Ashfall | Cinderfall | 4K standalone game capture' "$out"
ffprobe -v error -show_entries format=duration,size:stream=codec_name,width,height,nb_frames "$out"
