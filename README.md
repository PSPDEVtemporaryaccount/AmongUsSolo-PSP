# Among Us Solo PSP

Homebrew Among Us-inspired game for PSP, built with PSPSDK.

## Integrated branch: 0.6.0

- PSPDEV splash screen.
- Selectable Quick Chat during meetings, connected to the existing meeting chat.
- First-install package with a stable root launcher and two application slots.
- Startup trial journal: the launcher can detect an unconfirmed trial and return to the previous slot; holding L at launch selects the previous slot.
- GitHub Actions builds the game slot, the stable launcher, and the complete first-install folder layout.

Existing gameplay systems are retained, including analog-stick movement, The Skeld background, color selection, keyboard screen, and bot engine.

## OTA status — work in progress

The A/B boot foundation is now present, but **the in-game OTA updater is not complete yet**. The settings screen does not yet connect to Wi-Fi, query GitHub Releases, download or verify an update package, install into the inactive slot, or request a restart.

Those pieces must be added before this can honestly be called a complete OTA system. In particular, production updates need authenticated release metadata and package verification; a plain checksum supplied by the same download endpoint is not a signature. The release-signing private key must remain outside the repository.

## First installation

The GitHub Actions workflow produces `AmongUsSolo-PSP-0.6.0-A-B-Install.zip`. Extract its contents to the Memory Stick. The resulting layout is:

```
PSP/
  GAME/
    AmongUsSolo-PSP/
      EBOOT.PBP                 # Stable launcher; keep this file
      slot-a/EBOOT.PBP          # Game slot A
      slot-b/EBOOT.PBP          # Game slot B
      data/                     # Persistent OTA journal and game data
      Assets/Pictures/
        1_20261110_004844_0000.png
        ic_TheSkeldMap.png
        InShot_20261213_013948218.png
```

The stable launcher starts the selected slot. Do not install only the game EBOOT at the root: the launcher and both slots are required for this layout.
