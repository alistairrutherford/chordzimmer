#!/usr/bin/env bash
# Host validation (ChordChimp's PLAN.md §8): pluginval at strictness 10 for the VST3s (ChordZimmer
# and, since 1.8, ChordZimmer Track) and, since 1.14, their Audio Units (MIDI FX, type 'aumi',
# for Logic), with auval on each AU. (Chordism's AU builds were removed on 2026-10-20: in Live an
# AU MIDI effect reaches an instrument only through a virtual port. 1.14's AUs are for Logic's
# MIDI FX slot, which passes their MIDI straight on; Live uses the VST3s.)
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
AU="$HOME/Library/Audio/Plug-Ins/Components/ChordZimmer.component"
TRACK_AU="$HOME/Library/Audio/Plug-Ins/Components/ChordZimmer Track.component"
STRICTNESS="${PLUGINVAL_STRICTNESS:-10}"

[[ -d "$VST3" ]] || { echo "Missing $VST3: build ChordZimmer.jucer (Release) first." >&2; exit 2; }
[[ -d "$TRACK" ]] || { echo "Missing $TRACK: build ChordZimmerTrack.jucer (Release) first." >&2; exit 2; }
[[ -d "$AU" && -d "$TRACK_AU" ]] || { echo "Missing $AU or $TRACK_AU: run Tools/install.sh first." >&2; exit 2; }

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
for plugin in "$VST3" "$TRACK" "$AU" "$TRACK_AU"; do
    name="$(basename "$plugin")"
    format="VST3"
    [[ "$name" == *.component ]] && format="AU"
    name="${name%.*}"
    echo "== pluginval $name $format (strictness $STRICTNESS) =="
    if "$PV" --strictness-level "$STRICTNESS" --timeout-ms 600000 --validate-in-process \
             --output-dir "$HERE/build/pluginval" --validate "$plugin"; then
        echo "-- pluginval $name $format (strictness $STRICTNESS): PASS"
    else
        echo "-- pluginval $name $format (strictness $STRICTNESS): FAIL"
        status=1
    fi
done

# auval: Apple's own AU check, as Logic runs it before it lists a plug-in.
for sub in Czim Cztk; do
    echo "== auval aumi $sub ARut =="
    if auval -strict -v aumi "$sub" ARut > "$HERE/build/pluginval/auval-$sub.txt" 2>&1 \
            && grep -q "AU VALIDATION SUCCEEDED" "$HERE/build/pluginval/auval-$sub.txt"; then
        echo "-- auval aumi $sub ARut: PASS"
    else
        tail -25 "$HERE/build/pluginval/auval-$sub.txt"
        echo "-- auval aumi $sub ARut: FAIL (log: $HERE/build/pluginval/auval-$sub.txt)"
        status=1
    fi
done
exit $status
