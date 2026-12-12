#!/usr/bin/env bash
# Host validation (ChordChimp's PLAN.md §8): pluginval at strictness 10 for the VST3s (ChordZimmer
# and, since 1.8, ChordZimmer Track). (The AU builds, and
# auval with them, were removed on 2026-10-20.)
#
# Needs a Release build of ChordZimmer.jucer; its copy step puts the bundle in
# ~/Library/Audio/Plug-Ins. pluginval is found as $PLUGINVAL, on PATH, or in /Applications or
# ~/Applications.
#
#   Tests/run_validation.sh
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VST3="$HOME/Library/Audio/Plug-Ins/VST3/ChordZimmer.vst3"
TRACK="$HOME/Library/Audio/Plug-Ins/VST3/ChordZimmer Track.vst3"
STRICTNESS="${PLUGINVAL_STRICTNESS:-10}"

[[ -d "$VST3" ]] || { echo "Missing $VST3: build ChordZimmer.jucer (Release) first." >&2; exit 2; }
[[ -d "$TRACK" ]] || { echo "Missing $TRACK: build ChordZimmerTrack.jucer (Release) first." >&2; exit 2; }

PV="${PLUGINVAL:-}"
if [[ -z "$PV" ]]; then
    for c in "$(command -v pluginval || true)" /Applications/pluginval.app/Contents/MacOS/pluginval \
             "$HOME/Applications/pluginval.app/Contents/MacOS/pluginval"; do
        [[ -n "$c" && -x "$c" ]] && { PV="$c"; break; }
    done
fi
[[ -n "$PV" ]] || { echo "pluginval not found (set PLUGINVAL)." >&2; exit 2; }

mkdir -p "$HERE/build/pluginval"
status=0
for plugin in "$VST3" "$TRACK"; do
    name="$(basename "$plugin" .vst3)"
    echo "== pluginval $name VST3 (strictness $STRICTNESS) =="
    if "$PV" --strictness-level "$STRICTNESS" --timeout-ms 600000 --validate-in-process \
             --output-dir "$HERE/build/pluginval" --validate "$plugin"; then
        echo "-- pluginval $name VST3 (strictness $STRICTNESS): PASS"
    else
        echo "-- pluginval $name VST3 (strictness $STRICTNESS): FAIL"
        status=1
    fi
done
exit $status
