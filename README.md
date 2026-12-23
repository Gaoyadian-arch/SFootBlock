# SFootRestrictor

An SKSE64 plugin for Skyrim Special Edition. During SexLab scenes, it detects female actors wearing foot-slot armor and clamps the feet's local pitch (Euler X) to a minimum derived from heel height; pitch above that minimum follows the animation, while toe bones keep the original full-rotation capture/restore behavior.

SFootRestrictor is an independent work inspired by the original **OFootBlock** concept by Shyuecc. It is not a migration or port of OFootBlock; it is a separate implementation for SexLab that shares only the basic idea. The plugin, ESP, Papyrus script, and DLL are all named `SFootRestrictor`.

Only the basic idea is shared with the OStim version; the implementation and technical design are different. SFootRestrictor does NOT freeze the foot bones; it only restricts their pitch and can dynamically adapt the limit to heel height. The toe bones are an exception: they keep the original full-rotation capture/restore behavior.

> 这是一个用于 Skyrim Special Edition 的 SKSE64 插件。在 SexLab 场景进行期间，它会检测脚部装备槽中穿着护甲的女性角色，并根据鞋跟高度为脚部骨骼的局部 pitch（欧拉 X 分量）设定下限；高于下限的 pitch 跟随动画，脚趾骨骼仍保持原来的完整旋转捕获/恢复逻辑。
>
> SFootRestrictor 是受 Shyuecc 原版 **OFootBlock** 启发而创作的独立作品，并非 OFootBlock 的迁移或移植；它是专为 SexLab 编写的独立实现，两者仅共享基本思路。插件名称、ESP、Papyrus 脚本和 DLL 均统一命名为 `SFootRestrictor`。
>
> 它与 OStim 版本仅共享基本思路，具体实现和技术设计并不相同。SFootRestrictor 不会冻结脚部骨骼，只限制其 pitch，并能根据鞋跟高度动态调整这一限制。脚趾骨骼是例外：仍保持原有的完整旋转捕获/恢复逻辑。

## Requirements

- Skyrim Special Edition **1.5.97** (the version used for development and testing). The DLL is built with CommonLibSSE-NG using the Address Library and no engine struct layouts, and the ESP only depends on `Skyrim.esm`, so other Skyrim SE/AE versions supported by the installed CommonLibSSE-NG build, Address Library, and SexLab may also work; other versions have not been tested.
- SKSE64.
- Address Library for SKSE Plugins.
- SexLab Framework / SexLab P+ (developed and tested with SexLab P+ V2.17.1 NG; relies on `SexLabUtil` and the `HookAnimationStart` / `HookAnimationEnd` events).
- ConsoleUtilSSE NG (the Papyrus script uses `ConsoleUtil.PrintMessage` for the initialization message).
- RaceMenu / SKEE and a heel-height provider such as Heels Fix (optional; supplies the `"NPC"`/`"internal"` height offset. Without them the height is treated as 0).

## Compatibility

The old `OFootBlock` (for OStim) and `SFootRestrictor` (for SexLab) can coexist. They use different ESP, script, and DLL names, keep independent scene state, and an actor cannot be in an OStim and a SexLab scene at the same time, so each plugin only affects actors from its own framework's scenes. Both install their hooks on the same three vtable slots through the normal `write_vfunc` chain. Since both use the default Left Shift + F6 chord, pressing it toggles both plugins together, which is expected.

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

- Foot correction is enabled by default. Press **Left Shift + F6** together (hold one key, then press the other; either order works) to toggle the global switch. The current key codes are `42` (Left Shift) and `64` (F6) in `input.SetToggleKeys(42, 64)` in `src/Main.cpp` (Skyrim input event IDs / DIK scan codes; rebuild after changing them).
- When a scene starts, the Papyrus script sends the `sfr_scene_start` ModEvent to C++ with this payload:

  ```text
  Thread=<threadID>|Count=<n>|Actors=P:<playerFormID>,N:<npcFormID>,...
  ```

- When a scene ends, it sends the `sfr_scene_end` ModEvent with this payload:

  ```text
  Thread=<threadID>
  ```

- Only registered scene actors wearing foot-slot armor have their foot pitch clamped to a height-derived minimum (toe bones keep full-rotation freezing); pitch above the minimum follows the animation. The minimum is `asin(heelHeight / 20.0) + 10°` (foot length is fixed at `20.0`). Foot correction is released when the last associated thread ends.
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
Hook: clamp foot-bone local pitch to a height-derived minimum (toe rotations restored in full)
```

The plugin installs its vtable hooks and registers the scene event, equipment event, input event, and cell/menu listeners when `kDataLoaded` is received. Captured foot-bone transforms are stored per actor FormID; the corresponding data is removed when a scene ends or the cache is cleared.

## Known Limitations

- Only female actors are handled (`ActorCheckUtils::RegisterSceneActor` filters out non-female actors).
- "High heels" is detected by checking for armor in the Feet biped slot. The heel height is read from RaceMenu/SKEE's `NiTransform` override (`"NPC"` / `"internal"`); without RaceMenu/SKEE or height data, the height is treated as 0.
- The global toggle is not an MCM setting, and the default key chord is hardcoded in `src/Main.cpp`.
- The vtable offsets (`0x7D`, `0xAD`, `0x2C`) depend on the current CommonLibSSE-NG and runtime definitions; re-check them before upgrading CommonLib or changing the game runtime.

## License and Credits

- Original **OFootBlock** author: Shyuecc.
- SexLab Framework / SexLab P+ and its script API.
- CommonLibSSE-NG (`extern/CommonLibVR`).
- ConsoleUtilSSE NG.
- SFootRestrictor's own code is licensed under the PolyForm Noncommercial License 1.0.0 (see `LICENSE`). Third-party components, including CommonLibSSE-NG under `extern/CommonLibVR`, remain under their own licenses.
