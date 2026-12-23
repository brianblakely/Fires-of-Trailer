#!/usr/bin/env bash
# From the repository root run ./nix-develop -c scripts/package.sh
# Use --skip-editor-build when the Development editor target is already current.
set -euo pipefail

project="$PWD/FiresOfTrailer.uproject"
engine="${UE_ROOT:-$PWD/.unreal/UE_5.9}/Engine"
archive="$PWD/Saved/Releases"
logs="$PWD/Saved/Logs/Package"
build="$engine/Build/BatchFiles"
launcher="$archive/Linux/FiresOfTrailer.sh"

if [[ ! -f "$project" || ! -x "$build/RunUAT.sh" ]]; then
    echo "Run from the project root with Unreal Engine 5.9 installed or UE_ROOT set." >&2
    exit 1
fi
python scripts/audio.py --check
case "$*" in
    "") bash scripts/build.sh -WaitMutex ;;
    --skip-editor-build) test -f Binaries/Linux/libUnrealEditor-FiresOfTrailer.so ;;
    *) echo "Usage: scripts/package.sh [--skip-editor-build]" >&2; exit 2 ;;
esac

unset PYTHONPATH PYTHONHOME
export uebp_LogFolder="$logs/AutomationTool"
mkdir -p "$uebp_LogFolder" "$archive"

# Compile the standalone target separately to bound parallelism. Development
# retains the in-game verification log, including the final pass/fail marker.
bash "$build/Linux/Build.sh" FiresOfTrailer Linux Development "-Project=$project" \
    -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=4 "-Log=$logs/GameBuild.log"

# With the engine installed under the project, Zen otherwise puts ue.projectstore
# under FiresOfTrailer/.unreal/... instead of at the root expected by IoStore.
# Stage the built targets and cook inputs in a separate project tree.
if [[ $(realpath "$engine") == "$PWD/"* ]]; then
    mkdir -p Saved/PackageWork
    cookroot=$(mktemp -d "$PWD/Saved/PackageWork/cook.XXXXXXXX")
    trap 'rm -rf -- "$cookroot"' EXIT
    cp -a --reflink=auto "$project" Config Content Source Binaries "$cookroot/"
    project="$cookroot/FiresOfTrailer.uproject"
fi

# The level is populated by native code. The map references none of the
# runtime-loaded shapes, so include them alongside DefaultGame.ini's Foundry,
# Kestrel and Mix content. File-based animation metadata and PCM use UE's VFS.
bash "$build/RunUAT.sh" BuildCookRun "-project=$project" \
    -nocompileuat -installed -nop4 -utf8output -unattended \
    -platform=Linux -clientconfig=Development -skipbuildeditor -skipbuild \
    -cook -map=/Game/Ashfall "-cookdir=$engine/Content/BasicShapes" \
    -pak -stage -archive "-archivedirectory=$archive" -nodebuginfo

# Verify assets that the cooker cannot infer from a map dependency. A missing
# prop or sound can leave a playable build, so check the staged manifest too.
manifest="$archive/Linux/Manifest_UFSFiles_Linux.txt"
check_asset() {
    if ! grep -Fq "$1"$'\t' "$manifest"; then
        printf 'Missing cooked asset %s\n' "$1" >&2
        exit 1
    fi
}
for shape in Cube Sphere Cylinder; do
    check_asset "Engine/Content/BasicShapes/$shape.uasset"
done
for asset in Content/Ashfall.umap Content/Mix/Dialogue.tsv Content/Foundry/*.uasset \
             Content/Kestrel/parts.txt Content/Kestrel/*.uasset Content/Mix/*.pcm; do
    check_asset "FiresOfTrailer/$asset"
done

# Exercise the packaged map, movement, contracts and save-independent campaign.
test -x "$launcher"
timeout 180 "$launcher" -AshVerify -nullrhi -nosound -unattended \
    -usefixedtimestep -fps=30 -stdout -FullStdOutLogOutput \
    "-abslog=$logs/Standalone.log" | tee "$logs/FlightTest.log"
grep -Fq 'FLIGHT TEST PASS' "$logs/FlightTest.log"
printf 'Standalone Linux game ready at %s\n' "$launcher"
