#!/bin/bash
# Build Argussweep as a Debian package in OUT_DIR. MAINTAINER sets the package's maintainer field.
. "$(dirname "$0")/common.sh"
need cmake; need ninja; need dpkg-deb; need dpkg-shlibdeps
MAINTAINER=${MAINTAINER:-Argussweep <noreply@localhost>}
# Ends with a message.
die() { echo "package.sh: $*" >&2; exit 1; }
work=$BUILD_DIR/package
rm -rf -- "$work"; mkdir -p "$work" "$OUT_DIR"; cd "$work"
version=$(sed -n 's/^set(PRODUCT_VERSION \(.*\))$/\1/p' "$REPO/cmake/Product.cmake")
[[ -n $version ]] || die "No version in cmake/Product.cmake."
stage=$(sed -n 's/^set(PRODUCT_VERSION_STAGE "\(.*\)")$/\1/p' "$REPO/cmake/Product.cmake")
version+=${stage:+~$stage}  # "1.1.0~dev" is older than "1.1.0" to apt, so the release replaces it
cmake -S "$REPO" -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr -DARGUSSWEEP_BUILD_TESTS=OFF || missing "something CMake names above" build-deps.txt
cmake --build build --parallel "$JOBS"
pkg=$work/pkg
DESTDIR=$pkg cmake --install build --strip
mkdir -p debian "$pkg/DEBIAN" "$pkg/usr/share/doc/argussweep"
printf 'Source: argussweep\nSection: utils\nPriority: optional\nMaintainer: %s\n\nPackage: argussweep\nArchitecture: amd64\nDescription: System monitor\n' "$MAINTAINER" > debian/control
mapfile -d '' -t elf < <(find "$pkg/usr/bin" "$pkg/usr/libexec" -type f -perm /111 -print0)
args=(); for f in "${elf[@]}"; do args+=("-e$f"); done
deps=$(dpkg-shlibdeps -O "${args[@]}" | sed -n 's/^shlibs:Depends=//p')
[[ -n $deps ]] || die "No shared-library dependencies found for Argussweep."
# QML modules and the plugin that draws our icons are found when the app runs, so dpkg-shlibdeps cannot see them.
qml=$(packages run-deps.txt); qml=${qml% }; qml=${qml// /, }
printf 'Our own program; the source is https://github.com/Jithendiran/Argussweep\nLicense: GPL-3.0-or-later (/usr/share/common-licenses/GPL-3)\n' > "$pkg/usr/share/doc/argussweep/copyright"
printf 'Package: argussweep\nVersion: %s\nArchitecture: amd64\nMaintainer: %s\nSection: utils\nPriority: optional\nDepends: %s, %s, dbus-user-session, polkitd, systemd\nDescription: See what your computer is doing right now\n Processes, services and hardware: a library, a D-Bus service, a helper for\n protected details, a command-line client and a Qt app.\n' \
    "$version" "$MAINTAINER" "$deps" "$qml" > "$pkg/DEBIAN/control"
chmod -R g-w "$pkg"
dpkg-deb --root-owner-group --build "$pkg" "$OUT_DIR/argussweep_${version}_amd64.deb"
