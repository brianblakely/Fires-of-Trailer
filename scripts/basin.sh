#!/usr/bin/env bash
set -euo pipefail

run=-AshBasinRun
title='Free Roam'
output=assets/video/Ashfall-Free-Roam.mp4
if [[ ${1:-} == --pilots ]]; then
  run=-AshPilotsRun
  title='Roll Call and the Painted Road'
  output=assets/video/Ashfall-Pilots.mp4
  shift
fi
case "$*" in
  "")
    bash scripts/build.sh
    unreal-editor -game -unattended -nop4 -nosplash -RenderOffscreen -nosound \
      -windowed -ResX=1920 -ResY=1080 -ForceRes -NoVSync -ModelContextProtocolPort=8012 \
      -usefixedtimestep -fps=30 -AshCapture "$run" -stdout -FullStdOutLogOutput
    ;;
  --encode-only) python scripts/audio.py --check ;;
  *) echo 'Usage: bash scripts/basin.sh [--pilots] [--encode-only]' >&2; exit 2 ;;
esac

if (( $(stat -c %s Saved/Reel.bgra) != 1920 * 1080 * 4 * 2100 || $(stat -c %s Saved/Reel.pcm) < 24000 * 4 * 70 )); then
  echo "Expected 2,100 frames and 70 seconds of game audio" >&2
  exit 1
fi
mkdir -p assets/video
ffmpeg -nostdin -y -v warning \
  -f rawvideo -pixel_format bgra -video_size 1920x1080 -framerate 30 -i Saved/Reel.bgra \
  -f s16le -ar 24000 -ac 2 -i Saved/Reel.pcm -map 0:v -map 1:a \
  -vf 'scale=1920:1080:out_color_matrix=bt709:out_range=tv,format=yuv420p,fade=in:0:6,fade=out:2076:23' \
  -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv \
  -c:v libx264 -threads 8 -preset veryfast -crf 18 \
  -af 'aresample=48000,volume=-2dB,alimiter=limit=.85:level=0:latency=1,afade=t=in:st=0:d=0.12,afade=t=out:st=69.15:d=0.85' \
  -c:a aac -b:a 224k -t 70 -movflags +faststart \
  -metadata "title=Ashfall | $title" "$output"
ffmpeg -nostdin -v error -xerror -i "$output" -f null -
ffprobe -v error -show_entries stream=codec_name,width,height,avg_frame_rate,channels,duration,nb_frames -of compact "$output"
