# Kingdom Come: Deliverance II — Android Port Status & Hardware Verification

**Version:** `0.3.3-lazy` (`versionCode = 35`)  
**Package:** `ch.plum.kcd2` · **JIT Cache Prefix:** `kcd2jit-v6` · **Steam AppID:** `1771300`  
**Target:** Android `arm64-v8a` (API 29–35, 16-KiB ELF page aligned, ARMv8.0-A baseline)  
**Verified Release APK SHA-256:** `f7a21d0c2e4ed58d435de74d53d2e3fca71f2617de4a84ae91e7e23315e1017f` (`18 MB`, v2+v3 signed, `--v4-signing-enabled false`, `0` lifted symbols)

---

## 1. Real Android Hardware Verification (AYN Odin 3)

**Device:** AYN Odin 3 (Qualcomm Snapdragon 8 Elite / Adreno 830, 24 GB RAM, 1920×1080 display, Android 15, built-in Xbox Wireless Controller, microSD game storage).  
**Installed Build:** `KingdomComeDeliverance2-Android-Lazy-0.3.3.apk` (`versionCode=35`, SHA-256 `f7a21d0c2e4ed58d435de74d53d2e3fca71f2617de4a84ae91e7e23315e1017f`; Native 1080p Medium + Turnip `sysmem` + `vkd3d-proton` shader/descriptor turbo + `MAILBOX` + `120 Hz` panel mode + quarter-res SVOGI + `q_Renderer/Glass/FX/Sky/Ice=0` + `r_VolumetricFog=0` + `r_AntialiasingMode=0` on high-DPI native).  
**Vulkan Driver:** `DD-Turnip-Emu v1.5.0 [auto]` (downloaded 1-tap inside the launcher from `Droid-Deck/Drivers`, SHA-256 verified, loaded via `libadrenotools` → `Turnip Adreno (TM) 830`, Vulkan `1.4.370`, D3D `12_1` / SM `6.2`, 17,322 MB reported VRAM).  
**Settings Tested:** `1080p (1920×1080)` Full HD **Medium** (`Off / Native`, `FSR 3 Perf 2.0×`), `1080p Low` (`FSR 3 Perf 2.0×`, `FSR 3 Ultra 3.0×`), `720p`, `540p`, `60 FPS` cap, `Touch: Auto`, `Vulkan Driver: Auto`.

| Verification Area | Status | Observed Hardware Result |
|---|---|---|
| Launcher Branding & Localization | **PASS** | Trimmed transparent clickable Plum Productions logo (`1086×933` `drawable-nodpi/plum_productions_logo.png`) rendered at `204 dp` height in landscape split column (`188 dp` portrait banner) — `https://github.com/zwaetschge` clearly legible on Odin 3 screenshot; automatic EN/DE UI, bilingual **Upscaling** toggle (`Off \| FSR 3 Quality/Balanced/Perf/Ultra`), `600p`, SD card auto-detection. |
| On-Demand `DD-Turnip-Emu` Downloader | **PASS** | 1-tap `DD-Turnip laden` downloaded `DD-Turnip-Emu v1.5.0`, verified `.sha256`, preserved `meta.json`/`NOTICE`/`LICENSES/`, cleared `.vk_boot_pending` on frame 1 `Present()`. |
| ARM64 Dynarec Coverage & Warm Chaining (`kcd2jit-v6`) | **PASS** | Enabled Register-Pinned ARM64 Dynarec for ALL `has_eh` (~22,000+ C++ RAII) functions + zero-spill Win64 direct wrappers for `vkd3d-proton` COM & Win32/UCRT leaf calls. Live Odin 3 warm `kcd2jit-v6` (`152 MB`): `154,384` cached functions (`89.9%` live Dynarec), **`473,231 / 560,833` (`84.4%`)** direct calls patched into 1-instruction hardware `BL`/`B` branches (**+61% more chained calls vs `v0.2.0`**). |
| Displayed 3D FPS, Visual Quality & Frametimes (`SurfaceFlinger` BLAST + DXGI Present, Trosecko Open World — **Full HD `1920×1080` Medium**) | **PASS** | **`v0.3.3` (`vc=35`) — Native `1920×1080` Medium (NO FSR):** **`39.61 FPS`** sustained / **`41.42 FPS`** peak DXGI (`38.27 FPS` SF, `VmRSS=4.79 GiB`) even while thermally throttled to `832–967 MHz` (**`+28–34%`** clock-normalized over `vc=33` baseline `30.87 FPS`, and **`~48 FPS`** at peak `1050 MHz` — zero visual artifacts, crisp Medium forest/grass/cliffs/wildflowers, ideal for locked `40 FPS` on 120 Hz). **`1080p Medium + FSR 3.1 Perf (2.0×)`:** **`49.29 FPS`** peak (`45.20 FPS` SF, `p50=16.66 ms` = 60 FPS median, `max=33.33 ms`, even at `660–900 MHz` throttled; `~60 FPS` cool). A/B verified `TU_DEBUG=noconform,sysmem` (`+7.5%` vs `noconform`, `+22%` vs `gmem`). |
| Thermal & Idle Spin-Wait Reduction | **PASS** | Main Menu peak CPU dropped **`105.4 °C → 64.1 °C` (`-41.3 °C`)**, `Main` thread `7.6%` CPU, `Network` `0.0%` CPU, `612%/800%` CPU idle. Zero 100%-CPU runaway threads in live 3D gameplay. |
| Real Interactive 3D In-Game Rendering | **PASS** | Trosecko open-world forest/river/riders + Siege of Suchdol verified visually clean (zero rainbow HDR bloom, zero alpha=0 transparency, crisp German dialogue & subtitles, zero crashes). |
| Memory (`VmRSS` / `dumpsys meminfo`) | **MEASURED** | Trosecko open world steady-state `VmRSS ~4.6–5.3 GiB`; Kutná Hora / Siege of Suchdol peak `9.90 GiB` PSS (`10.03 GiB` RSS, `SWAP: 0 KB`). Confirms **16–24 GB RAM** recommendation. |
| Audio (`AAudio` + FMOD WASAPI + XAudio 2.9) | **PASS** | `AAudio 48000 Hz 2ch frames=512 (ll=1)`. Intro video locked `48.0 kHz` (`0` underruns); live 3D Siege of Suchdol battle audio `[wasapi] peak 0.776–1.705`, `0 of 1000 blocks short`. |
| Hardware Gamepad & Touch Controls | **PASS** | Built-in `Xbox Wireless Controller` detected (`XInputGetCapabilities(0) connected=1`, `[xinput] pad 0 polled (connected=1)`, `[android] first gamepad button event btn=0 mask=0x1000`). Verified native Xbox UI glyphs, menu navigation, walking up the ramparts, and aiming/firing crossbow live on Odin 3, plus touch-to-click menus and touch camera look. |
| Accessible Saves | **PASS** | Live autosave (`SaveEntities: 35991 entities saved`) wrote `3.1 MiB` (`3,277,707` bytes) to `/sdcard/Android/media/ch.plum.kcd2/saves/kingdomcome2/saves/playline0/permanent001.whs` with `.nomedia` present. |
| Android Background (`HOME`) → Resume | **PASS** | `[android] paused (surface detached)` → launcher re-entry → new `ANativeWindow` attached → `vkd3d-proton` Android WSI recreated `VkSurfaceKHR` cleanly (`Present` continued live 3D rendering with zero black screen). |

---

## 2. Host Verification (Linux x86-64 + RADV, Separate from Mobile Metrics)

- **Host Boot #55 (`kcd2-host`, 1920×1080, RADV):** Verified complete end-to-end progression from Deep Silver / CryEngine splash → Main Menu → New Game → Standard Mode → `intro_new_game` skip → `kutnohorsko` full level load → Siege of Suchdol interactive 3D courtyard + camera movement + `3.28 MB` `permanent001.whs` autosave (`EXIT=0`).
- **Self-Build AOT Compiler (`kcd2-aot`):** `cargo check --release --bin kcd2-aot` verified clean (`0` errors, `0` warnings).
- **Clean-Tree & Packaging Gates:**
  - `python3 scripts/audit-clean-tree.py` → `AUDIT PASS` (`0` findings).
  - `llvm-nm` on `libmain.so` → `0` lifted symbols.
  - `llvm-readelf` & `llvm-objdump` across all 8 `.so` libraries in `jniLibs/arm64-v8a/` → all `PT_LOAD` aligned to `0x4000` (16 KiB), `LRCPC2 = 0`.
  - `zipalign -c -P 16 4` → PASS.
  - `apksigner verify --min-sdk-version 24 --verbose` → `v2: true`, `v3: true`, `v4: false`.

---

## 3. Key Technical Fixes Built into v0.1.0 – v0.3.3

- **Native 1080p Medium + Turnip `sysmem` + `vkd3d-proton` Turbo (`v0.3.3`, `vc=35`, `android/native/android_main.c`, `Kcd2Activity.java`):**
  - Live Adreno 830 A/B benchmarking proved `TU_DEBUG=noconform,sysmem` is **`+7.5%` faster** than default `noconform` (`33.20` vs `30.87 FPS`) and **`+22%` faster** than `gmem` (`27.19 FPS`), because CryEngine's compute-interleaved deferred passes thrash on-chip GMEM tile binning/resolves.
  - Enabled `VKD3D_CONFIG=nodxr,force_static_cbv,no_invariant_position,no_default_heap_robustness` (static CBV hoisting, skip invariant-position vertex overhead & descriptor-heap redzone robustness checks) + `VKD3D_SWAPCHAIN_PRESENT_MODE=MAILBOX` (eliminates the 60 Hz FIFO half-rate cliff down to 30 FPS) + `Kcd2Activity` requesting the panel's native `120 Hz` mode whenever `fps > 30` (fixing the 60 Hz clamp for `40/45/60 FPS`).
  - Rebuilt the **Medium (`preset == 1`)** mobile 1080p profile to keep true Medium geometry/vegetation/character LODs (`e_LodRatio=14`, `e_ViewDistRatio=68`, `e_ViewDistRatioVegetation=70`, `e_MergedMeshesLodRatio=12`, `e_MergedMeshesViewDistRatio=50`) while eliminating every verified 1080p Adreno 830 GPU bottleneck: complete `q_Renderer/Glass/FX/Sky/Ice=0` (closing the 5 shader permutations left at `1` by `sys_spec_Quality [2]`), quarter-res bilateral SVOGI (`e_svoTI_ResScaleBase/Air=4`, `HalfresKernelPrimary/Secondary=1`, `SkipNonGILights=1` — verified `+2.5 FPS` while preserving warm Bohemian GI), `r_VolumetricFog=0` (`TexScale=32`, `TexDepth=8`), 1-cascade `256px` sun shadows (`45m`), `2× AF`, and `r_AntialiasingMode=0` on high-DPI native panels (cutting 3 full-screen 1080p SMAA passes). Result: **Native `1920×1080` Medium (NO FSR)** jumped from `30.87 FPS` → **`39.61–41.42 FPS`** sustained even at `832–967 MHz` (`~48 FPS` cool at `1050 MHz`); **`1080p Medium + FSR 3.1 Perf`** hit **`49.29 FPS`** (`p50=16.66 ms` even at `660–900 MHz`).

- **Sharp & Cool Visual/Thermal Rebalance (`v0.3.2`, `android/native/android_main.c`, `runtime/src/k32_sync.c`, `Launcher.java`):**
  - Overrode `LowSpec.cfg`'s blurry `r_SuperResolution_TextureMipBias = 1.5` with **`-0.35`** (zero GPU cost, ~3× sharper textures), bumped Low texture stream pool to `2048 MB` on 14+ GB RAM, restored **`4×` anisotropic filtering**, FSR 3.1 **RCAS sharpening (`0.45`) + reactive mask (`1`)**, 2-cascade `384px` shadows (`e_GsmLodsNum=2`, `e_GsmSizesWH=4,40`), and balanced forest/character LODs (`e_LodFaceAreaTargetSize=0.015`, `VegetationWH=0.010`, `wh_e_HLodVegetationSwitchingDistances=8000 1000 600 200`, `e_MergedMeshesLodRatio=8`), while keeping the heavy mobile GPU hogs disabled (`r_ssdo=0`, `q_Shader*=0`, `r_HDRBloomQuality=0`, `r_ShadowsPCFiltering=0`, `e_Tessellation=0`, `ca_ClothBypassSimulation=1`, `TU_DEBUG=noconform`).
  - Relaxed `win_prio_to_nice()` (`-8/-2/0` instead of `-16/-10/-6`) so Android EAS/WALT doesn't needlessly pin Prime/Gold cores to max turbo voltage, and added **`40 FPS`** to Launcher `FPS_CHOICES` (`30 | 40 | 45 | 60 | Uncapped`) as an exact 3:1 integer cadence for 120 Hz handheld AMOLED panels.

- **Mobile Tile-GPU Load Reduction (`v0.3.1`, `android/native/android_main.c`):**
  - Applied Warhorse's official `Battle.cfg [1]` & Xbox Series S geometry/HLOD/shadow CVars alongside mobile Adreno tile-GPU trims: single-cascade 256px sun shadow (`e_GsmLodsNum=1`, `e_GsmSizesWH=20`, `e_GsmCastFromTerrain=0`, `r_ShadowsPCFiltering=0`, `r_ShadowJittering=0`, `r_ShadowCascadesReprojectionWH=1`), `e_Tessellation=0`, `r_RefractionPartialResolveMaxResolveCountWH=2` (reduces mid-pass GMEM resolves), `r_PostProcessHUD3DCache=2`, `r_TexMaxAnisotropy=1`, `ca_ClothBypassSimulation=1`, trimmed SVOGI cone length (`10m`) & reflection voxels (`30`) while preserving warm 1-bounce GI (`e_svoTI_NumberOfBounces=1`) and `r_DeferredShading3PL=3` dialogue lighting, plus `r_SuperResolution_AMD_FSR_ReactiveMask_Mode=0`, `r_SuperResolution_Sharpness=0` on Low preset and `TU_DEBUG=noconform`.
  - Cut Adreno 830 GPU utilization nearly in half on `1080p + FSR 3 Ultra` (`95–99.9% → 55.9–56.6%` at locked `60.02 FPS`) and boosted `1080p + FSR 3 Perf (2.0×)` from `47.78 FPS` (`99%` GPU) to locked **`59.56 FPS`** (`75.0–78.5%` GPU).

- **EH-Function ARM64 Dynarec + Zero-Spill Win64 Direct Native Wrappers (`v0.3.0`, `kcd2jit-v6`, `jit/src/arm64_dynarec.rs`, `lib.rs`, `cache.rs`, `bin/aot_compile.rs`, `runtime/src/native_call.c`, `k32_sync.c`, `w64_jit.c`):**
  - Enabled Register-Pinned ARM64 Dynarec for ALL `has_eh` (`UNW_FLAG_EHANDLER`/`UNW_FLAG_UHANDLER`) functions (~22,000+ C++ RAII functions including `Main`!) via a 32-byte `EH_DYNAREC_HEADER` C-ABI adapter so `w64_jit_eh_call` enters `dynarec_enter` cleanly — boosting hardware-chained `BL`/`B` calls by **+61%** (`292,617 → 473,231`).
  - Added `emit_fast_win64_wrapper()` + concurrent-safe `emit_live_with_patch()` (`w64_jit_register_fast_win64`) to compile zero-`SeCpu`-spill Win64→AAPCS64 ARM64 stubs directly for ALL `vkd3d-proton` `NK_GENERIC` D3D12 COM methods (up to 14 args) and ~55 hot Win32/UCRT/libm leaf functions (`SRWLOCK`, `CriticalSection`, `QPC`, `TlsGet/SetValue`, `memcpy`/`memset`/`malloc`/`free`, `libm`).
- **Real AMD FidelityFX FSR 3.1 + `autoexec.cfg`/`attributes.xml` GPU Optimization (`v0.3.0`, `runtime/src/modules_lazy.c`, `k32_misc.c`, `kcd2_compat.c`, `w64.h`, `android/native/android_main.c`, `Launcher.java`, `Kcd2Activity.java`):**
  - Bumped `W64_MAX_MODULES = 32`, un-blacklisted `amd_fidelityfx_loader_dx12.dll`, and loaded both `amd_fidelityfx_loader_dx12.dll` and `amd_fidelityfx_upscaler_dx12.dll` from the user's `Bin/Win64Shared/` so AMD's official FSR 3.1 D3D12 compute shaders execute natively on `vkd3d-proton` + `DD-Turnip-Emu`.
  - Synced resolution & upscaling settings into BOTH `autoexec.cfg` (runs at `C_GameStartup` *after* `LowSpec.cfg`) and `profiles/default/attributes.xml` (`res_x`, `res_y`, `upscalingTechnology`, `upscalingMode`, `upscalingSharpness`, `r_MotionBlur`), paired with safe CryEngine Low-preset GPU CVars (`e_GsmLodsNum=2`, `e_ShadowsMaxTexResSunWH=512`, `r_VolumetricClouds=0`, `r_ssdo=0`, `r_DeferredShadingSSS=0`, `r_WaterReflections=0`, `r_DepthOfField=0`, `r_HDRBloomQuality=0`).

- **Register-Pinned Direct ARM64 Dynarec & `kcd2jit-v5` (`v0.2.0`, `jit/src/arm64_dynarec.rs`, `arm64_asm.rs`, `cache.rs`, `decoder.rs`, `lower.rs`, `runtime/src/w64_jit.c`):**
  - Pinned guest GPRs (`x0..x15`), XMMs (`v0..v15`), and Win64 `GS_REG` (`x21 = cpu->gs_base`) in hardware ARM64 registers with Pass-2 VA-sorted RX slab direct `BL`/`B` branch chaining (`85.0%` chained live) and automatic cleanup of older `kcd2jit-v1..v4` files.
  - Merged contiguous MSVC `UNW_FLAG_CHAININFO` shrink-wrap `.pdata` chunks back into parent spans, applied Smart ARM64 TSO (`SE64_JIT_TSO=1`) with `is_rodata` discrimination (so writable `[rip+disp]` globals get `LDAR`/`STLR` while `.rdata`/stack/TEB stay barrier-free), and enforced `is_standalone_func_entry()` on external branches so MSVC PGO cold→hot mid-function returns (e.g., `CStreamEngine::FreeFinishedRequests`) preserve live `RFLAGS` across chunk boundaries.
- **Spin-Wait & Thermal Elimination (`v0.2.0`, `android_main.c`, `kcd2_compat.c`, `k32_sync.c`, `ue5_compat.c`, `win_extra.c`, `hat_win32.c`, `win_more.c`):**
  - Replaced SDL3 3.4.8 Android `SDL_WaitEventTimeout` 100%-CPU wake-sentinel bug with `SDL_PollEvent` + `nanosleep(2ms/8ms)`.
  - Fixed `msvcp_Xtime_get_ticks_` to return Unix 1970 epoch (fixed 200%-CPU `std::this_thread::sleep_for` signed `int64_t` overflow spin).
  - Wired `thrd_yield_` and empty/error `select_`/`ws_select_` calls to `w64_yield_backoff()` / `nanosleep`, implemented `SetThreadDescription_` → `pthread_setname_np`, and restored `W64_MAX_CPUS=6` so CryEngine JobWorkers stay balanced.
- **Launcher Polish (`v0.2.0`, `Launcher.java`):** Added `600p (1066px)` resolution option and upgraded the trimmed transparent Plum Productions banner (`1086×933`) to `204 dp` landscape / `188 dp` portrait height so `https://github.com/zwaetschge` is crisp and legible on handheld screens.

0. **Automatic System-Language Text Localization & Scaleform Font Fix (`v0.1.1`, `Kcd2Activity.java`, `k32_misc.c`, `win_extra.c`, `ue5_compat.c`, `kcd2_compat.c`, `steam.c`, `ucrt.c`):** Forwards Android `Locale.getDefault()` (`W64_LANG`/`W64_LOCALE`) into Win32 & Steam locale APIs and seeds `<Attr name="g_language" value="..."/>` once into `profiles/default/attributes.xml` (never in `user.cfg`, so Scaleform `GfxLoader` loads `Libs/UI/gfxfontlib_glyphs.gfx` cleanly on profile login). Preserves any subsequent manual in-game Settings changes. Also implements `api-ms-win-crt-math-l1-1-0.dll!erff`/`erf`/`erfcf`/`erfc`. Verified on Odin 3 (`de-CH` → German Main Menu, German loading screen with Umlauts, and live 3D Trosecko open-world dialogue `Zustimmen`/`Widersprechen`, zero tofu boxes).

1. **CryEngine `_endthreadex` / `DuplicateHandle(-2)` Level-Load Deadlock Fix (`runtime/src/kcd2_compat.c`, `runtime/src/k32_sync.c`):** Routed `crt_endthreadex_` through `KERNEL32.dll!ExitThread` (instead of raw `pthread_exit`) and shared `t_thr->obj` in `DuplicateHandle(GetCurrentThread())`, unblocking `CThread::JoinThread()` in `C_XGenAIModule` / `C_TileCacheUpdateThread` during `kutnohorsko` load.
2. **ARM64 Unaligned `SRWLOCK` `SIGBUS` Fix (`runtime/src/k32_sync.c`):** Guarded 64-bit guest atomic loads/stores/CAS (`cs_lock_of`, `srw_of`, `cond_of`, `InitOnce*`) against 4-byte-aligned CryEngine structs that trigger ARM64 `LDAR`/`STLR` alignment faults (`sig=7`).
3. **CryEngine Handheld / XInput Activation (`runtime/src/steam.c`, `runtime/src/kcd2_compat.c`):** Exported `SteamUtils010#34` (`IsSteamRunningOnSteamDeck() = true`) and `ntdll.dll!RtlGetDeviceFamilyInfoEnum` (`DEVICEFORM_GAMING_HANDHELD = 0x2e`) so CryEngine enables native XInput (`xinput0`) when Windows GDK GameInput is absent.
4. **`vkd3d-proton` Android WSI Hardening (`tools/patch_vkd3d_android.py`, `gfx/kcd2_d3d12.cpp`):**
   - Recreates `VkSurfaceKHR` + swapchain cleanly when Android attaches a new `ANativeWindow` after `HOME` → resume (eliminates post-resume black screen).
   - Ignores benign `VK_SUBOPTIMAL_KHR` on Android panels using `IDENTITY` `preTransform` (eliminates per-frame swapchain recreation thrash).
   - Pure `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)` frame pacer (zero busy-spin tail) + `W64_FPS_CAP` sync-wait reduction.
   - Bionic/Scudo large-alignment (`> 64 KiB`) `mmap` allocator for `vkd3d-proton` descriptor heaps, non-fatal optional mobile meta compute pipelines, and single-texel-alignment compatibility.

---

## 4. Known Limitations (v0.1.1)

- **RAM Requirement:** Open-world Kutná Hora / Suchdol / Trosecko peaks at ~10 GiB PSS/RSS; devices with 8 GB RAM are currently insufficient (`lmkd`).
- **First-Launch Warm-Up:** On Clean-Room Lazy JIT, the very first region load compiles ~16,000 Vulkan PSOs and ARM64 JIT functions (~1–3 minutes once); caches persist across subsequent launches. Building a local Self-Build AOT APK via `./build.sh --aot` eliminates JIT warm-up overhead and improves CPU frametimes.
