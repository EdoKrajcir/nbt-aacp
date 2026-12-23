#!/usr/bin/env bash
set -euo pipefail
: "${RUNNER_TEMP:?}" "${GITHUB_ENV:?}"
cache="$RUNNER_TEMP/nbt-cache"
mkdir -p "$cache"
archive="$cache/nbt-toolchain-1.5.0-linux-x86_64.tar.xz"
if [[ ! -f "$archive" ]]; then
  curl --fail --retry 3 --silent --show-error --location --proto '=https' \
    "https://github.com/NBTFoundry/toolchains/releases/download/v1.5.0/$(basename "$archive")" -o "$archive"
fi
echo "bf721610ae25aae0277e389650212186aa1f1b265c922b94945342b571c2f908  $archive" | sha256sum --check -
tar -xJf "$archive" -C "$RUNNER_TEMP"
echo "NBT_TOOLCHAIN=$RUNNER_TEMP/nbt-toolchain-1.5.0" >> "$GITHUB_ENV"
