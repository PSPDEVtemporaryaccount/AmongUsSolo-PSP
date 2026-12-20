# Among Us Solo PSP

Homebrew Among Us-inspired game for PSP, built with PSPSDK.

## Integrated branch: 0.6.0

This branch adds:

- A startup splash screen using the PSPDEV artwork in `Assets/Pictures/InShot_20261213_013948218.png`.
- A selectable Quick Chat screen during meetings. The selected message is sent into the existing AI meeting chat through `ai_player_message()`.
- A PSP installation ZIP that keeps the EBOOT and the three runtime PNG assets together at `PSP/GAME/AmongUsSolo-PSP/`.
- A GitHub Actions build trigger for this integration branch.

Existing gameplay systems are retained, including the analog-stick movement, The Skeld PNG background, color selection, keyboard screen, and bot engine.

## Important status

The microphone module currently measures captured audio level; it does not perform speech-to-text.

**OTA is not implemented in this branch.** A safe Tilefinch-style updater needs a permanent launcher, A/B application slots, verified package metadata, and rollback handling. A release-check button alone would not be a safe OTA system. This branch does not claim otherwise.

## Build

The GitHub Actions workflow builds `EBOOT.PBP` and creates `AmongUsSolo-PSP-0.6.0.zip`.

Install the ZIP contents on the Memory Stick so that the resulting layout is:

```
PSP/
  GAME/
    AmongUsSolo-PSP/
      EBOOT.PBP
      Assets/
        Pictures/
          1_20261110_004844_0000.png
          ic_TheSkeldMap.png
          InShot_20261213_013948218.png
```

The game expects these assets to remain beside the EBOOT in that folder.
