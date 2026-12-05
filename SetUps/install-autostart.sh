#!/usr/bin/env bash
# Install with: sudo ~/laser-gallery-ui-stage/SetUps/install-autostart.sh
set -euo pipefail
if [ "$(id -u)" -ne 0 ]; then
    echo 'Run this installer with sudo.' >&2
    exit 1
fi
stage=/home/nicholas/laser-gallery-ui-stage
[ -x "$stage/ENSC351_GALLERY" ] && [ -f "$stage/scoreboard/server.py" ]
install -d -m 755 /usr/local/libexec
install -m 755 "$stage/SetUps/laser-gallery-autostart.sh" /usr/local/libexec/laser-gallery-autostart
install -m 644 "$stage/SetUps/laser-gallery.service" /etc/systemd/system/laser-gallery.service
systemctl daemon-reload
systemctl enable laser-gallery.service
echo 'Automatic game startup is enabled. Reboot the Beagle to test it.'
