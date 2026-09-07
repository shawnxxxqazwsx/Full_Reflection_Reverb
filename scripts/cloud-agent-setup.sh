#!/usr/bin/env bash
# Cloud Agent / Linux setup for Full Reflection Reverb.
#
# Installs the system toolchain and JUCE Linux dependencies, then builds the
# headless ISM/FDN sanity check plus the VST3 + Standalone targets in Release.
# On Linux only VST3 + Standalone are produced (AU is macOS-only); this is a
# CI/smoke build. The macOS VST3/AU/universal build lives in scripts/macos-build.sh.
#
# Safe to run repeatedly: apt install is idempotent and CMake reconfigures in place.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

JOBS="$(nproc 2>/dev/null || echo 4)"

# --- 1. System dependencies -------------------------------------------------
# Use sudo only when not already root.
SUDO=""
if [ "$(id -u)" -ne 0 ]; then
  SUDO="sudo"
fi

export DEBIAN_FRONTEND=noninteractive

APT_PACKAGES=(
  # Toolchain
  build-essential cmake ninja-build git curl pkg-config ca-certificates
  # Clang is the default `c++`/`cc` alternative on this image and targets the
  # gcc-14 toolchain, so it needs the matching libstdc++ development files.
  libstdc++-14-dev
  # JUCE Linux runtime/build dependencies (juce_gui_basics / juce_audio_devices).
  libasound2-dev libjack-jackd2-dev
  libfreetype-dev libfontconfig1-dev
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev
  libxinerama-dev libxrandr-dev libxrender-dev
  libglu1-mesa-dev mesa-common-dev
  libcurl4-openssl-dev
  # Headless display + tools for validating the GUI/Standalone without a monitor.
  xvfb x11-utils
)

if command -v apt-get >/dev/null 2>&1; then
  $SUDO apt-get update -y
  $SUDO apt-get install -y --no-install-recommends "${APT_PACKAGES[@]}"
else
  echo "apt-get not found; assuming required system packages are already present." >&2
fi

# --- 2. Configure + build ---------------------------------------------------
# Release build of the headless tests and the VST3 + Standalone plugin.
# FetchContent pulls JUCE 8.0.10 (needs network on first configure).
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DFULLREFLECTION_BUILD_TESTS=ON \
  -DFULLREFLECTION_BUILD_PLUGIN=ON

cmake --build build --config Release -j"${JOBS}"

# --- 3. Smoke check ---------------------------------------------------------
# The DSP sanity check needs no audio device or display.
ctest --test-dir build --output-on-failure

echo
echo "Setup complete. Build artifacts:"
echo "  Sanity test: build/IsmSanityCheck"
echo "  VST3:        build/FullReflectionReverb_artefacts/Release/VST3/Full Reflection Reverb.vst3"
echo "  Standalone:  build/FullReflectionReverb_artefacts/Release/Standalone/Full Reflection Reverb"
