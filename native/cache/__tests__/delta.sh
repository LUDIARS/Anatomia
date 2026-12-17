#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/delta.golden"
[[ ${#data[@]} == 44 ]]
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
args=(src/cache/work.cpp)
/bin/mkdir -p repo/spec/domains repo/src/cache cache
printf %s "${data[0]}" > repo/spec/domains/cache.json
printf '%s\n' "${data[@]:1:18}" > repo/src/cache/work.cpp
for i in {35..43}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
match() {
  call "${data[19+$1]:1:-1}"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[27+$1]}"'}' ]]
}
for i in {0..7}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
a=${data[19]:1:-1}
b=${data[20]:1:-1}
c=${data[21]:1:-1}
reject "${a//work.cpp/missing.cpp}"
reject "${a/work.cpp/other.cpp}"
reject "$a$b"
reject "${c/+6,3/+5,3}"
reject "${c/-5,4 +6,3/-3,4 +4,3}"
reject "${c/-5,4 +6,3/-1,4 +2,3}"
reject "${b/-5,4/-5,3}"
reject "${a/+1,4/+1,3}"
reject "${a/-1,3/-0,3}"
reject "${a/+1,4/+1,33}"
reject "${b/-5,4 +5,3/-16,4 +16,3}"
reject "${b/int y/int z}"
reject "${c/alpha/zebra}"
reject "${a/return x/return 7}"
reject "${a/int y/int x}"
reject "${a/x + 1/call()}"
reject "${a:0:-4}"
short=${a:0:-4}
reject "${short/1,3 +1,4/1,2 +1,3}"
/bin/mv cache saved
/bin/mkdir cache
reject "$a"
/bin/rmdir cache
/bin/mv saved cache
# The last hunk has a stale preimage. No result from the first may escape.
/bin/sed -i 's/int alpha/int other/' repo/src/cache/work.cpp
reject "$c"
printf '%s\n' "${data[@]:1:18}" > repo/src/cache/work.cpp
match 2
echo "8 complete delta responses, $count rejections and restored response"
