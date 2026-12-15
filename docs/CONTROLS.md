# Controls

## Keyboard

| Action | Keys |
| --- | --- |
| Left flipper | Left Shift, Z, Left arrow |
| Right flipper | Right Shift, `/`, M, Right arrow |
| Plunger | Hold Space or Down arrow; release to fire. The longer the pull, the harder the shot (full power after about 0.9 s) |
| Auto-launch | Enter (a medium plunge aimed at the middle paw lane) |
| Nudge | A (from the left), D (from the right), W or Up arrow (from the front) |
| Start game / add player | Enter or 1 on the title screen; 1 during ball 1 adds a player |
| Pause menu | Esc or P |
| Help | H or F1 |
| Settings | O |
| High scores | S (title screen) |
| Quit | Q asks first during a game. Ctrl+C leaves the table open. |

In menus, the arrows (or W) move, Left and Right change values, Enter or
Space confirm and Esc goes back. On the high-score screen, type your initials
directly or pick letters with the flippers and press Enter for the next one.

### Terminals without key-release events

The game uses the Kitty keyboard protocol to see key releases, so flippers
stay up exactly as long as you hold them. In a terminal that only sends key
presses, each press flips for a short pulse, and auto-repeat keeps the flipper
or plunger held.

## Mouse

| Action | Button |
| --- | --- |
| Left flipper | Left button |
| Right flipper | Right button |
| Plunger | Middle button (hold) |
| Menus | Left button confirms, right button goes back |

## Gamepad

Gamepads are read through the Linux joystick interface (`/dev/input/js*`) with
the common Xbox-style button layout, and can be plugged in while the game runs.

| Action | Control |
| --- | --- |
| Flippers | Left and right shoulder buttons, or the analog triggers |
| Plunger | A (hold) |
| Auto-launch | B |
| Nudge | X (left), Y (right), left stick or d-pad |
| Pause / start | Start |
| Help | Select / Back |
| Menus | Shoulders or d-pad move, A confirms, B goes back |
