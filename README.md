# MangoHud-win

A lightweight, native Windows gaming overlay showing FPS, frame time, CPU, RAM and GPU
utilization. This repository contains a new self-contained C++20 implementation in
`src/win/next/`; the original MangoHud source tree is preserved unchanged for reference
and legacy builds.

**Current release:** `0.1.2` — [download the latest release](https://github.com/SMHO179/MangoHud-win/releases/latest)
([pre-release v0.1.2](https://github.com/SMHO179/MangoHud-win/releases/tag/v0.1.2)).

## Features

- FPS and frametime graph data with average and p95 frame time.
- CPU usage, RAM usage and vendor-neutral GPU utilization.
- Optional frame-time logging and coarse FPS limiting.
- Per-user installer, portable ZIP and clean uninstall.
- Hooks for D3D11, D3D12, OpenGL 3.3+ and Vulkan.
- No separate runtime packages required on supported Windows versions.

## Screenshots

Screenshots are not committed yet. When available, place them under `assets/` and embed them
here. No screenshot is implied by this repository.

## Installation

1. Download `mangohud-setup-v0.1.2.exe` from the [latest release](https://github.com/SMHO179/MangoHud-win/releases/latest).
2. Run it. It installs per user under `%LOCALAPPDATA%\MangoHud-win` and does not require
   administrator rights.
3. Optional: copy `mangohud.conf.example` to `mangohud.conf` and edit it. An existing
   `mangohud.conf` is never overwritten by install or upgrade.

Alternatively extract `mangohud-portable-v0.1.2.zip` and inject `mangohud.dll` into the
game with any standard DLL injector.

### Uninstall

Use **Apps & features → MangoHud-win → Uninstall**, or run:

```bat
"%LOCALAPPDATA%\MangoHud-win\mangohud-installer.exe" /uninstall
```

The uninstall removes the DLL, examples and documentation but deliberately keeps
`mangohud.conf` so user settings survive a reinstall.

## Configuration

Set environment variables before launching the game:

```bat
set MANGOHUD=1
set MANGOHUD_CONFIG=fps=1,frametime=1,cpu=1,ram=1,gpu=1,fps_limit=0,log_path=
```

Or point to a config file:

```bat
set MANGOHUD_CONFIGFILE=%LOCALAPPDATA%\MangoHud-win\mangohud.conf
```

Available keys: `enabled`, `fps`, `frametime`, `cpu`/`cpu_stats`, `ram`/`mem`,
`gpu`/`gpu_stats`, `fps_limit`, `log_path`. Tokens may be separated by commas or newlines.

## Graphics API status

| API | Hook | Overlay | Verification |
| --- | --- | --- | --- |
| D3D11 | `D3D11CreateDeviceAndSwapChain` IAT + `Present` vtable | Native single-draw | Runtime-verified |
| OpenGL 3.3+ | `gdi32!SwapBuffers` IAT | Native single-draw | Runtime-verified |
| D3D12 | DXGI factory vtable → `Present` | Layered window fallback | Tested, no device available here |
| Vulkan | `GetProcAddress` → `vkQueuePresentKHR` | Layered window fallback | Dispatch tested with stub DLL; no device validation |

Frame metrics, CPU/RAM/GPU metrics, config, logging and FPS limiting are shared by all backends.

## Build for contributors

Windows with CMake 3.20+, Ninja and a C++20 compiler:

```bat
cmake -S src/win/next -B build-next -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release
cmake --build build-next
ctest --test-dir build-next --output-on-failure
cmake --install build-next --prefix C:\path\to\install
```

MSVC is supported through the Visual Studio generator. A tag push matching `v*` runs the
GitHub Actions workflow that builds with MSVC x64, runs all tests, creates the installer and
portable ZIP, generates checksums, and publishes a pre-release.

## Known limitations

- D3D12 and Vulkan overlays use a layered GDI window instead of an in-framebuffer draw; no real
  D3D12 or Vulkan device was available for runtime validation here.
- GPU utilization depends on the PDH `GPU Engine` counter and shows `GPU N/A` when unavailable.
  No per-vendor GPU temperatures are reported.
- FPS limiting uses `Sleep` and is therefore coarse near the target refresh rate.
- No keybindings or on-screen profile controls yet.

## License and credits

This project is MIT licensed; see [LICENSE](LICENSE). It builds on the original
[MangoHud](https://github.com/flightlessmango/MangoHud) by flightlessmango and contributors.
The legacy tree and its attribution are preserved. The new Windows implementation lives in
`src/win/next/`.
