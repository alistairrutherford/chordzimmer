#!/usr/bin/env bash
# Builds ChordZimmer and ChordZimmer Track (1.8) from this checkout and installs them for the current user (ChordChimp's PLAN.md §6, Phase 4:
# personal use, ad-hoc signed; no Developer ID or .pkg).
#
#   Tools/install.sh                  build (Release, universal), sign ad hoc, install
#   Tools/install.sh --validate       … then run pluginval (strictness 10) on the installed VST3s
#                                     and AUs, and auval on the AUs
#   Tools/install.sh --no-build       install the last build (dist/build) again
#   Tools/install.sh --uninstall      remove the installed plug-ins and app (presets stay)
#
#   --juce DIR        the JUCE 8.0.14 checkout (default: $JUCE_DIR, else ~/Development/JUCE)
#   --no-standalone   install the VST3 only
#
# Installs, for this user only:
#   ~/Library/Audio/Plug-Ins/VST3/ChordZimmer.vst3
#   ~/Library/Audio/Plug-Ins/VST3/ChordZimmer Track.vst3   (the companion)
#   ~/Library/Audio/Plug-Ins/Components/ChordZimmer.component         (1.14: AU MIDI FX, for Logic)
#   ~/Library/Audio/Plug-Ins/Components/ChordZimmer Track.component
#   ~/Applications/ChordZimmer.app            (the Standalone)
#   ~/Music/ChordZimmer/Presets/User/         (an empty folder for user presets; the factory
#                                           presets are built into the plug-in)
#
# The build happens in dist/build, a copy of ChordZimmer.jucer, Source/ and Resources/ with the JUCE module path
# set to --juce and Projucer's plug-in copy step turned off, so the checkout (and its committed
# Xcode project, which holds the developer's JUCE path) is left alone. So it works from a clean
# clone on any account: it needs Xcode (not just the command-line tools) and a JUCE checkout, and
# builds Projucer in that checkout if it hasn't been built. It never asks for a password: nothing
# goes outside the user's home folder.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUCE="${JUCE_DIR:-$HOME/Development/JUCE}"
BUILD_DIR="$REPO/dist/build"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
APP_DIR="$HOME/Applications"
PRESET_DIR="$HOME/Music/ChordZimmer/Presets/User"
EXPECTED_JUCE="8.0.14"

build=1 validate=0 standalone=1 uninstall=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --juce) JUCE="$2"; shift ;;
        --juce=*) JUCE="${1#--juce=}" ;;
        --validate) validate=1 ;;
        --no-build) build=0 ;;
        --no-standalone) standalone=0 ;;
        --uninstall) uninstall=1 ;;
        -h|--help) awk 'NR > 1 && /^#/ { sub (/^# ?/, ""); print; next } NR > 1 { exit }' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "Unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
    shift
done

say () { printf '== %s\n' "$*"; }
fail () { printf 'install.sh: %s\n' "$*" >&2; exit 1; }

if [[ $uninstall == 1 ]]; then
    for b in "$VST3_DIR/ChordZimmer.vst3" "$VST3_DIR/ChordZimmer Track.vst3" "$AU_DIR/ChordZimmer.component" \
             "$AU_DIR/ChordZimmer Track.component" "$APP_DIR/ChordZimmer.app"; do
        if [[ -e "$b" ]]; then rm -rf "$b"; say "removed $b"; fi
    done
    say "user presets left in ${PRESET_DIR%/User}"
    exit 0
fi

[[ "$(uname -s)" == Darwin ]] || fail "macOS only."
PRODUCTS="$BUILD_DIR/Builds/MacOSX/build/Release"
TRACK_PRODUCTS="$BUILD_DIR/Builds/MacOSXTrack/build/Release"

if [[ $build == 1 ]]; then
    xcodebuild -version > /dev/null 2>&1 \
        || fail "xcodebuild doesn't run: install Xcode, open it once, then: sudo xcode-select -s /Applications/Xcode.app"
    [[ -f "$JUCE/modules/juce_core/juce_core.h" ]] \
        || fail "no JUCE at $JUCE (git clone --branch $EXPECTED_JUCE https://github.com/juce-framework/JUCE.git there, or pass --juce DIR)"
    JUCE="$(cd "$JUCE" && pwd)"
    version="$(awk '{ sub (/\r$/, "") } /#define JUCE_(MAJOR|MINOR|BUILDNUMBER)/ { v = v (v ? "." : "") $3 } END { print v }' \
                   "$JUCE/modules/juce_core/system/juce_StandardHeader.h")"
    [[ "$version" == "$EXPECTED_JUCE" ]] || echo "warning: JUCE $version at $JUCE; ChordZimmer is built and tested with $EXPECTED_JUCE" >&2

    PROJUCER="$JUCE/extras/Projucer/Builds/MacOSX/build/Release/Projucer.app/Contents/MacOS/Projucer"
    if [[ ! -x "$PROJUCER" ]]; then
        say "building Projucer (once, in $JUCE)"
        mkdir -p "$REPO/dist"
        # JUCE 8.0.14's Projucer project targets macOS 10.13; Xcode 27 accepts 12.0 at the lowest.
        xcodebuild -project "$JUCE/extras/Projucer/Builds/MacOSX/Projucer.xcodeproj" -configuration Release \
                   MACOSX_DEPLOYMENT_TARGET=12.0 build \
            > "$REPO/dist/projucer-build.log" 2>&1 || { tail -30 "$REPO/dist/projucer-build.log" >&2; fail "Projucer didn't build"; }
    fi

    say "preparing $BUILD_DIR (JUCE $version at $JUCE)"
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR"
    cp "$REPO/ChordZimmer.jucer" "$REPO/ChordZimmerTrack.jucer" "$BUILD_DIR/"
    cp -R "$REPO/Source" "$REPO/Resources" "$BUILD_DIR/"
    for jucer in ChordZimmer ChordZimmerTrack; do
        sed -i '' -e "s#<MODULEPATH id=\"\([a-z_]*\)\" path=\"[^\"]*\"/>#<MODULEPATH id=\"\1\" path=\"$JUCE/modules\"/>#" \
                  -e 's#<CONFIGURATION #<CONFIGURATION enablePluginBinaryCopyStep="0" #' "$BUILD_DIR/$jucer.jucer"
        "$PROJUCER" --resave "$BUILD_DIR/$jucer.jucer" > "$BUILD_DIR/projucer.log" 2>&1 \
            || { cat "$BUILD_DIR/projucer.log" >&2; fail "Projucer couldn't save $jucer.jucer"; }
    done

    say "building VST3, AU and Standalone (Release, arm64 + x86_64); log: $BUILD_DIR/xcodebuild.log"
    if ! xcodebuild -project "$BUILD_DIR/Builds/MacOSX/ChordZimmer.xcodeproj" -target "ChordZimmer - All" -configuration Release build \
            > "$BUILD_DIR/xcodebuild.log" 2>&1; then
        grep -E "error:" "$BUILD_DIR/xcodebuild.log" | sort -u | head -20 >&2
        fail "the build failed (see $BUILD_DIR/xcodebuild.log)"
    fi
    say "building ChordZimmer Track (VST3, AU); log: $BUILD_DIR/xcodebuild-track.log"
    if ! xcodebuild -project "$BUILD_DIR/Builds/MacOSXTrack/ChordZimmerTrack.xcodeproj" -target "ChordZimmerTrack - All" -configuration Release build \
            > "$BUILD_DIR/xcodebuild-track.log" 2>&1; then
        grep -E "error:" "$BUILD_DIR/xcodebuild-track.log" | sort -u | head -20 >&2
        fail "the Track build failed (see $BUILD_DIR/xcodebuild-track.log)"
    fi
fi

[[ -d "$PRODUCTS/ChordZimmer.vst3" ]] || fail "no build in $PRODUCTS: run without --no-build"
[[ -d "$TRACK_PRODUCTS/ChordZimmer Track.vst3" ]] || fail "no Track build in $TRACK_PRODUCTS: run without --no-build"
[[ -d "$PRODUCTS/ChordZimmer.component" && -d "$TRACK_PRODUCTS/ChordZimmer Track.component" ]] \
    || fail "no AU build in $PRODUCTS or $TRACK_PRODUCTS: run without --no-build"

# Ad-hoc signature (no identity: "-"), then a strict check. Xcode signs ad hoc already; this
# makes the signature independent of the Xcode settings and seals the final bundle.
sign () {
    codesign --force --deep --sign - --timestamp=none "$1" > /dev/null 2>&1 || fail "codesign failed on $1"
    codesign --verify --deep --strict "$1" || fail "the signature of $1 doesn't verify"
}

install_bundle () {
    local src="$1" dest_dir="$2"
    local dest="$dest_dir/$(basename "$src")"
    mkdir -p "$dest_dir"
    rm -rf "$dest"
    ditto "$src" "$dest"
    xattr -dr com.apple.quarantine "$dest" 2> /dev/null || true
    codesign --verify --deep --strict "$dest" || fail "the installed $dest doesn't verify"
    local id archs
    id="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$dest/Contents/Info.plist")"
    archs="$(lipo -archs "$dest/Contents/MacOS/"* 2> /dev/null | head -1)"
    say "installed $dest ($id, $archs, $(codesign -dv "$dest" 2>&1 | grep -o 'Signature=.*'))"
}

sign "$PRODUCTS/ChordZimmer.vst3"
install_bundle "$PRODUCTS/ChordZimmer.vst3" "$VST3_DIR"
sign "$TRACK_PRODUCTS/ChordZimmer Track.vst3"
install_bundle "$TRACK_PRODUCTS/ChordZimmer Track.vst3" "$VST3_DIR"
sign "$PRODUCTS/ChordZimmer.component"
install_bundle "$PRODUCTS/ChordZimmer.component" "$AU_DIR"
sign "$TRACK_PRODUCTS/ChordZimmer Track.component"
install_bundle "$TRACK_PRODUCTS/ChordZimmer Track.component" "$AU_DIR"
if [[ $standalone == 1 ]]; then
    sign "$PRODUCTS/ChordZimmer.app"
    install_bundle "$PRODUCTS/ChordZimmer.app" "$APP_DIR"
fi
mkdir -p "$PRESET_DIR"

if [[ $validate == 1 ]]; then
    "$REPO/Tests/run_validation.sh"
fi

cat <<EOF
== done. In Ableton Live: Settings → Plug-Ins → turn on "Use VST3 Plug-In System Folders"
   (once), then Rescan, or restart Live. ChordZimmer appears under Plug-Ins → VST3 → Alistair
   Rutherford. Put it on a MIDI track and give an instrument track "MIDI From: <that track> →
   ChordZimmer" (README.md, "In Live"). ChordZimmer Track goes on a melody or bass track the
   same way, with the same Link letter as ChordZimmer (README.md, "ChordZimmer Track").
   In Logic Pro: both are Audio Unit MIDI FX: put ChordZimmer in a software instrument track's
   MIDI FX slot (Audio Units → Alistair Rutherford), above the instrument (README.md, "In Logic").
EOF
