#!/usr/bin/env bash
# Fetches what the Linux build needs into ./deps/linux: ONNX Runtime (CPU
# build) and the two models. libobs comes from the installed OBS Studio package.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
deps="$root/deps/linux"
dl="$deps/_downloads"
mkdir -p "$dl" "$deps/onnxruntime" "$deps/models" "$deps/models-audio"

# fetch <url> <sha256> <output file>
fetch() {
    if [ ! -f "$3" ] || ! echo "$2  $3" | sha256sum --check --status; then
        echo "Downloading $1"
        curl --fail --silent --show-error --location --retry 3 --output "$3.part" "$1"
        echo "$2  $3.part" | sha256sum --check --quiet
        mv "$3.part" "$3"
    fi
}

ort_version=1.22.0
fetch "https://github.com/microsoft/onnxruntime/releases/download/v$ort_version/onnxruntime-linux-x64-$ort_version.tgz" \
    8344d55f93d5bc5021ce342db50f62079daf39aaafb5d311a451846228be49b3 "$dl/onnxruntime-$ort_version.tgz"
tar -xzf "$dl/onnxruntime-$ort_version.tgz" -C "$deps/onnxruntime" --strip-components=1

fetch "https://raw.githubusercontent.com/royshil/obs-backgroundremoval/1.3.0/data/models/mediapipe.onnx" \
    7f785cf032261a07af7b845f891cab30da3f0757c7b362310e089e3aa8e8860a "$deps/models/mediapipe.onnx"

audio="$deps/models-audio/deepfilternet3.onnx"
audio_sha=b758c49d6708a5b7979e3de185705a8a4915076c862fb17b1b304d9a72b75cdc
if [ ! -f "$audio" ]; then
    echo "Downloading the audio model"
    curl --fail --silent --show-error --location --retry 3 --output "$dl/dfn3.tar" \
        "https://raw.githubusercontent.com/grazder/DeepFilterNet/torchDF_main/models/DeepFilterNet3_torchDF_onnx.tar"
    tar -xf "$dl/dfn3.tar" -C "$dl" DeepFilterNet3_torchDF_onnx/denoiser_model.onnx
    cp "$dl/DeepFilterNet3_torchDF_onnx/denoiser_model.onnx" "$audio.part"
    echo "$audio_sha  $audio.part" | sha256sum --check --quiet
    mv "$audio.part" "$audio"
fi

echo "Dependencies ready in $deps"
