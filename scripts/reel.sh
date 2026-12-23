#!/usr/bin/env bash
# Capture 6,420 game ticks. The stereo bus contains the score and effects.
set -euo pipefail
width=1920
height=1080
out=Saved/Ashfall-Cinderfall.mp4
rate=(-crf 17 -maxrate 1170k -bufsize 2260k)
format='fps=30,scale=1280:720:flags=lanczos,fade=in:0:12,fade=out:3180:30,format=yuv420p'
if [[ ${MASTER:-0} == 1 ]]; then
    out=Saved/Ashfall-Cinderfall-HQ.mp4
    rate=(-crf 16 -maxrate 45M -bufsize 90M)
    format='fade=in:0:24,fade=out:6360:60,format=yuv420p'
fi
if [[ ${1:-} != --encode-only ]]; then
    bash scripts/build.sh
    unreal-editor -game -unattended -nop4 -nosplash -RenderOffscreen -nosound \
        -windowed "-ResX=$width" "-ResY=$height" -ForceRes -NoVSync -ModelContextProtocolPort=8012 \
        -usefixedtimestep -fps=60 -Ash60 -AshCapture
else
    python scripts/audio.py --check
fi
if [[ $(stat -c %s Saved/Reel.bgra) != "$((width*height*4*6420))" || $(stat -c %s Saved/Reel.pcm) -lt 10272000 ]]; then
    echo "Incomplete capture or incorrect viewport size" >&2
    exit 1
fi
ffmpeg -nostdin -v warning -y -f rawvideo -pixel_format bgra -video_size "${width}x${height}" -framerate 60 \
    -i Saved/Reel.bgra -f s16le -ar 24000 -ac 2 -i Saved/Reel.pcm \
    -map 0:v -map 1:a -af 'aresample=48000,alimiter=limit=.87:level=0:latency=1,afade=t=out:st=105.8:d=1.2' \
    -vf "$format" \
    -c:v libx264 -preset fast "${rate[@]}" -threads 8 \
    -c:a aac -b:a 160k -t 107 -movflags +faststart -metadata title='Ashfall | Cinderfall | In-engine reel' "$out"
ffprobe -v error -show_entries format=duration,size:stream=codec_name,width,height,nb_frames "$out"
