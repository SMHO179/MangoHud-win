# MangoHud-win — native rewrite

Self-contained C++20 overlay. The legacy tree is untouched; this directory
builds a separate `mangohud.dll`.

## Build for Windows

MinGW-w64 (tested with GCC 16 / Ninja):

```bat
cmake -S src/win/next -B build-next -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release
cmake --build build-next
ctest --test-dir build-next --output-on-failure
cmake --install build-next --prefix C:\path\to\install
```

MSVC works with a matching generator and `CMAKE_CXX_COMPILER=cl`. The only
runtime dependency is the system `d3dcompiler_47.dll`; the CRT is linked
statically with MinGW.

## Run / use

Inject `build-next\mangohud.dll` into the game with any standard DLL injector.
Configuration is read once at attach time:

```bat
set MANGOHUD=1
set MANGOHUD_CONFIG=fps=1,frametime=1,cpu=1,ram=1,gpu=1,fps_limit=0,log_path=
set MANGOHUD_CONFIGFILE=C:\path\to\mangohud.conf
```

`fps_limit=0` disables limiting. `log_path` writes one frame time in ms per
line. Config files accept the same `key=value` tokens, separated by commas or
newlines. A ready-to-copy `mangohud.conf.example` is installed next to the DLL.

## Status

Legend: **implemented** = code exists; **tested** = exercised by CTest;
**runtime-verified** = exercised against a real graphics device/context.

| Backend | Hook / overlay | Status |
| --- | --- | --- |
| D3D11 | `D3D11CreateDeviceAndSwapChain` IAT + `Present` vtable, native single-draw overlay | Implemented, tested, runtime-verified (421 presents, 211 draws) |
| OpenGL 3.3+ | `gdi32!SwapBuffers` IAT, native single-draw overlay | Implemented, tested, runtime-verified (211 draws) |
| D3D12 | DXGI factory vtable -> `Present`; layered GDI overlay fallback | Implemented, tested; runtime test skips (no D3D12 device here) |
| Vulkan | `GetProcAddress` -> `vkGetInstanceProcAddr` / `vkQueuePresentKHR`; layered GDI overlay | Implemented, dispatch tested with a stub DLL; real Vulkan device not available, so not runtime-verified |
| GPU metrics | PDH `\GPU Engine(*)\Utilization Percentage`, loaded dynamically | Implemented, tested; unavailable here, falls back to `GPU N/A` |

IAT hooks are re-applied to modules loaded later via `LoadLibrary*`. Frame
metrics, CPU/RAM, logging, FPS limit and the config parser are shared by all
backends.

## Performance (this machine)

- `onPresent()` metric path: ~23 ns/call (1,000,000 iterations).
- D3D11 via WARP: present ~106 us/call, full HUD ~160 us/call, overlay+metrics
  delta ~54 us/call.
- GDI layered overlay: ~55 us/call (device-independent fallback).
- OpenGL via software renderer: ~6.9 ms/SwapBuffers, dominated by the driver.

## Remaining limitations

- Vulkan and D3D12 HUDs use a layered GDI window rather than an in-framebuffer draw; no real Vulkan or D3D12 device was available here, so those paths are not runtime-verified.
- GPU metrics depend on the PDH `GPU Engine` counter and show `GPU N/A` when unavailable; no per-vendor temperatures are reported.
- FPS limiting uses `Sleep`, so it is coarse near the target refresh rate.
- No keybinds or on-screen profile controls.
