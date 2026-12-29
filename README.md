# GTAVI-P2P-Coop

2 to 4 player **Peer-to-Peer (UDP)** cooperative gameplay mod for **GTA VI Story Mode** on PC (built for **Vodka-Continued 1.1.3** and **ScriptHook VI**).

Each player runs the game on their own PC with their own native camera, screen, and controls, connecting directly over LAN, VPN (Tailscale / ZeroTier / Radmin VPN), or UDP port forwarding without dedicated multiplayer servers. Local shared-screen co-op remains available as well.

## Features

- **2–4 Player UDP Peer-to-Peer:** Slot 0 is the Host (`P1`) and up to 3 friends join as `P2–P4`.
- **LAN Auto-Discovery:** Click **Scan for LAN Hosts** inside **F8 → Peer-to-Peer (P2P)** to discover and join hosts on your local network or virtual LAN with one click.
- **Smooth State Synchronization (30 Hz default):**
  - Position, velocity, heading, and smooth interpolation/extrapolation (`PeerInterpolator`) with teleport snapping.
  - On-foot locomotion (walk/run/sprint) and aiming poses.
  - Equipped weapon and gunshot synchronization.
  - Health bars, death/revive sync, and overhead player tags.
  - Shared and matched vehicle riding (seating into synced seats and driver transform sync).
  - Host → Peer **World Sync** (GTA VI time of day, weather, Friendly Fire, and Infinite Ammo rules).
  - **Summon / Teleport:** Host can summon all peers (`Summon all peers to me` / `Reunite team`), and clients can warp to the Host (`Teleport to Host`).
  - Live RTT ping (ms) and 4-player session roster in the in-game menu.

## Quick Setup (Pre-built Plugin from GitHub Actions)

1. Open the **Actions** tab of this repository, open the latest successful **Build 4PlayersCoop P2P Plugin** run, and download **`4PlayersCoop-P2P-Plugin.zip`**.
2. Extract the ZIP into your **4PlayersCoop v2.2.0** (Vodka-Continued 1.1.3) folder on each PC, replacing `runtime/shvi/plugins/story_probe.asi` and `runtime/shvi/coop.ini`.
3. Update the `story_probe.asi` hash in `SHA256SUMS.txt` so `Play-Coop.cmd` passes its integrity check:
   ```powershell
   (Get-FileHash .\runtime\shvi\plugins\story_probe.asi -Algorithm SHA256).Hash.ToLower()
   ```
4. Launch the game via `Play-Coop.cmd` or run **`Play-Coop-P2P.cmd`** (which opens `Configure-P2P.ps1` to set mode, name, IP, and port).

## Hosting & Joining In-Game

Press **F8** (or **LB/L1 + D-pad Left**) to open the Co-op menu, then open **Peer-to-Peer (P2P)**:

- **Host (P1):** Select **Host P2P Session** (listens on UDP port `7777` by default).
- **Clients (P2–P4):**
  - **Same LAN / Tailscale / ZeroTier:** Select **Scan for LAN Hosts**, then click the discovered host to join.
  - **Direct IP:** Set `p2p_host` and `p2p_port` in `runtime/shvi/coop.ini` (or via `Configure-P2P.ps1`), then select **Join P2P Session**.

See [docs/P2P-COOP.md](docs/P2P-COOP.md) for full networking details and [CONTROLS.md](CONTROLS.md) for controls.

## Configuration (`runtime/shvi/coop.ini`)

| Key | Default | Description |
| --- | --- | --- |
| `p2p_mode` | `off` | Auto-start mode on load: `off`, `host`, or `join` |
| `p2p_host` | `127.0.0.1` | Host IP/hostname when joining |
| `p2p_port` | `7777` | UDP port for hosting/joining |
| `p2p_name` | `Player` | Display name in the P2P roster (max 23 ASCII chars) |
| `p2p_sync_world` | `on` | Sync GTA VI clock and weather from Host (`on`/`off`) |
| `p2p_tick_hz` | `30` | Network update rate in Hz (`10`–`60`) |
| `friendly_fire` | `off` | Allow damage between co-op players (`on`/`off`) |
| `infinite_ammo` | `off` | Unlimited ammo reserve (`on`/`off`) |
| `health_bars` | `both` | `off`, `hud`, `overhead`, or `both` |

## Building from Source

See [BUILD.md](BUILD.md) for full toolchain prerequisites (Windows x64, Visual Studio 2022+, CMake 3.24+, ScriptHook VI SDK). To build the plugin and run all regression tests:

```powershell
cmake --build plugin --config Release --target story_probe coop_regression p2p_regression
ctest --test-dir plugin -C Release --output-on-failure
```

## License & Credits

Based on **4PlayersCoop** by `@vyksav`, VODKA / Vodka-Continued, and ScriptHook VI. Licensed under [GPL-3.0-or-later](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party notices.

This independent project contains no proprietary game files and is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
