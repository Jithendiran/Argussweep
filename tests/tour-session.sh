#!/bin/bash
# Runs inside the invisible screen of run-app-tour.sh.
export QT_QPA_PLATFORM=wayland QT_QPA_PLATFORMTHEME=kde
[ -z "${TEST_LIBRARIES:-}" ] || export LD_LIBRARY_PATH=$TEST_LIBRARIES
export XDG_DATA_DIRS=$BUILD/data:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}   # the names of our notifications
export MALLOC_PERTURB_=165   # freed memory is filled with rubbish: using it afterwards fails at once
# The administrator's part of the app talks to the stand-in helper, or to none.
[[ -z $ADMIN && $PAGES != screenshots ]] || export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS
if [[ $PAGES == screenshots ]]; then
    "$BUILD/tests/app_screenshots" "$PICTURES" >"$PICTURES/tour.log" 2>&1
elif [[ $PAGES == sweep* ]]; then
    # shellcheck disable=SC2086
    "$BUILD/tests/app_sweep" "$PICTURES" ${PAGES#sweep} >"$PICTURES/tour.log" 2>&1
elif [[ $PAGES == states* ]]; then
    # shellcheck disable=SC2086
    "$BUILD/tests/app_states" "$PICTURES" ${PAGES#states} >"$PICTURES/tour.log" 2>&1
elif [[ $PAGES == clicks* ]]; then
    # shellcheck disable=SC2086
    "$BUILD/tests/app_clicks" ${PAGES#clicks} >"$PICTURES/tour.log" 2>&1
elif [[ $PAGES == steady* ]]; then
    # shellcheck disable=SC2086
    "$BUILD/tests/app_steady" "$PICTURES" ${PAGES#steady} >"$PICTURES/tour.log" 2>&1
else
    # shellcheck disable=SC2086
    "$BUILD/tests/app_tour" "$PICTURES" $PAGES >"$PICTURES/tour.log" 2>&1
fi
echo $? > "$PICTURES/result"
