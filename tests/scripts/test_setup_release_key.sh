#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# scripts/setup-release-key.sh with stubs for the compiler, the signing tool and gh: no real key is
# read or made. A second key made by accident would lock every installed copy out of updates.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
export HOME="$work/home" GH_LOG="$work/gh.log" WORK="$work"
unset CHOBI_RELEASE_KEY_DIR CHOBI_GITHUB_REPO
mkdir -p "$work/bin" "$work/repo/scripts" "$work/repo/packaging"
cp "$root/scripts/setup-release-key.sh" "$work/repo/scripts/"
script="$work/repo/scripts/setup-release-key.sh"
pub="$work/repo/packaging/update-signing-key.pub"
seed="$HOME/.config/chobi-release/update-signing-seed.txt"

cat > "$work/chobi-sign" <<'STUB'
#!/usr/bin/env bash
case "$1" in
  keygen) printf 'seed (secret): new-seed\npublic key: new-pub\n' ;;
  sign) echo "signed, public key ${CHOBI_UPDATE_SIGNING_SEED/seed/pub}" ;;
esac
STUB
cat > "$work/bin/c++" <<'STUB'
#!/usr/bin/env bash
cp "$WORK/chobi-sign" "${!#}"
STUB
cat > "$work/bin/gh" <<'STUB'
#!/usr/bin/env bash
case "$1 $2" in
  "secret list") cat "$WORK/repo-secrets" ;;
  "secret set") echo "$* <- $(cat)" >> "$GH_LOG"; exit "${GH_SET_RESULT:-0}" ;;
  *) echo "$*" >> "$GH_LOG" ;;
esac
STUB
printf '#!/usr/bin/env bash\n' > "$work/bin/cc"
chmod +x "$work/chobi-sign" "$work/bin/"*
export PATH="$work/bin:$PATH"

fail() { echo "FAIL: $*" >&2; exit 1; }
printf 'CHOBI_UPDATE_SIGNING_SEED\t2026-10-29\n' > "$work/repo-secrets"

# A key exists, but not on this computer: nothing changes.
echo old-pub > "$pub"
if bash "$script" > "$work/out" 2>&1; then fail "made a second key"; fi
grep -q "has a signing key already" "$work/out" || fail "no reason given: $(cat "$work/out")"
[[ ! -e "$GH_LOG" && ! -e "$seed" && "$(cat "$pub")" == old-pub ]] || fail "changed something"

# GitHub refuses the new secret: the old one stays.
mkdir -p "$(dirname "$seed")"
echo old-seed > "$seed"
if GH_SET_RESULT=1 bash "$script" >/dev/null 2>&1; then fail "ignored gh's error"; fi
if grep -q "secret delete" "$GH_LOG"; then fail "deleted the only copy on GitHub"; fi

# With the key here, the secret moves to the environment, and the key stays the same.
rm "$GH_LOG"
bash "$script" > "$work/out"
grep -q -- "secret set CHOBI_UPDATE_SIGNING_SEED .*--env release.* <- old-seed" "$GH_LOG" || fail "not in the environment"
grep -q "secret delete CHOBI_UPDATE_SIGNING_SEED" "$GH_LOG" || fail "every workflow can still read it"
[[ "$(cat "$pub")" == old-pub ]] || fail "the public key changed"
if grep -q old-seed "$work/out"; then fail "printed the secret"; fi

# Rotation, and the very first key.
: > "$work/repo-secrets"
CHOBI_RELEASE_KEY_DIR="$work/rotated" bash "$script" >/dev/null
[[ "$(cat "$pub")" == new-pub && "$(cat "$work/rotated/update-signing-seed.txt")" == new-seed ]] || fail "rotation"
rm "$seed"
: > "$pub"
bash "$script" >/dev/null
[[ "$(cat "$pub")" == new-pub && "$(cat "$seed")" == new-seed ]] || fail "first key"

echo "setup-release-key.sh: all passed"
