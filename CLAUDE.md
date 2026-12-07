# Horizon (Asciiverse packaging)

Corg-Labs' Schwarzschild black hole (C, MIT, last upstream commit
2026-06-09), packaged for the Asciiverse catalog (kind `art`, id
`horizon`) as a terminal edition, `src/horizon.c`, binary `horizon`.
Upstream's own `horizon.c` is SDL and stays untouched. Upstream history
kept to `115dba9`; ours on branch `asciiverse`. Changes in `PATCHES.md`.

- Remotes: `upstream` is github.com/Corg-Labs/horizon; `origin` is
  github.com/theasciiverse/horizon.
- Build: `asciiverse/build.sh` (CC, CFLAGS, LDFLAGS, EXE from the
  environment); C99, libm and pthreads only.
- Release: tag `v<date of upstream's last commit>-av.<n>` (first
  `v2026.06.09-av.1`); the workflow builds static musl Linux, macOS and
  Windows. Windows is checked by the CI build only, never run locally.
- av starts it as `horizon`; q, Esc and Ctrl+C quit.
- Speed: `horizon --bench 200x60` (5.6 ms a frame at 100x30, 16.2 ms at
  200x60 on beast, 24 threads, 4 rays a pixel).
- Preview: `asciiverse/record-preview.sh out/horizon
  asciiverse/horizon.cast` (needs tmux, asciinema 3 and uv); about 6 MB.
