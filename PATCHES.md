# Changes from upstream

This is the Asciiverse packaging of Corg-Labs' Horizon
(github.com/Corg-Labs/horizon, the `upstream` remote), a Schwarzschild
black hole ray traced in C: an event horizon, an accretion disk and the
lensing that bends the disk's far side up over the hole. Its history is
kept whole, up to upstream's commit `115dba9` (2026-06-09); everything
after it is ours, on branch `asciiverse`. MIT License (`License.md`), like
the original.

## The terminal edition (`src/horizon.c`)

Upstream began in the terminal (`03febce`, 256 colours on stdout) and
moved to an SDL window in `115dba9`. Upstream's files stay as they are;
the catalog ships `horizon`, a terminal edition in one C file built from
upstream's model, so it runs in a terminal on Linux, macOS and Windows.

Kept from upstream: the black hole of radius 1, the disk from 2.5 to 8,
the camera circling at distance 10 just above the disk, the hot-to-cool
colour ramp, the spiral pattern, the Doppler brightening of the side
coming towards you, the violet sky gradient, the hashed star field, and
the `c / (1 + c)` tone map and gamma 2.2.

Changed:

- The bending is the exact Schwarzschild photon equation,
  `a = -1.5 h^2 r / |r|^5` with `h = |r x v|`, integrated with a step that
  grows with distance (600 steps at most), instead of upstream's
  `-1.5 r / |r|^3` pull folded into the direction at a fixed rate. The
  photon ring and the lensed far side come out where they should.
- The disk turns: each ring at its own orbital speed (`r^-1.5`), with a
  second, finer ripple and soft inner and outer edges.
- Colour: three stops in linear light (white hot, orange, deep red), tone
  mapped on brightness rather than per channel so the hue survives,
  light past white spilling into the other channels, and a soft glow
  around the brightest gas.
  The sky is darker and has a second layer of faint stars.
- Four rays a pixel on a rotated grid, dropping to one when a frame runs
  slow; rows are shared between all cores with pthreads.
- Drawn with half blocks (two pixels a cell), 24-bit colour where the
  terminal says so (`COLORTERM`, always on Windows), otherwise the nearest
  of the 256 colours; only cells that changed are sent.
- Keys: arrows orbit and tilt, `+` and `-` zoom, space pauses, `d` stops
  and starts the disk turning; `q`, Esc and Ctrl+C quit. A hint line shows
  them for five seconds. The camera drifts round on its own.
- Runs on the alternate screen, follows a resize, and restores the
  terminal on quit, SIGTERM and SIGHUP. Windows: VT output and UTF-8
  turned on for the console.
- `horizon --bench [WxH]` times frames without drawing.

## Packaging

- `asciiverse/build.sh` and `asciiverse/package.sh` build and pack it;
  `.github/workflows/release.yml` makes static musl Linux (x86_64,
  aarch64), macOS (Apple silicon, Intel) and Windows (MinGW) archives on
  `*-av.*` tags, with `License.md`, `Readme.md` and this file.
- `asciiverse/record-preview.sh` records the 100x30 catalog preview,
  sending keys through tmux; `asciiverse/cast-cap-fps.py` re-encodes it
  (from demos/calm, plus raw UTF-8 and rounding 24-bit colours to steps,
  so a shaded scene that changes every cell stays a few MB).

- Windows ARM64 (aarch64-pc-windows-gnu, v2026.06.09-av.2): the same Windows build,
  cross-compiled on Linux with llvm-mingw 20261202 (pinned by sha256) beside
  the x64 MinGW build. No source change.
- macOS archives in v2026.06.09-av.2 are carried over unchanged from v2026.06.09-av.1 (Mac
  runners oversubscribed; no Mac-side change).
