#!/bin/sh
set -eu

LIBSEAT_BACKEND="${LIBSEAT_BACKEND:-logind}" cage -- "$@"

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."
url=http://127.0.0.1:8080

if ! command -v python3 >/dev/null; then
    echo 'Install Python 3 on the Beagle to run the kiosk.' >&2
    exit 1
fi

if command -v chromium >/dev/null; then
    browser=chromium
elif command -v chromium-browser >/dev/null; then
    browser=chromium-browser
elif command -v firefox-esr >/dev/null; then
    browser=firefox-esr
elif command -v firefox >/dev/null; then
    browser=firefox
else
    echo 'Install Chromium or Firefox ESR on the Beagle to run the kiosk.' >&2
    exit 1
fi

compositor=
if [ -n "${WAYLAND_DISPLAY:-}" ]; then
    platform=wayland
elif [ -n "${DISPLAY:-}" ]; then
    platform=x11
elif command -v cage >/dev/null; then
    platform=wayland
    compositor=cage
else
    echo 'Run from the Beagle HDMI desktop, or use Cage from the local console.' >&2
    exit 1
fi

launch_browser() {
    if [ "$compositor" = cage ]; then
        printf 'Opening %s fullscreen in Cage.\n' "$1"
        LIBSEAT_BACKEND="${LIBSEAT_BACKEND:-logind}" cage -s -- "$@"
    else
        "$@"
    fi
}

ready() {
    python3 -c 'import urllib.request as http
opener = http.build_opener(http.ProxyHandler({}))
with opener.open("http://127.0.0.1:8080/api/state", timeout=1):
    pass' >/dev/null 2>&1
}

if ready; then
    echo 'Port 8080 is already serving a game. Close that kiosk first.' >&2
    exit 1
fi

profile=$(mktemp -d)
python3 scoreboard/server.py &
server_pid=$!
cleanup() {
    kill "$server_pid" 2>/dev/null || true
    wait "$server_pid" || true
    rm -rf -- "$profile"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

for attempt in 1 2 3 4 5 6 7 8 9 10; do
    if ! kill -0 "$server_pid" 2>/dev/null; then
        echo 'The kiosk server exited before it was ready.' >&2
        exit 1
    fi
    if ready; then
        if [ "$platform" = x11 ] && command -v xset >/dev/null; then
            xset s off -dpms s noblank 2>/dev/null || true
        fi
        case "$browser" in
            firefox*)
                if [ "$platform" = wayland ]; then
                    export MOZ_ENABLE_WAYLAND=1
                fi
                launch_browser "$browser" --no-remote --profile "$profile" --kiosk "$url/"
                ;;
            *)
                launch_browser "$browser" --ozone-platform="$platform" --kiosk --no-first-run \
                    --user-data-dir="$profile" "$url/"
                ;;
        esac
        exit 0
    fi
    sleep 0.3
done

echo 'The kiosk server did not become ready.' >&2
exit 1
