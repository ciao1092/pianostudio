#!/bin/sh
# Builds an installable Debian package (.deb) of pianostudio-client.
#
# Usage:
#   ./make-deb.sh
#
# Output: dist/pianostudio-client_<version>_<arch>.deb
# Build requirements: dpkg-deb (dpkg), gcc, meson, ninja-build, and the
# development packages listed in debian/control.
set -eu

cd "$(dirname "$0")"
SRCDIR="$(pwd)"
PACKAGE=pianostudio-client
BUILD_ROOT="$SRCDIR/build-deb"
STAGE="$BUILD_ROOT/stage"
DISTDIR="$SRCDIR/dist"
DPKG_DEB="${DPKG_DEB:-dpkg-deb}"

VERSION=$(sed -n '1s/^[^(]*(\([^)]*\)).*/\1/p' debian/changelog)
MAINTAINER=$(awk '/^ -- / { sub(/^ -- /, ""); sub(/  .*$/, ""); print; exit }' debian/changelog)

if [ -z "$VERSION" ]; then
    echo "Unable to determine version from debian/changelog" >&2
    exit 1
fi

if [ -z "$MAINTAINER" ]; then
    echo "Unable to determine maintainer from debian/changelog" >&2
    exit 1
fi

if [ -n "${ARCH:-}" ]; then
    :
elif command -v dpkg >/dev/null 2>&1; then
    ARCH=$(dpkg --print-architecture)
else
    case "$(uname -m)" in
        x86_64|amd64) ARCH=amd64 ;;
        aarch64|arm64) ARCH=arm64 ;;
        armv7*) ARCH=armhf ;;
        i?86) ARCH=i386 ;;
        riscv64) ARCH=riscv64 ;;
        ppc64le) ARCH=ppc64el ;;
        s390x) ARCH=s390x ;;
        *) ARCH=$(uname -m) ;;
    esac
fi

if ! command -v "$DPKG_DEB" >/dev/null 2>&1; then
    echo "dpkg-deb not found. Install dpkg (e.g. sudo apt install dpkg)." >&2
    exit 1
fi

RUNTIME_DEPENDS="libgtk-4-1 (>= 4.10), libjson-glib-1.0-0, libcurl4, libcanberra0, sound-theme-freedesktop, hicolor-icon-theme"
DEB="$DISTDIR/${PACKAGE}_${VERSION}_${ARCH}.deb"

rm -rf "$BUILD_ROOT"
mkdir -p "$STAGE/DEBIAN" "$DISTDIR"

meson setup "$BUILD_ROOT/meson-build" --prefix=/usr --buildtype=release
ninja -C "$BUILD_ROOT/meson-build"
DESTDIR="$STAGE" meson install -C "$BUILD_ROOT/meson-build" --no-rebuild

install -d "$STAGE/usr/share/doc/$PACKAGE"
install -m 0644 debian/copyright "$STAGE/usr/share/doc/$PACKAGE/copyright"
gzip -9nc debian/changelog > "$STAGE/usr/share/doc/$PACKAGE/changelog.Debian.gz"
chmod 0644 "$STAGE/usr/share/doc/$PACKAGE/changelog.Debian.gz"

(cd "$STAGE" && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
chmod 0644 "$STAGE/DEBIAN/md5sums"

INSTALLED_SIZE=$(du -sk "$STAGE/usr" | awk '{print $1}')

awk -v version="$VERSION" -v arch="$ARCH" -v maintainer="$MAINTAINER" \
    -v size="$INSTALLED_SIZE" -v depends="$RUNTIME_DEPENDS" '
  BEGIN { RS = ""; FS = "\n" }
  NR == 2 {
    for (i = 1; i <= NF; i++) {
      line = $i
      if (line ~ /^Package:/) {
        print line
        print "Version: " version
        print "Architecture: " arch
        print "Maintainer: " maintainer
        print "Installed-Size: " size
      } else if (line ~ /^Architecture:/) {
        continue
      } else if (line ~ /^Depends:/) {
        print "Depends: " depends
      } else {
        print line
      }
    }
    print ""
  }
' debian/control > "$STAGE/DEBIAN/control"
chmod 0644 "$STAGE/DEBIAN/control"

rm -f "$DEB"
"$DPKG_DEB" --root-owner-group --build "$STAGE" "$DEB"

echo
echo "Debian package built:"
ls -lh "$DEB"

echo
echo "Install with:"
echo "  sudo apt install ./$(basename "$DEB")"
