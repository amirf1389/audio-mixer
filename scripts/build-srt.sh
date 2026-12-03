#!/bin/sh
# Builds the two libraries the AmF X1 SRT extension is made of, as STATIC libraries, into one prefix:
#   SRT       https://github.com/Haivision/srt   (Secure Reliable Transport, MPL-2.0)
#   Mbed TLS  https://github.com/Mbed-TLS/mbedtls (the AES behind SRT's passphrase, Apache-2.0)
# Nothing of them is kept in this repository: both are fetched at the pinned tags below.
#
#   scripts/build-srt.sh host  [prefix]      this machine (the tests)            default prefix: .srt/host
#   scripts/build-srt.sh mingw [prefix]      Windows x64 with mingw-w64 (the DLL) default prefix: .srt/mingw
#
# Then: cmake -DAMFB_SRT_PREFIX=<prefix> ... (engine/cpp builds "AmF X1 SRT" only when the prefix is given).
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="${1:-host}"; P="${2:-$ROOT/.srt/$T}"; SRC="${AMFB_SRT_SRC:-$ROOT/.srt/src}"
SRT_TAG=v1.5.4; MBED_TAG=v3.6.2
mkdir -p "$SRC" "$P"
[ -d "$SRC/srt" ] || git clone -q --depth 1 --branch "$SRT_TAG" https://github.com/Haivision/srt.git "$SRC/srt"
[ -d "$SRC/mbedtls" ] || git clone -q --depth 1 --branch "$MBED_TAG" --recurse-submodules --shallow-submodules https://github.com/Mbed-TLS/mbedtls.git "$SRC/mbedtls"
TC=""; [ "$T" = mingw ] && TC="-DCMAKE_TOOLCHAIN_FILE=$ROOT/install/windows/mingw-cross.cmake"
J="$(nproc 2>/dev/null || echo 4)"
cmake -S "$SRC/mbedtls" -B "$P/build-mbedtls" $TC -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DUSE_STATIC_MBEDTLS_LIBRARY=ON -DMBEDTLS_FATAL_WARNINGS=OFF >/dev/null
cmake --build "$P/build-mbedtls" -j"$J" --target install >/dev/null
cmake -S "$SRC/srt" -B "$P/build-srt" $TC -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DENABLE_APPS=OFF -DENABLE_ENCRYPTION=ON -DUSE_ENCLIB=mbedtls \
  -DMBEDTLS_PREFIX="$P" -DCMAKE_PREFIX_PATH="$P" -DMBEDTLS_INCLUDE_DIR="$P/include" -DMBEDTLS_LIB="$P/lib/libmbedtls.a" -DMBEDCRYPTO_LIB="$P/lib/libmbedcrypto.a" -DMBEDX509_LIB="$P/lib/libmbedx509.a" -DENABLE_CXX11=ON -DENABLE_UNITTESTS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 >/dev/null
cmake --build "$P/build-srt" -j"$J" --target install >/dev/null
mkdir -p "$P/licenses"; cp "$SRC/srt/LICENSE" "$P/licenses/SRT-LICENSE.txt"; cp "$SRC/mbedtls/LICENSE" "$P/licenses/MbedTLS-LICENSE.txt"
echo "SRT $SRT_TAG + Mbed TLS $MBED_TAG ($T) in $P"; ls "$P/lib" | grep -E '\.a$' | tr '\n' ' '; echo
