# Releasing and updates

## One-time setup (project owner)

```bash
scripts/setup-release-key.sh
```

The script creates an Ed25519 signing key in `~/.config/chobi-release/` (outside the repo), stores
the secret as `CHOBI_UPDATE_SIGNING_SEED` in the GitHub environment `release`, which only a `v*` tag can
use, and writes the public half to `packaging/update-signing-key.pub`, which is compiled into the app
(commit it through a pull request). With a key already in place it needs that key on this computer, and
never makes a second one by accident.

**Back up `~/.config/chobi-release/update-signing-seed.txt` offline.** Installed copies only
accept updates signed with this key. If it is lost, a new key is needed and every user has to
install the next version by hand once.

## Every release

1. Write what changed under `## [Unreleased]` in `CHANGELOG.md` (it becomes the release notes).
2. Run:
   ```bash
   scripts/release.sh 0.3.0
   ```
   The script checks that `main` is clean and in sync, bumps the version (CMake + AppStream),
   dates the changelog, runs the unit tests and opens the pull request `Release 0.3.0`.
3. When its checks have passed, merge it, then tag it:
   ```bash
   git switch main && git pull
   scripts/release.sh --publish 0.3.0
   ```
   A pushed tag can't be moved or deleted, and a published release can't be changed. If a release
   fails because of the code, fix it and release the next version.
4. The tag runs `.github/workflows/release.yml` (about 15 minutes):
   - **AppImage:** builds on Debian 13, runs all tests, packages, then starts the AppImage on
     Ubuntu 26.04, Fedora 43 and Arch to catch missing libraries.
   - **Windows:** MSYS2 build, all tests, portable zip, Inno Setup installer, and a list of the
     bundled MSYS2 packages with links to their source archives (GPL corresponding source).
   - **Publish:** writes `update.json`, signs it, checks that the signature verifies with the key
     built into the app, writes `SHA256SUMS`, and publishes the GitHub release.

   Watch it with `gh run watch`. To rehearse without publishing, use "Run workflow" on the
   Release workflow: same builds, artifacts only.
5. Within a day, every installed copy offers the update (or immediately via Settings → Check
   now).

## How the in-app updater works

- Fetches `https://github.com/dev-taosif-net/chobi/releases/latest/download/update.json` and
  `update.json.sig` (about 1 KB in total), at most once a day and 15 s after startup. No identifiers,
  usage data or file information are sent; the request is a plain HTTPS GET with the User-Agent
  `Chobi/<version>`.
- The signature (Ed25519, Monocypher) must verify against the built-in public key, otherwise
  nothing is offered. The manifest lists each package's URL, size and SHA-256, and a download
  is only used if both match.
- **AppImage:** the new file is downloaded next to the running one and atomically renamed over
  it. "Restart now" relaunches it on the same video, at the same position.
- **Windows installer build** (has `chobi-install.ini` next to `chobi.exe`): the new per-user
  installer is saved in a new private folder (`Chobi-update-…` in the temporary folder, removed
  after a day), runs with `/SILENT /CLOSEAPPLICATIONS`, Chobi quits, and the installer relaunches it.
- **Everything else** (portable zip, distro packages, source builds): "Download" opens the
  release page.
- `/releases/latest` ignores pre-releases, so a pre-release never reaches users automatically.
- Distribution packagers should build with `-DCHOBI_ENABLE_UPDATER=OFF`.

## Key rotation

If the key ever leaks: run `scripts/setup-release-key.sh` with a fresh `CHOBI_RELEASE_KEY_DIR`,
commit the new public key, and release. Copies with the old key will refuse the new manifest, so
announce in the release notes that users must download that version by hand.

## How the repository is protected

These are settings on GitHub, not files, so they are written down here.

- **`main`** (ruleset "Protect main"): changes only through a pull request, for the owner too. The
  check `CI passed` must be green on top of the latest `main`, and every review comment resolved.
  Squash merges only; no force push, no deletion.
- **Tags `v*`:** only an admin creates them (ruleset "Release tags: who"); nobody moves or deletes them
  (ruleset "Release tags: fixed"). Published releases are immutable.
- **Signing key:** in the environment `release`, which only `v*` tags may use. The workflow also
  refuses a tag that isn't on `main`.
- **Actions:** only GitHub's own and `msys2/setup-msys2`, pinned to a commit. The default token can only
  read. Workflows of everyone outside the project wait for an approval, and never get secrets.
- **Scanning:** CodeQL, secret scanning with push protection, Dependabot alerts and updates, and private
  vulnerability reports.

Approvals are not required while there is one maintainer, because nobody can approve their own pull
request. Only people with write access can merge. **When a second maintainer joins, set "Required
approvals" to 1** and turn on "Require review from Code Owners" in "Protect main".

Before approving the workflow run of an outside pull request, look at what it changes in
`.github/`, `scripts/`, `packaging/`, `third_party/` and the CMake files: that code runs in CI.
