# Changelog

## 1.0.2 - 2026-12-16

### Added

- Linux x86-64 downloads include a new in-game mix with ElevenLabs sound effects.
  Listen for the flipper coils, plunger, wire ramp, gears and ball drain.
- Source builds keep the original procedural sound and work offline.

### Changed

- Ctrl+C leaves the game running. It keeps held flippers down and leaves
  high-score initials alone. Use Esc to pause, then choose Quit.
- Clockwork Cavern has an illustrated foundry playfield, turbine pop caps and an enamel lockdown bar. The landscape backbox houses the glass and dot-matrix display together.
- The Forge Ramp has a marked entry flap, lit climbing arrows and an open wire return into the left inlane. Preview a ball on the climb with the `ramp` render-test scene.

### Fixed

- Holding Esc keeps the pause menu open even without key release reports.
  Repeated Q and Enter events cannot confirm a choice in the new menu.
- Connecting a controller no longer activates the table. Flippers and the plunger release correctly across pauses and unplugging, even with several buttons or keys held.
- Saves work when `~/.local/share` is a symbolic link.
- The initial Wayland window fits the logical display, including on small
  and scaled desktops.
- Quitting normally restores Kitty without redundant graphics resets.
  Interrupted frames still receive a recovery sequence.

## 1.0.1 - 2026-12-03

### Fixed

- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.
- Quitting while frames are sent inline (the WSL companion) restores the
  terminal: the pinned game SDK now closes any open graphics escape before
  it resets the keyboard and mouse modes.
- Ctrl+C quits at once. In raw mode it arrived as a key the game ignored,
  so the only ways out were Q or a signal.

### Tests

- `tests/pty_check.py`, run by `make test` (or `make pty-check`): on a
  pseudo-terminal it ends the game with Q on the title, Q twice during a
  game, Ctrl+C, SIGINT, SIGTERM and SIGHUP, over both shared-memory and
  inline frames, and checks the terminal settings come back, the alternate
  screen is left and the keyboard and mouse modes are reset after the last
  frame.
- `tests/cli.sh` checks that `--renderer=gl` without a Wayland session
  exits 1 with a hint instead of starting.

## 1.0.0 - 2026-12-01

First release: the Clockwork Cavern table.

- **Physics.**
  - A 240 Hz fixed step with adaptive substeps.
  - Swept continuous collision against capsules, circles and arcs. 400 random shots at the speed cap were checked, with no tunneling.
  - Tapered coil-driven flippers. Shot windows are mapped for the scoop, ramp, both orbits and the spinner.
  - Slingshots, pop bumpers, a spinner, drop and standup targets, and a layered ramp.
  - Orbits with a pop-up diverter, a scoop, a core sink with a subway, a kickback, a plunger with variable pull, and cabinet nudging.
- **Rules.**
  - six timed missions, three-ball forge multiball with jackpots and a super jackpot, and Core Overload (wizard mode)
  - combos, a skill shot, inlane doubling and extra balls
  - an end-of-ball bonus with a multiplier
  - ball save, tilt warnings and a tilt
  - up to four players
- **Presentation.**
  - a dot-matrix display with animated messages, a lamp light show and an attract mode
  - title, pause, settings, help, high-score and initials screens
  - screen shake and flash, with a reduced-flash option
  - landscape and portrait layouts that adapt live to resizing
- **Sound.**
  - 39 procedurally synthesized effects, generated reproducibly and checked by `make test`
  - a live procedural soundtrack whose scene follows play, missions, multiball and wizard mode
- **Front ends.**
  - Kitty graphics in the terminal, with a fallback for terminals without key-release events
  - an optional native Wayland/EGL/GLES2 window
  - keyboard, mouse and gamepad input
- **Persistence.** Settings and a high-score table with initials are kept in `$XDG_DATA_HOME/kilix-pinball`.
- **Tooling.**
  - `--selftest` (autoplayed games with invariant, balance and determinism checks)
  - `--render-test` for PNG scenes
  - `--asset-check`, a man page, and staged install and uninstall
- Built on Kilix Game SDK game-kit 0.7, which adds 2D continuous collision and high-score tables to the SDK for this game.
