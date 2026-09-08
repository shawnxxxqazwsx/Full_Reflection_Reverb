#!/usr/bin/env bash
# Build VST3 + AU on macOS (universal). Run from the repo root.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="${CMAKE_OSX_DEPLOYMENT_TARGET:-10.13}" \
  -DFULLREFLECTION_BUILD_TESTS=ON \
  -DFULLREFLECTION_BUILD_PLUGIN=ON \
  -DFRR_LISTENING_DEBUG_UI=OFF

cmake --build build --config Release -j"${JOBS}"

ART="build/FullReflectionReverb_artefacts/Release"
echo
echo "Built:"
echo "  VST3: ${ART}/VST3/Full Reflection Reverb.vst3"
echo "  AU:   ${ART}/AU/Full Reflection Reverb.component"
echo
echo "Install (user plug-in folders):"
echo "  mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components"
echo "  cp -R \"${ART}/VST3/\"*.vst3 ~/Library/Audio/Plug-Ins/VST3/"
echo "  cp -R \"${ART}/AU/\"*.component ~/Library/Audio/Plug-Ins/Components/"
echo
echo "Optional ad-hoc sign (not notarized):"
echo "  codesign --force --deep --sign - \"${ART}/VST3/Full Reflection Reverb.vst3\""
echo "  codesign --force --deep --sign - \"${ART}/AU/Full Reflection Reverb.component\""
echo
echo "AU validate: auval -v aufx FrRv FlRf"
