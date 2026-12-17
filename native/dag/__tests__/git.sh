#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin
base=$(mktemp -d)
trap 'rm -rf -- "$base"' EXIT
export HOME="$base" GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null GIT_OPTIONAL_LOCKS=0
tests=$(dirname "$0")
wrapper="$tests/../../git-tree.sh"
mkdir "$base/main"
cd "$base/main"
git init -q
mkdir src
printf 'int same(){return 1;}\n' >tracked.cpp
printf 'int same(){return 2;}\n' >src/keep.cpp
printf 'int same(){return 3;}\n' >'with space.hpp'
git add .
printf '/build/\n*.cpp\n!fresh.cpp\n!module.cpp\n' >.gitignore
printf '*.h\n!allow.h\n' >src/.gitignore
printf 'local.cc\n' >.git/info/exclude
git add .gitignore src/.gitignore
git -c user.name=Fixture -c user.email=fixture@example.invalid commit -qm fixture
git worktree add -q --detach "$base/linked"
git worktree add -q --detach nested
printf '@' >nested/invalid.cc
git init -q clone
mkdir .git/modules
printf '@' >clone/invalid.cc
printf '@' >"$base/outside.cc"
for root in "$base/main" "$base/linked"; do
  cd "$root"
  mkdir build dist
  printf '@' | tee build/no.cc ignored.cpp src/no.h local.cc dist/no.cc >/dev/null
  printf 'int same(){return 4;}\n' >fresh.cpp
  printf 'int same(){return 5;}\n' >src/allow.h
  ln -s ../outside.cc escape.cc
  ln -s .. loop
  # Submodule-shaped marker, referencing only synthetic administration data.
  git init -q --separate-git-dir="$base/main/.git/modules/$(basename "$root")" module
  printf 'int same(){return 6;}\n' >module/module.cpp
done
if [[ $1 == oracle ]]; then
  "$2" "$tests/git.mjs" "$base/main" "$base/linked" "$3"
  exit
fi
exe=$1
compare() {
  PATH=/nonexistent /bin/bash "$wrapper" "$exe" "$@" >"$base/out" 2>"$base/err" ||
    { cat "$base/err"; exit 1; }
  test ! -s "$base/err"
  diff -u "$tests/git.golden" "$base/out"
}
reject() {
  local status=0
  "$@" >"$base/out" 2>"$base/err" || status=$?
  [[ $status == 1 && ! -s "$base/out" && -s "$base/err" ]]
  ! grep -Eq 'Sanitizer|runtime error' "$base/err" || exit 1
  echo "rejected $(head -1 "$base/err")"
}
for root in "$base/main" "$base/linked"; do
  cd "$root"
  compare
  compare 'with space.hpp' tracked.cpp src/keep.cpp src/allow.h module/module.cpp fresh.cpp ./fresh.cpp
  echo "matched $(basename "$root") full + explicit"
  for p in ../outside.cc escape.cc loop/outside.cc ignored.cpp build/no.cc local.cc src/no.h; do
    reject /bin/bash "$wrapper" "$exe" "$p"
  done
done
cd "$base/main"
for p in nested/tracked.cpp clone/invalid.cc; do
  reject /bin/bash "$wrapper" "$exe" "$p"
done
# Malformed metadata is tested through the consumer alone. No Git invocation.
printf '\0' >"$base/end"
mkdir bad
printf 'gitdir: ../../outside\n' >bad/.git
reject "$exe" --git-tree <"$base/end"
rm bad/.git
ln -s ../../outside.cc bad/.git
reject "$exe" --git-tree <"$base/end"
rm bad/.git
ln -s ../../outside.cc bad/.gitignore
reject "$exe" --git-tree <"$base/end"
rm bad/.gitignore
for stream in '' 'build/\0' 'bad' '/outside\0\0' '../outside\0\0' '\0tail'; do
  printf '%b' "$stream" >"$base/broken"
  reject "$exe" --git-tree <"$base/broken"
done
if (( EUID != 0 )); then
  chmod 000 .git/info/exclude
  reject /bin/bash "$wrapper" "$exe" tracked.cpp
  chmod 600 .git/info/exclude
fi
printf 'invalid' >.git/index
reject /bin/bash "$wrapper" "$exe"
cd "$base"
reject "$exe" --git-tree <"$base/end"
mkdir empty
cd empty
git init -q
PATH=/nonexistent /bin/bash "$wrapper" "$exe" >"$base/out"
[[ $(cat "$base/out") == "repo e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" ]]
echo "matched empty git root"
echo 'git checks passed'
