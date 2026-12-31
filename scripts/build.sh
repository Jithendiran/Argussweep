#!/bin/bash
# Build Argussweep.  INSTANCE=Devel builds a copy that runs beside the installed one; STAGE_DIR=DIR installs into DIR.
. "$(dirname "$0")/common.sh"
need cmake; need ninja
cmake -S "$REPO" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr -DARGUSSWEEP_BUILD_TESTS=OFF \
    "-DARGUSSWEEP_INSTANCE=$INSTANCE" || missing "something CMake names above" build-deps.txt
cmake --build "$BUILD_DIR" --parallel "$JOBS"
if [[ -n $STAGE_DIR ]]; then DESTDIR=$STAGE_DIR cmake --install "$BUILD_DIR" >/dev/null; fi
