# Changelog

## Unreleased

### Changed

- Clockwork Cavern has an illustrated foundry playfield, turbine pop caps and an enamel lockdown bar. The landscape backbox houses the glass and dot-matrix display together.
- The Forge Ramp has a marked entry flap, lit climbing arrows and an open wire return into the left inlane. Preview a ball on the climb with the `ramp` render-test scene.

### Fixed

- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.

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
