#!/usr/bin/env bash
set -euo pipefail

# Bumps the project version in VERSION and keeps MODULE.bazel in sync.
# (The C++ binary version in src/platform is generated automatically from VERSION.)
#
# Usage:
#   ./scripts/bump_version.sh [patch|minor|major|<X.Y.Z>]
#
# Default action is `patch` (increments Z in X.Y.Z).

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
VERSION_FILE="${REPO_ROOT}/VERSION"
MODULE_FILE="${REPO_ROOT}/MODULE.bazel"

SEMVER_REGEX='^[0-9]+\.[0-9]+\.[0-9]+$'

if [[ ! -f "${VERSION_FILE}" ]]; then
  echo "Error: ${VERSION_FILE} not found." >&2
  exit 1
fi

current_version="$(tr -d '[:space:]' < "${VERSION_FILE}")"
if [[ ! "${current_version}" =~ ${SEMVER_REGEX} ]]; then
  echo "Error: VERSION contains invalid SemVer '${current_version}' (expected X.Y.Z)." >&2
  exit 1
fi

IFS='.' read -r major minor patch <<< "${current_version}"
arg="${1:-patch}"

case "${arg}" in
  patch)
    new_version="${major}.${minor}.$((10#${patch} + 1))"
    ;;
  minor)
    new_version="${major}.$((10#${minor} + 1)).0"
    ;;
  major)
    new_version="$((10#${major} + 1)).0.0"
    ;;
  -h|--help)
    echo "Usage: $(basename "$0") [patch|minor|major|<X.Y.Z>]"
    exit 0
    ;;
  *)
    if [[ ! "${arg}" =~ ${SEMVER_REGEX} ]]; then
      echo "Error: invalid argument '${arg}'. Expected patch, minor, major, or X.Y.Z." >&2
      exit 1
    fi
    new_version="${arg}"
    ;;
esac

printf '%s\n' "${new_version}" > "${VERSION_FILE}"

python3 - "${MODULE_FILE}" "${new_version}" <<'PY'
import re
import sys
from pathlib import Path

module_path = Path(sys.argv[1])
new_version = sys.argv[2]
text = module_path.read_text(encoding="utf-8")

pattern = re.compile(r'(module\s*\([^)]*?version\s*=\s*")[^"]+(")', re.DOTALL)
updated, count = pattern.subn(rf'\g<1>{new_version}\g<2>', text, count=1)
if count != 1:
    sys.exit(f"Error: could not find module(..., version = \"...\") in {module_path}")

module_path.write_text(updated, encoding="utf-8")
PY

echo "Bumped version: ${current_version} -> ${new_version} (updated VERSION and MODULE.bazel)"
