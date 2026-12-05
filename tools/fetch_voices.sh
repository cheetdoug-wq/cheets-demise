#!/usr/bin/env bash
# Downloads the two public-domain Piper voices used to pre-render NPC dialogue (not shipped in the APK).
set -euo pipefail
cd "$(dirname "$0")" && mkdir -p voices && cd voices
base=https://huggingface.co/rhasspy/piper-voices/resolve/main/en/en_US
for v in kristin norman; do
  for e in onnx onnx.json; do
    [ -f en_US-$v-medium.$e ] || curl -sfLO "$base/$v/medium/en_US-$v-medium.$e"
  done
done
echo "voices ready"
