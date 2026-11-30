#!/bin/sh
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."

echo "InitPWM"
sudo beagle-pwm-export --pin hat-32

echo "TESTING LED RING"
./ENSC351_GALLERY --test-ring 1

echo "TESTING IR SENSOR"
./ENSC351_GALLERY --test-ir 1
