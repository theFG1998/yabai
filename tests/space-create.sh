#!/bin/sh
# Opt-in integration test for a running yabai on macOS 27. Adds one desktop.
# Run with no arguments to test the active display, or pass a display index.
set -eu

yabai=${YABAI:-yabai}
display=$("$yabai" -m query --displays --display "$@" | jq -er '.index')

desktops() {
    "$yabai" -m query --spaces | jq -ce '
        [.[] | select(."is-native-fullscreen" == false) | {id, display}] | sort_by(.id)
    '
}

before=$(desktops)
if "$yabai" -m space --create 0 2>/dev/null; then
    echo "Creation on an invalid display unexpectedly succeeded" >&2
    exit 1
fi
test "$(desktops)" = "$before"

"$yabai" -m space --create "$@"
after=$(desktops)
jq -en --argjson before "$before" --argjson after "$after" --argjson display "$display" '
    ($after - $before) as $added |
    ($before - $after) == [] and ($added | length) == 1 and $added[0].display == $display
' >/dev/null || {
    echo "Expected exactly one new desktop on display $display" >&2
    exit 1
}
echo "Created one desktop on display $display"
