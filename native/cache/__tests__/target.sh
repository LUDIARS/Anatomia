#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/target.golden"
[[ ${#data[@]} == 15 ]]
tmp=$(/usr/bin/mktemp -d)
trap '/bin/rm -rf -- "$tmp"' EXIT
cd "$tmp"
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
failure='{"jsonrpc":"2.0","id":2,"result":{"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]}}'
request() {
  local reply
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture verify-target)
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) ]]
}
/bin/mkdir -p repo/src cache
before='int echo(int x){return x;}'
after='int echo(int x){return 7;}'
for f in left right other; do printf '%s\n' "$before" >"repo/src/$f.cpp"; done
for i in {1..6}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  files[i]=cache/$name
  printf %s "${data[i]#* }" >"${files[i]}"
done
patch() {
  local p=$1
  printf '%s' "diff --git a/$p b/$p\n--- a/$p\n+++ b/$p\n@@ -1 +1 @@\n-${2-$before}\n+${3-$after}\n"
}
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
left=$(patch src/left.cpp)
right=$(patch src/right.cpp)
expect_match() {
  call "$1"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[$2]#* }"'}' ]]
}
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
expect_match "$left" 7
expect_match "$right" 8
expect_match "${left//\\n/\\r\\n}" 7
reject "$(patch src/left.cpp "$before" "$before")"
reject "$(patch src/other.cpp)"
reject "$(patch src/missing.cpp)"
reject "$after"
reject "$(patch src/left.cpp "$after" "$before")"
reject ''
reject "$(patch ../left.cpp)"
reject "$(patch /src/left.cpp)"
reject "$(patch src/../src/left.cpp)"
reject "$(patch src//left.cpp)"
reject "$(patch src/left.cpp "$before" "${after/echo/copy}")"
reject "${left/left/right}"
reject "${left/+1/+2}"
reject "$left$right"
reject "${left}@@ -1 +1 @@\n"
reject "${left/7;/7+;}"
# Removing even the unmodified domain must invalidate the whole comparison.
for i in 1 2 3 4 5 6; do
  /bin/mv "${files[i]}" held
  if [[ ${files[i]} == cache/fb091fe9194b38861751294fc82f025f1b5f557bb6b4c281a92d28fb68e1048a.json ]]; then
    # One changed-text vector belongs only to the old Node empty diff.
    expect_match "$left" 7
  else
    reject "$left"
  fi
  /bin/mv held "${files[i]}"
done
/bin/mv repo/src/right.cpp held
reject "$left"
/bin/ln -s other.cpp repo/src/right.cpp
reject "$right"
/bin/unlink repo/src/right.cpp
/bin/mv held repo/src/right.cpp
expect_match "$right" 8
echo "scoped replacements matched, $count rejected, recovery matched"
