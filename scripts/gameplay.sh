#!/usr/bin/env bash
# Run from the repository root with ./nix-develop -c bash scripts/gameplay.sh
# Use --encode-only to reuse Saved/Reel.bgra and the game's stereo mix.
set -euo pipefail

if (( $# > 1 )) || [[ $# == 1 && $1 != --encode-only ]]; then
    echo "Usage: bash scripts/gameplay.sh [--encode-only]" >&2
    exit 2
fi
if [[ ${1:-} == --encode-only ]]; then
    python scripts/audio.py --check
else
    # build.sh checks the ElevenLabs bank before compiling.
    bash scripts/build.sh
    unreal-editor -game -unattended -nop4 -nosplash -RenderOffscreen -nosound \
        -windowed -ResX=1920 -ResY=1080 -ForceRes -NoVSync -ModelContextProtocolPort=8012 \
        -usefixedtimestep -fps=30 -AshCapture -AshGameplay -stdout -FullStdOutLogOutput
fi

frames=$((120 * 30))
if [[ ! -f Saved/Reel.bgra || ! -f Saved/Reel.pcm ]] ||
   (( $(stat -c %s Saved/Reel.bgra) != 1920 * 1080 * 4 * frames ||
      $(stat -c %s Saved/Reel.pcm) < 24000 * 4 * 120 )); then
    echo "Expected 3,600 frames at 1920x1080 and 120 seconds of stereo game audio." >&2
    exit 1
fi

master=Ashfall-Field-Run-HQ.mp4
email=Ashfall-Field-Run.mp4
work=$(mktemp -d Saved/.field-run.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
input=(ffmpeg -nostdin -v warning -y -filter_threads 3
       -f rawvideo -pixel_format bgra -video_size 1920x1080 -framerate 30 -i Saved/Reel.bgra)
audio=(-f s16le -ar 24000 -ac 2 -i Saved/Reel.pcm -map 0:v -map 1:a
       -af 'aresample=48000,volume=-2dB,alimiter=limit=.85:level=0:latency=1,afade=t=in:st=0:d=0.2,afade=t=out:st=119.6:d=0.4' -c:a aac)
# Convert full-range RGB once, then fade in video range. Frame 3599 is black.
finish='out_color_matrix=bt709:out_range=tv,format=yuv420p,fade=in:0:8,fade=out:3587:12'
tags=(-t 120 -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv
      -metadata 'title=Ashfall | Field Run | Gameplay' -movflags +faststart)

encode_master() {
    local -a source=("${input[@]}" "${audio[@]}" -vf "scale=1920:1080:$finish" -b:a 256k)
    # The Nix FFmpeg binary loads the host driver's CUDA and NVENC libraries
    # dynamically. Expose just these drivers, keeping the Nix runtime intact.
    local driver
    for driver in /run/opengl-driver/lib /usr/lib; do
        if [[ -f $driver/libcuda.so.1 && -f $driver/libnvidia-encode.so.1 ]]; then
            ln -s "$driver/libcuda.so.1" "$driver/libnvidia-encode.so.1" "$driver/libnvcuvid.so.1" "$work/"
            break
        fi
    done
    if ! LD_LIBRARY_PATH="$work${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
        "${source[@]}" -c:v h264_nvenc -preset p6 -tune hq -rc vbr -cq 16 -b:v 0 \
        -maxrate 55M -bufsize 110M -multipass fullres -rc-lookahead 32 \
        -spatial-aq 1 -temporal-aq 1 -bf 3 "${tags[@]}" "$work/$master"; then
        echo "NVENC unavailable or failed. Encoding the master with libx264." >&2
        "${source[@]}" -c:v libx264 -preset fast -crf 16 -threads:v 7 "${tags[@]}" "$work/$master"
    fi
}

encode_email() {
    # Lanczos retains the thin HUD strokes. Two-pass allocation reserves bits
    # for motion and fire. Allow for stereo AAC and MP4 overhead below 18 MB.
    local -a video=(-vf "scale=1280:720:flags=lanczos+accurate_rnd:$finish"
        -c:v libx264 -preset slow -threads:v 10 -x264-params aq-mode=3
        -passlogfile "$work/email")
    "${input[@]}" -map 0:v -an "${video[@]}" -b:v 1040k -pass 1 -t 120 -f null -
    local rate
    for rate in 1040k 985k; do
        "${input[@]}" "${audio[@]}" "${video[@]}" -b:v "$rate" -pass 2 -b:a 128k \
            "${tags[@]}" "$work/$email"
        if (( $(stat -c %s "$work/$email") < 18000000 )); then return 0; fi
    done
    echo "The email copy exceeds the 18 MB budget." >&2
    return 1
}

encode_master &
hq_pid=$!
encode_email &
mail_pid=$!
status=0
wait "$hq_pid" || status=$?
wait "$mail_pid" || status=$?
if (( status )); then exit "$status"; fi

# Promote both outputs only after checking video and audio lengths independently.
python - "$work/$master" "$work/$email" <<'PY'
import json
import pathlib
import subprocess
import sys

for path, size in zip(sys.argv[1:], [(1920, 1080), (1280, 720)]):
    meta = json.loads(subprocess.check_output([
        'ffprobe', '-v', 'error', '-show_streams', '-show_format', '-of', 'json', path]))
    video, audio = meta['streams']
    if ((video['width'], video['height']) != size or video['codec_name'] != 'h264'
            or video['avg_frame_rate'] != '30/1' or int(video['nb_frames']) != 3600
            or audio['codec_name'] != 'aac' or audio['channels'] != 2
            or any(float(track['duration']) != 120 for track in (video, audio, meta['format']))):
        raise SystemExit(f'Invalid gameplay export {path}')
    print(f"{pathlib.Path(path).name} | {size[0]}x{size[1]} | 120s | {meta['format']['size']} bytes")
PY
mv -f "$work/$master" "$work/$email" Saved/
