#!/bin/bash
set -euo pipefail
umask 077
export PATH=/usr/bin:/bin
objects=$(realpath "${1:?path to trusted d4e5e5c limited build out}")
cd "$(dirname "$0")"
work=$(mktemp -d)
export TMPDIR=$work
for name in unit review; do
  c++ -std=c++23 -Os -pipe -s -Wall -Wextra -Werror "$name.cpp" \
    "$objects"/{adapter,hash,lookup,merkle,normalize,parser,runtime,scanner,signature,source}.o -lcrypto -o "$work/$name"
  PATH=/nonexistent /usr/bin/python3 test.py "$work/$name"
  if [[ $name == unit ]]; then unlink "$work/unit"; fi
done
echo "isolated candidate $work/review"
