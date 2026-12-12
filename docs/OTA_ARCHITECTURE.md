# Among Us PSP — OTA A/B architecture

Status: design foundation only. This document does not claim that OTA is implemented.

## Why the current EBOOT cannot safely self-update

The current project builds one `EBOOT.PBP` from the root `Makefile`. Its GitHub Actions workflow uploads that EBOOT and two PNG assets. There is no permanent bootstrap launcher, no network client, no update package format, no slot journal, and no rollback path.

Replacing the currently running EBOOT in place is not crash-safe. The first OTA-capable installation must therefore be a manual package that installs a small stable launcher and two application slots. Later updates can be installed into the inactive slot.

## Target Memory Stick layout

```text
ms0:/PSP/GAME/AmongUsPSP/
  EBOOT.PBP          # stable launcher; never replaced by an in-app update
  launcher.cfg       # active slot + trial state, written atomically
  slot-a/
    EBOOT.PBP        # complete game build
    Assets/
  slot-b/
    EBOOT.PBP
    Assets/
  data/              # future shared game data; never part of a slot update
```

Existing AI learning is currently stored separately at
`ms0:/PSP/SAVEDATA/AMONGUSAI/learning.dat`. The migration must preserve it and must never recursively delete or replace `PSP/SAVEDATA`.

## Boot and rollback rules

1. The stable launcher reads a checksummed, redundant state record.
2. A normal boot starts the last known-good slot.
3. An update is downloaded to a temporary file and verified before extraction.
4. The inactive slot is populated; the active slot is not modified.
5. The launcher marks the new slot as a trial and starts it.
6. The game must explicitly report a healthy startup before the trial is committed.
7. If the trial crashes, fails to report health, or the user holds L at boot, the launcher returns to the previous known-good slot.
8. Power loss during download, extraction, or journal writing must leave the previous slot bootable.

## Network and release contract

- Check the physical WLAN switch first and show a clear message if it is off. Software must not claim it can switch the physical switch on.
- Let the user select one of the PSP's saved network profiles, then connect with the PSP network/APCTL APIs.
- Query the GitHub Releases API for the configured repository.
- Ignore drafts and prereleases unless a separate beta channel is explicitly selected.
- Require a version, monotonic release sequence, package URL, exact byte size, SHA-256 digest, and signed manifest.
- Embed only the public verification key in the stable launcher. The private signing key must never be committed to this repository or placed in GitHub Actions logs.
- Verify metadata signature, package size, package hash, path allowlist, and each extracted file before trial boot.
- Reject older release sequences by default.

## Release artifacts

A future release workflow should publish:
- a one-time first-install ZIP containing the launcher and both slot directories;
- a versioned update package for the inactive slot;
- signed release metadata;
- a checksum file for independent inspection.

The current artifact workflow only uploads the root EBOOT and PNG assets. It must not be described as OTA-ready until the launcher, installer, package verifier, release artifacts, and rollback tests all exist.

## Implementation milestones

- [ ] M1 — stable launcher project and host-testable journal format.
- [ ] M2 — boot active slot, trial slot, healthy-start acknowledgement, and L rollback.
- [ ] M3 — PSP WLAN switch detection, saved-profile selection, and APCTL connection.
- [ ] M4 — GitHub release metadata fetch and strict parser.
- [ ] M5 — signed package verification and bounded ZIP extraction.
- [ ] M6 — inactive-slot installer with interruption-safe journal commits.
- [ ] M7 — first-install ZIP and OTA update assets in GitHub Actions.
- [ ] M8 — hardware tests: WLAN off, bad profile, disconnect, corrupt metadata, wrong hash, full Memory Stick, cancellation, and power loss at each install stage.

## Non-goals for the first OTA milestone

- Do not overwrite the stable launcher from inside the application.
- Do not delete user saves or bot learning data.
- Do not silently install updates; the player confirms installation and reboot.
- Do not call a release check alone a completed OTA system.
