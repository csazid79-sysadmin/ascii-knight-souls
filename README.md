# ASHEN ASCII — Fake-Isometric Souls-Like with Steam P2P Lobbies

A C++17 / Raylib ASCII-art action RPG rendered in **fake isometric perspective without a depth buffer** (back-to-front Painter's Algorithm sorting), featuring Dark Souls-inspired combat and **Steamworks public lobbies joinable by 6-character room codes**.

## Features

- **Fake Isometric ASCII Renderer (No Depth Buffer)**:
  - Pure 2D `DrawTextEx` projection (`src/iso_math.hpp`) with `(wx + wy)` Painter's Algorithm sorting (`src/world.cpp`) so pillars, bonfires, enemies, and knights naturally occlude one another.
- **Dark Souls Combat (`src/combat.cpp`)**:
  - **Stamina management** with regen delay and exhaustion penalty.
  - **Dodge Roll (`SPACE`)** with timed **i-frames** (cyan tint + `DODGE` popup).
  - **3-hit Light Attack (`LMB`)** with input buffering and **Heavy Attack (`Shift+LMB` or `R`)** with high poise damage.
  - **Shield Block (`RMB`)** with stamina drain + Guard Break, and **Parry (`F`)** opening enemies to a **2.5x Riposte** critical.
  - **Estus Flask (`Q`)** & **Bonfire Rest (`E`)** to restore flasks and respawn enemies.
- **Steamworks Networking (`src/steam_net.cpp`)**:
  - Uses `ISteamMatchmaking` for **public lobbies** tagged with `"room_code"` metadata so players can host and share a 6-character code (or browse public lobbies).
  - Uses `ISteamNetworkingSockets` (`CreateListenSocketP2P` / `ConnectP2P`) over Steam Datagram Relay for P2P co-op sync.
  - Gracefully falls back to **Offline Solo Mode** if the Steam client isn't running.

## Building on Windows

1. Ensure **CMake** (3.16+) and a C++17 compiler (Visual Studio / MSVC or MinGW-w64) are installed.
2. Make sure **Steam** is running in the background (uses `steam_appid.txt` = `480` for development; replace with your own AppID for release).
3. Run:
   ```bat
   build_windows.bat
   ```
   CMake will automatically find Raylib (or fetch Raylib 5.5 via `FetchContent`), link `third_party/steamworks/lib/steam_api64.lib`, and copy `steam_api64.dll` and `steam_appid.txt` next to the executable.

## Controls

| Action | Key / Mouse |
| :--- | :--- |
| Move / Sprint | `WASD` / Hold `Shift` |
| Aim | Mouse Cursor |
| Dodge Roll (i-frames) | `SPACE` |
| Light Attack (3-hit combo) | `Left Click` |
| Heavy Attack | `Shift + Left Click` or `R` |
| Shield Block |Hold `Right Click` |
| Parry | `F` |
| Estus Flask | `Q` |
| Rest at Bonfire | `E` (near bonfire) |
| Steam Public Lobbies & Room Code Menu | `TAB` |
