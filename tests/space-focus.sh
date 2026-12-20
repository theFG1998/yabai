#!/bin/sh
# Opt-in test on a single display. Pass two or more existing space selectors.
# Example: tests/space-focus.sh web dev chat trade
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <space> <space> [...]" >&2
    exit 2
fi
yabai=${YABAI:-yabai}
space_id() {
    "$yabai" -m query --spaces --space "$@" | jq -er '.id'
}
original=$(space_id)
restore() {
    if [ "$(space_id)" != "$original" ]; then
        index=$("$yabai" -m query --spaces | jq -er --argjson id "$original" '.[] | select(.id == $id) | .index')
        "$yabai" -m space --focus "$index"
    fi
}
trap restore EXIT

for target do
    expected=$(space_id "$target")
    if [ "$(space_id)" != "$expected" ]; then
        "$yabai" -m space --focus "$target"
        sleep 0.5
    fi
    actual=$(space_id)
    if [ "$expected" != "$actual" ]; then
        echo "$target: expected space ID $expected, got $actual" >&2
        exit 1
    fi
    echo "$target: focused space ID $actual"
done
