#!/usr/bin/env bash
# Host-side helper for developers; the GitHub Actions workflow uses a separate
# ubuntu-latest job so the minimal pspdev container does not need curl.
set -euo pipefail

ROOT="third_party/tilefinch_transport"
CACHE="$ROOT/third_party/cache"
mkdir -p "$CACHE"

fetch_verified() {
    local url="$1" file="$2" expected="$3"
    if [[ ! -f "$file" ]]; then
        curl --fail --location --retry 3 --silent --show-error "$url" -o "$file.part"
        mv "$file.part" "$file"
    fi
    printf '%s  %s\n' "$expected" "$file" | sha256sum --check
}

fetch_verified "https://curl.se/download/curl-8.22.0.tar.xz" \
  "$CACHE/curl-8.22.0.tar.xz" \
  "f7ef3ae8a22e521f289803fe93543eb64c329b58aa73a9e224dfd915a2a5f4f7"

fetch_verified "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2" \
  "$CACHE/mbedtls-3.6.7.tar.bz2" \
  "a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6"
