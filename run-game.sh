#!/usr/bin/env bash
# Start the C game and its HDMI touchscreen interface on the Beagle.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
root=$PWD
url=http://127.0.0.1:8080
log=/tmp/laser-gallery-ui.log
[ -x "$root/ENSC351_GALLERY" ] && [ -f "$root/scoreboard/server.py" ] || { echo 'Run this script from the staged game folder containing ENSC351_GALLERY.' >&2; exit 1; }
if [ ! -e /dev/hat/pwm/GPIO12/period ]; then
    echo 'Setting up the servo (sudo password may be required)...'
    sudo /usr/sbin/beagle-pwm-export --pin hat-32
fi
if ! aplay -l 2>/dev/null | grep -q 'card [0-9]*: Audio \[USB Audio\]'; then
    echo 'Dock headphone audio not detected. Connect the dock and try again.' >&2
    exit 1
fi
if [ ! -e /dev/serial/by-id/usb-Arduino__www.arduino.cc__0043_13448474939351119886-if00 ]; then
    echo 'Arduino LED controller not detected. Connect its USB cable and try again.' >&2
    exit 1
fi
config=/tmp/laser-dock-alsa.conf
cat > "$config" <<'ALSA'
</usr/share/alsa/alsa.conf>
pcm.!default { type plug slave.pcm "hw:Audio,0" }
ctl.!default { type hw card "Audio" }
ALSA
if pgrep -u "$(id -u)" -f '^python3 -u scoreboard/server.py$' >/dev/null; then
    echo 'Game server is already running.'
else
    if python3 -c 'import socket; s=socket.socket(); s.settimeout(1); exit(s.connect_ex(("127.0.0.1",8080)) == 0)' ; then :; else
        echo 'Port 8080 is already in use by another program. Stop it before starting the C game.' >&2
        exit 1
    fi
    nohup env LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ALSA_CONFIG_PATH="$config" python3 -u scoreboard/server.py </dev/null >"$log" 2>&1 &
    for n in {1..30}; do
        if python3 -c 'import urllib.request; urllib.request.urlopen("http://127.0.0.1:8080/api/state",timeout=1)' >/dev/null 2>&1; then break; fi
        sleep 0.2
    done
    if ! python3 -c 'import urllib.request; urllib.request.urlopen("http://127.0.0.1:8080/api/state",timeout=1)' >/dev/null 2>&1; then
        echo "Game server did not start. See $log" >&2; exit 1
    fi
fi
if [ -S /tmp/.X11-unix/X0 ] && pgrep -f 'firefox-esr --kiosk http://127.0.0.1:8080/' >/dev/null; then
    echo 'Game is already open on the screen.'
else
    if [ -S /tmp/.X11-unix/X0 ]; then
        echo 'A different graphical session is already using display :0. Close it before starting the game.' >&2
        exit 1
    fi
    if ps -t tty3 -o pid= 2>/dev/null | grep -q '[0-9]'; then
        echo 'Virtual console 3 is being used by another program; close it before starting the game.' >&2
        exit 1
    fi
    # The previous X session may have left tty3 allocated after its processes exited.
    # Reuse it only after checking that no process remains on it.
    pkill -u "$(id -u)" -f "^python3 -u $root/SetUps/kiosk-display.py$" 2>/dev/null || true
    echo 'Opening the game on the screen (sudo password may be required)...'
    sudo -v
    sudo -n openvt -f -c 3 -s -- xinit /usr/bin/firefox --kiosk "$url/" -- :0 vt3 </dev/null >/tmp/laser-game-display.log 2>&1 &
    display_pid=$!
    opened=false
    for n in {1..40}; do
        if [ -S /tmp/.X11-unix/X0 ] && pgrep -f 'firefox-esr --kiosk http://127.0.0.1:8080/' >/dev/null; then
            opened=true
            break
        fi
        if ! kill -0 "$display_pid" 2>/dev/null; then break; fi
        sleep 0.5
    done
    if [ "$opened" != true ]; then
        echo 'The game screen did not start. Details:' >&2
        tail -12 /tmp/laser-game-display.log >&2 || true
        exit 1
    fi
fi
# Apply kiosk sizing and hide the pointer after the window appears.
if ! pgrep -u "$(id -u)" -f "^python3 -u $root/SetUps/kiosk-display.py$" >/dev/null; then
    nohup env DISPLAY=:0 python3 -u "$root/SetUps/kiosk-display.py" </dev/null >/tmp/laser-game-display-helper.log 2>&1 &
fi
echo 'Game ready. Tap a game mode on the screen.'
echo "If the screen does not open, check /tmp/laser-game-display.log."
