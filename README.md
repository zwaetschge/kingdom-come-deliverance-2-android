# Kingdom Come: Deliverance II — Android Port (Clean-Room Lazy JIT + Self-Build AOT)

> **Deutsch:** [README.de.md](README.de.md) · **Port Status & Verification:** [port/RECOMP_STATUS.md](port/RECOMP_STATUS.md) · **Licenses:** [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)

An independent, 100% clean-room Android (`arm64-v8a`) compatibility runtime and static recompilation / Lazy-JIT port of **Kingdom Come: Deliverance II** (PC Win64, CryEngine, Direct3D 12 SM 6.2 DXIL).

**Zero copyrighted game code, binaries, shaders, or assets** are included in this repository or in prebuilt GitHub Releases. You must supply your own legally owned PC copy of *Kingdom Come: Deliverance II*.

---

## Screenshots (AYN Odin 3 — Snapdragon 8 Elite / Adreno 830)

| Launcher (`DD-Turnip-Emu v1.5.0` + Plum Productions) | Main Menu (1280×720, Vulkan 1.4.370) |
|---|---|
| ![Launcher](docs/screenshot-launcher.png) | ![Main Menu](docs/screenshot-menu.png) |

| In-Game 3D Gameplay — Siege of Suchdol | Interactive 3D Camera & Combat HUD |
|---|---|
| ![In-Game 1](docs/screenshot-ingame-1.png) | ![In-Game 2](docs/screenshot-ingame-2.png) |

---

## Architecture

- **Clean-Room x86-64 → ARM64 Engine (`jit/`):** Register-pinned direct ARM64 Dynarec (~89.9% live function coverage including ~22,000+ C++ EH/RAII functions via 32-byte `EH_DYNAREC_HEADER` adapters, Pass-2 VA-sorted hardware `BL`/`B` branch chaining of `473,231 / 560,833` calls, zero-`SeCpu`-spill Win64→AAPCS64 direct native wrappers for all `vkd3d-proton` D3D12 COM & Win32/UCRT leaf calls, pinned `GS_REG` TEB/TLS, and Smart ARM64 TSO) paired with `iced-x86` + Cranelift (`cranelift-codegen`) fallback (`kcd2jit-v6`), supporting **both**:
  1. **Prebuilt Clean-Room Lazy-JIT APK** (zero lifted game symbols, ready to install from GitHub Releases; compiles x86-64 functions on-device and persists them in `jit_cache/` across launches).
  2. **Reproducible Self-Build AOT Path** (`./build.sh --aot "/path/to/KingdomComeDeliverance2"`): compiles your own PC copy's `WHGame.dll` & engine DLLs ahead-of-time into native ARM64 machine code bundled into your private local APK, with automatic Lazy-JIT fallback for any unharvested functions.
- **Direct3D 12 → Vulkan + Real AMD FidelityFX FSR 3.1 (`gfx/` + `vkd3d-proton`):** Custom DXGI 1.6 / D3D12 Win64 ABI bridge over Android `arm64-v8a` `vkd3d-proton`, with persistent DXIL→SPIR-V shader cache (`vkd3d_cache/`), real **AMD FidelityFX FSR 3.1** upscaling loaded cleanly from your PC copy's `Bin/Win64Shared/` (`Off | FSR 3 Quality 1.5× | Balanced 1.7× | Performance 2.0× | Ultra 3.0×`), and pure `clock_nanosleep` frame pacing (`30 | 45 | 60 | Uncapped`).
- **On-Demand `Droid-Deck/Drivers` (`DD-Turnip-Emu`) + Custom Vulkan Driver Support:**
  - Zero bundled Mesa/Turnip `.so` files in `jniLibs/` (keeps the APK ~18 MB, 16-KiB page-size clean, and license-clean).
  - 1-tap launcher downloader/updater fetches the latest `DD-Turnip-Emu-v*.zip` + `.sha256` from [Droid-Deck/Drivers](https://github.com/Droid-Deck/Drivers), verifies SHA-256, and preserves `meta.json`, `NOTICE`, and `LICENSES/`.
  - Also supports importing any custom Adrenotools `.zip` or `arm64-v8a` `.so` Vulkan driver via Android SAF (`Auto | Turnip | System | Custom`).
  - Automatic `minApi` + ELF `PT_LOAD` page-size pre-flight check and `.vk_boot_pending` crash-guard fallback to System Vulkan.
- **Audio, Input, Saves & Lifecycle:**
  - FMOD Studio / WASAPI + XAudio 2.9 master mixer bridged to SDL3 AAudio (`48.0 kHz` stereo, adaptive queue sizing, zero underruns).
  - Full hardware gamepad support (XInput pad 0, tested with Odin 3 / Xbox controllers), touch-to-click menus, phantom-gamepad filtering (Xiaomi/POCO safe), Android Back → Pause (`VK_ESCAPE`), and optional **Gyro Aiming** (`Off | While Aiming (L2/LT) | Always On` + `0.5x–2.0x` sensitivity).
  - User-accessible saves in `/sdcard/Android/media/ch.plum.kcd2/saves/` (with `.nomedia`).
  - Dedicated `:game` process + `GameTaskService.onTaskRemoved()` for clean restarts without Force Stop.
  - Bilingual **English & German** UI automatically following Android system language, plus **1-Tap Copy Log** and **Export Log (GitHub)** via Android SAF.

---

## Option 1: Install Prebuilt Clean-Room Lazy-JIT APK (No PC Build Required)

1. Download `KingdomComeDeliverance2-Android-Lazy-0.3.3.apk` (and verify `SHA256SUMS.txt`) from [GitHub Releases](https://github.com/zwaetschge/kingdom-come-deliverance-2-android/releases).
2. Install the APK on your Android `arm64-v8a` device (Android 10+ / API 29+, **12 GB+ RAM strongly recommended**, 24 GB ideal; ~95 GB free internal or microSD storage).
3. Open **Kingdom Come: Deliverance II** and supply your own PC installation (~90 GB, containing `Bin/Win64MasterMasterSteamPGO/KingdomCome.exe`, `WHGame.dll`, `Bin/Win64Shared/`, `Engine/`, `Data/`, `Localization/`):
   - **Choose Folder** (Android SAF folder picker),
   - **Choose Data Pack (ZIP / ZIP64)**, or
   - **USB / microSD direct copy** to:
     - Internal: `/sdcard/Android/data/ch.plum.kcd2/files/game/`
     - microSD: `/storage/<SD-UUID>/Android/data/ch.plum.kcd2/files/game/`
4. *(Recommended on Qualcomm Adreno 6xx/7xx/8xx)* Tap **Download DD-Turnip** in the launcher to install the latest SHA-256-verified `DD-Turnip-Emu` Vulkan driver, then leave **Vulkan Driver: Auto**. On Mali / Immortalis / Xclipse, `Auto` uses **System Vulkan**.
5. Tap **Play**. Note: the first launch compiles x86-64 functions and Vulkan PSOs into `jit_cache/` and `vkd3d_cache/`; subsequent boots are significantly faster.

---

## Option 2: Self-Build Native ARM64 AOT APK (Linux / WSL2 + Docker)

Building your own local AOT APK pre-compiles functions from your legally owned PC copy into native ARM64 machine code (with automatic Lazy-JIT fallback for any remaining functions) for maximum CPU performance and minimal first-boot stutter. **Never distribute your self-built AOT APK publicly.**

### Prerequisites
- Docker (Linux or Windows with WSL2 + Docker Desktop)
- Your legally owned PC copy of *Kingdom Come: Deliverance II*

### Build Commands

```bash
git clone https://github.com/zwaetschge/kingdom-come-deliverance-2-android.git
cd kingdom-come-deliverance-2-android

# Build your personal Self-Build ARM64 AOT APK (with Lazy-JIT fallback):
./build.sh --aot "/path/to/KingdomComeDeliverance2"

# Or rebuild the 100% clean-room Lazy-JIT APK from source (no game files needed):
./build.sh --lazy
```

The signed, 16-KiB-aligned APK and `SHA256SUMS.txt` are written to `out/`:
- `out/KingdomComeDeliverance2-Android-AOT-0.3.3.apk` (private local build — do not redistribute)
- `out/KingdomComeDeliverance2-Android-Lazy-0.3.3.apk` (clean-room build)

### Optional AOT Tuning Flags
- `--caps 0` *(default)*: Baseline ARMv8.0-A compatibility (works on all 64-bit Android devices).
- `--caps 7`: Enable ARMv8.2+ features for modern Snapdragon 8 Gen 2/3/Elite SoCs.
- `--tso 1` *(default in v0.2.0)*: Smart TSO memory ordering (barrier-free stack/TEB/`.rdata`, `LDAR`/`STLR` on writable globals & lock-free sync).

---

## Hardware Requirements & Recommendations

- **SoC / GPU:** Qualcomm Snapdragon 8 Gen 2 / 8 Gen 3 / 8 Elite (Adreno 740 / 750 / 830 with `DD-Turnip-Emu` or System Vulkan).
- **RAM:** **16–24 GB RAM** recommended (CryEngine's Kutná Hora / Suchdol map + DX12 heaps + JIT cache peaks around ~6–9 GB PSS on mobile). 8 GB devices will likely be terminated by Android's `lmkd` during open-world loading.
- **Storage:** ~95 GB free space (microSD supported natively via `getExternalFilesDirs`).
- **Default Mobile Settings & Verified v0.3.2 Sharp & Cool Performance (Odin 3, Snapdragon 8 Elite / Adreno 830, `DD-Turnip-Emu v1.5.0`):**
  - Default `720p (1280×720)`, `Low`, `30 FPS` cap for broad device compatibility; launcher FPS cap now includes **`40 FPS`** (`30 | 40 | 45 | 60 | Uncapped` — exact 3:1 integer cadence on 120 Hz AMOLED panels for cool/quiet fans with crisp Full HD visuals!).
  - **`v0.3.2` Sharp & Cool Low Preset:** Fixes LowSpec's blurry `+1.5` texture mip bias (`r_SuperResolution_TextureMipBias = -0.35`), restores `4×` anisotropic filtering, `2 GB` texture pool (14+ GB RAM), FSR 3.1 RCAS (`0.45`) + reactive mask, 2-cascade `384px` shadows, balanced forest/character LODs, and EAS-friendly thread priorities (`nice -2/0`) while keeping heavy mobile GPU hogs off (`r_ssdo=0`, `q_Shader*=0`, `r_HDRBloomQuality=0`, `e_Tessellation=0`, `TU_DEBUG=noconform`).
  - Live 3D open-world Trosecko on Odin 3 (`1920×1080` Low, warm `kcd2jit-v6`): **`48.41 FPS`** (`p50 = 16.7 ms`, crisp textures & foliage) on **`1080p + FSR 3.1 Performance (2.0×)`**, ideal for locked **`40 FPS`** quiet-fan play on 120 Hz (or **`900p + FSR 3 Perf` / `1080p + FSR 3 Ultra`** for locked **`60 FPS`**). Main Menu CPU peak remains `64.1 °C`.

---

## License & Legal

The clean-room compatibility runtime, launcher, and tooling in this repository are licensed under the [MIT License](LICENSE). Third-party open-source components (`vkd3d-proton`, `SDL3`, `Cranelift`, `iced-x86`, `libadrenotools`, `stb_vorbis`) are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

*Kingdom Come: Deliverance II* and *CryEngine* are trademarks and copyrighted works of Warhorse Studios s.r.o., Deep Silver / PLAION GmbH, and Crytek GmbH. This project is an independent, unofficial open-source project and is not affiliated with or endorsed by the rights holders.
