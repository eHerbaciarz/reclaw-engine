#!/usr/bin/env bash
# The devkitPro repositories do not supply a Wii (libogc) HTTPS stack.
# Pin the upstream Wii port packages and their SHA-256 digests.
set -euo pipefail
: "${DEVKITPRO:?DEVKITPRO must point to the devkitPro SDK}"
base='https://github.com/AndrewPiroli/wii-curl/releases/download/c8.12.1%2Bm3.6.2'
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
cat > SHA256SUMS <<'SUMS'
7116ae86cbc6bfba4a54dffbd0c57aecdddced22d1aab103b5b6ab475c0aef0a  libwiisocket-0.1-1-any.pkg.tar.gz
8d2b952cbbd80532f7ffe1927a5593940f50c65451015e963d7ca1d4dfeefdbe  wii-curl-8.12.1-1-any.pkg.tar.gz
8c363f88b0c95103758f290db832504f7384ed0ebb6eed689b793b80dcf014cc  wii-mbedtls-3.6.2-2-any.pkg.tar.gz
SUMS
while read -r hash file; do
    curl --fail --location --retry 3 --proto '=https' --proto-redir '=https' "$base/$file" --output "$file"
done < SHA256SUMS
sha256sum --check SHA256SUMS
for file in *.pkg.tar.gz; do
    tar -xzf "$file" --strip-components=2 -C "$DEVKITPRO" opt/devkitpro
done
test -f "$DEVKITPRO/portlibs/wii/include/curl/curl.h"
test -f "$DEVKITPRO/portlibs/wii/lib/libcurl.a"
test -f "$DEVKITPRO/libogc/lib/wii/libwiisocket.a"
