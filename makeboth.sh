#!/bin/bash
set -euo pipefail

DISTRO=`git status |grep ^On|awk '{print $3}'`
echo ${DISTRO}

echo "PICO_SDK_PATH=${PICO_SDK_PATH:-<unset>}"
mkdir -p uf2
cd uf2

builds=(
  "RunCPM_pico_spi:-DRUNCPM_LEGACY_SD=ON -DPICO_BOARD=pico"
  "RunCPM_pico2_spi:-DRUNCPM_LEGACY_SD=ON -DPICO_BOARD=pico2"
  "RunCPM_pico:-DPICO_BOARD=pico RUNCPM_LEGACY_SD=OFF"
  "RunCPM_pico2:-DPICO_BOARD=pico2 RUNCPM_LEGACY_SD=OFF"
)

jobs="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

for entry in "${builds[@]}"; do
  name="${entry%%:*}"
  flags="${entry#*:}"

  rm -rf "$name"
  mkdir -p "$name"
  (
    cd "$name"
    # shellcheck disable=SC2086
    cmake $flags ../..
    make -j"$jobs"
  cp *.uf2 ../${name}.uf2
  )
done



