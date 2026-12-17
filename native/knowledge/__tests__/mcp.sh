#!/bin/bash
# Only Bash builtins and the C++ child. No Node, jq, or project checkout.
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t expected < "${0%/*}/mcp.golden"
[[ ${#expected[@]} == 4 ]]
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
call='{"jsonrpc":"2.0","id":"r","method":"tools/call","params":{"name":"anatomia.scenes","arguments":{"project":"demo"}}}'
selected='{"method":"tools/call","params":{"name":"anatomia.scenes"},"id":"r","jsonrpc":"2.0"}'
failure='{"jsonrpc":"2.0","id":"r","result":{"isError":true,"content":[{"type":"text","text":"Scene inspection unavailable"}]}}'
request() {
  local fixture=$1 reply
  shift
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture "$fixture") || exit 1
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) && ${rows[0]} == *'"protocolVersion":"2025-11-25"'* ]]
}
i=0
for fixture in full clear replace restore; do
  request "$fixture" "$call" "$selected"
  want='{"jsonrpc":"2.0","id":"r","result":'"${expected[i]}"'}'
  [[ ${rows[1]} == "$want" && ${rows[2]} == "$want" ]]
  echo "exact MCP result $fixture explicit + selected"
  i=$((i+1))
done
for fixture in partial missing old truncated unsupported unverified mismatch; do
  request "$fixture" "$call"
  [[ ${rows[1]} == "$failure" ]]
  echo "no partial response $fixture"
done
request conflict "$call" "$call"
[[ ${rows[1]} == "$failure" && ${rows[2]} == "$want" ]]
request edit "$call"
[[ ${rows[1]} == *'entryCodeSymbolIds'* && ${rows[1]} == *'code:demo/typescript-'* ]]
request full "${call/demo/unknown}" "${call/project/path}" "${call/anatomia.scenes/anatomia.verify}" \
  '{"id":1,"id":2}' '{' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
[[ ${rows[1]} == "$failure" && ${rows[2]} == "$failure" && ${rows[3]} == *'"code":-32602'* ]]
[[ ${rows[4]} == *'"code":-32700'* && ${rows[5]} == *'"code":-32700'* && ${rows[6]} == *'"name":"anatomia.scenes"'* ]]
reply=$(printf '%s\n' "$call" | "$exe" --fixture full)
[[ $reply == *'"code":-32002'* ]]
reply=$(printf '%09000d\n' 0 | "$exe" --fixture full)
[[ $reply == *'"code":-32700'* ]]
echo 'conflict and retry, code evidence, project, arguments, protocol, malformed input and size checks passed'

mapfile -t statuses < "${0%/*}/status.golden"
[[ ${#statuses[@]} == 4 ]]
status_call=${call/anatomia.scenes/anatomia.knowledge.status}
status_selected=${selected/anatomia.scenes/anatomia.knowledge.status}
i=0
for fixture in full clear replace restore; do
  request "$fixture" "$status_call" "$status_selected"
  want='{"jsonrpc":"2.0","id":"r","result":'"${statuses[i]}"'}'
  [[ ${rows[1]} == "$want" && ${rows[2]} == "$want" ]]
  i=$((i+1))
done
request conflict "$status_call" "$status_selected"
[[ ${rows[1]} == "$failure" && ${rows[2]} == "$want" ]]
for fixture in partial missing old truncated unsupported unverified mismatch; do
  request "$fixture" "$status_call" "$status_selected"
  [[ ${rows[1]} == "$failure" && ${rows[2]} == "$failure" ]]
done
request full "${status_call/demo/unknown}" "${status_call/project/path}" "${status_call/\"demo\"/1}" \
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
[[ ${rows[1]} == "$failure" && ${rows[2]} == "$failure" && ${rows[3]} == "$failure" ]]
[[ ${rows[4]} == *'"name":"anatomia.knowledge.status"'* ]]
echo 'status: 4 exact SDK results explicit + selected, 7 invalid snapshots x 2, 3 bad arguments, conflict and retry'

read -r missing < "${0%/*}/missing.golden"
request absent "$status_call" "$status_selected" "$call"
want='{"jsonrpc":"2.0","id":"r","result":'"$missing"'}'
[[ ${rows[1]} == "$want" && ${rows[2]} == "$want" && ${rows[3]} == "$failure" ]]
for fixture in absent-damaged absent-page absent-log absent-change absent-conflict absent-return; do
  request "$fixture" "$status_call"
  [[ ${rows[1]} == "$failure" ]]
done
echo 'missing: exact SDK result explicit + selected, scenes refused, 6 additional faults refused'

read -r stale < "${0%/*}/stale.golden"
request lag "$status_call" "$status_selected" "$call"
want='{"jsonrpc":"2.0","id":"r","result":'"$stale"'}'
[[ ${rows[1]} == "$want" && ${rows[2]} == "$want" && ${rows[3]} == "$failure" ]]
for fixture in lag-absent lag-short lag-damaged lag-inventory lag-conflict lag-republish lag-mixed lag-log lag-pin; do
  request "$fixture" "$status_call"
  [[ ${rows[1]} == "$failure" ]] || { echo "unexpected status $fixture"; exit 1; }
done
echo 'stale: exact SDK result explicit + selected, scenes refused, 9 additional faults refused'
