# Tilefinch updater source reference — porting notes

This directory vendors selected updater sources from [stjanovitz/tilefinch](https://github.com/stjanovitz/tilefinch), upstream commit `703b0d1f19755910a8f0490c48589f903972d03e`.

The upstream project is distributed under the MIT License. The original license and secure-update design document are retained alongside the copied sources. Preserve the copyright and license notice in any redistribution of substantial portions.

## Status: reference snapshot only

**This is not yet an operational OTA updater and is deliberately not linked into Among Us Solo's EBOOT.** The current game is a single-EBOOT homebrew with no qualified HTTPS/TLS transport, signed update metadata, update package installer, stable launcher, A/B slots, or trial rollback.

The copied files rely on Tilefinch-only interfaces and modules (including its budget allocator, fetch/URL abstractions, component store, SHA-256 helpers, PSP transport, boot cache and launcher support). They cannot be added to the existing Makefile as-is. The build remains unchanged until those dependencies have been deliberately ported.

## Among Us Solo port requirements

1. Replace Tilefinch-specific abstractions with small, bounded interfaces suitable for this game and PSP memory limits.
2. Implement certificate-verified HTTPS and a fixed official GitHub release endpoint.
3. Create an Among Us Solo signing root. Do not reuse Tilefinch's embedded trust root. Keep the private signing key offline; never commit it, embed it in EBOOT, or put it in GitHub Actions.
4. Port signed manifest and package verification, including package size/hash, per-file hashes, expiry and anti-downgrade sequence.
5. Implement a stable launcher plus A/B slots and a journalled transactional installer. Qualify the required LoadExec handoff on supported CFW and PPSSPP before relying on it.
6. Keep player data outside both executable slots. Existing `ms0:/PSP/SAVEDATA/AMONGUSAI/learning.dat` must survive every update. Future per-bot memories must also be stored in persistent shared data.
7. Add interruption/full-card/tamper/downgrade fault tests, PSP cross-builds and isolated PPSSPP end-to-end update tests.

## First installation

A current installation containing only `EBOOT.PBP` cannot safely transform itself into the permanent-launcher + A/B layout while guaranteeing recovery. The first OTA-capable release will require a one-time manual installation/migration.

## Trust boundary

The public key in the eventual Among Us launcher must be generated specifically for Among Us Solo. Tilefinch's trust material is not copied. A network response must never be able to enable an unsigned channel or select an older release.

Until the port and its tests are complete, users must install game releases manually. Do not advertise this reference snapshot as automatic updating.
