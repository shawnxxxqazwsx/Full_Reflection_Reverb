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
  -DFRR_LISTENING_DEBUG_UI=ON

cmake --build build --config Release -j"${JOBS}"

ART="build/FullReflectionReverb_artefacts/Release"

copy_font_licenses() {
  local dest="$1"
  mkdir -p "${dest}/comfortaa" "${dest}/figtree"
  cp -f Fonts/NOTICE.txt "${dest}/NOTICE.txt"
  cp -f Fonts/comfortaa/OFL.txt "${dest}/comfortaa/OFL.txt"
  cp -f Fonts/figtree/OFL.txt "${dest}/figtree/OFL.txt"
  echo "  licenses: ${dest}"
}

echo
echo "Font licenses (OFL + NOTICE):"
shopt -s nullglob
for bundle in "${ART}/VST3/"*.vst3 "${ART}/AU/"*.component; do
  copy_font_licenses "${bundle}/Contents/Resources/Licenses"
done
if [[ -d "${ART}/Standalone/Lumora Veil.app" ]]; then
  copy_font_licenses "${ART}/Standalone/Lumora Veil.app/Contents/Resources/Licenses"
else
  copy_font_licenses "${ART}/Standalone/Licenses"
fi
shopt -u nullglob

echo
echo "Built:"
echo "  VST3: ${ART}/VST3/Lumora Veil.vst3"
echo "  AU:   ${ART}/AU/Lumora Veil.component"
echo
echo "Install (user plug-in folders):"
echo "  mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components"
echo "  cp -R \"${ART}/VST3/\"*.vst3 ~/Library/Audio/Plug-Ins/VST3/"
echo "  cp -R \"${ART}/AU/\"*.component ~/Library/Audio/Plug-Ins/Components/"
echo
echo "Optional ad-hoc sign (not notarized):"
echo "  codesign --force --deep --sign - \"${ART}/VST3/Lumora Veil.vst3\""
echo "  codesign --force --deep --sign - \"${ART}/AU/Lumora Veil.component\""
echo
echo "AU validate: auval -v aufx FrRv FlRf"
