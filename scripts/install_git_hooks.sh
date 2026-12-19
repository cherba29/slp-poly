#!/usr/bin/env bash
set -euo pipefail

# Configures this local clone to use the repository-tracked git hooks in .githooks/
# and (when Jujutsu is present) repo-local `jj` aliases for version checking & pushing.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

cd "${REPO_ROOT}"
chmod +x \
  .githooks/pre-commit \
  scripts/bump_version.sh \
  scripts/check_version.sh \
  scripts/install_git_hooks.sh \
  scripts/jj_push.sh
git config core.hooksPath .githooks

echo "Installed git hooks: core.hooksPath=.githooks"
echo "Every git commit will now require VERSION and MODULE.bazel to be bumped and in sync."

if command -v jj >/dev/null 2>&1 && [[ -d "${REPO_ROOT}/.jj" ]]; then
  jj config set --repo aliases.bump '["util", "exec", "--", "./scripts/bump_version.sh"]'
  jj config set --repo aliases.check-version '["util", "exec", "--", "./scripts/check_version.sh", "--jj"]'
  jj config set --repo aliases.push '["util", "exec", "--", "./scripts/jj_push.sh"]'
  echo "Installed jj repo aliases: 'jj bump', 'jj check-version', 'jj push'"
fi
