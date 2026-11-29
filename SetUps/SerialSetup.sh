#!/bin/sh
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd -- "$script_dir/.."

./ENSC351_GALLERY --test-ring 1
exec ./ENSC351_GALLERY
