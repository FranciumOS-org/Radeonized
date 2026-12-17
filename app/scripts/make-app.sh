#!/bin/sh
# Builds Radeonize.app from the SwiftPM package. Ad-hoc signed; no notarization
# (the driver targets Intel Macs, and this app is for personal use).
#
#   ./scripts/make-app.sh                                 -> build/Radeonize.app (online only)
#   ./scripts/make-app.sh --bundle-release <zip>          -> the same, with that release inside
#   RADEONIZE_RELEASE_ZIP=<zip> ./scripts/make-app.sh     -> the same as --bundle-release
#   RADEONIZE_VERSION=0.2.0 ./scripts/make-app.sh        -> CFBundleShortVersionString (default 0.1.0)
#
# An app with a release inside verifies and unpacks that release itself, with no
# network, and goes online only when the user presses "Check online".
set -eu

usage() {
    echo "usage: $0 [--bundle-release <Radeonized-X.Y.Z.zip>]" >&2
    exit 2
}

release_zip="${RADEONIZE_RELEASE_ZIP:-}"
while [ $# -gt 0 ]; do
    case "$1" in
        --bundle-release)
            [ $# -ge 2 ] || usage
            release_zip="$2"
            shift 2
            ;;
        -h|--help) usage ;;
        *) echo "make-app.sh: unknown argument: $1" >&2; usage ;;
    esac
done

# The version is set here and nowhere else. make-dmg.sh reads it back from the
# built app's Info.plist, so the .dmg name cannot drift from the app.
version="${RADEONIZE_VERSION:-0.1.0}"
if ! printf '%s\n' "$version" | grep -Eq '^[0-9]+(\.[0-9]+)+$'; then
    echo "make-app.sh: REFUSING - version '$version' is not X.Y or X.Y.Z." >&2
    exit 1
fi

root="$(cd "$(dirname "$0")/.." && pwd)"
if [ -n "$release_zip" ]; then
    if [ ! -f "$release_zip" ]; then
        echo "make-app.sh: REFUSING - no such release zip: $release_zip" >&2
        exit 1
    fi
    # Absolute before the cd below, so a relative path means what the caller typed.
    release_zip="$(cd "$(dirname "$release_zip")" && pwd)/$(basename "$release_zip")"
fi
cd "$root"

# OFFLINE RELEASE: check the zip BEFORE anything is built, so a bad one fails in a
# second and not after a compile. scripts/check-release-zip.py does the checks: the
# name, the .sha256 sidecar, the archive, both kexts, and no video BIOS in them
# (CLAUDE.md: a build/ plugin carries this board's own VBIOS, which LICENSE.amdgpu
# does not cover; only RELEASE builds are shippable).
if [ -n "$release_zip" ]; then
    verdict="$(python3 -I "$root/scripts/check-release-zip.py" "$release_zip")" \
        || { echo "make-app.sh: REFUSING - the release zip failed its checks (see above)." >&2; exit 1; }
    set -- $verdict
    tag="$1"; zip_name="$2"; zip_sha="$3"
fi

swift build -c release
bin_dir="$(swift build -c release --show-bin-path)"
app="$root/build/Radeonize.app"

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$bin_dir/Radeonize" "$app/Contents/MacOS/Radeonize"
# ISSUE #6: ship the helper BOTH ways.
#
# The flat copy is the one the app actually looks for first. It is a plain file
# in Contents/Resources, so it is sealed by the signature like any other
# resource and there is no nested bundle to load, seal separately, or lose on
# a quarantined download - which is the class of failure that crashed v0.1.0
# in `Bundle.module` on a reporter's Sequoia machine, before the app's own
# "helper is missing" path could ever run.
cp "$root/Sources/Radeonize/Resources/radeonize-helper.sh" \
   "$app/Contents/Resources/radeonize-helper.sh"
# The SwiftPM bundle stays as the fallback, for `swift run` and for anything
# that still expects the old layout.
cp -R "$bin_dir/Radeonize_Radeonize.bundle" "$app/Contents/Resources/"
cp "$root/Resources/AppIcon.icns" "$app/Contents/Resources/AppIcon.icns"

# ISSUE #6, the packaging half: REFUSE TO SHIP AN APP WITH NO HELPER.
# v0.1.0 shipped, ran, and died in `Bundle.module` on a machine where the
# script could not be found. The app can now report that instead of crashing,
# but a build that cannot find its own helper is a packaging failure and
# belongs here, loudly, not in a user's crash report. Checks the flat copy the
# app looks for FIRST, and that it is non-empty and a shell script.
helper="$app/Contents/Resources/radeonize-helper.sh"
if [ ! -s "$helper" ]; then
    echo "make-app.sh: REFUSING - $helper is missing or empty." >&2
    echo "  The app would build, launch, and then fail at the first" >&2
    echo "  privileged step. Check Package.swift's resources and the" >&2
    echo "  copy above." >&2
    exit 1
fi
if ! head -n 1 "$helper" | grep -q '^#!'; then
    echo "make-app.sh: REFUSING - $helper has no #! line, so it is not the" >&2
    echo "  helper script." >&2
    exit 1
fi

cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Radeonize</string>
  <key>CFBundleDisplayName</key><string>Radeonize</string>
  <key>CFBundleIdentifier</key><string>org.franciumos.radeonize</string>
  <key>CFBundleExecutable</key><string>Radeonize</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST

# OFFLINE RELEASE, embedded. The zip and its sidecar are copied beside a manifest.
# The app reads the manifest, never the network, to know which release it carries.
if [ -n "$release_zip" ]; then
    offline="$app/Contents/Resources/offline"
    mkdir -p "$offline"
    cp "$release_zip" "$offline/$zip_name"
    cp "$release_zip.sha256" "$offline/$zip_name.sha256"
    printf '{\n  "tag": "%s",\n  "zip": "%s",\n  "sha256": "%s"\n}\n' \
        "$tag" "$zip_name" "$zip_sha" > "$offline/manifest.json"
    # The copy is what ships, so hash the copy, not the source it came from.
    copied="$(shasum -a 256 "$offline/$zip_name" | cut -d' ' -f1)"
    if [ "$copied" != "$zip_sha" ]; then
        echo "make-app.sh: REFUSING - the embedded copy hashes to $copied, not $zip_sha." >&2
        exit 1
    fi
fi

# Signed last, after every resource is in place, so the seal covers the offline
# folder too. The verify is the same check a user's machine would make.
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
echo "built $app (version $version)"
if [ -n "$release_zip" ]; then
    echo "  offline: release $tag built in ($zip_name, sha256 $zip_sha)"
else
    echo "  online only: no release built in"
fi
