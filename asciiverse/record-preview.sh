#!/bin/sh
# Records the catalog preview at 100x30 (hub/RECORDING.md): the orbit, then
# keys sent through tmux to rise over the disk, close in on the shadow and
# drop below the disk. Ended by SIGTERM, then re-encoded at a capped frame
# rate: the disk turns, so nearly every cell changes every frame and the raw
# cast is large. Needs tmux, asciinema 3 and uv (for pyte).
#
#   asciiverse/record-preview.sh out/horizon asciiverse/horizon.cast [seconds] [fps]
set -eu
binary=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
case "$2" in /*) out=$2 ;; *) out=$(pwd)/$2 ;; esac
seconds=${3:-19}
fps=${4:-8}
here=$(cd "$(dirname "$0")" && pwd)
home=$(mktemp -d)
session=horizon-preview-$$
trap 'tmux kill-session -t "$session" 2>/dev/null || true; rm -rf "$home"' EXIT
mkdir "$home/bin" && cp "$binary" "$home/bin/horizon"
cd "$home"  # nothing in the recording names a local path
tmux new-session -d -s "$session" -x 100 -y 30 -c "$home" \
  "HOME='$home' PATH='$home/bin:$PATH' TERM=xterm-256color COLORTERM=truecolor LANG=C.UTF-8 \
   asciinema rec --overwrite -q --window-size 100x30 --idle-time-limit 2 \
   --capture-env TERM,COLORTERM,LANG --title horizon \
   --command 'timeout --foreground -s TERM $seconds horizon' '$home/raw.cast'"
keys() { sleep "$1"; shift; for k in "$@"; do tmux send-keys -t "$session" "$k"; sleep 0.15; done; }
keys 4 Up Up Up Up Up Up Up            # rise over the disk
keys 2 + + + + +                       # close in on the shadow
keys 3 Down Down Down Down Down Down Down Down Down Down Down Down Down  # drop below it
keys 2 - - - - -                       # and back out
while tmux has-session -t "$session" 2>/dev/null; do sleep 0.5; done  # asciinema ends with the timeout
sleep 1
uv run -q --with pyte python -I "$here/cast-cap-fps.py" "$home/raw.cast" "$out" "$fps" 10
[ -z "${KEEP_RAW:-}" ] || cp "$home/raw.cast" "$KEEP_RAW"
exit 0
