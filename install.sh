#!/bin/sh
set -eu

REPOSITORY=https://github.com/stellift/osviz
PREFIX=${PREFIX:-/usr/local}
PROGRAMS="osviz-source osviz-viewer"

usage() {
    cat <<TEXT
Usage: install.sh [source | viewer | uninstall]

Installs both programs when no name is given.

PREFIX   install location, /usr/local by default
VERSION  release tag, the latest by default
TEXT
}

fail() {
    echo "osviz: $1" >&2
    exit 1
}

require_supported_machine() {
    [ "$(uname -s)" = Linux ] || fail "only Linux is supported"
    [ "$(uname -m)" = x86_64 ] || fail "only x86-64 is supported"
    grep -qw avx2 /proc/cpuinfo || fail "a processor with AVX2 is required"
    if ldd --version 2>&1 | grep -qi musl; then fail "glibc is required"; fi
}

require_commands() {
    for name in curl tar sha256sum; do
        command -v "$name" >/dev/null || fail "$name is required"
    done
}

latest_version() {
    url=$(curl -fsSL -o /dev/null -w '%{url_effective}' "$REPOSITORY/releases/latest")
    echo "${url##*/}"
}

as_owner() {
    if mkdir -p "$PREFIX/bin" 2>/dev/null && [ -w "$PREFIX/bin" ]; then
        "$@"
    elif command -v sudo >/dev/null; then
        sudo "$@"
    else
        fail "cannot write to $PREFIX/bin, run as root or set PREFIX"
    fi
}

download() {
    version=${VERSION:-$(latest_version)}
    archive=osviz-$version-linux-x86_64.tar.gz
    base=${DOWNLOAD_URL:-$REPOSITORY/releases/download/$version}
    curl -fsSL -o "$workspace/$archive" "$base/$archive" || fail "could not download $version"
    curl -fsSL -o "$workspace/SHA256SUMS" "$base/SHA256SUMS" || fail "could not download the checksums"
    (cd "$workspace" && grep "  $archive\$" SHA256SUMS | sha256sum -c - >/dev/null) || fail "checksum mismatch"
    tar -xzf "$workspace/$archive" -C "$workspace"
}

report_missing_libraries() {
    missing=$(ldd "$PREFIX/bin/$1" | awk '/not found/ {print $1}' | sort -u | tr '\n' ' ')
    [ -z "$missing" ] || echo "osviz: $1 needs these libraries: $missing" >&2
}

report_missing_elements() {
    command -v gst-inspect-1.0 >/dev/null || return 0
    for element in appsrc h264parse openh264dec videoconvert gtk4paintablesink; do
        gst-inspect-1.0 "$element" >/dev/null 2>&1 || echo "osviz: osviz-viewer needs the GStreamer element $element" >&2
    done
}

install_program() {
    as_owner mkdir -p "$PREFIX/bin"
    as_owner install -m 755 "$workspace/$1" "$PREFIX/bin/$1"
    echo "installed $PREFIX/bin/$1"
    report_missing_libraries "$1"
    if [ "$1" = osviz-viewer ]; then report_missing_elements; fi
}

uninstall() {
    for program in $PROGRAMS; do
        [ -e "$PREFIX/bin/$program" ] || continue
        as_owner rm "$PREFIX/bin/$program"
        echo "removed $PREFIX/bin/$program"
    done
}

main() {
    case "${1:-all}" in
        all) selected=$PROGRAMS ;;
        source | viewer) selected=osviz-$1 ;;
        uninstall) uninstall && return ;;
        -h | --help) usage && return ;;
        *) usage >&2 && exit 2 ;;
    esac
    require_supported_machine
    require_commands
    workspace=$(mktemp -d)
    trap 'rm -rf "$workspace"' EXIT
    download
    for program in $selected; do install_program "$program"; done
}

main "$@"
