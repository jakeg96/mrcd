#!/usr/bin/env bash
# Turn a StarDict archive into the four files the device downloads:
#   en-en.ifo  en-en.idx  en-en.syn  en-en.dict.dz
#
# Usage: scripts/prepare_dictionary.sh <archive URL or path> <output dir>
#
# The default source is the English Wiktionary build from
# https://github.com/xxyzz/wiktionary_stardict (CC BY-SA 4.0). The device
# needs an uncompressed .idx and a dictzip'd .dict.dz.
set -euo pipefail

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
  cp "$dir/$stem.dict.dz" "$out/en-en.dict.dz"
elif [[ -f "$dir/$stem.dict" ]]; then
  cp "$dir/$stem.dict" "$out/en-en.dict"
  dictzip "$out/en-en.dict"  # writes en-en.dict.dz
else
  echo "no .dict in archive" >&2; exit 1
fi

# The device reads 32-bit index offsets only.
if grep -q '^idxoffsetbits=64' "$out/en-en.ifo"; then
  echo "64-bit index offsets are not supported on the device" >&2; exit 1
fi
ls -l "$out"
