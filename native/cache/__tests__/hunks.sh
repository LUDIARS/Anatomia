#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/hunks.golden"
[[ ${#data[@]} == 26 ]]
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
printf '%s\n' "${data[@]:1:6}" > repo/src/cache/work.cpp
for i in {19..25}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
match() {
  call "${data[7+$1]:1:-1}"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[13+$1]}"'}' ]]
}
for i in {0..5}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
a=${data[7]:1:-1}
b=${data[8]:1:-1}
reject "${a//work.cpp/missing.cpp}"
reject "${a//work.cpp/..\/outside.cpp}"
reject "${a/work.cpp/other.cpp}"
reject "$a$a"
reject "$a${a//work.cpp/other.cpp}"
reject "${a//-4 +4/-1 +1}"
reject "${b//-4 +4/-2 +2}"
reject "${a/-4 +4/-4 +5}"
reject "${a/-4 +4/-0 +0}"
reject "${a/-4 +4/-04 +04}"
reject "${a/-4 +4/-33 +33}"
reject "${a/-4 +4/-9999999999999999999999 +9999999999999999999999}"
reject "${b/-1,2 +1,2/-1,3 +1,3}"
reject "${b/alpha/missing}"
reject "${a/bravo/other}"
reject "${a/return 7/return x}"
reject "${a//return 7/return (}"
reject "${a:0:-3}"
reject "${a%%@@ -4*}"
reject "${a}@@ -6 +6 @@\\n int cider(int x){return x;}\\n"
printf -v long '%04100d' 0
reject "$a$long"
# A hit for the smaller change must not substitute for the context case.
file=cache/${data[19]%% *}
/bin/mv "$file" held
match 0
reject "$b"
/bin/mv held "$file"
/bin/mv repo/src/cache/work.cpp base
printf '%s\n' "${data[@]:1:6}" "${data[1]}" > repo/src/cache/work.cpp
reject "$a"
/bin/mv base repo/src/cache/work.cpp
match 0
echo "6 complete same-file responses, $count rejections and restored response"
