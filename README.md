# GTAVI-P2P-Coop

A **2 to 4 player Peer-to-Peer (UDP) Co-op mod** for **GTA VI Story Mode** on PC.

Works as a universal **ScriptHook VI (`.asi`) mod** with no runtime or launcher lock-in. Every player plays on their own PC with their own native camera, screen, and controls over LAN, virtual LAN (Tailscale / ZeroTier / Radmin VPN), or UDP port forwarding—no dedicated servers required.

---

## Easy Install

### Suspect Launcher (1-Step Drag & Drop)
1. Download **`GTAVI-P2P-Coop-Windows-x64.zip`** from the **[Releases](../../releases/latest)** page.
2. **Drag and drop the ZIP** (without extracting) onto the **Suspect Launcher** window (or click **Mods → Add mod…**).
3. Launch GTA VI and press **F8** in Story Mode!

### Any Other GTA VI Launcher / Port (One-Click Installer)
1. Download and extract **`GTAVI-P2P-Coop-Windows-x64.zip`** from **[Releases](../../releases/latest)**.
2. Double-click **`Install-GTAVI-P2P-Coop.cmd`** — it auto-detects `%LOCALAPPDATA%\Suspect\mods` or lets you pick any GTA VI runtime/game folder, installs `shvi_core.dll`, `plugins/story_probe.asi`, `natives/1794606036.json`, and `coop.ini`, and walks you through P2P setup.

---

## How to Play (2–4 Players)

Once in Story Mode, press **F8** (or **LB/L1 + D-pad Left** on controller) and open **Peer-to-Peer (P2P)**:

### Host (P1)
- Select **Host P2P Session** — this automatically **starts a dedicated background UDP server (`p2p_server.exe`)** on port `7777` (stays responsive even during loading screens/cutscenes/low FPS) and copies your **Host Invite** (`GTAVI-P2P://<ip>:<port>/<room>`) to your clipboard!
- Paste (**Ctrl+V**) the invite to your friends in Discord/chat. You can click **Copy Host Invite** again anytime (or **Switch Invite Network IP** if you use Radmin VPN / Tailscale / ZeroTier).
- Use **Summon all peers to me** (or **Reunite team**) to bring connected friends to your location.
- Server logs are written to `shvi\p2p_server.log` for easy troubleshooting.

### Friends (P2–P4)
- **Join via Host Invite (Easiest):**
  1. Copy the Host's `GTAVI-P2P://...` invite from Discord/chat (**Ctrl+C**).
  2. In-game, open **F8 → Peer-to-Peer (P2P) → Join from Clipboard Invite**.
- **Same Wi-Fi / LAN Auto-Discovery:**
  - Open **F8 → Peer-to-Peer (P2P) → Scan for LAN Hosts** and click your friend's session to join.

---

## Features

- **2–4 Player UDP Peer-to-Peer:** Slot 0 = Host (`P1`), Slots 1–3 = Remote Peers (`P2–P4`).
- **Universal GTA VI Support:** Works with any GTA VI PC port/runtime that loads ScriptHook VI `.asi` plugins.
- **LAN Auto-Discovery:** One-click host scanning and joining inside the in-game menu.
- **30 Hz State Sync (configurable 10–60 Hz):**
  - Smooth position, velocity, and heading interpolation/extrapolation (`PeerInterpolator`) with teleport snapping.
  - On-foot locomotion (walk/run/sprint) and aiming animations.
  - Equipped weapon and gunshot synchronization.
  - Shared & matched vehicle riding with seat and driver transform sync.
  - Health bars, overhead player tags, and death/revive sync.
  - **Host World Sync:** Synchronizes GTA VI time of day, weather, Friendly Fire, and Infinite Ammo rules.
  - **Live Roster & Ping:** Displays all connected players and RTT ping (ms) in-game.

---

## Configuration (`coop.ini`)

The mod automatically locates `coop.ini` beside `story_probe.asi`, in its parent directory, or in `shvi/coop.ini`.

| Setting | Default | Description |
| --- | --- | --- |
| `p2p_mode` | `off` | Auto-start on load: `off`, `host`, or `join` |
| `p2p_host` | `127.0.0.1` | Host IP address or hostname when joining |
| `p2p_port` | `7777` | UDP port for hosting and joining |
| `p2p_name` | `Player` | Display name in the P2P roster (up to 23 ASCII chars) |
| `p2p_sync_world` | `on` | Sync GTA VI clock and weather from Host (`on` / `off`) |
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

## Building from Source

Requires Windows x64, Visual Studio 2022+ (MSVC), CMake 3.24+, and the ScriptHook VI SDK:

```powershell
cmake -S probe -B plugin -A x64 "-DSHVI_SOURCE_DIR=<path-to-scripthook-vi>"
cmake --build plugin --config Release --target story_probe coop_regression p2p_regression
ctest --test-dir plugin -C Release --output-on-failure
```

---

## License

Licensed under [GPL-3.0-or-later](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party notices.
