#!/bin/bash
set -e
cd -- "$(dirname -- "$0")/hardware-prefetch-multicast"
bash gem5-compilation.sh
bash benchmark-compilation.sh
