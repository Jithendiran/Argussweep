#!/bin/bash
# run-app-tour.sh BUILD_FOLDER PICTURE_FOLDER [page... | part PART PARTS]   or: run-app-tour.sh BUILD_FOLDER PICTURE_FOLDER clicks [group 0|1|2|3]
#   or: ... steady [PART PARTS]   new readings change numbers and nothing else
#   or: ... states [processes|services|window|devices|unlock]...   every menu, dialog and tab, with a picture of each
#   or: ... screenshots   the pictures of docs/screenshots/, with invented hardware and programs (tests/mock/)
#   or: ... sweep units|layout   every view in every set of units, or at every size (about 10 minutes)
# FONT_SIZE=14: with this size of the desktop's font in place of your own.
# ADMIN=allow|deny|cancel|missing: what the person answers to "Unlock" (a stand-in helper, only on the private bus).
# Opens the app's pages on an invisible KDE screen and a private bus. Your desktop and your settings are not touched.
set -Eeuo pipefail
build=$(realpath "$1"); pictures=$(realpath -m "$2"); shift 2
mkdir -p "$pictures"
config=$(mktemp -d); trap 'rm -rf -- "$config"' EXIT
# The same colours, fonts and icons as your desktop.
cp "${XDG_CONFIG_HOME:-$HOME/.config}/kdeglobals" "$config/" 2>/dev/null || true
export XDG_CONFIG_HOME=$config
if [[ -n ${FONT_SIZE:-} ]]; then
    touch "$config/kdeglobals"
    sed -i -E '/^(font|menuFont|toolBarFont|smallestReadableFont)=/d' "$config/kdeglobals"
    printf '\n[General]\nfont=Noto Sans,%s,-1,5,400,0,0,0,0,0\n' "$((FONT_SIZE))" >>"$config/kdeglobals"
fi
# A bus that starts nothing by itself: no portals or other desktop parts that would outlive the test.
cat > "$config/bus.conf" <<'CONF'
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
CONF
export BUILD=$build PICTURES=$pictures PAGES="$*" ADMIN=${ADMIN:-}
# kwin_wayland runs with extra rights, so Linux removes this setting on the way: passed on under another name.
export TEST_LIBRARIES=${LD_LIBRARY_PATH:-}
rm -f "$pictures/result"
limit=160; [[ $PAGES != clicks* ]] || limit=240; [[ $PAGES != steady* ]] || limit=180; [[ $PAGES != states* ]] || limit=420
screen=(--width 1300 --height 850); [[ $PAGES != sweep* ]] || { limit=1200; screen=(--width 2000 --height 1100); }
export SCREEN="${screen[*]}"
timeout --kill-after=5 "$limit" dbus-run-session --config-file="$config/bus.conf" -- bash -c '
    "$BUILD/service/argussweepd" & service=$!
    helper=
    case $ADMIN in allow|deny|cancel) "$BUILD/tests/helper_with_test_polkit" "$ADMIN" & helper=$! ;; esac
    trap "kill $service $helper 2>/dev/null" EXIT
    # The tests take pictures of the whole invisible screen, to see menus and the blur
    # behind them, and move its pointer.
    KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 kwin_wayland --virtual $SCREEN --no-lockscreen --no-global-shortcuts --socket argussweep-tour-$$ \
        --exit-with-session "$BUILD/tests/tour-session.sh"' >"$pictures/kwin.log" 2>&1 || true
cat "$pictures/tour.log"
exit "$(cat "$pictures/result" 2>/dev/null || echo 1)"
