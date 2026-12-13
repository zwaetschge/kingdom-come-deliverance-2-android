# Kingdom Come: Deliverance II — Android Port Status & Hardware Verification

**Version:** `0.1.1-lazy` (`versionCode = 14`)  
**Package:** `ch.plum.kcd2` · **JIT Cache Prefix:** `kcd2jit-v1` · **Steam AppID:** `1771300`  
**Target:** Android `arm64-v8a` (API 29–35, 16-KiB ELF page aligned, ARMv8.0-A baseline)  
**Verified Release APK SHA-256:** `56fa633c64df4a98b5ea840ac87b8f8897a896013e5b04db8ddab4431ee936b8` (`18 MB`, v2+v3 signed, `--v4-signing-enabled false`, `0` lifted symbols, `0` LRCPC2)

---

## 1. Real Android Hardware Verification (AYN Odin 3)

**Device:** AYN Odin 3 (Qualcomm Snapdragon 8 Elite / Adreno 830, 24 GB RAM, 1920×1080 display, Android 15, built-in Xbox Wireless Controller, microSD game storage).  
**Installed Build:** `KingdomComeDeliverance2-Android-Lazy-0.1.1.apk` (`versionCode=14`, verified byte-for-byte SHA-256 `c4f58c200d1136567b0dd7c77bf54c94c1bf9b0c447d8c36801bb911636d878f`; extends `v0.1.0-lazy` `vc=12` Siege of Suchdol verification with Trosecko open-world & German text/UI verification).  
**Vulkan Driver:** `DD-Turnip-Emu v1.5.0 [auto]` (downloaded 1-tap inside the launcher from `Droid-Deck/Drivers`, SHA-256 verified, loaded via `libadrenotools` → `Turnip Adreno (TM) 830`, Vulkan `1.4.370`, D3D `12_1` / SM `6.2`, 17,322 MB reported VRAM).  
**Settings:** `720p (1280×720)`, `Low` preset, `30 FPS` cap, `Touch: Auto`, `Vulkan Driver: Auto`.

| Verification Area | Status | Observed Hardware Result |
|---|---|---|
| Launcher Branding & Localization | **PASS** | Transparent clickable Plum Productions logo (`drawable-nodpi/plum_productions_logo.png`), automatic German UI matching device locale (EN/DE 89/89 key parity), SD card auto-detection (`getExternalFilesDirs`). |
| On-Demand `DD-Turnip-Emu` Downloader | **PASS** | 1-tap `DD-Turnip laden` downloaded `DD-Turnip-Emu v1.5.0`, verified `.sha256`, preserved `meta.json`/`NOTICE`/`LICENSES/`, cleared `.vk_boot_pending` on frame 1 `Present()`. |
| Boot → Main Menu → New Game | **PASS** | Warhorse / CryEngine splashes → Main Menu → `New Game` → `Standard Mode` → Bink2 `intro_new_game` → `kutnohorsko` level load (95 blocking PSOs in `0.068 s` warm, 15,989 graphics PSOs + 61 compute PSOs precached). |
| Real Interactive 3D In-Game Rendering | **PASS** | Siege of Suchdol (*Last Rites*, Captain Godwin, courtyard + front ramparts, crossbow ADS, animated defenders/Dry Devil, SVOGI, torches, HUD). Zero visual glitches, zero alpha=0 transparency, zero crashes (`[crash]: 0`). |
| Displayed 3D FPS & Frametimes (`SurfaceFlinger` BLAST) | **PASS** | **`20.23 FPS`** displayed in heavy Siege of Suchdol 3D courtyard (`127` frames over `6.23 s`, `p50 = 50.0 ms`, `p95 = 66.6 ms`, `p99 = 83.3 ms`, `max = 83.3 ms`, `min = 16.7 ms` — Clean-Room Lazy JIT mode; `30.0 FPS` locked in menus/intro via pure `clock_nanosleep` pacer). |
| Memory (`dumpsys meminfo ch.plum.kcd2:game`) | **MEASURED** | In-game 3D peak: **`TOTAL PSS: 10,376,533 KB` (~9.90 GiB)**, **`TOTAL RSS: 10,517,922 KB` (~10.03 GiB)** (`Native Heap: 3.21 GiB`, `Graphics: 4.51 GiB`, `SWAP: 0 KB`). Confirms **16–24 GB RAM** recommendation. |
| Thermals (`dumpsys battery` & `thermal_zone`) | **MEASURED** | Battery `41.0 °C` immediately after full `kutnohorsko` load + 15,989 PSOs + live 3D courtyard gameplay. |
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

## 3. Key Technical Fixes Built into v0.1.0 / v0.1.1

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
