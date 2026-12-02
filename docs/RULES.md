# Clockwork Cavern rules

Kilix the cat explores a cave workshop full of glowing machines. Fire up the
forge, finish six missions and reach **Core Overload**.

## The table

```
            ___ top arc ____________________________
           /  | | | |   paw lanes (3)                \
          /    O   O    pop bumpers ("the boiler")    \
  left   |       O                                    |  right
  orbit  |  ramp  .--.        scoop                   |  orbit
  + gear |  /‾‾\  |core|        (·)                    |
 spinner | |    | |____| <- 3 drop targets             |  L I X
  K I    | |    |                                      |  standups
standups | |    |  lock lamps   jackpot arrows         |
         |  \  /                                       |
  out|in  \  sling                       sling  /  in|out  shooter
  lane     \______   [L flipper] [R flipper]  ___/          lane
                        drain
```

| Feature | What it does |
| --- | --- |
| Paw lanes | Three rollover lanes above the bumpers. Light all three to raise the bonus multiplier (up to 10x) and spot a K-I-L-I-X letter. The flippers rotate the lit lanes. |
| Skill shot | While the ball waits in the shooter lane one paw lane flashes. Plunge into it within a few seconds for 100,000 (+50,000 per earlier skill shot). The left flipper moves the flashing lane. |
| Pop bumpers | The boiler. Each hit scores 1,000, or triple during Boiler Blast. |
| Slingshots | Kick the ball back into play: 110 points. |
| Gear spinner | On the left orbit. 250 per revolution. Every 25 revolutions light the kickback. |
| Left and right orbits | Loops around the top of the table: 20,000. |
| Forge ramp | The left ramp, fed from the right flipper. Returns the ball to the left inlane: 25,000. |
| Forge scoop | Starts lit missions, awards extra balls and starts Core Overload. When nothing is lit it spots a K-I-L-I-X letter. |
| K-I-L-I-X standups | Two on the left, three on the right. Completing the word lights a mission (or awards big points) and resets the letters. |
| Drop targets | Guard the forge core. Knock all three down to light the lock. |
| Forge core | The hole behind the drops. With the lock lit it locks a ball; during multiball it collects the super jackpot. |
| Inlanes | After an inlane, the next major shot on the opposite side scores double for 4 seconds. |
| Kickback | Lit kickback in the left outlane fires the ball back into play once. The spinner relights it. |

## Missions

Hit K-I-L-I-X (or let the scoop spot letters) to light a mission, then shoot
the scoop to start it. The first mission is lit when the game starts. While the
ball waits in the shooter lane, the right flipper chooses which mission the
scoop starts. Missions are timed: 55, 45 or 35 seconds by difficulty.

| Mission | Goal |
| --- | --- |
| Boiler Blast | 10 boiler hits: pop bumpers and paw lanes count 1, each orbit counts 2 (the boiler diverter drops looping balls into the bumpers) |
| Gear Grinder | 20 spinner revolutions |
| Ramp Run | 3 ramps |
| Orbit Express | 3 orbits, either side |
| Target Practice | 6 drop or standup targets |
| Lantern Hunt | 2 hits on the roving lit shot |

Each completed mission scores 500,000 plus 250,000 for every mission already
completed. A mission that runs out of time can be replayed later; the selector
moves on to the next unfinished mission.

## Forge multiball

1. Knock down the three drop targets to light the lock.
2. Shoot the forge core to lock a ball. The ball is held in the forge and a new ball is served.
3. Lock three balls to start a 3-ball **Forge Multiball** with 15 seconds of ball save.

During multiball the left orbit, ramp and right orbit each light a
**jackpot** (250,000, +50,000 per jackpot collected). After all three, the drop
targets drop and the core lights the **super jackpot**: 1,000,000 plus the
jackpot value. Then the jackpots relight.

## Core Overload (wizard mode)

Complete all six missions and Core Overload is lit at the scoop. It is a 4-ball
mode where the orbits, ramp and scoop are all lit.
- Each lit shot scores an increasing 500,000 award.
- After all four, the core opens for the **5,000,000 Overload**.

When it ends the missions reset for another lap.

## Combos

Major shots made within 3.5 seconds of each other, each to a different shot,
build combos worth 50,000 x the combo count.

## Extra balls

An extra ball is lit at the scoop after the 3rd and 5th completed missions, and
after 15 ramps (the ramp award stops once two extra balls have been earned). **SHOOT AGAIN** means the
next ball is the same ball number.

## Ball save and tilt

- Each ball starts with a ball save: 15, 10 or 6 seconds by difficulty. Served replacement balls get a short save of their own.
- Nudging shakes the cabinet and can rescue a ball, but every nudge adds to a tilt meter that slowly cools.
- Two warnings are given. The third is a **TILT**: the flippers and bumpers die and the ball's bonus is lost.
- The tilt setting (forgiving, normal, strict) scales how much each nudge adds.

## End-of-ball bonus

When a ball drains, the bonus counts:
- missions this ball x 50,000
- ramps x 10,000
- orbits x 8,000
- targets x 3,000
- bumpers x 1,000
- gear spins x 500

The total is multiplied by the bonus multiplier.

## Games and scores

- A game is 3 or 5 balls (Settings, or `--balls=5`). Up to four players take turns: press Start (Enter, or 1) during ball 1 to add a player.
- High scores are kept in a table of eight with initials. It is stored in `$XDG_DATA_HOME/kilix-pinball` (normally `~/.local/share/kilix-pinball`) together with your settings.
