#!/usr/bin/env bash
# Started as root by systemd. The game server and display helper run as nicholas.
set -euo pipefail
stage=/home/nicholas/laser-gallery-ui-stage
user=nicholas
url=http://127.0.0.1:8080/

cd "$stage"
[ -x "$stage/ENSC351_GALLERY" ] && [ -f "$stage/scoreboard/server.py" ]
[ -f "$stage/SetUps/kiosk-display.py" ]

# The PWM device can appear shortly after the service starts.
if [ ! -e /dev/hat/pwm/GPIO12/period ]; then
    /usr/sbin/beagle-pwm-export --pin hat-32
fi

# ALSA resolves the card name when a round begins, including a dock plugged in later.
cat > /run/laser-gallery-alsa.conf <<'ALSA'
</usr/share/alsa/alsa.conf>
pcm.!default { type plug slave.pcm "hw:Audio,0" }
ctl.!default { type hw card "Audio" }
ALSA
chmod 644 /run/laser-gallery-alsa.conf

server_pid=
display_pid=
helper_pid=
cleanup() {
    trap - EXIT TERM INT
    for pid in "$helper_pid" "$display_pid" "$server_pid"; do
        if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; fi
    done
    wait || true
}
trap cleanup EXIT
trap 'exit 0' TERM INT

/usr/sbin/runuser -u "$user" -- env \
    LD_LIBRARY_PATH="$stage/lib" ALSA_CONFIG_PATH=/run/laser-gallery-alsa.conf \
    python3 -u scoreboard/server.py &
server_pid=$!

# Start even if HDMI is attached after power-up, without racing display detection.
while [ ! -r /sys/class/drm/card0-HDMI-A-1/status ] || \
      [ "$(cat /sys/class/drm/card0-HDMI-A-1/status 2>/dev/null)" != connected ]; do
    kill -0 "$server_pid" 2>/dev/null || { wait "$server_pid"; exit 1; }
    sleep 2
done

# Run the sizing helper independently; retry if Firefox is slow to start.
(
    while kill -0 "$server_pid" 2>/dev/null; do
        /usr/sbin/runuser -u "$user" -- env DISPLAY=:0 \
            python3 -u "$stage/SetUps/kiosk-display.py" || true
        sleep 2
    done
) &
helper_pid=$!

# On this board the touchscreen session runs on virtual console 3.
openvt -f -w -c 3 -s -- xinit /usr/bin/firefox --kiosk "$url" -- :0 vt3 &
display_pid=$!

# A deliberate Exit Program shuts the server down cleanly. Failures are retried
# by systemd; the EXIT trap tears down the other components.
set +e
wait -n "$server_pid" "$display_pid"
status=$?
set -e
exit "$status"
