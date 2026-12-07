#!/bin/bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
mkdir -p figures
mkdir -p figures/reproduce

mkdir -p figures/background
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list baseline stride --scheme-names NoPrefetch Stride --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/background --plot --print-csv --action runtime --num-cpus 16 64
cp figures/background/all-cpus-speedup-background.pdf ./figures/reproduce/Fig_1.pdf

mkdir -p figures/speedup
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride bingo-stride prepush-multicast-feedback-restart-ratio prepush-stride softprepush dynprepush --scheme-names Stride L1Bingo-L2Stride PushMulticast PushMulticast-S SPM HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/speedup --plot --print-csv --action runtime --num-cpus 16 64
cp figures/speedup/all-cpus-speedup-mpki-categories.pdf ./figures/reproduce/Fig_14.pdf

mkdir -p figures/multicast-usage
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride bingo-stride prepush-stride softprepush dynprepush --scheme-names Stride Bingo-Stride PushMulticast-S SPM HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/multicast-usage --plot --print-csv --action prepush --num-cpus 16 64
cp figures/multicast-usage/all-prepush-breakdown-percentage.pdf ./figures/reproduce/Fig_15.pdf

mkdir -p figures/traffic
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride bingo-stride prepush-multicast-feedback-restart-ratio prepush-stride softprepush dynprepush --scheme-names Stride L1Bingo-L2Stride PushMulticast PushMulticast-S SPM HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/traffic --plot --print-csv --action traffic --num-cpus 16 64
cp figures/traffic/concise-normalized-traffic-breakdown.pdf ./figures/reproduce/Fig_16.pdf
cp figures/traffic/normalized-l2-in-eject-traffic-breakdown.pdf ./figures/reproduce/Fig_17.pdf
cp figures/traffic/normalized-llc-in-eject-traffic-breakdown.pdf ./figures/reproduce/Fig_18.pdf

mkdir -p figures/llc-bandwidth
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride bingo-stride prepush-multicast-feedback-restart-ratio prepush-stride softprepush dynprepush --scheme-names Stride L1Bingo-L2Stride PushMulticast PushMulticast-S SPM HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/llc-bandwidth --plot --print-csv --action llc-bandwidth --num-cpus 16 64
cp figures/llc-bandwidth/llc_bandwidth.pdf ./figures/reproduce/Fig_19.pdf

mkdir -p ./figures/TimeoutThreshold
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride dynprepush-256-4096 dynprepush-512-4096 dynprepush-768-4096 dynprepush-1024-4096 dynprepush-1536-4096 --scheme-names Baseline 256 512 768 1024 1536 --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/TimeoutThreshold --plot --print-csv --action sensitivity --num-cpus 16
cp figures/TimeoutThreshold/speedup.pdf ./figures/reproduce/Fig_20.pdf

mkdir -p ./figures/SwitchThreshold
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride dynprepush-768-1024 dynprepush-768-2048 dynprepush-768-4096 dynprepush-768-8192 dynprepush-768-16384 --scheme-names Baseline 1024 2048 4096 8192 16384 --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/SwitchThreshold --plot --print-csv --action sensitivity --num-cpus 16
cp figures/SwitchThreshold/speedup.pdf ./figures/reproduce/Fig_21.pdf

mkdir -p figures/linkstudy
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride dynprepush --scheme-names Stride HPM --link-widths 64 128 256 512 --m5out-dir ./m5out --fig-dir ./figures/linkstudy --plot --print-csv --action runtime-link-widths --num-cpus 16 64
cp figures/linkstudy/Link-Width-Study.pdf ./figures/reproduce/Fig_22.pdf

mkdir -p figures/all-speedup-morebenchmarks
python3 ./utils/process-stats.py --benchmark-list bfs hotspot lud nw srad blackscholes-large bodytrack-large fluidanimate-large --benchmark-names bfs hotspot lud nw srad blackscholes bodytrack fluidanimate --scheme-list stride dynprepush --scheme-names Stride HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/all-speedup-morebenchmarks --plot --print-csv --action runtime --num-cpus 16 64
cp figures/all-speedup-morebenchmarks/all-cpus-speedup-mpki-categories-nowarm.pdf ./figures/reproduce/Fig_23.pdf

mkdir -p figures/ablation
python3 ./utils/process-stats.py --benchmark-list cachebw readbw_multilevel backprop conv3dfoowarm mlp mv particlefilter-2fr --benchmark-names cachebw multilevel backprop conv3d mlp mv particlefilter --scheme-list stride dynprepush-nothing dynprepush-train-free dynprepush-latency-aware dynprepush --scheme-names Stride MulticastPrefetch FreeTraining LatencyAware HPM --link-widths 64 128 256 512 --m5out-dir ./m5out/link-128bits --fig-dir ./figures/ablation --plot --print-csv --action runtime --num-cpus 16 64
cp figures/ablation/ablation-speedup.pdf ./figures/reproduce/Fig_24.pdf
