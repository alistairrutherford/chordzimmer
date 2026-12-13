#!/usr/bin/env bash
# The installed Audio Units (1.14), as a host loads them: builds the snapshot app (Tests/Snapshot)
# and runs its --au-host mode, which loads ~/Library/Audio/Plug-Ins/Components/ChordZimmer.component
# and ChordZimmer Track.component through JUCE's AU host and checks that each is a MIDI effect at
# this version, that ChordZimmer sends chords on the host's beats, and that the Track, on the same
# link, plays their bass. Run after Tools/install.sh. (Logic isn't needed; nothing else must be
# using Link A while it runs.)
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$HERE/snapshot_build.sh"
APP="$(snapshot_build "$HERE" | tail -1)"
echo "** BUILD SUCCEEDED **"
VERSION="$(sed -n 's/.*jucerFormatVersion="[0-9]*" version="\([0-9.]*\)".*/\1/p' "$HERE/../ChordZimmer.jucer")"
"$APP" --au-host "$VERSION"
