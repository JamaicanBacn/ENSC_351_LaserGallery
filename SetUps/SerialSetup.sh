#!/bin/sh
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."

echo "InitPWM"
sudo beagle-pwm-export --pin hat-32
sudo beagle-pwm-export --pin hat-33