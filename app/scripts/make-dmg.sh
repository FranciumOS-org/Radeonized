#!/bin/sh
# Builds the disk image that carries Radeonize.app.
#
#   ./scripts/make-dmg.sh                       -> build/Radeonize-<version>.dmg (online only)
#   ./scripts/make-dmg.sh --offline <zip>       -> build/Radeonize-<version>-offline.dmg, with the
#                                                  release zip built into the app (no network needed)
#
# The layout is the one Radeonize-0.1.0.dmg shipped with: the app and an Applications
# link to /Applications, and nothing else. The version is set once, in make-app.sh
# (RADEONIZE_VERSION), and read back here from the built app's Info.plist.
#
# The app is always rebuilt first, so the image cannot carry a stale build.
set -eu

usage() {
    echo "usage: $0 [--offline <Radeonized-X.Y.Z.zip>]" >&2
    exit 2
}

offline_zip=""
while [ $# -gt 0 ]; do
    case "$1" in
        --offline)
            [ $# -ge 2 ] || usage
            offline_zip="$2"
            shift 2
            ;;
        -h|--help) usage ;;
        *) echo "make-dmg.sh: unknown argument: $1" >&2; usage ;;
    esac
done

root="$(cd "$(dirname "$0")/.." && pwd)"

if [ -n "$offline_zip" ]; then
    # make-app.sh checks the zip and refuses a bad one, so no image is made from it.
    "$root/scripts/make-app.sh" --bundle-release "$offline_zip"
    suffix="-offline"
else
    "$root/scripts/make-app.sh"
    suffix=""
fi

app="$root/build/Radeonize.app"
version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$app/Contents/Info.plist")"
stage="$root/build/dmgroot"
dmg="$root/build/Radeonize-$version$suffix.dmg"

rm -rf "$stage"
mkdir -p "$stage"
ditto "$app" "$stage/Radeonize.app"
ln -s /Applications "$stage/Applications"
# The copy in the image must verify on its own, not only the one in build/.
codesign --verify --deep --strict "$stage/Radeonize.app"

rm -f "$dmg"
hdiutil create -quiet -volname "Radeonize" -srcfolder "$stage" -format UDZO -ov "$dmg"
hdiutil verify -quiet "$dmg"

echo "built $dmg ($(du -h "$dmg" | cut -f1))"
if [ -n "$offline_zip" ]; then
    zip_name="$(sed -n 's/.*"zip": "\(.*\)".*/\1/p' "$app/Contents/Resources/offline/manifest.json")"
    echo "  carries the release built into the app. To check its zip by hand, in the image:"
    echo "  cd 'Radeonize.app/Contents/Resources/offline' && shasum -a 256 -c '$zip_name.sha256'"
fi
