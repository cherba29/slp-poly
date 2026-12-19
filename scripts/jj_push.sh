#!/usr/bin/env bash
set -euo pipefail

# Pre-push gate for Jujutsu (jj) in a colocated Git repository.
# Configured as the `jj push` repo alias via ./scripts/install_git_hooks.sh.
#
# Runs `jj git push --dry-run` to determine the exact bookmark/commit updates to be pushed,
# verifies VERSION/MODULE.bazel/src/platform/BUILD sync and strict version increment on
# every pushed bookmark, and then executes `jj git push "$@"`.
#
# Optional convenience:
#   AUTO_BUMP_VERSION=1 jj push ...
#     Automatically bumps patch version when the target commit is @ (or @- when @ is empty)
#     and VERSION has not yet been incremented over the base commit.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

is_dry_run=0
for arg in "$@"; do
  if [[ "${arg}" == "--dry-run" ]]; then
    is_dry_run=1
  fi
done

run_dry_run() {
  if [[ "${is_dry_run}" == "1" ]]; then
    jj --no-pager git push "$@" 2>&1
  else
    jj --no-pager git push --dry-run "$@" 2>&1
  fi
}

extract_targets() {
  python3 -c '
import re, sys
text = sys.stdin.read()
for line in text.splitlines():
    m = re.match(r"^\s*Move \w+ bookmark (\S+) from ([0-9a-f]+) to ([0-9a-f]+)\s*$", line)
    if m:
        print(f"MOVE {m.group(1)} {m.group(2)} {m.group(3)}")
        continue
    m = re.match(r"^\s*Add bookmark (\S+) to ([0-9a-f]+)\s*$", line)
    if m:
        print(f"ADD {m.group(1)} - {m.group(2)}")
'
}

check_targets() {
  local dry_output="$1"
  local targets
  targets="$(printf '%s\n' "${dry_output}" | extract_targets)"

  if [[ -z "${targets}" ]]; then
    return 0
  fi

  local trunk_sha
  trunk_sha="$(jj --no-pager log -r 'trunk()' --no-graph -T 'commit_id' 2>/dev/null || true)"

  local kind bookmark old_sha new_sha base_sha
  while read -r kind bookmark old_sha new_sha; do
    [[ -z "${kind}" ]] && continue
    if [[ "${kind}" == "MOVE" ]]; then
      base_sha="${old_sha}"
    else
      base_sha="${trunk_sha}"
    fi

    echo "Checking version for bookmark '${bookmark}' (${new_sha})..."
    if [[ -n "${base_sha}" ]]; then
      "${REPO_ROOT}/scripts/check_version.sh" --base "${base_sha}" --target "${new_sha}"
    else
      "${REPO_ROOT}/scripts/check_version.sh" --base "${new_sha}" --target "${new_sha}"
    fi
  done <<< "${targets}"
}

if ! dry_output="$(run_dry_run "$@")"; then
  printf '%s\n' "${dry_output}" >&2
  exit 1
fi

if ! check_targets "${dry_output}"; then
  if [[ "${AUTO_BUMP_VERSION:-0}" == "1" ]]; then
    wc_sha="$(jj --no-pager log -r '@' --no-graph -T 'commit_id.short(12)')"
    wc_empty="$(jj --no-pager log -r '@' --no-graph -T 'empty')"
    parent_sha="$(jj --no-pager log -r '@-' --no-graph -T 'commit_id.short(12)' 2>/dev/null || true)"
    targets="$(printf '%s\n' "${dry_output}" | extract_targets)"
    target_count="$(printf '%s\n' "${targets}" | sed '/^$/d' | wc -l | tr -d ' ')"

    if [[ "${target_count}" == "1" ]]; then
      read -r _kind _bm _old target_sha <<< "${targets}"
      if [[ "${wc_sha}" == "${target_sha}"* ]]; then
        echo "AUTO_BUMP_VERSION=1: bumping patch version in @..."
        "${REPO_ROOT}/scripts/bump_version.sh" patch
        dry_output="$(run_dry_run "$@")"
        check_targets "${dry_output}"
      elif [[ "${wc_empty}" == "true" && -n "${parent_sha}" && "${parent_sha}" == "${target_sha}"* ]]; then
        echo "AUTO_BUMP_VERSION=1: bumping patch version and squashing into @-..."
        "${REPO_ROOT}/scripts/bump_version.sh" patch
        jj --no-pager squash --use-destination-message
        dry_output="$(run_dry_run "$@")"
        check_targets "${dry_output}"
      else
        echo "AUTO_BUMP_VERSION=1 skipped: target revision ${target_sha} is neither @ nor @-." >&2
        exit 1
      fi
    else
      echo "AUTO_BUMP_VERSION=1 skipped: multiple bookmarks are being pushed." >&2
      exit 1
    fi
  else
    echo "Push aborted by version check." >&2
    echo "To bump before pushing: run 'jj bump' (and 'jj squash -u' if @ is empty above your bookmark)," >&2
    echo "or run 'AUTO_BUMP_VERSION=1 jj push ...'." >&2
    exit 1
  fi
fi

if [[ "${is_dry_run}" == "1" ]]; then
  printf '%s\n' "${dry_output}"
  exit 0
fi

exec jj git push "$@"
