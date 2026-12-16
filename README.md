# Kilix Pinball

An original arcade pinball table that runs in your terminal. **Clockwork Cavern**
follows Kilix, an orange tabby adventurer, through a cave workshop full of
glowing machines.
- You fire up the boiler, grind the gears, forge multiball and push the core to overload.
- The source build includes the original sound effects and music.

![Ball climbing the Forge Ramp with the mission arrows lit](docs/screenshots/ramp.jpg)

Shoot the flared brass lip marked **RAMP** on the left. The arrows follow the climb to the crest. From there the wireform carries the ball down to the left inlane. [View the table during regular play](docs/screenshots/play.jpg).

| Title and attract mode | Forge multiball | Core Overload |
| --- | --- | --- |
| ![Title](docs/screenshots/title.jpg) | ![Multiball](docs/screenshots/multiball.jpg) | ![Wizard mode](docs/screenshots/wizard.jpg) |

| Jackpot on the dot-matrix display | Rules in the help screen | Tall windows |
| --- | --- | --- |
| ![Jackpot](docs/screenshots/jackpot.jpg) | ![Help](docs/screenshots/help.jpg) | ![Portrait layout](docs/screenshots/portrait.jpg) |

## Features

- **Real pinball physics.**
  - The simulation is a fixed 240 Hz step, split into adaptive substeps.
  - Collision is exact and continuous, so the ball cannot tunnel through anything, even at 7 m/s.
  - The flippers are tapered and coil-driven, so you can cradle, live catch and post pass.
- **Playfield parts.**
  - slingshots, pop bumpers, paw-lane rollovers and a gear spinner
  - drop targets and K-I-L-I-X standups
  - a layered ramp and two orbits
  - a scoop, and a sink hole with a subway
  - a kickback, outlanes and a boiler diverter
- **Rules.**
  - six timed missions and three-ball forge multiball with jackpots and a super jackpot
  - combos, a skill shot and extra balls
  - an end-of-ball bonus with multipliers
  - Core Overload, a 4-ball wizard mode
  - ball save, and tilt with nudging
  - The goals panel always shows the current objective.
- **Presentation.**
  - a 128x32 dot-matrix display with animations
  - a light show in the playfield lamps
  - an attract mode and title menu
  - screen shake and flashes, with a reduced setting
  - procedural sound effects and a live procedural soundtrack that follows the game
  - The layout fits any window: landscape side panels or a portrait stack, and it adapts when you resize.
- **Complete game.**
  - 3- or 5-ball games for up to four players
  - a high-score table with initials, saved between runs
  - settings for volume, balls, difficulty, tilt, renderer and flash
  - pause and help
  - keyboard, mouse and gamepad
- **Two renderers.**
  - A native Wayland/EGL window.
  - Kitty graphics in the terminal: kitty, Ghostty, WezTerm, Konsole and other terminals with the Kitty graphics protocol.

## Download and play

Choose a [Linux x86-64 release](https://github.com/itsmygithubacct/kilix-pinball/releases)
for glibc 2.38 or newer. The terminal build runs in Kilix or another terminal
with Kitty graphics. The Wayland build also supports a native GPU window.
Extract the entire archive and run `./bin/kilix-pinball` inside the extracted
directory. Use `pacat`, `pw-play`, `aplay` or `play` for sound.

The executable mixes original game audio with effects made using ElevenLabs.
Listen for the flipper coils, plunger, wire ramp, gears and ball drain.
Playback works offline without an account. The audio is for use in the game.
The [sound effects terms](https://elevenlabs.io/creative-terms) apply to the
generated material, which is excluded from the source tree's MIT license.
The source downloads and local builds use the original procedural audio.

## Build and run

Play in [Kilix](https://github.com/itsmygithubacct/kilix) or another terminal with Kitty graphics support.

```sh
git clone --recursive https://github.com/itsmygithubacct/kilix-pinball.git
cd kilix-pinball
make
./bin/kilix-pinball
```

### Requirements

You need:
- a C11 compiler, `make` and `pkg-config` on Linux
- a terminal with the Kitty graphics protocol, which is used for display and for key-release events

The native window is optional. To build it you also need:
- `wayland-client`, `wayland-egl` and `wayland-protocols`
- `wayland-scanner`
- `xkbcommon`
- EGL and GLES2

When those are present, `make` builds the window automatically. Use
`make ENABLE_GPU=0` for a terminal-only build, or `ENABLE_GPU=1` to require the
window.

Sound needs one of `pacat`, `pw-play`, `aplay` or `play` on the `PATH`. Without
them the game runs silently.

### Command line

```
kilix-pinball [--renderer=auto|gl|scalar] [--balls=3|5]
kilix-pinball --selftest [GAMES [SEED]]
kilix-pinball --render-test OUTPUT SCENE [--size=WxH]
kilix-pinball --list-scenes | --asset-check | --help | --version
```

- `--renderer=auto` (the default) prefers the native window and falls back to the terminal.
- `--render-test` writes any of the scenes listed by `--list-scenes` to a PNG, with no terminal needed. The screenshots above were made this way.
- `--selftest` plays robot games headless and reports balance statistics, physics invariants and replay determinism.

Source builds look for artwork and audio next to the executable or in the installed share
directory. Set `KILIX_PINBALL_DATA_DIR` to override that. Settings and high
scores live in `$XDG_DATA_HOME/kilix-pinball`, which is normally
`~/.local/share/kilix-pinball`.

## Controls

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Flippers | Left/Right Shift, Z and `/`, or the arrows | Left/right button | Shoulders or triggers |
| Plunger | Hold Space or Down, release to fire | Middle button | A |
| Auto-launch / start | Enter | | B / Start |
| Nudge | A, D, W | | X, Y, stick |
| Pause, help, settings, quit | Esc, H, O, Q (Ctrl+C leaves the game open) | | Start, Select |

See [docs/CONTROLS.md](docs/CONTROLS.md) for every binding, and
[docs/RULES.md](docs/RULES.md) for the table guide and full rules.

## How to play, quickly

1. Hold Space to pull the plunger and release it into the flashing paw lane for a **skill shot**.
2. Shoot the **forge scoop** to start the lit mission. The goals panel and the display tell you what to hit and how long you have.
3. Knock down the three **drop targets**, then shoot the **core** behind them to lock a ball. Three locks start **Forge Multiball**.
4. Spell **K-I-L-I-X** on the standups to light more missions. Finish all six for **Core Overload**.

## Development

```sh
make test                     # physics, rules, app and CLI suites, an audio drift check,
                              # and the pty lifecycle check (tests/pty_check.py)
make sanitize                 # the same under ASan and UBSan
make test-clang               # clang with -Werror
make generate-audio           # re-render assets/audio from src/sfx.c
make test-install             # staged install, asset check and uninstall
./bin/kilix-pinball --selftest 100 1
```

- The game builds on the [Kilix Game SDK](third_party/kilix-game-sdk). It is pinned as a submodule; set `KILIX_GAME_SDK_DIR` to build against another checkout.
- The physics tests check:
  - no tunneling at the speed cap
  - flipper shot accuracy for every major shot
  - cradle, live catch and post pass
  - energy sanity and determinism
- The rules tests drive missions, multiball, jackpots, tilt and the rest with scripted, aimed flipper shots.

Install with `make install` (`PREFIX=/usr/local` by default, `DESTDIR` for
staging). That installs the binary, the assets, the docs and the
`kilix-pinball(6)` manual page.

## Credits and license

- Code: MIT, see [LICENSE](LICENSE).
- The source artwork, sound and music are original to this project. See `assets/*/PROVENANCE.md` for details.
