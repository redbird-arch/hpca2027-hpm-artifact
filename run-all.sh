#!/bin/bash
set -e
cd -- "$(dirname -- "$0")"
bash compile-all.sh
cd hardware-prefetch-multicast
bash run-experiment-all.sh
bash plot-figure.sh
