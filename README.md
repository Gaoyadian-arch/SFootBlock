# SFootRestrictor

An SKSE64 plugin for Skyrim Special Edition. During SexLab scenes, it detects female actors wearing foot-slot armor, captures their foot-bone rotations, and keeps restoring those rotations while the scene is running.

The project was originally named **OFootBlock** and written for OStim. It has been migrated to SexLab; the plugin name, ESP, Papyrus script, and DLL are now consistently named `SFootRestrictor`.

> 这是一个用于 Skyrim Special Edition 的 SKSE64 插件。在 SexLab 场景进行期间，它会检测脚部装备槽中穿着护甲的女性角色，捕获她们的脚部骨骼旋转，并在场景运行期间持续恢复这些旋转。
>
> 本项目最初名为 **OFootBlock**，为 OStim 编写，现已迁移到 SexLab；插件名称、ESP、Papyrus 脚本和 DLL 现已统一命名为 `SFootRestrictor`。

## Requirements

- Skyrim Special Edition (developed and tested for SE; uses the Address Library and does not depend on engine struct layouts).
- SKSE64.
- Address Library for SKSE Plugins.
- SexLab Framework / SexLab P+ (developed and tested with SexLab P+ V2.17.1 NG; relies on `SexLabUtil` and the `HookAnimationStart` / `HookAnimationEnd` events).
- ConsoleUtilSSE NG (the Papyrus script uses `ConsoleUtil.PrintMessage` for the initialization message).
- Do not load the old `OFootBlock` alongside `SFootRestrictor`. They are separate plugins with different ESP/script names, but both patch the same engine vtable hooks and keep independent OStim/SexLab scene state; they are not designed to run together. Use only one version in `SKSE/Plugins` and in your mod list.

> SexLab is a hard requirement; the plugin does not fall back to a non-SexLab mode.

## Installation

1. Install with a mod manager such as Mod Organizer 2, or copy the contents of `data/` into the game's `Data` directory manually.
2. The mod layout inside the game's `Data` directory should be:

   ```text
   SFootRestrictor.esp
   Scripts/
     SFootRestrictorQuest.pex
   SKSE/
     Plugins/
       SFootRestrictor.dll
   ```

3. Enable `SFootRestrictor.esp` (ESL-flagged, masters only `Skyrim.esm`) and the required dependencies in your mod manager.

## Usage and Behavior

- Freezing is enabled by default. Press **Left Shift + F6** together (hold one key, then press the other; either order works) to toggle the global switch. The current key codes are `42` (Left Shift) and `64` (F6) in `input.SetToggleKeys(42, 64)` in `src/Main.cpp` (Skyrim input event IDs / DIK scan codes; rebuild after changing them).
- When a scene starts, the Papyrus script sends the `sfr_scene_start` ModEvent to C++ with this payload:

  ```text
  Thread=<threadID>|Count=<n>|Actors=P:<playerFormID>,N:<npcFormID>,...
  ```

- When a scene ends, it sends the `sfr_scene_end` ModEvent with this payload:

  ```text
  Thread=<threadID>
  ```

- Only registered scene actors wearing foot-slot armor have their foot bones frozen; freezing is released when the last associated thread ends.
- If an actor equips or unequips foot-slot gear during a scene, the `TESEquipEvent` listener updates its state.
- The toggle is a global runtime switch, not an MCM setting.

## Building from Source

### Prerequisites

- Windows x64
- Visual Studio 2022 with the "Desktop development with C++" workload
- CMake >= 3.21
- Git
- vcpkg with the `VCPKG_ROOT` environment variable set

### Getting the Source (with submodules)

`extern/CommonLibVR` is managed as a git submodule (CommonLibSSE-NG, `ng` branch). Clone recursively to fetch it:

```powershell
git clone --recurse-submodules https://github.com/Gaoyadian-arch/SFootBlock.git
cd SFootBlock

# If the repository was already cloned without submodules:
git submodule update --init --recursive
```

### Configure and Build (Release / MSVC)

```powershell
$env:VCPKG_ROOT = 'C:\vcpkg'  # replace with your vcpkg path
cmake --preset build-release-msvc
cmake --build --preset release-msvc
```

- The first configure installs the dependencies declared in `vcpkg.json` through vcpkg; it needs network access and may take several minutes.
- Build outputs go to `build/release-msvc/`; the post-build step copies the DLL and PDB to `data/SKSE/Plugins/`.
- If you change the Papyrus script, compile `data/Scripts/Source/SFootRestrictorQuest.psc` with the game's `PapyrusCompiler.exe`. The import paths must include `data/Scripts/Source` and the game's `Data/Scripts/Source` (including the SexLab script sources), using `Data/Scripts/Source/TESV_Papyrus_Flags.flg` as the flag file, and write the output to `data/Scripts/SFootRestrictorQuest.pex`. The compiler used in this environment does not support `-final`.
- `build/`, build logs, PDBs, and similar artifacts are ignored by `.gitignore`.

## Architecture and Event Flow

```text
SexLab HookAnimationStart / HookAnimationEnd
        |
        v
SFootRestrictorQuest.psc (Papyrus)
        |
        v  SKSE ModEvent: sfr_scene_start / sfr_scene_end
SceneEventListener (C++)
        |
        v
ActorCheckUtils + BoneTransformManager / BoneCache
        |
        v
Hook: restore / preserve foot-bone rotations
```

The plugin installs its vtable hooks and registers the scene event, equipment event, input event, and cell/menu listeners when `kDataLoaded` is received. Captured foot-bone transforms are stored per actor FormID; the corresponding data is removed when a scene ends or the cache is cleared.

## Known Limitations

- Only female actors are handled (`ActorCheckUtils::RegisterSceneActor` filters out non-female actors).
- "High heels" is currently detected by checking for armor in the Feet biped slot; actual heel height or offset data is not parsed.
- The global toggle is not an MCM setting, and the default key chord is hardcoded in `src/Main.cpp`.
- The vtable offsets (`0x7D`, `0xAD`, `0x2C`) depend on the current CommonLibSSE-NG and runtime definitions; re-check them before upgrading CommonLib or changing the game runtime.

## License and Credits

- Original **OFootBlock** author: Shyuecc.
- SexLab Framework / SexLab P+ and its script API.
- CommonLibSSE-NG (`extern/CommonLibVR`).
- ConsoleUtilSSE NG.
- The project metadata declares the license as GPL-3.0 (see `vcpkg.json` and `cmake/version.rc.in`).
