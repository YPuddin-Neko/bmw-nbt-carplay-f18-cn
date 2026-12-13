# BMW NBT Head Unit Safety & Handoff

## Hard Safety Rules

- **NEVER run `/sbin/shutdown` on the BMW NBT head unit** (whether over SSH, serial console, scripts, or automation). It causes a boot lock that can only be cleared by disconnecting the vehicle 12V battery.
- To reboot the NBT head unit, **always use the vehicle ZGW (central gateway) diagnostic reset (`UDS 11 01`)** via `python3 scripts/nbt_reset.py` or `nbt_reset` on the unit (see [src/idrive/reboot/README.md](src/idrive/reboot/README.md)), or hold the iDrive volume/power knob for ~30 seconds for an ordinary hang.
- **Never stop or restart stock NBT system processes** (such as `io-nme`, `HmiMain3D`, `WalServer`, `DisplayManager`). Only stop processes owned by this project using `SIGTERM`.
- Write target files as `.tmp`, verify contents, then atomically rename. Test experimental binaries in `/fs/ram3/` first so a reboot restores a clean state.

## Project Handoff Entry Points

- **SSH Unlock Guide (Chinese)**: [docs/CN-SSH-UNLOCK.md](docs/CN-SSH-UNLOCK.md)
- **Localization, Cluster Nav & GPS/Wheel-Speed Handoff**: [docs/CN-IMPLEMENTATION-HANDOFF.md](docs/CN-IMPLEMENTATION-HANDOFF.md)
- **Preflight / Telemetry Scripts**:
  - `python3 scripts/check_nbt_ssh.py` — checks ENET `169.254.x.x` route, ZGW gateway + VIN, TCP ports `22` / `31`, and SSH banner (read-only).
  - `python3 scripts/probe_car_telemetry.py --fetch-hmi-libs` — collects read-only head unit telemetry and pulls `libAppFramework.A.so` / `libCoreFramework.A.so`.
