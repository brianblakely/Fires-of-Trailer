# Packaged by writeShellApplication with errexit, nounset and pipefail.
project="$PWD/FiresOfTrailer.uproject"
[[ -f "$project" ]] || { echo "Run unreal-editor from the Fires of Trailer repository root." >&2; exit 1; }
version=$(jq -r .EngineAssociation "$project")
root="${UE_ROOT:-$PWD/.unreal/UE_$version}"
editor=Engine/Binaries/Linux/UnrealEditor

check_engine() {
    if [[ ! -x "$1/$editor" ]] ||
       ! jq -e --arg version "$version" '"\(.MajorVersion).\(.MinorVersion)" == $version' \
           "$1/Engine/Build/Build.version" >/dev/null; then
        echo "Expected Unreal Engine $version for Linux in $1." >&2
        echo "Set UE_ROOT or run unreal-editor --install /path/to/Epic-Linux.zip" >&2
        exit 1
    fi
}

if [[ ${1:-} == --install ]]; then
    [[ $# == 2 && -f $2 ]] || { echo "Usage: unreal-editor --install <Linux ZIP>" >&2; exit 1; }
    [[ ! -e "$root" ]] || { echo "Will not overwrite $root." >&2; exit 1; }
    mkdir -p "$(dirname "$root")"
    temp=$(mktemp -d "$root.tmp.XXXXXXXX")
    trap 'rm -rf -- "$temp"' EXIT
    bsdtar -xf "$2" -C "$temp"
    source_dir="$temp"
    # Some ZIPs put the entire installation inside a versioned directory.
    if [[ ! -d "$temp/Engine" ]]; then
        for dir in "$temp"/*; do
            if [[ -d "$dir/Engine" ]]; then source_dir="$dir"; break; fi
        done
    fi
    check_engine "$source_dir"
    mv -T "$source_dir" "$root"
    echo "Installed UE $version in $root."
    exit 0
fi

check_engine "$root"
unset PYTHONPATH PYTHONHOME
exec "$root/$editor" "$project" "$@"
