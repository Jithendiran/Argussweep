#!/bin/bash
# Check descriptions and notes, then build the test programs with the memory and undefined-behaviour checkers and run them.
# The app itself, on an invisible screen: tests/run-app-tour.sh (README.md, "Tests").
. "$(dirname "$0")/common.sh"
need cmake; need ninja; need dbus-run-session
"$REPO/scripts/check-comments.py"
"$REPO/scripts/check-notes.sh"
cmake -S "$REPO" -B "$BUILD_DIR-tests" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DARGUSSWEEP_BUILD_TESTS=ON -DARGUSSWEEP_SANITIZE=ON \
    || missing "something CMake names above" build-deps.txt
cmake --build "$BUILD_DIR-tests" --parallel "$JOBS"
if [[ -z ${XDG_RUNTIME_DIR:-} ]]; then XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; fi
ctest --test-dir "$BUILD_DIR-tests" -j4 --output-on-failure
