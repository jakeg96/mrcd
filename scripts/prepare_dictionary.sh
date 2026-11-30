#!/usr/bin/env bash
# Turn a StarDict archive into the four files the device downloads:
#   en-en.ifo  en-en.idx  en-en.syn  en-en.dict.dz
#
# Usage: scripts/prepare_dictionary.sh <archive URL or path> <output dir>
#
# The default source is the English Wiktionary build from
# https://github.com/xxyzz/wiktionary_stardict (CC BY-SA 4.0). The device
# needs an uncompressed .idx and a dictzip'd .dict.dz.
#
# Entries are slimmed to what the device shows (scripts/slim_dictionary.cpp,
# built from the firmware's own parser): about 1 GB of HTML becomes ~100 MB.
# Set SLIM=0 to publish the entries unchanged. Needs g++ and dictzip.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"

src="${1:?archive URL or path}"
out="${2:?output dir}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

archive="$work/archive"
if [[ "$src" == http://* || "$src" == https://* ]]; then
  curl -fL --retry 3 -o "$archive" "$src"
else
  cp "$src" "$archive"
fi

mkdir -p "$work/x"
case "$src" in
  *.tar.zst) tar --zstd -xf "$archive" -C "$work/x" ;;
  *.tar.gz | *.tgz) tar -xzf "$archive" -C "$work/x" ;;
  *.zip) unzip -q "$archive" -d "$work/x" ;;
  *) tar -xf "$archive" -C "$work/x" ;;
esac

ifo="$(find "$work/x" -name '*.ifo' | head -n 1)"
[[ -n "$ifo" ]] || { echo "no .ifo in archive" >&2; exit 1; }
dir="$(dirname "$ifo")"
stem="$(basename "$ifo" .ifo)"

mkdir -p "$out"
cp "$ifo" "$out/en-en.ifo"

if [[ -f "$dir/$stem.idx" ]]; then
  cp "$dir/$stem.idx" "$out/en-en.idx"
elif [[ -f "$dir/$stem.idx.gz" ]]; then
  gzip -dc "$dir/$stem.idx.gz" > "$out/en-en.idx"
else
  echo "no .idx in archive" >&2; exit 1
fi

if [[ -f "$dir/$stem.syn" ]]; then
  cp "$dir/$stem.syn" "$out/en-en.syn"
elif [[ -f "$dir/$stem.syn.gz" ]]; then
  gzip -dc "$dir/$stem.syn.gz" > "$out/en-en.syn"
fi

if [[ -f "$dir/$stem.dict.dz" ]]; then
  gzip -dc "$dir/$stem.dict.dz" > "$work/full.dict"  # dictzip is gzip-compatible
elif [[ -f "$dir/$stem.dict" ]]; then
  cp "$dir/$stem.dict" "$work/full.dict"
else
  echo "no .dict in archive" >&2; exit 1
fi

if [[ "${SLIM:-1}" != 0 ]]; then
  g++ -O2 -std=c++20 -I"$root/src" "$root/scripts/slim_dictionary.cpp" -o "$work/slim_dictionary"
  "$work/slim_dictionary" "$work/full.dict" "$out/en-en.idx" "$out/en-en.dict" "$work/slim.idx"
  mv "$work/slim.idx" "$out/en-en.idx"
else
  mv "$work/full.dict" "$out/en-en.dict"
fi
rm -f "$work/full.dict" "$out/en-en.dict.dz"
dictzip "$out/en-en.dict"  # writes en-en.dict.dz

# The device reads 32-bit index offsets only.
if grep -q '^idxoffsetbits=64' "$out/en-en.ifo"; then
  echo "64-bit index offsets are not supported on the device" >&2; exit 1
fi
ls -l "$out"
