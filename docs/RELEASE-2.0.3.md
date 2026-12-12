## Composer 2.0.3: a smoother Player with 8 parts

**Installing 2.0.3 starts the FM-1 with an empty library**, as every release does since 2.0.2. Back up any song you
want first: `./fm1c pull <id>` for each one listed by `./fm1c list`, then push it back after installing.

- **Less lag with many parts.** The FM-1's screen is fed over a 12 MHz link, enough for about 13 full screens a
  second. With 8 parts the Player redrew every note lane every 60 ms, and 96% of what it sent was already on the
  screen, so the link was busy more than half the time and knobs and buttons waited behind it. Now the lanes, the
  part rows and the knob bar send only the pixels that changed.
  Measured in the FM-1 emulator with its real-hardware timing, a song with 8 parts playing:

  | | 2.0.2 | 2.0.3 |
  |---|---|---|
  | screen link busy | 56% | about 15% |
  | turning SELECT until the screen shows it | about 82 ms | about 45-50 ms |

- **A slightly lighter sound engine.** The mixer skips effect sends that are off, and the sine and soft-clip tables
  are read from RAM. The sound is unchanged: 32 test songs covering all 204 sounds render to exactly the same bytes.
- Everything on screen looks exactly as in 2.0.2.

These numbers come from the FM-1 emulator, which runs the real firmware and models the screen link's speed. Please
report it if your FM-1 still feels slow somewhere.

[Read the FM-1 controls and installation guide](https://github.com/cindulasai/fm1-composer/blob/v2.0.3/app/README.md)
