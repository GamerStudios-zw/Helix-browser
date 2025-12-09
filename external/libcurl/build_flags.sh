#!/usr/bin/env bash
# Example env / flags used when building curl for this project.
# Edit prefixes to match where dependencies are installed.

export PREFIX="/usr/local"
export OPENSSL_DIR="$PREFIX"
export NGHTTP2_DIR="$PREFIX"
export NGHTTP3_DIR="$PREFIX"
export NGTCP2_DIR="$PREFIX"

./buildconf && ./configure \
  --with-ssl=$OPENSSL_DIR \
  --with-nghttp2=$NGHTTP2_DIR \
  --with-nghttp3=$NGHTTP3_DIR \
  --with-ngtcp2=$NGTCP2_DIR \
  --enable-http \
  --enable-ipv6 \
  --disable-shared \
  --enable-static
