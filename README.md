# Description:
This project includes the implementation of **Hardware Prefetch Multicast** and other implementations for comparison.

It also includes the benchmarks for performance evaluation and scripts for compilation, running experiment, and generating figures for results.

# Structure:
```shell
hardware-prefetch-multicast-artifact/
├── hardware-prefetch-multicast/
│   ├── benchmarks                        # includes source codes and executable files of benchmarks
│   ├── gem5                              # includes source codes and executable files of gem5
│   ├── benchmark-compilation.sh          # script for compiling benchmarks
│   ├── delete-benchmark.sh               # script for deleting compiled benchmarks
│   ├── gem5-compilation.sh               # script for compiling gem5
│   ├── delete-gem5.sh                    # script for deleting compiled gem5
│   ├── run-experiment-all.sh             # script for running all experiment and generating results in m5out/
│   ├── delete-m5out.sh                   # script for deleting results in m5out/
│   ├── plot-figure.sh                    # script for generating figures of results in figures/
│   └── delete-figures.sh                 # script for deleting figures in figures/
├── clean-all.sh                          # script for cleaning all compiled files and results
├── compile-all.sh                        # script for compiling gem5 and benchmarks only
├── build-docker-image.sh                 # script for building docker image
├── Dockerfile                            # file for building docker image
├── enter-docker-container.sh             # script for entering docker container
├── remove-docker-container.sh            # script for removing docker container
└── run-all.sh                            # script for compilation, running all experiments, and generating figures for results
```

# Click-to-run for all figures and result
We provide a single script named `run-all.sh` for click-to-run the full artifact. Executing `run-all.sh` includes:
- Compile gem5
- Compile benchmarks
- Run experiment
- Generate figures

# Note
We default that the experiments run at a 64-core system with the configuration of `--sweep-thread-pool-size=64` in `./hardware-prefetch-multicast/run-experiment-all.sh`. If have sufficient/insufficient resources, we suggest to increase/decrease value of this configuration to perfectly make use of the resources and get the results as soon as possible.

## Detailed Commands
To execute run-all.sh, you need to first enter the docker we provide, which includes building, setting up, and entering:
```shell
   bash build-docker-image.sh
   bash enter-docker-container.sh
```

Inside the container, run the complete workflow from the repository root. The `run-all.sh` script first calls `compile-all.sh`, then runs all experiments and generates the figures:
```shell
   bash run-all.sh
```

To compile only, without starting experiments or generating figures, run the following command from the repository root inside the container:
```shell
   bash compile-all.sh
```

The `compile-all.sh` script enters `hardware-prefetch-multicast/`, runs `gem5-compilation.sh` first, and then runs `benchmark-compilation.sh`. It stops if either compilation step fails. Preserve this order when compiling manually because the scripts select the compilers required by each stage. You do not need to run `compile-all.sh` separately before `run-all.sh`.

The complete workflow is:
```text
run-all.sh
  -> compile-all.sh
       -> gem5-compilation.sh
       -> benchmark-compilation.sh
  -> run-experiment-all.sh
  -> plot-figure.sh
```

The results locate in `./hardware-prefetch-multicast/m5out/`, and the reproduce figures locate in `./hardware-prefetch-multicast/figures/reproduce/`.

After you exitting the docker, you can stop and remove the docker:
```shell
   bash remove-docker-container.sh
```

If you want to delect all the compiled file, results and figures, please execute:
```shell
   bash clean-all.sh
```

## Experiment parameters

The main HPM experiments use timeout/leader-switch thresholds of 768/4096 for 16 cores and 2048/16384 for 64 cores. The 16-core sensitivity sweeps use timeout values 256, 512, 768, 1024, 1536 with switch fixed at 4096, and switch values 1024, 2048, 4096, 8192, 16384 with timeout fixed at 768.
