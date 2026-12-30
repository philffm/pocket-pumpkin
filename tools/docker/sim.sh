#!/bin/sh
# Inside the build container, after setup.sh: the simulator build (arm64) of the core libraries.
set -eu
cd /work/PumpkinOS/src
build() {
  make -j6 MACHINE=aarch64 BITS=64 OSNAME=GNU/Linux WARN_FLAGS="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0" \
    OPTIMIZATION=-O2 LOGTRAP= BUILD_DEBUG= BASE_MODULES="${MODULES:-libpit lua libpumpkin libos}" EXTRA_MODULES="libkindlesim linux" \
    > /work/sim-build.log 2>&1
}
# the parallel link steps race the first time (docs/BUILDING.md)
build || build || { grep -E "error:|\*\*\*|fatal|ERROR|cannot find" /work/sim-build.log | head -8; exit 1; }
ls ../bin
