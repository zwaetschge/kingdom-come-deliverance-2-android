# Kingdom Come: Deliverance II — Android-Port (Clean-Room Lazy JIT + Self-Build AOT)

> **English:** [README.md](README.md) · **Port-Status & Verifikation:** [port/RECOMP_STATUS.md](port/RECOMP_STATUS.md) · **Lizenzen:** [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)

Eine unabhängige, 100 % Clean-Room Android-(`arm64-v8a`)-Kompatibilitätsschicht mit Static-Recompilation / Lazy-JIT für **Kingdom Come: Deliverance II** (PC Win64, CryEngine, Direct3D 12 SM 6.2 DXIL).

Dieses Repository und die vorgefertigten GitHub-Releases enthalten **keinerlei urheberrechtlich geschützten Spielcode, Binärdateien, Shader oder Assets**. Du benötigst deine eigene legal erworbene PC-Kopie von *Kingdom Come: Deliverance II*.

---

## Screenshots (AYN Odin 3 — Snapdragon 8 Elite / Adreno 830)

| Launcher (`DD-Turnip-Emu v1.5.0` + Plum Productions) | Hauptmenü (1280×720, Vulkan 1.4.370) |
|---|---|
| ![Launcher](docs/screenshot-launcher.png) | ![Hauptmenü](docs/screenshot-menu.png) |

| Echtes 3D-Gameplay — Belagerung von Suchdol | Interaktive 3D-Kamera & Kampf-HUD |
|---|---|
| ![In-Game 1](docs/screenshot-ingame-1.png) | ![In-Game 2](docs/screenshot-ingame-2.png) |

---

## Architektur

- **Clean-Room x86-64 → ARM64 Engine (`jit/`):** Register-gepinnter direkter ARM64-Dynarec (~89,9 % Live-Abdeckung inkl. ~22.000+ C++-EH/RAII-Funktionen über 32-Byte-`EH_DYNAREC_HEADER`-Adapter, Pass-2-VA-sortiertes Hardware-`BL`/`B`-Chaining von `473.231 / 560.833` Calls, Zero-`SeCpu`-Spill-Win64→AAPCS64-Direktwrapper für alle `vkd3d-proton`-D3D12-COM- & Win32/UCRT-Leaf-Aufrufe, gepinntes `GS_REG` für Win64-TEB/TLS und Smart-ARM64-TSO) kombiniert mit `iced-x86` + Cranelift (`cranelift-codegen`) als Fallback (`kcd2jit-v6`), in **beiden Modi**:
  1. **Vorgefertigte Clean-Room Lazy-JIT APK** (0 geliftete Spielsymbole, direkt über GitHub Releases installierbar; übersetzt x86-64-Funktionen direkt auf dem Gerät und speichert sie dauerhaft in `jit_cache/`).
  2. **Reproduzierbarer Self-Build-AOT-Pfad** (`./build.sh --aot "/pfad/zu/KingdomComeDeliverance2"`): kompiliert `WHGame.dll` & Engine-DLLs deiner eigenen PC-Kopie per Docker vorab in nativen ARM64-Maschinencode in deine private lokale APK — inklusive automatischem Lazy-JIT-Fallback für nicht vorab erfasste Funktionen.
- **Direct3D 12 → Vulkan + Echtes AMD FidelityFX FSR 3.1 (`gfx/` + `vkd3d-proton`):** Eigene DXGI-1.6-/D3D12-Win64-ABI-Brücke auf Android `arm64-v8a` `vkd3d-proton`, mit persistentem DXIL→SPIR-V-Shader-Cache (`vkd3d_cache/`), echtem **AMD FidelityFX FSR 3.1**-Upscaling direkt aus `Bin/Win64Shared/` deiner PC-Kopie (`Aus | FSR 3 Qualität 1,5× | Ausgewogen 1,7× | Leistung 2,0× | Ultra 3,0×`) und echtem `clock_nanosleep`-Frame-Pacer (`30 | 45 | 60 | Offen`).
- **On-Demand `Droid-Deck/Drivers` (`DD-Turnip-Emu`) + Eigene Vulkan-Treiber:**
  - Keine eingebetteten Mesa/Turnip-`.so`-Dateien in `jniLibs/` (hält die APK schlank bei ~18 MB, 16-KiB-Page-Size-konform und lizenzsauber).
  - Ein-Klick-Downloader/Updater im Launcher lädt die neueste `DD-Turnip-Emu-v*.zip` + `.sha256` von [Droid-Deck/Drivers](https://github.com/Droid-Deck/Drivers), prüft SHA-256 und bewahrt `meta.json`, `NOTICE` sowie `LICENSES/`.
  - Zusätzlich Import eigener Adrenotools-`.zip`- oder `arm64-v8a`-`.so`-Treiber über Android SAF (`Auto | Turnip | System | Benutzerdefiniert`).
  - Automatischer Pre-Flight-Check (`minApi` + ELF `PT_LOAD`-Alignment) und `.vk_boot_pending`-Crash-Guard mit automatischem Fallback auf System-Vulkan.
- **Audio, Steuerung, Spielstände & Lebenszyklus:**
  - FMOD Studio / WASAPI + XAudio-2.9-Master-Mixer über SDL3 AAudio (`48.0 kHz` Stereo, adaptive Queue, 0 Underruns).
  - Volle Hardware-Gamepad-Unterstützung (XInput Pad 0, getestet auf AYN Odin 3 / Xbox-Controller), Touch-to-Click in Menüs, Phantom-Gamepad-Filter (Xiaomi/POCO-sicher), Android Zurück → Pause (`VK_ESCAPE`) und optionales **Gyro-Zielen** (`Aus | Beim Zielen (L2/LT) | Immer an` + `0.5x–2.0x` Empfindlichkeit).
  - Frei zugängliche Spielstände unter `/sdcard/Android/media/ch.plum.kcd2/saves/` (mit `.nomedia`).
  - Isolierter `:game`-Prozess + `GameTaskService.onTaskRemoved()` für saubere Neustarts ohne „Beenden erzwingen“.
  - Zweisprachige Oberfläche (**Deutsch & Englisch**, automatisch passend zur Android-Systemsprache) inkl. **Log kopieren** und **Log für GitHub exportieren** via Android SAF.

---

## Option 1: Vorgefertigte Clean-Room Lazy-JIT APK installieren (ohne PC-Build)

1. Lade `KingdomComeDeliverance2-Android-Lazy-0.3.1.apk` (und prüfe `SHA256SUMS.txt`) aus den [GitHub Releases](https://github.com/zwaetschge/kingdom-come-deliverance-2-android/releases) herunter.
2. Installiere die APK auf deinem Android-`arm64-v8a`-Gerät (Android 10+ / API 29+, **mind. 12–16 GB RAM empfohlen**, 24 GB ideal; ~95 GB freier interner oder microSD-Speicher).
3. Starte **Kingdom Come: Deliverance II** und stelle deine eigene PC-Installation (~90 GB, mit `Bin/Win64MasterMasterSteamPGO/KingdomCome.exe`, `WHGame.dll`, `Bin/Win64Shared/`, `Engine/`, `Data/`, `Localization/`) bereit:
   - **Ordner wählen** (Android SAF),
   - **Datenpaket wählen (ZIP / ZIP64)**, oder
   - **Direkt per USB / microSD kopieren** nach:
     - Intern: `/sdcard/Android/data/ch.plum.kcd2/files/game/`
     - microSD: `/storage/<SD-UUID>/Android/data/ch.plum.kcd2/files/game/`
4. *(Empfohlen auf Qualcomm Adreno 6xx/7xx/8xx)* Tippe im Launcher auf **DD-Turnip laden**, um den aktuellen SHA-256-verifizierten `DD-Turnip-Emu`-Vulkan-Treiber zu installieren, und belasse **Vulkan-Treiber: Auto**. Auf Mali / Immortalis / Xclipse wählt `Auto` automatisch **System-Vulkan**.
5. Tippe auf **Spielen**. Hinweis: Beim ersten Start werden x86-64-Funktionen und Vulkan-PSOs in `jit_cache/` und `vkd3d_cache/` kompiliert; nachfolgende Starts sind deutlich schneller.

---

## Option 2: Eigene native ARM64-AOT-APK selbst bauen (Linux / WSL2 + Docker)

Mit dem Self-Build-AOT-Pfad kannst du aus deiner eigenen PC-Kopie vorab eine private native ARM64-AOT-APK (mit automatischem Lazy-JIT-Fallback) erstellen — für maximale CPU-Leistung und minimalen Erststart-Ruckler. **Bitte verbreite deine selbst gebaute AOT-APK niemals öffentlich.**

### Voraussetzungen
- Docker (Linux oder Windows mit WSL2 + Docker Desktop)
- Deine legal erworbene PC-Kopie von *Kingdom Come: Deliverance II*

### Build-Befehle

```bash
git clone https://github.com/zwaetschge/kingdom-come-deliverance-2-android.git
cd kingdom-come-deliverance-2-android

# Persönliche Self-Build-ARM64-AOT-APK erstellen (mit Lazy-JIT-Fallback):
./build.sh --aot "/pfad/zu/KingdomComeDeliverance2"

# Oder die 100 % Clean-Room Lazy-JIT APK selbst aus dem Quellcode bauen (ohne Spieldateien):
./build.sh --lazy
```

Die signierte, 16-KiB-ausgerichtete APK sowie `SHA256SUMS.txt` liegen anschließend in `out/`:
- `out/KingdomComeDeliverance2-Android-AOT-0.3.1.apk` (privater lokaler Build — nicht weitergeben)
- `out/KingdomComeDeliverance2-Android-Lazy-0.3.1.apk` (Clean-Room-Build)

### Optionale AOT-Parameter
- `--caps 0` *(Standard)*: ARMv8.0-A-Basiskompatibilität (läuft auf allen 64-Bit-Android-Geräten).
- `--caps 7`: Aktiviert ARMv8.2+-Erweiterungen für moderne Snapdragon-8-Gen-2/3/Elite-SoCs.
- `--tso 1` *(Standard ab v0.2.0)*: Smart-TSO-Speicherordnung (barrierefrei für Stack/TEB/`.rdata`, `LDAR`/`STLR` für schreibbare Globals & lockfreie Sync-Pfade).

---

## Systemanforderungen & Empfehlungen

- **SoC / GPU:** Qualcomm Snapdragon 8 Gen 2 / 8 Gen 3 / 8 Elite (Adreno 740 / 750 / 830 mit `DD-Turnip-Emu` oder System-Vulkan).
- **RAM:** **16–24 GB RAM** empfohlen (CryEngines Kutná-Hora-/Suchdol-Karte + DX12-Heaps + JIT-Cache erreichen mobil ca. 6–9 GB PSS). Geräte mit 8 GB RAM werden beim Laden der Spielwelt in der Regel durch Androids `lmkd` beendet.
- **Speicherplatz:** ~95 GB frei (microSD wird nativ über `getExternalFilesDirs` unterstützt).
- **Standard-Mobil-Einstellungen & verifizierte v0.3.1 Full-HD-Leistung & GPU-Entlastung (Odin 3, Snapdragon 8 Elite / Adreno 830, `DD-Turnip-Emu v1.5.0`):**
  - Standard: `720p (1280×720)`, Preset `Niedrig`, `30 FPS`-Limit für breite Gerätekompatibilität; auf Snapdragon-8-Elite-Handhelds einfach **`1080p (1920×1080)` + `FSR 3 Leistung (2,0×)` oder `FSR 3 Ultra (3,0×)` + `60 FPS`** wählen.
  - Live-3D-Open-World Trosecko in **Full HD `1920×1080` Niedrig (warmer `kcd2jit-v6`, `60 FPS`-Limit, `v0.3.1` Mobile-GPU-Entlastung):**
    - **1080p + FSR 3.1 Ultra (3,0×):** **Konstante `60,02 FPS`** (`min = p50 = p95 = p99 = max = 16,7 ms` über 125/125 Frames) bei **nahezu halbierter GPU-Auslastung (`55,9–56,6 %` statt `95–99,9 %` in `v0.3.0`)**, `cpu-1-0-0 = 78,7 °C` (`-19,7 °C`), `gpuss-0 = 80,7 °C` (`-6,9 °C`).
    - **1080p + FSR 3.1 Leistung (2,0×):** **Konstante `59,56 FPS`** (`min = p50 = p95 = p99 = 16,7 ms`, vorher `47,78 FPS`) bei nur **`75,0–78,5 %` GPU-Last** (`cpu-1-0-0 = 80,3 °C`).
    - **1080p Nativ (Aus):** **`33,20 FPS`** (`p50 = p95 = p99 = max = 33,3 ms`, vorher `23,78 FPS`).
  - Hauptmenü-CPU-Spitze bleibt bei `64,1 °C` (`-41,3 °C` ggü. `v0.1.1`).

---

## Lizenz & Rechtliches

Die Clean-Room-Kompatibilitätsschicht, der Launcher und alle Build-Werkzeuge in diesem Repository stehen unter der [MIT-Lizenz](LICENSE). Verwendete Open-Source-Drittkomponenten (`vkd3d-proton`, `SDL3`, `Cranelift`, `iced-x86`, `libadrenotools`, `stb_vorbis`) sind in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) dokumentiert.

*Kingdom Come: Deliverance II* und *CryEngine* sind Marken und urheberrechtlich geschützte Werke der Warhorse Studios s.r.o., Deep Silver / PLAION GmbH und Crytek GmbH. Dieses Projekt ist ein unabhängiges, inoffizielles Open-Source-Projekt ohne Verbindung zu den Rechteinhabern.
