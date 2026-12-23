#!/usr/bin/env bash
set -euo pipefail
bash scripts/build.sh
exec unreal-editor -game -nosplash "$@"
