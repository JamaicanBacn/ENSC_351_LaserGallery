set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."

echo "TESTING LED RING"
./ENSC351_GALLERY --test-ring 1

echo "TESTING IR SENSOR"
./ENSC351_GALLERY --test-ir 1

echo "TESTING SERVO"

sudo beagle-pwm-export --pin hat-32
./ENSC351_GALLERY --test-servo 1