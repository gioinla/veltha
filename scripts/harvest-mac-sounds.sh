#!/bin/bash
# Copy every built-in Mac sound into one folder as normal audio files any DAW opens.
#
#   ./harvest-mac-sounds.sh                 -> ~/Music/Mac System Sounds  (24-bit WAV)
#   ./harvest-mac-sounds.sh ~/Desktop/Snd   -> custom destination
#   FORMAT=aif ./harvest-mac-sounds.sh      -> AIFF instead (Logic's native format)
#   DEEP=1 ./harvest-mac-sounds.sh          -> also dig through every app & framework
#   ./harvest-mac-sounds.sh --list          -> just print where the sounds live
#
# Uses afconvert, which ships with macOS. Your originals are never touched.

DEST="$HOME/Music/Mac System Sounds"
LIST_ONLY=0
for arg in "$@"; do
    case "$arg" in
        --list) LIST_ONLY=1 ;;
        *) DEST="$arg" ;;
    esac
done

FORMAT="${FORMAT:-wav}"
if [ "$FORMAT" = "aif" ]; then AF_ARGS="-f AIFF -d BEI24"; else FORMAT=wav; AF_ARGS="-f WAVE -d LEI24"; fi

TONES="/System/Library/PrivateFrameworks/ToneLibrary.framework/Versions/A/Resources"
LOCATIONS="Alerts|/System/Library/Sounds
System UI|/System/Library/Components/CoreAudio.component/Contents/SharedSupport/SystemSounds
Alert Tones|$TONES/AlertTones
Ringtones|$TONES/Ringtones
VoiceOver|/System/Library/PrivateFrameworks/ScreenReader.framework/Versions/A/Resources/Sounds
Library|/Library/Sounds
My Sounds|$HOME/Library/Sounds"

if ! command -v afconvert >/dev/null 2>&1 && [ "$LIST_ONLY" = 0 ]; then
    echo "afconvert not found - this script needs to run on a Mac." >&2
    exit 1
fi

count=0
skipped=0

convert_one() {  # $1 = source file, $2 = output folder
    local src="$1" outdir="$2" name out
    name="$(basename "${src%.*}")"
    out="$outdir/$name.$FORMAT"
    if [ -e "$out" ]; then skipped=$((skipped + 1)); return; fi
    mkdir -p "$outdir"
    if afconvert $AF_ARGS "$src" "$out" 2>/dev/null; then
        count=$((count + 1))
    else
        echo "  could not convert: $src" >&2
    fi
}

find_audio() {  # $1 = folder, extra find args follow
    local dir="$1"; shift
    find "$dir" "$@" -type f \( -iname '*.aif' -o -iname '*.aiff' -o -iname '*.aifc' -o -iname '*.caf' \
        -o -iname '*.wav' -o -iname '*.m4r' -o -iname '*.m4a' -o -iname '*.mp3' \) -print0 2>/dev/null
}

while IFS='|' read -r label dir; do
    [ -d "$dir" ] || continue
    n=$(find_audio "$dir" | tr -cd '\0' | wc -c | tr -d ' ')
    printf '%-12s %4s sounds   %s\n' "$label" "$n" "$dir"
    [ "$LIST_ONLY" = 1 ] && continue

    while IFS= read -r -d '' f; do
        rel="${f#$dir/}"
        sub="$(dirname "$rel")"
        outdir="$DEST/$label"
        [ "$sub" != "." ] && outdir="$outdir/$sub"
        convert_one "$f" "$outdir"
    done < <(find_audio "$dir")
done <<< "$LOCATIONS"

if [ "${DEEP:-0}" = 1 ]; then
    echo "Deep scan: searching every app and framework (takes a minute)..."
    for root in /System/Library /System/Applications /Applications; do
        while IFS= read -r -d '' f; do
            case "$f" in
                /System/Library/Sounds/*|*/SharedSupport/SystemSounds/*|*/ToneLibrary.framework/*|*/ScreenReader.framework/*) continue ;;
                */Apple\ Loops/*|*/Caches/*) continue ;;
            esac
            # name the folder after the app / framework that ships the sound
            owner="$(printf '%s' "$f" | sed -E 's#^.*/([^/]+)\.(app|framework|bundle|component|appex)/.*$#\1#')"
            [ "$owner" = "$f" ] && owner="$(basename "$(dirname "$f")")"
            if [ "$LIST_ONLY" = 1 ]; then echo "  $f"; continue; fi
            convert_one "$f" "$DEST/Deep/$owner"
        done < <(find_audio "$root" -size -8M)
    done
fi

if [ "$LIST_ONLY" = 0 ]; then
    echo
    echo "Done: $count new sounds ($skipped already there) in:"
    echo "  $DEST"
    open "$DEST" 2>/dev/null || true
fi
