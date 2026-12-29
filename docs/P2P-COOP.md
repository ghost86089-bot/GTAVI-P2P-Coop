# Peer-to-Peer (P2P) 2–4 Player Co-op

This fork extends **4PlayersCoop** with a built-in **UDP Peer-to-Peer (P2P)** networking layer (`probe/coop_p2p.h`, `probe/coop_p2p.cpp`) so 2 to 4 players can play GTA VI Story Mode together on separate PCs—each with their own native camera, screen, and controls—without needing a dedicated server or Parsec stream.

## How it works

- **Host-Coordinated P2P (UDP, 2–4 players):** One player starts as **Host (P1)** on a UDP port (default `7777`). Up to 3 friends join as **P2–P4**.
- **Individual Screens & Cameras:** Each player controls their own native protagonist (`PLAYER_PED_ID()`) with their own camera. Dynamic shared-screen camera is automatically kept off during P2P sessions.
- **Automatic Remote Peer Clones:** Connected remote friends automatically spawn into local clone slots (`P2`–`P4`) using 4PlayersCoop's safe ped-owner spawn pipeline and despawn cleanly when they disconnect.
- **What is synchronized (30 Hz default):**
  - Position, velocity, heading, and smooth interpolation/extrapolation (`PeerInterpolator`) with teleport snapping.
  - On-foot locomotion (walk/run/sprint) and aiming poses (`TASK_GO_STRAIGHT_TO_COORD`, `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`).
  - Equipped weapon and gunshot events (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY`).
  - Health bars, death/revive sync, and overhead player tags.
  - Shared & matched vehicle riding (if a peer is in your vehicle or a matching nearby vehicle, their clone seats into their synced seat and smoothly syncs driver transforms).
  - **LAN Auto-Discovery:** Click **Scan for LAN Hosts** in **F8 → Peer-to-Peer (P2P)** to discover active P2P hosts on your LAN/VPN and join with one click.
  - Host → Peer **World Sync**: GTA VI clock (time of day), weather, Friendly Fire, and Infinite Ammo rules.
  - **Summon / Teleport:** Host can summon all peers (`Reunite team` / `Summon all peers to me`), and clients can warp to the Host (`Teleport to Host`).
  - Live RTT ping (ms) and 4-player roster in the in-game **F8 → Peer-to-Peer (P2P)** menu.

## Quick Setup

1. Run **`Configure-P2P.ps1`** (or double-click **`Play-Coop-P2P.cmd`**) to set:
   - **Mode:** `host`, `join`, or `off` (manual start from the in-game F8 menu)
   - **Player Name**
   - **UDP Port** (default `7777`)
   - **Host IP** (when joining)
2. **Networking options:**
   - **LAN:** Clients enter the Host's local IPv4 address (e.g. `192.168.1.50`).
   - **Over the Internet (Recommended — zero port forwarding):** Install **Tailscale**, **ZeroTier**, or **Radmin VPN** on all PCs and have clients enter the Host's virtual LAN IP.
   - **Direct Internet (Port Forwarding):** Forward **UDP port 7777** on the Host's router to the Host's PC and allow UDP `7777` in Windows Firewall.
3. In-game, open the Co-op menu (**F8** or **LB/L1 + D-pad Left**) → **Peer-to-Peer (P2P)** to Host, Join, Disconnect, Teleport to Host, or inspect connected peers and ping.

## Building & Testing

Follow [BUILD.md](../BUILD.md) using x64 Developer PowerShell for VS 2022 (`MSVC v143` + `CMake 3.24+`). `probe/CMakeLists.txt` automatically builds `coop_p2p.cpp`, links `ws2_32`, and registers the `p2p_regression` CTest suite:

```powershell
cmake --build plugin --config Release --target story_probe coop_regression p2p_regression
ctest --test-dir plugin -C Release --output-on-failure
```
