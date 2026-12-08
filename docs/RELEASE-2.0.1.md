## Composer 2.0.1: SAVE hotfix

- **SAVE no longer stalls the FM-1.** In 2.0.0 every press of **SAVE** erased and rewrote all of the song settings in flash, even when nothing had changed. Each erase pauses the FM-1 for about 50 ms, so the sound and the screen could hang. SAVE now writes only what changed. Pressing it again on an unchanged song writes nothing.
- Everything else is as in 2.0.0.

This was tested in the FM-1 emulator, which runs the real firmware but does not model the flash chip's erase time. Please report it if SAVE still hangs on your FM-1.

[Read the FM-1 controls and installation guide](https://github.com/cindulasai/fm1-composer/blob/v2.0.1/app/README.md)
