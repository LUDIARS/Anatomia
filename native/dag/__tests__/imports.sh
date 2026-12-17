#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin
tests=$(dirname "$0")
suite=${4:-imports}
# Under env -i Bash otherwise prints Unicode escapes as literal backslashes.
if [[ $suite == flow || $suite == loops || $suite == constructors || $suite == literals || $suite == values || $suite == records || $suite == regexes || $suite == members || $suite == templates || $suite == throws ]]; then export LC_ALL=C.UTF-8; fi
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
mkdir "$temp/root"
cd "$temp/root"
cp "$tests/$suite.data" "$temp/cases"
if [[ $suite == objects ]]; then
  # Test the pattern limit independently of the general AST depth guard.
  for depth in 4 32 128 512; do
    pattern="{x}"
    for ((i=1; i<depth; i++)); do pattern="{key:$pattern}"; done
    printf 'reject|depth-%s.ts|function bad(%s){return x;}\n' "$depth" "$pattern" >>"$temp/cases"
  done
fi
if [[ $suite == branches ]]; then
  for depth in 128 512; do
    branch='return x;'
    for ((i=0; i<depth; i++)); do branch="if(x)$branch"; done
    printf 'reject|depth-%s.ts|function bad(x){%s}\n' "$depth" "$branch" >>"$temp/cases"
  done
fi
if [[ $suite == constraints ]]; then
  for depth in 128 512; do
    bound='A | B'
    for ((i=0; i<depth; i++)); do bound="($bound)"; done
    printf 'reject|depth-%s.ts|function bad<T extends %s>(x:T){return x;}\n' "$depth" "$bound" >>"$temp/cases"
    printf 'reject|class-depth-%s.ts|class C<T extends %s> {}\n' "$depth" "$bound" >>"$temp/cases"
  done
fi
if [[ $suite == compounds ]]; then
  for depth in 128 512; do
    annotation='A | B'
    for ((i=0; i<depth; i++)); do annotation="($annotation)"; done
    printf 'reject|depth-%s.ts|function bad(x:%s){return x;}\n' "$depth" "$annotation" >>"$temp/cases"
  done
fi
# Keep every union separator in the last field.
while IFS='|' read -r key path code; do
  if [[ $3 != ON && $path != *.ts ]]; then continue; fi
  # Match promoted fixtures byte-for-byte before using the new positive suite.
  case "$suite/$path" in
    defaults/bad19.ts|strings/default.ts)
      grep -Fxq "${suite}_${path%.ts}|$path|$code" "$tests/loops.data"
      continue ;;
    parameters/default.ts|aliases/default.ts|objects/default.ts|objects/init.ts|arrays/init.ts)
      grep -Fxq "${suite}_${path%.ts}|$path|$code" "$tests/defaults.data"
      continue ;;
  esac
  # Match promoted fixtures byte-for-byte before using the new positive suite.
  case "$suite/$path" in
    parameters/rest.ts|aliases/rest.ts|objects/rest.ts|arrays/rest.ts)
      grep -Fxq "${suite}_${path%.ts}|$path|$code" "$tests/rests.data"
      continue ;;
  esac
  case "$suite/$path" in
    branches/ternary.ts) promoted=branches_ternary ;;
    records/value.ts) promoted=records_value ;;
    strings/computed.ts) promoted=strings_computed ;;
    branches/object.ts) promoted=branches_object ;;
    templates/member.ts) promoted=templates_member ;;
    strings/template.ts) promoted=strings_template ;;
    strings/plainTemplate.ts) promoted=strings_plainTemplate ;;
    strings/mixed.ts) promoted=strings_mixed ;;
    throws/template.ts) promoted=throws_template ;;
    branches/throw.ts) promoted=branches_throw ;;
    branches/inner.ts) promoted=branches_inner ;;
    strings/nested.ts) promoted=strings_nested ;;
    attributes/body.ts) promoted=attributes_body ;;
    attributes/body.tsx) promoted=attributes_tsx ;;
    branches/string.ts) promoted=branches_string ;;
    *) promoted= ;;
  esac
  if [[ -n $promoted ]]; then
    target=strings
    case $promoted in
      branches_ternary|records_value|strings_computed) target=values ;;
      branches_object) target=records ;;
      templates_member) target=members ;;
      strings_template|strings_plainTemplate|strings_mixed|throws_template) target=templates ;;
      branches_throw|branches_inner|strings_nested) target=throws ;;
    esac
    grep -Fxq "$promoted|$path|$code" "$tests/$target.data"
    continue
  fi
  if [[ $suite == compounds && ( $path == constraint.ts || $path == class.ts ) ]]; then
    grep -Fxq "compounds_${path%.ts}|$path|$code" "$tests/constraints.data"
    continue
  fi
  if [[ $suite == parameters && $path == array.ts ]]; then
    # Keep 3p's historical input and ID intact. dag.arrays checks this case.
    grep -Fxq "previous|$path|$code" "$tests/arrays.data"
    continue
  fi
  if [[ $key == objects ]]; then
    case "$suite/$path" in
      parameters/deep.ts) variant=previous ;;
      aliases/deep.ts) variant=previousAlias ;;
      aliases/nested.jsx) variant=callback ;;
      *) exit 1 ;;
    esac
    grep -Fxq "$variant|$path|$code" "$tests/objects.data"
    continue
  fi
  if [[ $key == aliases ]]; then
    # Promoted cases are checked by dag.aliases against the original IDs.
    case $path in
      alias.ts) variant=previous ;;
      callback.jsx) variant=callback ;;
      *) exit 1 ;;
    esac
    grep -Fxq "$variant|$path|$code" "$tests/aliases.data"
    continue
  fi
  printf '%b' "$code" >"$path"
  if [[ $key == reject ]]; then
    printf 'function prior(){}' >a.ts
    for mode in --tree --files --bases --resolve-method; do
      args=("$mode")
      if [[ $mode == --files ]]; then args+=(a.ts "$path"); fi
      if [[ $mode == --resolve-method ]]; then args+=(View render); fi
      status=0
      PATH=/nonexistent "$1" "${args[@]}" >"$temp/out" 2>"$temp/err" || status=$?
      [[ $status == 1 && ! -s "$temp/out" && $(cat "$temp/err") == 'source rejected' ]]
    done
    rm a.ts
    echo "rejected $path"
  else
    awk -v key="[$key]" '/^\[/{copy=($0==key);next}copy' "$tests/$suite.golden" >"$temp/expected"
    test -s "$temp/expected"
    args=("$path")
    if [[ $suite == parameters || $suite == aliases || $suite == objects || $suite == defaults || $suite == rests || $suite == flow || $suite == loops || $suite == constructors || $suite == literals || $suite == values || $suite == records || $suite == regexes || $suite == members || $suite == templates || $suite == throws || $suite == strings || $suite == branches || $suite == constraints || $suite == compounds || $suite == arrays ]]; then args+=(--hex-signature); fi
    PATH=/nonexistent "$2" "${args[@]}" <"$path" >"$temp/shapes"
    PATH=/nonexistent "$1" --tree >"$temp/tree"
    PATH=/nonexistent "$1" --files "./$path" "$path" >"$temp/explicit"
    diff -u "$temp/tree" "$temp/explicit"
    cat "$temp/shapes" "$temp/tree" >"$temp/out"
    diff -u "$temp/expected" "$temp/out"
    echo "matched $key"
  fi
  rm "$path"
done <"$temp/cases"
