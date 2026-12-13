# Kingdom Come: Deliverance II — Android Port Status & Hardware Verification

**Version:** `0.2.0-lazy` (`versionCode = 24`)  
**Package:** `ch.plum.kcd2` · **JIT Cache Prefix:** `kcd2jit-v5` · **Steam AppID:** `1771300`  
**Target:** Android `arm64-v8a` (API 29–35, 16-KiB ELF page aligned, ARMv8.0-A baseline)  
**Verified Release APK SHA-256:** `212b1298ae9f2b828d672856ece6e61651cf1e1e340e9a6b835e5f3463e885b7` (`18 MB`, v2+v3 signed, `--v4-signing-enabled false`, `0` lifted symbols)

---

## 1. Real Android Hardware Verification (AYN Odin 3)

**Device:** AYN Odin 3 (Qualcomm Snapdragon 8 Elite / Adreno 830, 24 GB RAM, 1920×1080 display, Android 15, built-in Xbox Wireless Controller, microSD game storage).  
**Installed Build:** `KingdomComeDeliverance2-Android-Lazy-0.2.0.apk` (`versionCode=24`, SHA-256 `212b1298ae9f2b828d672856ece6e61651cf1e1e340e9a6b835e5f3463e885b7`; extends `v0.1.0`/`v0.1.1` Siege of Suchdol & German localization verification with Register-Pinned ARM64 Dynarec `kcd2jit-v5`, spin-wait thermal elimination, and warm-cache Trosecko benchmarks).  
**Vulkan Driver:** `DD-Turnip-Emu v1.5.0 [auto]` (downloaded 1-tap inside the launcher from `Droid-Deck/Drivers`, SHA-256 verified, loaded via `libadrenotools` → `Turnip Adreno (TM) 830`, Vulkan `1.4.370`, D3D `12_1` / SM `6.2`, 17,322 MB reported VRAM).  
**Settings Tested:** `720p (1280×720)`, `600p (1066×600)` launcher preset added, `540p (960×540)`, `Low` preset, `60 FPS` & `30 FPS` cap, `Touch: Auto`, `Vulkan Driver: Auto`.

| Verification Area | Status | Observed Hardware Result |
|---|---|---|
| Launcher Branding & Localization | **PASS** | Trimmed transparent clickable Plum Productions logo (`1086×933` `drawable-nodpi/plum_productions_logo.png`) rendered at `204 dp` height in landscape split column (`188 dp` portrait banner) — `https://github.com/zwaetschge` clearly legible on Odin 3 screenshot; automatic EN/DE UI, `600p` added, SD card auto-detection. |
| On-Demand `DD-Turnip-Emu` Downloader | **PASS** | 1-tap `DD-Turnip laden` downloaded `DD-Turnip-Emu v1.5.0`, verified `.sha256`, preserved `meta.json`/`NOTICE`/`LICENSES/`, cleared `.vk_boot_pending` on frame 1 `Present()`. |
| ARM64 Dynarec Coverage & Warm Chaining (`kcd2jit-v5`) | **PASS** | Full `WHGame.dll` sweep: `265,837/265,837` (100.0%, `0` skipped in `7.4 s`), `84.1%` total / `92.7%` non-EH Dynarec. Live Odin 3 warm `kcd2jit-v5` (`145 MB`): `141,172` cached functions (`81.4%` live Dynarec), **`292,617 / 344,210` (`85.0%`)** direct calls patched into 1-instruction hardware `BL`/`B` branches. |
| Displayed 3D FPS & Frametimes (`SurfaceFlinger` BLAST, Trosecko Open World) | **PASS** | **540p Low (60 FPS cap, warm `kcd2jit-v5`):** **`44.93 FPS`** (`n=125`, `min=16.7 ms`, **`p50=16.7 ms`** 60-FPS median, `p95=33.3 ms`, `p99=33.3 ms`, **`max=33.3 ms`** — **+122% vs v0.1.1 `20.23 FPS`**). **720p Low (60 FPS cap):** **`35.50–41.09 FPS`** (`p50=16.7–33.3 ms`, `p95=33.3 ms`, `max=33.3–50.0 ms`, GPU-bound at 99.7% Adreno 830). |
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

## 3. Key Technical Fixes Built into v0.1.0 – v0.2.0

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
