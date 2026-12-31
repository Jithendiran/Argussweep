# Shared by scripts/*.sh. Works in a plain clone. Never uses sudo.
#   BUILD_DIR (build/)  OUT_DIR (dist/)  JOBS  INSTANCE (name of a second copy, e.g. Devel)  STAGE_DIR (install tree)
# Exit codes: 0 done, 1 failed, 3 something is missing on this computer (the message says what to install).
set -Eeuo pipefail
REPO=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
BUILD_DIR=${BUILD_DIR:-$REPO/build}
OUT_DIR=${OUT_DIR:-$REPO/dist}
JOBS=${JOBS:-$(nproc)}
INSTANCE=${INSTANCE:-}
STAGE_DIR=${STAGE_DIR:-}
packages() { grep -vE '^[[:space:]]*(#|$)' "$REPO/scripts/$1" | tr '\n' ' '; }
# missing WHAT LIST: says what is not there and how to install it, then ends.
missing() { echo "Missing: $1" >&2; echo "Install what is needed with:  sudo apt install $(packages "$2")" >&2; exit 3; }
# need PROGRAM: ends when a program is not installed.
need() { command -v "$1" >/dev/null || missing "$1" build-deps.txt; }
