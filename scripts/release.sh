#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Cuts a release in two steps, because main only takes pull requests:
#
#   scripts/release.sh 0.3.0            prepares it and opens the pull request
#   scripts/release.sh --publish 0.3.0  once that is merged: tags it, which publishes it
#
# The first step
#   - checks you're on an up-to-date, clean main with an "Unreleased" changelog section,
#   - sets the version in CMakeLists.txt and the AppStream metainfo,
#   - turns "## [Unreleased]" into "## [0.3.0] - <date>" (keeping a fresh Unreleased section),
#   - runs the unit tests, commits "Release 0.3.0" on the branch release/0.3.0 and opens the
#     pull request.
#
# The second step tags main as v0.3.0. The tag starts .github/workflows/release.yml, which builds
# the AppImage and the Windows installer, signs update.json and publishes the GitHub release.
# Installed copies then offer the update within a day (or immediately via Settings → Check now).
# A pushed tag can't be moved or deleted.
set -euo pipefail

usage="usage: scripts/release.sh [--publish] X.Y.Z"
publish=no
if [[ "${1:-}" == --publish ]]; then publish=yes; shift; fi
version="${1:?$usage}"
[[ $# -eq 1 ]] || { echo "$usage" >&2; exit 1; }
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "expected X.Y.Z, got: $version" >&2; exit 1; }
cd "$(dirname "$0")/.."

[[ -s packaging/update-signing-key.pub ]] || {
  echo "No update signing key yet: run scripts/setup-release-key.sh first." >&2; exit 1; }
[[ "$(git rev-parse --abbrev-ref HEAD)" == main ]] || { echo "switch to main first" >&2; exit 1; }
[[ -z "$(git status --porcelain)" ]] || { echo "working tree not clean" >&2; exit 1; }
git fetch -q --tags origin main
[[ "$(git rev-parse HEAD)" == "$(git rev-parse FETCH_HEAD)" ]] || {
  echo "main is not in sync with origin/main" >&2; exit 1; }
if git rev-parse -q --verify "refs/tags/v$version" >/dev/null; then
  echo "tag v$version exists" >&2; exit 1
fi

if [[ "$publish" == yes ]]; then
  current="$(sed -n 's/^  VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt | head -1)"
  [[ "$current" == "$version" ]] || {
    echo "main is version $current, not $version: is the release pull request merged?" >&2; exit 1; }
  git tag -a "v$version" -m "Chobi $version"
  git push -q origin "v$version" || { git tag -d "v$version" >/dev/null; exit 1; }
  echo "Pushed v$version. Follow the build: gh run watch \$(gh run list -w Release -L 1 --json databaseId -q '.[0].databaseId')"
  exit 0
fi

command -v gh >/dev/null || { echo "needs the GitHub CLI (gh), logged in" >&2; exit 1; }
notes="$(awk '/^## \[Unreleased\]/{f=1; next} /^## \[/{f=0} f' CHANGELOG.md | sed '/^[[:space:]]*$/d')"
[[ -n "$notes" ]] || { echo "CHANGELOG.md: the Unreleased section is empty" >&2; exit 1; }

branch="release/$version"
git switch -q -c "$branch"
today="$(date -u +%Y-%m-%d)"
sed -i -E "0,/^  VERSION [0-9]+\.[0-9]+\.[0-9]+/s//  VERSION $version/" CMakeLists.txt
sed -i -E "s|<releases>|<releases>\n    <release version=\"$version\" date=\"$today\"/>|" \
  packaging/linux/io.github.dev_taosif_net.Chobi.metainfo.xml
sed -i "s/^## \[Unreleased\]$/## [Unreleased]\n\n## [$version] - $today/" CHANGELOG.md

cmake -S . -B build-release-check -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-release-check >/dev/null
ctest --test-dir build-release-check -L unit --output-on-failure >/dev/null
[[ "$(build-release-check/src/chobi --version)" == "Chobi $version" ]] || {
  echo "version bump failed" >&2; exit 1; }

git add CMakeLists.txt CHANGELOG.md packaging/linux/io.github.dev_taosif_net.Chobi.metainfo.xml
git commit -q -m "Release $version"
git push -q -u origin "$branch"
gh pr create --base main --head "$branch" --title "Release $version" \
  --body "Version and changelog for $version. After the merge: \`scripts/release.sh --publish $version\`"
echo "When it is merged:  git switch main && git pull && scripts/release.sh --publish $version"
