#!/bin/sh
# Builds an installable RPM (and SRPM) of pianostudio-client.
#
# Usage:
#   ./make-rpm.sh                 # build for the running Fedora release
#   DIST=.fc44 ./make-rpm.sh      # override the %{dist} tag
#
# Output: dist/pianostudio-client-<version>-<release>.<arch>.rpm
# Build requirements: rpm-build, gcc, meson, ninja-build, gtk4-devel,
# json-glib-devel, libcurl-devel.
set -eu

cd "$(dirname "$0")"
SRCDIR="$(pwd)"
TOP="${RPM_TOPDIR:-$SRCDIR/build-rpm}"
DISTDIR="$SRCDIR/dist"

NAME=pianostudio-client
VERSION=$(sed -n 's/^Version:[[:space:]]*//p' rpm/$NAME.spec | head -n 1)
TARBALL="$NAME-$VERSION.tar.gz"

rm -rf "$TOP"
mkdir -p "$TOP"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS} "$DISTDIR"

# Stage a clean source tree (no build artifacts or local packaging files).
STAGE="$TOP/$NAME-$VERSION"
mkdir -p "$STAGE"
cp meson.build README.md build.sh install.sh "$STAGE/"
cp -r src packaging "$STAGE/"
tar -C "$TOP" -czf "$TOP/SOURCES/$TARBALL" "$NAME-$VERSION"
rm -rf "$STAGE"
cp rpm/$NAME.spec "$TOP/SPECS/"

rpmbuild -ba \
    --define "_topdir $TOP" \
    --define "dist ${DIST:-$(rpm --eval '%{?dist}')}" \
    "$TOP/SPECS/$NAME.spec"

find "$TOP/RPMS" -name '*.rpm' -exec cp -v {} "$DISTDIR/" \;
find "$TOP/SRPMS" -name '*.src.rpm' -exec cp -v {} "$DISTDIR/" \;

echo
echo "RPM built in $DISTDIR:"
ls -1 "$DISTDIR"/*.rpm

echo
echo "Install with:"
echo "  sudo dnf install ./$(basename "$(find "$TOP/RPMS" -name '*.rpm' | head -n 1)")"
