# Third-Party Notices

This clean-room Android compatibility runtime for **Kingdom Come: Deliverance II** bundles or links against the following open-source projects. Zero copyrighted game code, binaries, shaders, or assets are included in this repository or its prebuilt Lazy-JIT releases.

## 1. vkd3d-proton (LGPL-2.1-or-later)
- **Project**: [HansKristian-Work/vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) (3.2.0)
- **Role**: Direct3D 12 to Vulkan translation layer (`libvkd3d-proton-d3d12.so`, `libvkd3d-proton-d3d12core.so`)
- **License**: GNU Lesser General Public License v2.1 or later (LGPL-2.1-or-later). Dynamically linked as standalone shared libraries in the APK; full source and Android build patches (`tools/patch_vkd3d_android.py`) are provided so users can rebuild or replace the libraries.

## 2. SDL3 (zlib License)
- **Project**: [libsdl-org/SDL](https://github.com/libsdl-org/SDL) (3.4.8)
- **Role**: Android windowing, Vulkan surface lifecycle, audio (AAudio), and hardware gamepad input (`libSDL3.so`)
- **License**: zlib License.

## 3. Cranelift (`cranelift-codegen`, `cranelift-frontend`) (Apache-2.0 WITH LLVM-exception)
- **Project**: [bytecodealliance/wasmtime](https://github.com/bytecodealliance/wasmtime) (0.138)
- **Role**: Clean-room on-device x86-64 → ARM64 JIT / local Self-Build AOT compiler backend (`kcd2jit`)
- **License**: Apache License 2.0 with LLVM Exception.

## 4. iced-x86 (MIT License)
- **Project**: [icedland/iced](https://github.com/icedland/iced) (1.22)
- **Role**: x86-64 instruction decoder for the clean-room JIT/AOT engine
- **License**: MIT License.

## 5. libadrenotools (BSD-3-Clause)
- **Project**: [bylaws/libadrenotools](https://github.com/bylaws/libadrenotools)
- **Role**: Custom Vulkan driver / Mesa Turnip loading on Android (`vk_driver.cpp`)
- **License**: BSD-3-Clause License.

## 6. Droid-Deck / Mesa Turnip Drivers (Optional On-Demand Download — Not Bundled)
- **Project**: [Droid-Deck/Drivers](https://github.com/Droid-Deck/Drivers) (`DD-Turnip-Emu` builds of [Mesa 3D](https://mesa3d.org/) Turnip)
- **Role**: Optional open-source Vulkan driver for Qualcomm Adreno 6xx/7xx/8xx GPUs. **Not bundled inside the APK or repository** — users may optionally download `DD-Turnip-Emu-v*.zip` + `.sha256` on-demand from the launcher into app-private storage (preserving upstream `meta.json`, `NOTICE`, and `LICENSES/`), or import any custom Adrenotools `.zip`/`.so` driver via Android SAF.
- **License**: Upstream Mesa / Turnip and Droid-Deck driver notices are preserved verbatim inside the downloaded driver folder.

## 7. stb_vorbis (MIT / Public Domain)
- **Project**: [nothings/stb](https://github.com/nothings/stb)
- **Role**: Lightweight audio utility support
- **License**: MIT License or Public Domain (dual-licensed).

## Trademark & Copyright Notice
*Kingdom Come: Deliverance II* and *CryEngine* are trademarks and copyrighted works of Warhorse Studios s.r.o., Deep Silver / PLAION GmbH, and Crytek GmbH. This project is an independent, unofficial clean-room compatibility layer and is not affiliated with or endorsed by the rights holders. Users must supply their own legally owned PC copy of the game.
