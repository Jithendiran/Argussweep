#!/bin/bash
# A second copy of Argussweep beside any installed one: its own D-Bus name, title and settings. Close the window to stop.
# It runs on your real desktop and reads your real computer. Nothing is installed.
#   scripts/start.sh [--page processes]
# NO_BUILD=1 STAGE_DIR=DIR uses a copy that was built already.
# "Unlock" needs the installed package: the helper that runs as root works only from the system's own folders.
. "$(dirname "$0")/common.sh"
INSTANCE=${INSTANCE:-Devel}
STAGE_DIR=${STAGE_DIR:-$REPO/build-devel/stage}
if [[ ${NO_BUILD:-0} != 1 ]]; then
    for p in $(packages run-deps.txt); do
        dpkg-query -W -f '${Status}' "$p" 2>/dev/null | grep -q 'ok installed' || missing "$p" run-deps.txt
    done
    INSTANCE=$INSTANCE STAGE_DIR=$STAGE_DIR BUILD_DIR=$REPO/build-devel bash "$REPO/scripts/build.sh"
fi
root=$STAGE_DIR/usr
[[ -x $root/bin/argussweep ]] || { echo "No built copy in $STAGE_DIR" >&2; exit 1; }
name=io.github.jithendiran.Argussweep.Monitor1.$INSTANCE
entry=${XDG_RUNTIME_DIR:?no desktop session}/dbus-1/services/$name.service
wrapper=$STAGE_DIR/service.sh
# Makes the session bus read its list of services again.
reload() { busctl --user --quiet call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ReloadConfig; }
# Takes the service of this start away: its entry on the bus and its process.
clean() { rm -f -- "$entry"; pkill -f -- "^$root/libexec/argussweepd" || true; reload || true; }
trap clean EXIT; trap 'exit 130' INT TERM HUP
# D-Bus starts the service, so the search paths this script was given go into a small wrapper.
{
    echo '#!/bin/bash'
    for v in LD_LIBRARY_PATH XDG_DATA_DIRS; do [[ -z ${!v:-} ]] || printf 'export %s=%q\n' "$v" "${!v}"; done
    printf 'exec %q\n' "$root/libexec/argussweepd"
} > "$wrapper"
mkdir -p "$(dirname "$entry")"
printf '[D-BUS Service]\nName=%s\nExec=/bin/bash %s\n' "$name" "$wrapper" > "$entry"
reload
XDG_DATA_DIRS=$root/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share} "$root/bin/argussweep" "$@"
