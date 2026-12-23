#!/usr/bin/env bash
set -eu
python scripts/audio.py --check
root="${UE_ROOT:-$PWD/.unreal/UE_5.9}"
exec bash "$root/Engine/Build/BatchFiles/Linux/Build.sh" FiresOfTrailerEditor Linux Development \
    "-Project=$PWD/FiresOfTrailer.uproject" -NoHotReloadFromIDE -MaxParallelActions=5 "$@"
