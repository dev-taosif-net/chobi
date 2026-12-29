# Contributing to Chobi

Thanks for helping! Bug reports, test files that don't play, translations and code are all welcome.

## Reporting a bug

Please include your OS and version, the Chobi version (`chobi --version`), and for playback
problems the output of `CHOBI_MPV_LOG=1 chobi yourfile.mkv 2> log.txt`. Do not attach copyrighted
media; describe it (container, codecs) or share a short clip you made yourself.

## Sending a change

Anyone can; you don't need to be a member of the project.

1. For anything large, open an issue first, so that no work is wasted. Issues labelled
   [good first issue](https://github.com/dev-taosif-net/chobi/labels/good%20first%20issue) are a good start.
2. Fork the repository and make a branch: `git switch -c fix/what-it-fixes`.
3. Make the change with its tests, and run the suite (below).
4. Push to your fork and open a pull request against `main`. A maintainer has to approve the CI run of
   an outside contributor, so it may not start at once.
5. When `CI passed` is green and the comments are resolved, a maintainer merges it as one commit.

`main` is protected: nobody pushes to it directly, the maintainers included. New GitHub Actions must
be pinned to a full commit, and need a maintainer to allow them first. Security problems go
[here, privately](SECURITY.md), not into an issue or a pull request.

## Building and testing

See [docs/building.md](docs/building.md). Before opening a pull request:

```bash
cmake --build build && ctest --test-dir build --output-on-failure
```

The integration tests generate their own media with ffmpeg; nothing binary is committed.
A sanitizer build is available with `-DCHOBI_SANITIZE=ON` (CI runs it too).

## The golden rule: every feature is properly tested

No feature or fix is done until it is tested:

- **It comes with automated tests**, in the same pull request: unit tests for rules in `src/core/`,
  UI tests for what the user sees and presses, integration tests with the real libmpv for playback.
- **Not only the good case:** also wrong input, limits, switching videos in the middle of it, and the
  feature turned off. A bug fix has a test that fails without the fix.
- **Windows and Linux are different.** Whatever touches windows, menus, the mouse, keys, files or the
  desktop also gets a test in `tests/desktop/`, which uses Chobi on a real GNOME desktop. Offscreen
  tests can't see such a fault.
- **The whole suite passes**, also with `-DCHOBI_SANITIZE=ON`. A test that fails only sometimes is a
  bug to be found, not a test to be run again.
- **What a test can't see is tried by hand** and is in the checklist in
  [docs/testing.md](docs/testing.md). Say openly in the pull request what you could not test, such
  as another platform.

## Code layout and rules

- `src/core/`: pure C++17, **no Qt, no libmpv**. Every behavior rule (key map, seeking and volume
  clamps, Backspace order, subtitle matching, resume policy) lives here and has unit tests.
- `src/engine/`: libmpv integration. After initialization only the asynchronous,
  render-thread-safe libmpv API may be used, because the GUI thread also renders video
  (see the comment in `MpvEngine.h`). Never add a synchronous `mpv_get_property`/`mpv_command`.
- `src/app/`: Qt Widgets UI. No filesystem work on the UI thread; use the thread pool.
- Event-driven only: no polling timers for playback state.
- Format with `clang-format` (config in the repo). Match the surrounding style.
- Every source file starts with `// SPDX-License-Identifier: GPL-3.0-or-later`.

## License of contributions

By submitting a contribution you agree that it is licensed under the GNU GPL v3.0 or later,
the same license as the project.
