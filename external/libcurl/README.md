# external/libcurl — build notes & recommended flags

This directory contains notes and helper scripts for building libcurl for the browser
project with HTTP/2 and HTTP/3 enabled.

Recommended dependencies (pin exact versions in your CI):
- OpenSSL (or BoringSSL) for TLS
- nghttp2 for HTTP/2
- nghttp3 + ngtcp2 OR quiche for HTTP/3 / QUIC support

Example Linux build (adjust prefix paths for your environment):

./buildconf && ./configure \
  --with-ssl=/usr/local/ssl \
  --with-nghttp2=/usr/local \
  --with-nghttp3=/usr/local \
  --with-ngtcp2=/usr/local \
  --enable-http \
  --enable-ipv6 \
  --disable-shared \
  --enable-static \
  --with-libssh2=/usr/local

See curl's official documentation for current HTTP/3 build instructions and
compatibility notes (ngtcp2/nghttp3 vs quiche and TLS backend constraints).

The script build_flags.sh in this directory is a starting point; pin versions in CI.
