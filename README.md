# GTAVI-P2P-Coop

A **2 to 4 player Peer-to-Peer (UDP) Co-op mod** for **GTA VI Story Mode** on PC.

Built as a universal **ScriptHook VI (`.asi`) plugin** with no runtime or launcher lock-in—works with any GTA VI PC port, runtime, or emulator that loads ScriptHook VI plugins. Every player plays on their own PC with their own native camera, screen, and controls over LAN, virtual LAN (Tailscale / ZeroTier / Radmin VPN), or direct UDP port forwarding.

---

## Features

- **2–4 Player Peer-to-Peer Networking (UDP):** Host (`P1`) accepts up to 3 remote friends (`P2–P4`) with zero dedicated servers required.
- **Universal GTA VI Compatibility:** Drop-in `.asi` plugin (`story_probe.asi`) with automatic config resolution—no locked launcher, no hardcoded host binary checks, and no PE timestamp restrictions.
- **One-Click LAN Auto-Discovery:** Click **Scan for LAN Hosts** inside the in-game menu to find and join active sessions on your LAN or virtual LAN without editing config files.
- **Real-Time State Synchronization (30 Hz default, configurable 10–60 Hz):**
  - Smooth position, velocity, and heading interpolation/extrapolation (`PeerInterpolator`) with automatic teleport snapping.
  - On-foot locomotion (walk/run/sprint) and aiming animations.
  - Equipped weapon and gunshot synchronization.
  - Shared and matched vehicle riding (seating into synced seats + driver transform sync).
  - Health bars, overhead player tags, and death/revive synchronization.
  - **Host World Sync:** Synchronizes GTA VI time of day, weather, Friendly Fire, and Infinite Ammo rules across all players.
  - **Summon & Teleport:** Host can summon all peers to their position, and clients can teleport to the Host anytime.
  - **Live Session Roster:** Shows connected players and live ping (ms) directly in the in-game menu.

---

## Installation

### Option 1: Download Pre-Built Plugin (Recommended)
1. Go to the **[Actions](../../actions)** tab of this repository and open the latest green **Build 4PlayersCoop P2P Plugin** workflow run.
2. Download the **`4PlayersCoop-P2P-Plugin`** artifact ZIP.
3. Extract `story_probe.asi` and `coop.ini` into your GTA VI **ScriptHook VI `plugins`** folder (or extract the whole ZIP into your game/runtime root folder).
4. Launch GTA VI normally using your preferred port/launcher (or run `Play-Coop.cmd` / `Play-Coop-P2P.cmd`).

### Option 2: Build from Source
Requires Windows x64, Visual Studio 2022+ (MSVC), CMake 3.24+, and the ScriptHook VI SDK:

```powershell
cmake -S probe -B plugin -A x64 "-DSHVI_SOURCE_DIR=<path-to-scripthook-vi>"
cmake --build plugin --config Release --target story_probe coop_regression p2p_regression
ctest --test-dir plugin -C Release --output-on-failure
```

The compiled plugin is output to `plugin/Release/story_probe.asi`.

---

## How to Play (2–4 Players)

Open the in-game Co-op menu with **F8** (or **LB/L1 + D-pad Left** on controller), then select **Peer-to-Peer (P2P)**:

### Hosting (P1)
1. Open **F8 → Peer-to-Peer (P2P) → Host P2P Session**.
2. The host listens on UDP port `7777` by default.
3. Use **Summon all peers to me** (or **Reunite team**) to warp connected friends to your location.

### Joining (P2–P4)
- **Same Wi-Fi / LAN / Tailscale / ZeroTier / Radmin VPN (Easiest):**
  1. Open **F8 → Peer-to-Peer (P2P) → Scan for LAN Hosts**.
  2. Click your friend's session to join immediately.
- **Direct IP / Port Forwarding:**
  1. Host forwards **UDP port 7777** (and allows UDP `7777` in Windows Firewall).
  2. Run `Configure-P2P.ps1` (or edit `coop.ini`) to set `p2p_host` to the host's IP address.
  3. Open **F8 → Peer-to-Peer (P2P) → Join P2P Session**.

---

## Configuration (`coop.ini`)

The plugin automatically finds `coop.ini` beside `story_probe.asi`, in its parent directory, or in `shvi/coop.ini`.

| Setting | Default | Description |
| --- | --- | --- |
| `p2p_mode` | `off` | Auto-start on load: `off`, `host`, or `join` |
| `p2p_host` | `127.0.0.1` | Host IP address or hostname when joining |
| `p2p_port` | `7777` | UDP port used for hosting and joining |
| `p2p_name` | `Player` | Player name shown in the P2P roster (up to 23 ASCII chars) |
| `p2p_sync_world` | `on` | Sync GTA VI clock and weather from the host (`on` / `off`) |
| `p2p_tick_hz` | `30` | Network update rate in Hz (`10`–`60`) |
| `friendly_fire` | `off` | Allow damage between co-op players (`on` / `off`) |
| `infinite_ammo` | `off` | Unlimited ammo reserve (`on` / `off`) |
| `health_bars` | `both` | `off`, `hud`, `overhead`, or `both` |
| `ammo_display` | `on` | Show ammo count on the side HUD (`on` / `off`) |

---

## Controls

| Action | Keyboard / Mouse | Controller |
| --- | --- | --- |
| Open Co-op Menu | `F8` | `LB / L1 + D-pad Left` |
| Toggle Dynamic Camera (Local Mode) | `F6` / `Ctrl+6` | `LB / L1 + R3` |
| Menu Select / Back | `Enter` / `Backspace` | `A / B` or `Cross / Circle` |

---

## License

Licensed under [GPL-3.0-or-later](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party component notices.
