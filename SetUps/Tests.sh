set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."

echo "TESTING LED RING"
./ENSC351_GALLERY --test-ring 1
./ENSC351_GALLERY --test-ring 2
./ENSC351_GALLERY --test-ring 3
./ENSC351_GALLERY --test-ring 4
./ENSC351_GALLERY --test-ring 5
./ENSC351_GALLERY --test-ring 6

echo "TESTING IR SENSOR"
./ENSC351_GALLERY --test-ir 1
./ENSC351_GALLERY --test-ir 2
./ENSC351_GALLERY --test-ir 3
./ENSC351_GALLERY --test-ir 4
./ENSC351_GALLERY --test-ir 5
./ENSC351_GALLERY --test-ir 6

echo "TESTING SERVO"

sudo beagle-pwm-export --pin hat-32
sudo beagle-pwm-export --pin hat-33
./ENSC351_GALLERY --test-servo 1
./ENSC351_GALLERY --test-servo 3