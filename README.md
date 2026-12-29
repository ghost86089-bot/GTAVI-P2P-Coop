# 4PlayersCoop for GTA VI

Experience GTA VI Story Mode with up to three friends through shared-screen cooperative gameplay. Play locally on the same PC or remotely using input-streaming tools, without dedicated multiplayer servers.

**[Download v2.2.0 for Windows x64](https://github.com/vyksav/4PlayersCoop/releases/tag/v2.2.0)** · Stable release for **Vodka-Continued 1.1.3**

> **Using an older host or legacy GPU?** `v2.2.0` targets **Vodka-Continued 1.1.3** (the active continuation of VODKA). For **VODKA v0.7.3** use [v2.1.0](https://github.com/vyksav/4PlayersCoop/releases/tag/v2.1.0); for **LarpCity 1.2.4** use [v1.1.0](https://github.com/vyksav/4PlayersCoop/releases/tag/v1.1.0); for **GTX 10-series / Pascal / RDNA 1** GPUs without native Mesh Shaders, see [v2.1.0-legacy-test.1](https://github.com/vyksav/4PlayersCoop/releases/tag/v2.1.0-legacy-test.1).

[Screenshots & video](#screenshots--gameplay-video) · [Installation](#clean-installation) · [Upgrade from v2.1.0](#upgrading-from-v210-vodka-v073) · [Upgrading from v1.1.0](#upgrading-from-v110-larpcity-124) · [Full controls](CONTROLS.md) · [Changelog](CHANGELOG.md) · [Support](#support-and-bug-reports)

![Shared-screen co-op in GTA VI Story Mode](docs/GTAVI-Coop-Image1.jpg)

## Official Trailer

https://github.com/user-attachments/assets/333f7ef8-4972-44cc-89b5-253429a5bd51

**v2.2.0** migrates 4PlayersCoop to **Vodka-Continued 1.1.3** while keeping all gameplay, driving, combat, and stability improvements introduced in **v2.1.0**.

## What's new in v2.2.0

- **Vodka-Continued 1.1.3 host baseline:** ports all 4PlayersCoop host patches (ScriptHook VI hosted startup, independent multi-controller XInput + PlayStation HID routing, driver vehicle camera & rumble mirroring, pause isolation, passenger combat trigger gating, and scene camera reservation) onto [ClemEsBot1/vodka-continued](https://codefloe.com/ClemEsBot1/vodka-continued) (`vodka-continued-1.1.3` / `53ed9997`), compiled with `x86-64-v3`, fat LTO, and remapped paths.
- **Vodka-Continued launcher integration:** `Play-Coop.cmd` validates `D3D12\D3D12Core.dll` and the Vodka-Continued `shader-replace/` pack, resolves `bindings.ini` and optional `dlss`/`fsr`/`xess`/`streamline` folders beside the host or game `bin/`, and guards against launching while `vodka-continued` or `vodka-continued-launcher` is running.
- **2-door pickup boarding crash fix:** prevents P3/P4 from crashing when attempting to board invalid rear/bed seats on 2-door pickups (such as Jason's truck), cleanly capping 2-door cab vehicles to the front passenger seat (`seat = 0`) while keeping full 4-player boarding on 4-door and open vehicles.
- **ABI 1.8 co-op core & updated plugin:** ships the verified `v2.1.0` `shvi_core.dll` and the updated `story_probe.asi` with all v2.1.0 co-op features preserved.

## Highlights from v2.1.0

**Driving and camera**

- P2–P4 can get back behind the wheel when P1 stays in the passenger seat. Let go of the accelerator to coast straight, or brake to slow down before shifting into reverse.
- The driver keeps the camera while P1 uses assisted aim or carries a throwable. With P1's phone in **2D Overlay**, the driver can still orbit the car and look behind with R3.
- When P1 rides along, the driver now feels vehicle rumble on supported Xbox and PlayStation controllers.

**Combat and movement**

- P2–P4 can aim, shoot and cycle firearms while driving. With Infinite Ammo off, shots use ammunition and weapons need reloading.
- P1 gets assisted aim as a passenger while retaining the weapon wheel and native throwable controls. Auto-aim skips teammates in the same car and tracks crouching, prone and seated targets more accurately.
- P2–P4 turn more quickly when reversing direction on foot. Giving them another weapon or loadout keeps their previous weapons.

**Shortcuts and stability**

- Toggle Dynamic Camera with **LB/L1 + R3** on any controller. Open the menu with **LB/L1 + D-pad Left** by default, or choose one of six presets under **Menu shortcut**. **F8** still works.
- The mod sends fewer repeated aiming commands on foot and in vehicles. Changing seats also cancels pending cleanup for the old seat. Both changes reduce unnecessary work in busy fights and address a recurring crash risk.

## Screenshots & Gameplay Video

| Story Characters & NPC Skins (Beta) | In-Game Co-op Menu & Health/Ammo HUD |
| :---: | :---: |
| ![Four players with custom Story Character and NPC skins](docs/GTAVI-Coop-Image4.jpg) | ![4PlayersCoop menu with four active players and health/ammo HUD](docs/GTAVI-Coop-Image5.jpg) |

| Dynamic Camera & Co-op Auto-Aim | Beach Co-op & Classic Menu View |
| :---: | :---: |
| ![Dynamic camera with P2 auto-aim reticle and side HUD](docs/GTAVI-Coop-Image6.jpg) | ![Four players on the beach in co-op](docs/GTAVI-Coop-Image2.jpg) |

[Close-up of the main Co-op Menu](docs/GTAVI-Coop-Image3.jpg)

### Gameplay Demo Video (v1.0.0)

[![Watch 4PlayersCoop v1.0.0 gameplay demo on YouTube](https://img.youtube.com/vi/LuQS2LR_EJQ/maxresdefault.jpg)](https://www.youtube.com/watch?v=LuQS2LR_EJQ)

> This video shows the original v1.0.0 release. See the [controls guide](CONTROLS.md) for current shortcuts.

## Features

- Local co-op for 2, 3 or 4 players on **Vodka-Continued 1.1.3** (`x86-64-v3`, fat LTO).
- Automatic dynamic shared camera with live movement while the Co-op Menu is open.
- Simultaneous **XInput + native PlayStation HID** (DualShock 4 / DualSense) and keyboard/mouse input routing with individual slot assignments.
- Isolated pause control: only **P1** (on P1's assigned device) and **Keyboard** (`Esc` / `P`) can pause the game; P2–P4 controllers cannot accidentally trigger pause.
- Independent combat, target selection (`Q`/`E` or right-stick flick), individual loadouts, shared or individual pickups, customizable health bars, ammo display, optional infinite ammo, configurable Friendly Fire, and manual or automatic teammate revival.
- Cooperative driving:
  - Whoever drives the vehicle (P1–P4) moves the vehicle camera (`Right Stick` / `Mouse` + `Look Behind`); P1 can use assisted aim from a passenger seat without taking over the camera.
  - P2–P4 carjack NPC drivers out of occupied vehicles just like P1, while always boarding ally-driven vehicles as passengers.
  - Passengers stay seated when the driver exits and can move voluntarily to an empty driver seat by pressing accelerate (`W` or `RT`/`R2`).
- **Story Characters** skin selector (Jason, Lucia and story characters available at your story point) with accurate default protagonist labels.
- **Change appearance (NPC) [Beta]**: transforms a clone into a nearby or aimed NPC in-place at the clone's position (experimental).
- In-game co-op menu with keyboard and controller support.

## Requirements and compatibility

| Component | What you need |
| --- | --- |
| Platform | Windows 10/11 x64 on an **x86-64-v3 (AVX2)** CPU with a working **Vodka-Continued 1.1.3** installation (portable or installed) and its runtime prerequisites (D3D12 Agility SDK, SDL3, DLSS/FSR/XeSS as configured) |
| Game | Your own GTA VI Xbox Series build `1.0.2.1` with `game_scarlett_master.exe` (PE timestamp `1794606036`) |
| Host baseline | **Vodka-Continued 1.1.3** (`53ed9997`). Not compatible with VODKA v0.7.3 (use `v2.1.0`), LARP v1.2.4 (use `v1.1.0`), or unverified forks. |
| Input | One device per simultaneous player. Keyboard and mouse count as one device. Supports Xbox/XInput and native USB/Bluetooth PlayStation controllers simultaneously. See [controller mappings](CONTROLS.md). |

Co-op runs in offline Story Mode. Everyone shares one view. Remote desktop tools such as Parsec can stream the host's session and forward inputs. Assign each guest only their own device. The mod has no built-in network multiplayer or split-screen.

> **Why Play-Coop.cmd instead of VODKA's built-in Mods tab?** 4PlayersCoop requires host-level patches compiled into `vodka-coop.exe` (independent multi-controller sampling before merging, driver vehicle camera routing, pause isolation, ScriptHook VI hosted startup, and reserving the scene camera publication for the shared co-op camera). Always launch co-op through **Play-Coop.cmd** with the standard VODKA launcher closed.

## Clean installation

1. Set up **Vodka-Continued 1.1.3** in its own folder. Open **Vodka-Continued Launcher** once, configure your game folder (`game_scarlett_master.exe`), install the recommended runtimes (`D3D12`, `SDL3`, `DLSS`/`FSR`, etc.), confirm that Story Mode starts, and then **close both the game and Vodka-Continued Launcher**.
2. Download `4PlayersCoop-v2.2.0-Windows-x64.zip` and the release's `SHA256SUMS.txt` from [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases). In PowerShell, run `Get-FileHash .\4PlayersCoop-v2.2.0-Windows-x64.zip -Algorithm SHA256` and compare the result with the ZIP's entry. Stop if they differ.
3. Extract the **entire Windows ZIP** directly into your **Vodka-Continued 1.1.3** folder (beside `vodka-continued.exe` and `vodka-continued-launcher.exe`). You should see `Play-Coop.cmd`, `vodka-coop.exe`, `PROVENANCE.json`, `SHA256SUMS.txt`, `scripts/`, and `runtime/` beside `vodka-continued.exe`. Keep the downloaded outer checksum file elsewhere and keep Vodka-Continued's `shader-replace/` folder intact.
4. Make sure `vodka-continued.exe` and `vodka-continued-launcher.exe` are closed, then run **Play-Coop.cmd**. Once you can move in Story Mode, press **F8** (or **LB/L1 + D-pad Left** by default) and select **P2 → Create P2**.

`Play-Coop.cmd` reads your `launcher-config.json` automatically (portable folder first, then `%APPDATA%\app.skuza.vodka\launcher-config.json`) so your game path, saves, shader cache, resolution, DLSS/FSR/XeSS/Streamline/MFG settings, and bindings carry over automatically. It also verifies `vodka-coop.exe`, `runtime/shvi/shvi_core.dll`, and `runtime/shvi/plugins/story_probe.asi` against both `SHA256SUMS.txt` and `PROVENANCE.json` on every launch.

To verify your paths and hashes without starting the game, run:

```powershell
.\Play-Coop.cmd -Check
```

## Upgrading from v2.1.0 (VODKA v0.7.3)

Close the game and any VODKA launcher. Back up your saves and `runtime/shvi/coop.ini`. Install **Vodka-Continued 1.1.3** in a fresh folder (do not extract Vodka-Continued over an old VODKA v0.7.3 folder), verify it launches once, close it, and then extract the complete [v2.2.0 Windows ZIP](https://github.com/vyksav/4PlayersCoop/releases/download/v2.2.0/4PlayersCoop-v2.2.0-Windows-x64.zip) into that Vodka-Continued folder. Copy your preferred settings into `runtime/shvi/coop.ini` and run `Play-Coop.cmd -Check` before playing.

## Upgrading from v1.1.0 (LarpCity 1.2.4)

1. Close LARP / VODKA completely and back up your old `profile/` folder (saves and `coop-input.cfg`) and `runtime/shvi/coop.ini` outside the destination.
2. Set up a fresh **Vodka-Continued 1.1.3** folder (never extract Vodka-Continued files on top of an old LarpCity folder or reuse old LARP shader caches).
3. Import your LarpCity saves into Vodka-Continued's `data/7952987A/saves/` folder, verify Story Mode loads cleanly, and close the launcher.
4. Extract `4PlayersCoop-v2.2.0-Windows-x64.zip` into the Vodka-Continued 1.1.3 folder and transfer your preferred settings into `runtime/shvi/coop.ini` (leaving new keys/defaults intact).
5. Launch via **Play-Coop.cmd**, reassign devices in **F8 → P1 / P2–P4 → Device** if needed (assignments save to `coop-input.cfg` inside the `data` directory), and confirm your save works.

## Mod Menu and configuration

P1 controls the protagonist. Each friend controls a separate character (a **clone**) in slots P2–P4. Use **Testing** to try multiple characters with one device.

Open **F8 → P1 → Device** to choose your input. Create each teammate from their own page, then choose **Device** there. If a device is reserved, change its current owner's assignment first. **Reunite team** brings teammates back to P1.

**Dynamic camera** starts with the first clone and restores the original view when the last one is removed. You can toggle it at any time in the menu or with **F6**, **Ctrl+6** or **LB/L1 + R3**. **Shift+F6** keeps VODKA's cursor lock shortcut. Under **Weapons & pickups**, choose individual or team pickups. Use a player's **Weapon** page for a specific loadout, **Story Characters** to swap between story models (Jason, Lucia, and unlocked story characters), or **Change appearance (NPC) [Beta]** to borrow a nearby or aimed NPC's appearance in-place.

The menu saves these preferences to `runtime/shvi/coop.ini`. Close the game before editing by hand.

| Menu option | Default | Effect |
| --- | --- | --- |
| Health Bars | `health_bars = both` | Choose `hud`, `overhead`, `both` or `off`. Tags remain when bars are off. |
| Ammo Display | `ammo_display = on` | Show total ammo and reload status independently of health bars. |
| Friendly Fire | `friendly_fire = off` | Enable teammate damage and co-op targeting with `on`. |
| Infinite Ammo | `infinite_ammo = off` | Give P2–P4 unlimited reserve with normal reloads using `on`. |
| P2-P4 Revive | `clone_revive = manual` | Choose **Revive** on the downed player's page or set `auto` for a five-second delay. |

## Controls at a glance

| Action | Keyboard and mouse | Xbox / PlayStation |
| --- | --- | --- |
| Toggle Co-op menu | F8 | LB / L1 + D-pad Left by default (configurable under **Menu shortcut**) |
| Toggle Dynamic camera | F6 or Ctrl+6 | LB / L1 + R3 |
| Toggle VODKA cursor lock / settings | Shift+F6 / F10 | — |
| Pause game | Esc or P (always allowed) | Start / Options (**P1 only**) |
| Select / back in menu | Enter / Backspace | A / B or Cross / Circle |
| Move | W A S D | Left stick |
| Aim / fire | Right / left mouse button | LT / RT or L2 / R2 |
| Cycle weapon on foot or as a passenger (P2–P4) | Tab | LB / L1 |
| Aim while driving (P2–P4) | Hold right mouse button | Hold LB / L1 |
| Fire while aiming as driver (P2–P4) | Left mouse button or G | RB or B / R1 or Circle |
| Cycle firearms while driving (P2–P4) | Tab | X / Square |
| Switch targets while aiming | Q / E | Flick right stick |
| Enter, carjack NPC, or exit vehicle | F | Y / Triangle |
| Move passenger to empty driver seat | W (from front passenger seat) | RT / R2 (from front passenger seat) |

See the **[full controls guide](CONTROLS.md)** for P1 camera modes, P2–P4 mappings, driver camera control, vehicle boarding, Testing and fallback shortcuts.

## Known Issues & Limitations

- When P1 rides with a teammate, the camera may zoom slightly at low speeds. P1 can fire with assisted aim even when the lean-out animation is missing.

- **Change appearance (NPC) is Beta**: borrowing an ambient NPC's appearance is more stable than in the LarpCity builds (no longer deadlocks on VODKA and transforms in-place), but NPC entities can still exhibit occasional animation, vehicle, or AI quirks. Keep the default protagonist or **Story Characters** models for the most predictable experience.
- **Story Characters** depends on your current story progress and some non-protagonist characters may show missing textures in early chapters.
- **First-person FOV override**: VODKA's custom first-person FOV hook is automatically disabled while 4PlayersCoop is loaded so ScriptHook VI can safely own the shared scene camera. Stock VODKA (`vodka.exe` / `vodka-launcher.exe`) retains it.
- **Native PlayStation controllers**: when using DualShock 4 or DualSense directly over USB/Bluetooth, avoid running third-party virtual Xbox remappers (such as DS4Windows exposing a duplicate XInput pad) at the same time, or one controller may appear twice. Adaptive trigger/haptic effects remain disabled in co-op for input stability.
- **P2–P4 scope**: clones implement a focused subset of native actions; police response and wanted levels have no dedicated shared co-op system.
- **Ammo Display** shows the total for the equipped ammo type rather than a magazine/reserve split and hides when the game cannot report it.
- **AMD / Intel GPUs**: follows VODKA v0.7.3's GPU support matrix (NVIDIA RTX tested; AMD Radeon RDNA 2+ experimental).

## Development Roadmap

| Feature | Status |
|---|---|
| Migration from LARP to VODKA | Done (v2.0.0) |
| AMD GPU Support | Experimental (via VODKA) |
| Expanded Character Customization | In Progress (Story Characters + NPC Beta) |
| Split-screen Support | Planned |
| Online Multiplayer | Planned |
| Co-op Police & Wanted System | Under Research |
| Performance & Stability Improvements | Ongoing |
| Dedicated Co-op Launcher | Under Consideration |

Plans depend on technical feasibility and community feedback. There are no promised dates.

## Support and bug reports

Use [GitHub Issues](https://github.com/vyksav/4PlayersCoop/issues) for technical support and bug reports. Include the mod version (`v2.1.0`), VODKA version (`v0.7.3`), game build, GPU and driver, player count, device assignments, steps to reproduce, expected and actual results, and how often it happens.

Attach relevant excerpts from `runtime/logs/play-coop-*.out.log`, `runtime/logs/play-coop-*.err.log`, and `runtime/logs/play-coop-*.shvi.log` (or `runtime/shvi/shvi.log`). Remove personal paths and identifiers first.

Follow [@vyksav on X](https://x.com/vyksav) for updates. Get compiled downloads and matching Corresponding Source from [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases).

## Credits and licenses

Created by [@vyksav](https://x.com/vyksav) with contributions from the community. Thanks to the VODKA (`skuza`), LarpCity / LARP, CNF LARP, VIctory and ScriptHook VI contributors.

Project code is licensed under [GPL-3.0-or-later](LICENSE). See [third-party notices and credits](THIRD_PARTY_NOTICES.md) for upstream licenses, including VODKA, libdeflate, Opus, Rust dependencies, and NativeDB attribution. See [BUILD.md](BUILD.md) for Corresponding Source and [CONTRIBUTING.md](CONTRIBUTING.md) to contribute.

This independent project contains no proprietary game files and is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
