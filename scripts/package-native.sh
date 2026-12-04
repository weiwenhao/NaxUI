#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(sed -n 's/^version = "\(.*\)"/\1/p' "$ROOT/package.toml")"
PLATFORM="${NAXUI_PLATFORM:-linux-x86_64}"
DIST="$ROOT/dist"
NAME="naxui-native-$VERSION-$PLATFORM"
STAGE="$DIST/$NAME"

bash "$ROOT/scripts/build-native.sh"

rm -rf "$STAGE"
mkdir -p "$STAGE"
cp "$ROOT/native_counter" "$STAGE/naxui-native"
cp "$ROOT/README.md" "$ROOT/DESIGN.md" "$ROOT/package.toml" "$STAGE/"
printf 'NaxUI %s\nplatform: %s\nbackend: linux-gtk3 (runtime verified on Linux)\nbinary: naxui-native\n' \
  "$VERSION" "$PLATFORM" > "$STAGE/BUILD_INFO.txt"
chmod 755 "$STAGE/naxui-native"

tar --sort=name --owner=0 --group=0 --numeric-owner \
  -C "$DIST" -czf "$DIST/$NAME.tar.gz" "$NAME"
rm -rf "$STAGE"

( cd "$DIST" && sha256sum "$NAME.tar.gz" > "$NAME.tar.gz.sha256" )
echo "wrote $DIST/$NAME.tar.gz"
echo "wrote $DIST/$NAME.tar.gz.sha256"
