# Hotkeys, Settings & Performance Tuning Guide

**English** | [简体中文](../zh/08-settings-and-hotkeys.md) | [Back to Docs Index](../README.md)

ChiyanMap is engineered for deep customization. From hotkeys and visuals to low-level SQLite disk I/O throughput and render framerates, every parameter can be tuned to suit your preferences and hardware setup.

---

## 1. Hotkey Rebinding System

Click the gear icon on the World Map and switch to the **Hotkeys** tab:

### 1.1 Key Listening Workflow
- Click any action's keybind button. The button will highlight in a listening state (`[Press any key...]`);
- Press any physical key on your keyboard to instantly bind it. The new configuration saves immediately.
- Press **`Esc`** at any time to cancel rebinding.
- Click the reset/disable icon next to a keybind to clear it.

### 1.2 Modifier Key Combinations
The system supports single keys (e.g., `M`, `U`, `N`) as well as multi-key modifier combinations:
- Examples: `Ctrl + M`, `Shift + Alt + W`, `Ctrl + Shift + F`.
- Uses conflict-free low-level physical key scanning (`ReadPhysicalKeyState`). It intelligently yields during text entry while delivering instant response during gameplay.

### 1.3 Rebind Undo (Ctrl+Z)
If you make a mistake while rebinding hotkeys, press **`Ctrl + Z`** inside the Hotkeys tab to revert to your previous configuration.

### 1.4 Vanilla Key Bindings (Recommended)
ChiyanMap registers every hotkey with LeviLamina's `ll::input::KeyRegistry`, which means:

- Open the game's **Settings > Controls / Keyboard & Mouse** to rebind ChiyanMap keys in the same list as other mods, and to see and resolve key conflicts. Editing `config.json` is no longer necessary.
- The single-key bindings in `config.json` become the **default keys** for these entries on first launch; later changes are stored by the game itself in its own options.
- `Ctrl / Shift / Alt` chords cannot be expressed by the vanilla controls screen, so they keep using ChiyanMap's own hotkey system. Actions sharing the same configured key are also kept on the built-in system to avoid misdispatch.
- Actions that were unbound appear with a placeholder key that no physical key can trigger; simply rebind it in the vanilla controls screen.
- Editing a row in ChiyanMap's Hotkeys tab switches that action back to the built-in hotkey system to avoid double triggering. Use **"Use vanilla bindings for all"** in the panel to hand every action back to the game.
- To fully revert to the legacy behaviour, set `"useNativeKeyRegistry": false` in `config.json` and restart the game.

> Entries in the vanilla controls screen are named `key.ChiyanMap.openBigMap` etc., matching the keys under `hotkeys` in `config.json`. All **31 actions** and their default bindings are listed below:
>
> | Key (`hotkeys.*`) | Default | Action |
> | :--- | :--- | :--- |
> | `openBigMap` | `M` | Toggle Fullscreen World Map (cannot be cleared) |
> | `openWaypointMgr` | `U` | Toggle Waypoint Manager |
> | `openDeathPointMgr` | `I` | Toggle Death Point Manager |
> | `toggleMinimap` | `N` | Toggle MiniMap Visibility |
> | `toggleMinimapShape` | `Y` | Toggle MiniMap Shape (Circle / Square) |
> | `toggleMinimapRot` | `J` | Toggle MiniMap Rotation (Player / North) |
> | `holdEntities` | `Tab` | Hold to Temporarily Show/Hide Entity Heads |
> | `toggleSeedMap` | `K` | Toggle Seed Map |
> | `enlargeMinimap` | `X` | Enlarge MiniMap (Hold / Toggle) |
> | `centerCamera` | `Space` | Center World Map on Player |
> | `selectExportArea` | `Shift` | Box-Select Area to Export PNG |
> | `toggleDrawingMode` | `P` | Toggle Drawing Mode on World Map |
> | `toggleBigMapUI` | `F1` | Toggle World Map UI Visibility |
> | `toggleSlimeChunks` | Unbound | Toggle Slime Chunks Overlay |
> | `switchWaypointSet` | Unbound | Switch Waypoint Set |
> | `toggleHighways` | Unbound | Toggle Highways Overlay |
> | `toggleAnarchySettings` | Unbound | Toggle Anarchy Settings Panel |
> | `toggleDoubleMinZoom` | Unbound | Toggle Double Minimum MiniMap Zoom |
> | `toggleTransBg` | Unbound | Toggle Transparent Unloaded Background |
> | `minimapZoomIn` / `minimapZoomOut` | Unbound | MiniMap Zoom In / Out |
> | `togglePreferOwWaypoints` | Unbound | Toggle Prefer Overworld Waypoints |
> | `quickCreateWaypoint` | Unbound | Quick Create Waypoint |
> | `toggleViewDistance` / `toggleSimulationDistance` | Unbound | Toggle View / Simulation Distance Overlay |
> | `toggleFollowPlayer` | Unbound | Toggle Follow Player on World Map |
> | `toggle3DWaypoints` | Unbound | Toggle In-Game 3D Waypoints |
> | `toggleLightOverlay` | Unbound | Toggle Light Level Overlay |
> | `bigMapZoomIn` / `bigMapZoomOut` | Unbound | World Map Zoom In / Out (hold `Ctrl` for larger step) |
> | `toggleBigMapDimension` | Unbound | Cycle Map Dimension (hold `Shift` to reverse) |

### 1.5 UI Fonts & Feedback
- **Embedded Pixel Font & Force Unicode (`uiFontMode` / `forceUnicodeFont`)**: Switch between the built-in Minecraft-style pixel font and fallback rendering, or force Unicode glyphs.
- **UI Click Sound (`uiClickSound`)**: Toggle button and switch click audio feedback inside mod panels.
- **Decoupled UI Scaling (`globalUIScale`)**: Global interface scaling adapts to screen resolution automatically and can be fine-tuned between `0.5` and `2.5`.

---

## 2. Search Filter & Factory Reset

### 2.1 Live Fuzzy Search
The settings panel contains dozens of granular settings. To locate options quickly, use the **Live Search Bar** at the top:
- **Multilingual Search**: Type English keywords (e.g., `scale`, `radar`, `opacity`) or localized terms to filter options instantly.
- **Sub-Option Search**: Search matches every collapsible sub-option's localized label and keywords, automatically expanding its parent group when matched.
- The indicator displays total matches (e.g., `Matched 4 settings`), with a one-click button to clear the query.

### 2.2 Dual-Granularity Factory Reset
- **Per-Setting Reset**: Every slider and toggle features a small reset arrow (`↺`) to restore that individual setting to its official default.
- **Global Reset**: Click "Restore Defaults" at the bottom of the panel to bring up a confirmation dialog. Confirming resets the page and refreshes GPU textures immediately.

---

## 3. Native Independent IME Support (Native IME)

In standard Bedrock ImGui overlays, Chinese/multilingual Input Method Editors (IME) often fail to trigger, or typing forces the game into a background pause state.

ChiyanMap solves this with a **Floating Host Native IME Bridge**:
- Full compatibility with Microsoft Pinyin, Sogou, WeChat Keyboard, and standard Windows IME engines.
- In waypoint naming, search filters, coordinate inputs, and drawing text boxes, the IME candidate box floats naturally alongside the cursor.
- **Anti-Pause Interception**: The system tricks the game window into maintaining active status during text entry, ensuring the game never pauses or drops frames while typing.

---

## 4. Storage Architecture & Performance Tuning

For long-term multiplayer worlds or massive maps with hundreds of thousands of explored blocks, the mod offers deep storage options:

### 4.1 SQLite WAL High-Speed Database vs. JSON Mode
- **`useSqliteDatabase` Toggle**:
  - *Enabled (Recommended)*: Activates the embedded SQLite3 engine with `WAL (Write-Ahead Logging)`, `NORMAL` synchronous mode, and `MEMORY` temporary caching.
  - Delivers extraordinary disk write throughput, ensuring **zero frame drops or stuttering** even during high-speed elytra flight or Nether ice highway travel.
  - *Disabled*: Data is saved as standard `.json` files, suitable for players who prefer manually inspecting or editing files with a text editor.

### 4.2 Fast Writes & Batch Interval
- **Fast Writes (`fastWritesEnabled`)**: Groups scattered chunk updates into an in-memory queue.
- **Batch Interval (`writeBatchIntervalMs`)**: Configurable between `100ms` and `2000ms`. Increasing the interval on lower-end systems reduces solid-state drive (SSD) write amplification and saves CPU cycles.

### 4.3 MiniMap FPS Limit
- The MiniMap updates at your monitor's full refresh rate (e.g., 144Hz / 240Hz) by default.
- When playing on laptops or integrated graphics, you can cap the MiniMap to `30 FPS` or `60 FPS` in settings to conserve battery life and reduce thermal load.

### 4.4 Runtime Directory Structure Reference
For backups, migrations, or modpack creation, the runtime data layout in `mods/ChiyanMap/` is structured as follows:

```text
mods/ChiyanMap/
├── ChiyanMap.dll                  # Core compiled mod dynamic link library
├── manifest.json / tooth.json     # LeviLamina dependencies and version metadata
├── config.json                    # User graphics, radar rules, and hotkey bindings
├── lang/*.json                    # 16 localization language dictionaries
├── heads/*.png                    # 80+ mob radar pixel head textures
├── data/
│   ├── <World_ID>_database.db     # SQLite WAL database file
│   ├── cache/<World_ID>/          # 512x512 region binary terrain chunks
│   │   ├── dim_0/                 # Overworld chunks (includes cave/ data)
│   │   ├── dim_1/ & dim_2/        # Nether and The End chunks
│   │   └── maps/<Map_ID>/         # Custom multiworld instance chunks
│   └── export/*.png               # High-resolution PNG map exports
├── waypoints/<World_ID>_*.json    # Waypoints, sets, and category folders
├── deaths/<World_ID>.json         # Death records linked to waypoints
├── drawings/<World_ID>_*.json     # Vector annotations and layer data
├── anarchy/<World_ID>_anarchy.json# Historical player modification hotspots
├── breadcrumbs/*.json             # Exploration movement trails
└── backups/*.json                 # Manual and automated snapshot archives
```

For detailed component descriptions, see the [Runtime Directory Structure Guide](../README.md#runtime-directory-structure--file-breakdown-modschiyanmap). For line-by-line annotations and parameter definitions for `config.json`, see the [Configuration File Reference Guide (09-config-json.md)](./09-config-json.md).

---

[← Previous Chapter: 07 - Seed Map & Structure Predictions](./07-seedmap.md) | [Next Chapter: 09 - Configuration File Annotated Reference →](./09-config-json.md)
