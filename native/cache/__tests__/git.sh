#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/git.golden"
[[ ${#data[@]} == 54 ]]
tmp=$(/usr/bin/mktemp -d)
trap '/bin/rm -rf -- "$tmp"' EXIT
cd "$tmp"
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
failure='{"jsonrpc":"2.0","id":2,"result":{"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]}}'
request() {
  local reply
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture verify-config "${args[@]}")
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) ]]
}
args=(src/cache/c.cpp src/cache/a.cpp src/cache/b.cpp)
/bin/mkdir -p repo/spec/domains repo/src/cache cache
printf %s "${data[0]}" > repo/spec/domains/cache.json
printf '%s\n' "${data[@]:1:3}" > repo/src/cache/a.cpp
printf '%s\n' "${data[@]:4:4}" > repo/src/cache/b.cpp
printf '%s\n' "${data[@]:8:2}" > repo/src/cache/c.cpp
for i in {49..53}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
match() {
  call "${data[10+$1]:1:-1}"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[19+$1]}"'}' ]]
}
for i in {0..8}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
for i in {28..48}; do reject "${data[i]:1:-1}"; done
all=${data[18]:1:-1}
# An incomplete scope and an altered old file must invalidate every section.
/bin/mv repo/src/cache/a.cpp saved
reject "$all"
printf '%s\n' "${data[1]}" "${data[2]/left/right}" "${data[3]}" > repo/src/cache/a.cpp
reject "$all"
/bin/mv saved repo/src/cache/a.cpp
/bin/mv cache records
/bin/mkdir cache
reject "$all"
/bin/rmdir cache
/bin/mv records cache
match 8
echo "9 Git responses, $count rejections and restored response"
