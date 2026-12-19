#!/usr/bin/env bash
set -euo pipefail

# Validates that VERSION is valid SemVer (X.Y.Z), stays synced with MODULE.bazel and
# src/platform/BUILD (which generates Version.h from //:VERSION), and (when requested)
# was strictly incremented relative to a base ref.
#
# Usage:
#   ./scripts/check_version.sh                                   # Check working tree sync only
#   ./scripts/check_version.sh --staged                          # Check staged git index vs HEAD
#   ./scripts/check_version.sh --jj                              # Check working tree vs jj trunk()
#   ./scripts/check_version.sh --base <ref> [--target <ref>]     # Check <target> (default HEAD) vs <base>

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

SEMVER_REGEX='^[0-9]+\.[0-9]+\.[0-9]+$'
MODE="worktree"
BASE_REF=""
TARGET_REF="HEAD"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --staged)
      MODE="staged"
      shift
      ;;
    --jj)
      MODE="jj"
      shift
      ;;
    --base)
      MODE="base"
      BASE_REF="${2:-}"
      if [[ -z "${BASE_REF}" ]]; then
        echo "Error: --base requires a git ref argument." >&2
        exit 1
      fi
      shift 2
      ;;
    --target)
      TARGET_REF="${2:-}"
      if [[ -z "${TARGET_REF}" ]]; then
        echo "Error: --target requires a git ref argument." >&2
        exit 1
      fi
      shift 2
      ;;
    -h|--help)
      echo "Usage: $(basename "$0") [--staged | --jj | --base <gitref> [--target <gitref>]]"
      exit 0
      ;;
    *)
      echo "Error: unknown argument '$1'." >&2
      exit 1
      ;;
  esac
done

version_gt() {
  local a="$1" b="$2"
  local a1 a2 a3 b1 b2 b3
  IFS='.' read -r a1 a2 a3 <<< "${a}"
  IFS='.' read -r b1 b2 b3 <<< "${b}"
  (( 10#${a1} > 10#${b1} )) && return 0
  (( 10#${a1} < 10#${b1} )) && return 1
  (( 10#${a2} > 10#${b2} )) && return 0
  (( 10#${a2} < 10#${b2} )) && return 1
  (( 10#${a3} > 10#${b3} )) && return 0
  return 1
}

extract_module_version() {
  python3 -c '
import re, sys
text = sys.stdin.read()
m = re.search(r"module\s*\([^)]*?version\s*=\s*\"([^\"]+)\"", text, re.DOTALL)
if m:
    print(m.group(1))
'
}

read_version() {
  case "${MODE}" in
    staged) git show :VERSION 2>/dev/null || true ;;
    base) git show "${TARGET_REF}:VERSION" 2>/dev/null || true ;;
    worktree|jj) cat VERSION 2>/dev/null || true ;;
  esac
}

read_module() {
  case "${MODE}" in
    staged) git show :MODULE.bazel 2>/dev/null || true ;;
    base) git show "${TARGET_REF}:MODULE.bazel" 2>/dev/null || true ;;
    worktree|jj) cat MODULE.bazel 2>/dev/null || true ;;
  esac
}

read_platform_build() {
  case "${MODE}" in
    staged) git show :src/platform/BUILD 2>/dev/null || true ;;
    base) git show "${TARGET_REF}:src/platform/BUILD" 2>/dev/null || true ;;
    worktree|jj) cat src/platform/BUILD 2>/dev/null || true ;;
  esac
}

current_version="$(read_version | tr -d '[:space:]')"
if [[ -z "${current_version}" ]]; then
  echo "Error: VERSION file is missing or empty." >&2
  exit 1
fi

if [[ ! "${current_version}" =~ ${SEMVER_REGEX} ]]; then
  echo "Error: VERSION '${current_version}' is not valid SemVer (expected X.Y.Z)." >&2
  exit 1
fi

module_version="$(read_module | extract_module_version)"
if [[ "${module_version}" != "${current_version}" ]]; then
  echo "Error: MODULE.bazel version ('${module_version:-<unset>}') does not match VERSION ('${current_version}')." >&2
  echo "Run './scripts/bump_version.sh ${current_version}' to sync them." >&2
  exit 1
fi

if ! read_platform_build | grep -q '//:VERSION'; then
  echo "Error: src/platform/BUILD does not appear to generate Version.h from //:VERSION." >&2
  exit 1
fi

if [[ "${MODE}" == "staged" ]]; then
  # Skip bump check during merge, rebase, or cherry-pick operations.
  git_dir="$(git rev-parse --git-dir)"
  if [[ -f "${git_dir}/MERGE_HEAD" || -f "${git_dir}/CHERRY_PICK_HEAD" || -d "${git_dir}/rebase-merge" || -d "${git_dir}/rebase-apply" ]]; then
    exit 0
  fi

  if git rev-parse -q --verify HEAD >/dev/null && git cat-file -e HEAD:VERSION 2>/dev/null; then
    head_version="$(git show HEAD:VERSION | tr -d '[:space:]')"
    if ! version_gt "${current_version}" "${head_version}"; then
      echo "Error: VERSION must be incremented on every commit (staged: ${current_version}, HEAD: ${head_version})." >&2
      echo "Run './scripts/bump_version.sh' and stage VERSION and MODULE.bazel," >&2
      echo "or run 'AUTO_BUMP_VERSION=1 git commit ...' to auto-bump the patch version." >&2
      exit 1
    fi
  fi
elif [[ "${MODE}" == "base" ]]; then
  if git cat-file -e "${BASE_REF}:VERSION" 2>/dev/null; then
    base_version="$(git show "${BASE_REF}:VERSION" | tr -d '[:space:]')"
    if ! version_gt "${current_version}" "${base_version}"; then
      echo "Error: VERSION must be greater than ${BASE_REF} (${TARGET_REF}: ${current_version}, ${BASE_REF}: ${base_version})." >&2
      echo "Run './scripts/bump_version.sh' (or 'jj bump') to increment VERSION and MODULE.bazel." >&2
      exit 1
    fi
  fi
elif [[ "${MODE}" == "jj" ]]; then
  trunk_sha="$(jj --no-pager log -r 'trunk()' --no-graph -T 'commit_id' 2>/dev/null || true)"
  if [[ -n "${trunk_sha}" ]] && git cat-file -e "${trunk_sha}:VERSION" 2>/dev/null; then
    trunk_version="$(git show "${trunk_sha}:VERSION" | tr -d '[:space:]')"
    if ! version_gt "${current_version}" "${trunk_version}"; then
      echo "Error: VERSION must be greater than trunk() (${current_version} <= ${trunk_version})." >&2
      echo "Run 'jj bump' (or './scripts/bump_version.sh') to increment VERSION and MODULE.bazel." >&2
      exit 1
    fi
  fi
fi

echo "Version check passed: ${current_version} (VERSION, MODULE.bazel, src/platform/BUILD in sync)"
