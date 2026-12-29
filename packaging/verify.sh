#!/bin/sh
set -eu

fail() {
    echo "verify: $1" >&2
    exit 1
}

for program in osviz-source osviz-viewer; do
    path=$(command -v "$program") || fail "$program is not installed"
    if ldd "$path" | grep 'not found'; then fail "$program misses libraries"; fi
done

for element in appsrc h264parse openh264dec videoconvert gtk4paintablesink; do
    gst-inspect-1.0 "$element" >/dev/null || fail "missing GStreamer element $element"
done

connect_640x480='\017\010\000\000\000\200\002\000\000\340\001\000\000'
frames=$({ printf %b "$connect_640x480"; sleep 2; } | osviz-source demo | wc -c)
[ "$frames" -gt 1000 ] || fail "osviz-source produced no video"
echo "verify: ok"
