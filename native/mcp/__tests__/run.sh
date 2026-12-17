#!/bin/bash
# Run from the repository root, using a private disposable build per variant.
set -euo pipefail
vendor=$(realpath "$1")
mode=${2:-normal}
case "$mode" in
  normal) flags="" ;;
  address|undefined) flags="-fsanitize=$mode -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie" ;;
  *) exit 2 ;;
esac
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
cmake -S native -B "$build" -G 'Unix Makefiles' -DANATOMIA_TS_ROOT="$vendor" \
  -DBUILD_TESTING=OFF -DANATOMIA_TYPESCRIPT=OFF -DANATOMIA_TSX=OFF \
  -DANATOMIA_ISOLATED_VERIFY_MCP=ON -DCMAKE_C_FLAGS="$flags" \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic -Werror $flags"
cmake --build "$build" --target anatomia_verify_mcp -j2
# Inject an inventory event in a separate probe. The actual MCP binary is unchanged.
c++ -std=c++23 $flags -Wl,--wrap=poll native/mcp/__tests__/during.cpp \
  "$build"/CMakeFiles/anatomia_verify_mcp.dir/mcp/*.o \
  "$build"/CMakeFiles/anatomia_verify_mcp.dir/knowledge/scene_mcp.cpp.o \
  -L "$build" -lanatomia_git_verify -lanatomia_scene_read -lanatomia_card_read \
  -lanatomia_source -lanatomia_runtime -lanatomia_cpp -lanatomia_dag -lcrypto -o "$build/probe"
python3 native/mcp/__tests__/isolated.py "$build/anatomia_verify_mcp" "$build/probe"
PATH=/usr/bin:/bin python3 native/mcp/__tests__/map_domains.py "$build/anatomia_verify_mcp" "$build" "$build/probe"
PATH=/usr/bin:/bin python3 native/mcp/__tests__/project_cli.py "$build/anatomia_verify_mcp" "$build" "$build/probe"
PATH=/usr/bin:/bin python3 native/mcp/__tests__/symbols.py "$build/anatomia_verify_mcp" "$build/probe"
PATH=/usr/bin:/bin python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp" --offline --approved
if [[ ${3:-} == --worktree-only ]]; then
  PATH=/usr/bin:/bin python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp" --offline
  PATH=/usr/bin:/bin python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp" --offline --worktree "$build/probe"
  exit 0
fi
node native/cache/__tests__/git-fixture.mjs "$build/anatomia_verify_mcp" --isolated-git
node native/mcp/__tests__/analyze.mjs "$build/anatomia_verify_mcp"
node native/mcp/__tests__/projects.mjs
node native/mcp/__tests__/roots.mjs "$build/anatomia_verify_mcp"
PATH=/usr/bin:/bin python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp" --offline
python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp"
c++ -std=c++23 -Wall -Wextra -Wpedantic -Werror $flags native/mcp/__tests__/snapshot.cpp \
  -L "$build" -lanatomia_source -lanatomia_runtime -lanatomia_cpp -lanatomia_dag -lcrypto -o "$build/snapshot"
node native/mcp/__tests__/snapshots.mjs "$build/snapshot"
python3 native/mcp/__tests__/reacquire.py "$build/anatomia_verify_mcp" --matrix "$build/probe"
