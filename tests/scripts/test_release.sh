#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# scripts/release.sh against a local stand-in for GitHub whose main refuses direct pushes, as the
# real one does. cmake, ctest and gh are stubs: nothing is built and nothing leaves this computer.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
top="$(mktemp -d)"
trap 'rm -rf "$top"' EXIT
export GIT_CONFIG_GLOBAL="$top/gitconfig" GIT_CONFIG_NOSYSTEM=1
unset GIT_DIR GIT_WORK_TREE
git config --global user.name Test
git config --global user.email test@example.invalid
git config --global init.defaultBranch main
git config --global core.autocrlf false

mkdir "$top/bin"
cat > "$top/bin/cmake" <<'STUB'
#!/usr/bin/env bash
mkdir -p build-release-check/src
v="$(sed -n 's/^  VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt | head -1)"
printf '#!/usr/bin/env bash\necho "Chobi %s"\n' "$v" > build-release-check/src/chobi
chmod +x build-release-check/src/chobi
STUB
printf '#!/usr/bin/env bash\nexit "${CTEST_RESULT:-0}"\n' > "$top/bin/ctest"
printf '#!/usr/bin/env bash\necho "$*" >> "$GH_LOG"\n' > "$top/bin/gh"
chmod +x "$top/bin/"*
export PATH="$top/bin:$PATH"

metainfo=packaging/linux/io.github.dev_taosif_net.Chobi.metainfo.xml
fresh() {  # fresh NAME: a new "GitHub" and a clone of it in $work/repo, with something to release
  work="$top/$1"
  export GH_LOG="$work/gh.log"
  mkdir "$work"
  cd "$work"
  git init -q --bare hub.git
  mkdir -p repo/scripts repo/packaging/linux
  cp "$root/scripts/release.sh" repo/scripts/
  cp "$root/CMakeLists.txt" "$root/.gitignore" repo/
  cp "$root/packaging/update-signing-key.pub" repo/packaging/
  cp "$root/$metainfo" "repo/$metainfo"
  sed 's/^## \[Unreleased\]$/&\n\n- Something new/' "$root/CHANGELOG.md" > repo/CHANGELOG.md
  cd repo
  git init -q
  git add -A
  git commit -q -m Start
  git remote add origin "$work/hub.git"
  git push -q -u origin main
  cat > "$work/hub.git/hooks/pre-receive" <<'HOOK'
#!/bin/sh
while read -r _ _ ref; do
  if [ "$ref" = refs/heads/main ]; then echo "main is protected" >&2; exit 1; fi
done
HOOK
  chmod +x "$work/hub.git/hooks/pre-receive"
}
merge() {  # what "Squash and merge" does on GitHub
  local tree commit
  tree="$(git -C "$work/hub.git" rev-parse "$1^{tree}")"
  commit="$(git -C "$work/hub.git" commit-tree "$tree" -p main -m "$1")"
  git -C "$work/hub.git" update-ref refs/heads/main "$commit"
}
fail() { echo "FAIL: $*" >&2; exit 1; }
hub() { git -C "$work/hub.git" "$@"; }
refuses() {  # refuses MESSAGE ARGS...: fails, says why, and pushes nothing
  local message="$1" before out; shift
  before="$(hub for-each-ref)"
  if out="$(scripts/release.sh "$@" 2>&1)"; then fail "accepted: $*"; fi
  [[ "$out" == *"$message"* ]] || fail "$*: expected '$message', got: $out"
  [[ "$(hub for-each-ref)" == "$before" ]] || fail "$*: pushed something"
}

# The good case, both steps.
both_steps() {
  fresh both_steps
  main_before="$(hub rev-parse main)"
  scripts/release.sh 99.1.0 >/dev/null
  [[ "$(hub rev-parse main)" == "$main_before" ]] || fail "main changed without a pull request"
  [[ -z "$(hub tag)" ]] || fail "tagged before the merge"
  grep -q -- "pr create --base main --head release/99.1.0" "$GH_LOG" || fail "no pull request"
  grep -qx "  VERSION 99.1.0" <<< "$(hub show release/99.1.0:CMakeLists.txt)" || fail "version"
  grep -q '<release version="99.1.0"' <<< "$(hub show "release/99.1.0:$metainfo")" || fail "metainfo"
  grep -q '^## \[99.1.0\] - ' <<< "$(hub show release/99.1.0:CHANGELOG.md | grep -A4 -Fx "## [Unreleased]")" ||
    fail "changelog"

  git switch -q main
  refuses "is the release pull request merged?" --publish 99.1.0
  merge release/99.1.0
  refuses "not in sync" --publish 99.1.0
  git pull -q
  refuses "is the release pull request merged?" --publish 99.2.0
  scripts/release.sh --publish 99.1.0 >/dev/null
  [[ "$(hub rev-parse 'v99.1.0^{commit}')" == "$(hub rev-parse main)" ]] || fail "the tag is not on main"
  refuses "tag v99.1.0 exists" --publish 99.1.0
  refuses "tag v99.1.0 exists" 99.1.0
}

# A tag GitHub refuses isn't left behind here, so the step can be repeated.
refused_tag() {
  fresh refused_tag
  v="$(sed -n 's/^  VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt | head -1)"
  printf '#!/bin/sh\nexit 1\n' > "$work/hub.git/hooks/pre-receive"
  if scripts/release.sh --publish "$v" >/dev/null 2>&1; then fail "a refused tag counted as published"; fi
  [[ -z "$(git tag)" ]] || fail "a refused tag was left behind"
}

# Everything that must stop it.
wrong_use() {
  fresh wrong_use
  refuses "usage:"
  refuses "usage:" --publish
  refuses "usage:" 99.1.0 extra
  refuses "expected X.Y.Z" 99.1
  refuses "expected X.Y.Z" v99.1.0
  touch stray
  refuses "not clean" 99.1.0
  rm stray
}

wrong_state() {
  fresh wrong_state
  git switch -q -c other
  refuses "switch to main" 99.1.0
  refuses "switch to main" --publish 99.1.0
  git switch -q main
  git commit -q --allow-empty -m Local
  refuses "not in sync" 99.1.0
  git reset -q --hard origin/main
  CTEST_RESULT=1 refuses "" 99.1.0
}

empty_changelog() {
  fresh empty_changelog
  awk '/^## \[Unreleased\]/{print; skip=1; next} /^## \[/{skip=0} !skip' CHANGELOG.md > "$work/changelog"
  cp "$work/changelog" CHANGELOG.md
  git commit -q -a -m Empty
  git push -q origin main:refs/heads/tmp
  merge tmp
  git fetch -q
  git reset -q --hard origin/main
  refuses "Unreleased section is empty" 99.1.0
}

# Side by side: each has its own folder.
cases=(both_steps refused_tag wrong_use wrong_state empty_changelog)
pids=()
for c in "${cases[@]}"; do (set -e; "$c") & pids+=($!); done
failed=0
for i in "${!cases[@]}"; do
  if wait "${pids[$i]}"; then echo "PASS ${cases[$i]}"; else echo "FAIL ${cases[$i]}"; failed=1; fi
done
exit "$failed"
