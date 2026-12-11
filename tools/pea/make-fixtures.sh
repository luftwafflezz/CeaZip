#!/bin/sh
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: makes the PEA test archives in tests/data/pea with PeaZip's own
# pea program (PeaZip 10.x), so CeaZip's reader is tested against PeaZip.
# Copyright (C) 2026 _luftwaffle and CeaZip contributors
#
# Usage: make-fixtures.sh WORKDIR OUTDIR
# PEA stores absolute names, so names in the archives start with WORKDIR.
set -eu
work=$1
out=$(realpath -m "$2")
pea=${PEA:-pea}
rm -rf "$work"
mkdir -p "$work/in/dir/empty" "$work/in0/dir" "$out"
printf 'hello\n' > "$work/in/a.txt"
printf 'world\n' > "$work/in/dir/b.txt"
: > "$work/in/dir/zero.txt"
# Over one compression buffer (1 MiB), so compressed files take two blocks.
awk 'BEGIN { for (i = 0; i < 61112; i++) printf "compressible line %05d\n", i % 1000 }' \
    > "$work/in/text.txt"
# Incompressible: stored as is inside compressed archives.
cp "$(dirname "$0")/incompressible.bin" "$work/in/dir/noise.bin"
printf 'hello\n' > "$work/in0/a.txt"
printf 'world\n' > "$work/in0/dir/b.txt"

run() { QT_QPA_PLATFORM=offscreen "$pea" "$@" > /dev/null; }
for algo in NOALGO ADLER32 CRC32 CRC64 MD5 RIPEMD160 SHA1 SHA256 SHA512 \
            WHIRLPOOL SHA3_256 SHA3_512 BLAKE2S BLAKE2B; do
    run PEA "$out/algo-$algo" 0 PCOMPRESS2 "$algo" "$algo" "$algo" BATCH FROMCL "$work/in"
done
run PEA "$out/store" 0 PCOMPRESS0 CRC32 CRC64 SHA256 BATCH FROMCL "$work/in0"
run PEA "$out/fast" 0 PCOMPRESS1 CRC32 CRC32 SHA256 BATCH FROMCL "$work/in"
run PEA "$out/best" 0 PCOMPRESS3 CRC32 CRC32 SHA256 BATCH FROMCL "$work/in"
run PEA "$out/split" 3000 PCOMPRESS2 SHA256 CRC32 BLAKE2B BATCH FROMCL "$work/in"
# Two inputs side by side, and a file given alone.
run PEA "$out/two" 0 PCOMPRESS2 CRC32 CRC32 SHA256 BATCH FROMCL "$work/in0/dir" "$work/in/a.txt"
# Encrypted, password "pw": every stream encryption PEA has (the cascades'
# digit is the iteration multiplier, 0 when absent).
for algo in EAX256 TF256 SP256 EAX TF SP HMAC TRIATS TRITSA TRISAT SRIATS SRITSA SRISAT \
            HRIATS HRITSA HRISAT TRIATS1; do
    name=$(echo "$algo" | tr 'A-Z' 'a-z')
    run PEA "$out/$name" 0 PCOMPRESS2 CRC32 CRC32 "$algo" BATCH pw NOKEYFILE FROMCL "$work/in0"
done
# Split, uncompressed, with a keyfile (its first 2048 bytes count).
head -c 3000 "$(dirname "$0")/incompressible.bin" > "$work/keyfile.bin"
run PEA "$out/keyfile" 0 PCOMPRESS0 CRC32 SHA256 EAX256 BATCH pw "$work/keyfile.bin" FROMCL "$work/in0"
run PEA "$out/locked-split" 3000 PCOMPRESS2 CRC32 CRC32 TRIATS BATCH pw NOKEYFILE FROMCL "$work/in"
cp "$work/keyfile.bin" "$out/keyfile.key"
