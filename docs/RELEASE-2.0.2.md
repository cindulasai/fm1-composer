## Composer 2.0.2: SAVE saves your song, a full library handled safely

**Installing 2.0.2 starts the FM-1 with an empty library.** Songs and settings kept by an earlier version are not
read (each new version now starts clean). Back up any song you want first: `./fm1c pull <id>` for each one listed by
`./fm1c list`, then push it back after installing.

- **SAVE saves the song you are on, never a second copy.** In 2.0.1, every SAVE while EVOLVE played kept another
  copy (`<song> EVO n`), so the library filled up fast. Now SAVE always saves over the current song, and pressing it
  again with nothing changed says **ALREADY SAVED** and writes nothing.
- **Hold SAVE for a second to keep a separate copy** (a save point): `COPY: <song> COPY 1`, or `<song> EVO 1` while
  EVOLVE runs.
- **Room is kept free.** A new song made on the FM-1 leaves three library places free, so saving over a song and
  deleting always work. From five places left, the footer says **SAVED: ROOM FOR n MORE**.
- **LIBRARY FULL says what to do:** `LIBRARY FULL: HOME, FX DELETES`. Press HOME (twice if the song is unsaved) to
  reach the library, then FX, and FX again to confirm.
- **A calmer safe-mode screen.** If COMPOSER restarts twice within 30 seconds of switching on, it opens **SAFE MODE**:
  `YOUR SONGS ARE SAFE`, `SWITCH OFF AND ON`. Safe mode writes nothing to flash, and switching off and on starts
  COMPOSER again. A line `CODE W`, `CODE C <8 digits>` or `CODE R` says why it restarted; please send a photo of it.
- Long library operations keep the FM-1's watchdog fed, so a slow flash chip cannot trigger a restart.

The restart seen on a real FM-1 could not be reproduced in the FM-1 emulator, which runs the real firmware but does
not model the flash chip's timing. If SAFE MODE appears again, the code on its screen tells us where to look.

[Read the FM-1 controls and installation guide](https://github.com/cindulasai/fm1-composer/blob/v2.0.2/app/README.md)
