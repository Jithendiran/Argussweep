#!/bin/bash
# accuracy.sh BUILD_FOLDER [SCRATCH_FOLDER]: compares what the monitor service reports with what Linux's own tools and
# files say at the same moment, with some load made for the purpose (a busy processor thread, a steady file writer, a
# program holding memory, a silent sound, a few seconds of every processor thread busy and a slow download from
# deb.debian.org). Runs beside everything else, on a private bus.
# SCRATCH_FOLDER must be on a real drive (not /tmp, which is memory); about 150 MB are written there and removed.
set -Eeuo pipefail
build=$(realpath "$1")
scratch=$(mktemp -d -p "${2:-$build}" accuracy.XXXXXX); trap 'rm -rf -- "$scratch"' EXIT
here=$(dirname "$(realpath "$0")")
SERVICE=$build/service/argussweepd CTL=$build/cli/argussweepctl SCRATCH=$scratch HERE=$here \
    timeout --kill-after=5 180 dbus-run-session -- bash -c '
    "$SERVICE" >/dev/null 2>&1 & service=$!
    trap "kill $service 2>/dev/null" EXIT
    sleep 0.5
    python3 -I "$HERE/accuracy.py" "$CTL" "$SCRATCH"'
