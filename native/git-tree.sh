#!/bin/bash
# Trusted synthetic fixture only. Git itself follows linked administration
# files. Never run this producer on arbitrary or user-controlled checkouts.
set -euo pipefail
exe=$1
shift
[[ ! -L .git && ( -d .git || -f .git ) ]] || exit 1
mode=--git-tree
if (( $# )); then mode=--git-files; fi
# Keep the NUL stream on fd 3. Git can warn about unreadable rules while
# exiting successfully, so require clean stderr as well as a zero exit.
produce() {
  local diagnostics
  if diagnostics=$(/usr/bin/env -i GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null \
      GIT_OPTIONAL_LOCKS=0 /usr/bin/git -c core.fsmonitor=false \
      ls-files -z --others --ignored --exclude-standard --directory 2>&1 >&3) &&
      [[ -z $diagnostics ]]; then
    printf '\0'
  else
    echo 'git exclusion query failed or warned' >&2
    return 1
  fi
}
produce 3>&1 | "$exe" "$mode" "$@"
