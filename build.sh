#!/usr/bin/env bash
# Dual-Mode reproducible Android APK builder for Kingdom Come: Deliverance II:
#   ./build.sh --lazy                                 (Clean-Room Lazy JIT APK, zero PC game files required)
#   ./build.sh --aot "/path/to/KingdomComeDeliverance2" [--caps 0|7] [--tso 3]
#                                                     (Self-Build ARM64 AOT APK + Lazy-JIT fallback from your PC copy)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
IMAGE="${KCD2_DOCKER_IMAGE:-kcd2-build:1}"
MODE="lazy"
GAMEDIR=""
AOT_CAPS="${KCD2_AOT_CAPS:-0}"
AOT_TSO="${KCD2_AOT_TSO:-3}"
VERSION="${KCD2_VERSION:-0.1.1}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --lazy) MODE="lazy"; shift ;;
    --aot)  MODE="aot"; GAMEDIR="${2:-}"; shift 2 ;;
    --caps) AOT_CAPS="${2:-0}"; shift 2 ;;
    --tso)  AOT_TSO="${2:-3}"; shift 2 ;;
    -h|--help)
      echo "Usage:"
      echo "  ./build.sh --lazy                                           Build Clean-Room Lazy-JIT APK (zero PC game files)"
      echo "  ./build.sh --aot \"/path/to/KingdomComeDeliverance2\" [--caps 0|7] [--tso 3]  Build Self-Build ARM64 AOT APK"
      exit 0 ;;
    *)
      if [ -d "$1" ] || [ -f "$1" ]; then MODE="aot"; GAMEDIR="$1"; shift
      else echo "Unknown argument: $1" >&2; exit 2; fi ;;
  esac
done

if [ "$MODE" = "aot" ] && [ -z "$GAMEDIR" ]; then
  echo "ERROR: --aot requires path to your Kingdom Come: Deliverance II PC folder or WHGame.dll" >&2
  exit 1
fi

if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
  echo "[build] Building Docker image $IMAGE..."
  docker build -t "$IMAGE" -f "$ROOT/docker/Dockerfile" "$ROOT"
fi

bash "$ROOT/tools/fetch_deps.sh"

cleanup_aot() {
  rm -rf "$ROOT/android/app/src/main/assets/aot"
}
trap cleanup_aot EXIT

DOCKER_MOUNTS=(-v "$ROOT:/w")
AOT_ARG=""
if [ "$MODE" = "aot" ]; then
  if [ -d "$GAMEDIR" ]; then
    DOCKER_MOUNTS+=(-v "$(cd "$GAMEDIR" && pwd):/game:ro")
    AOT_ARG="/game"
  else
    DOCKER_MOUNTS+=(-v "$(cd "$(dirname "$GAMEDIR")" && pwd):/game:ro")
    AOT_ARG="/game/$(basename "$GAMEDIR")"
  fi
fi

docker run --rm "${DOCKER_MOUNTS[@]}" \
  -e KCD2_BUILD_AOT="$AOT_ARG" \
  -e KCD2_AOT_CAPS="$AOT_CAPS" \
  -e KCD2_AOT_TSO="$AOT_TSO" \
  -e KCD2_VERSION="$VERSION" \
  "$IMAGE" bash -c '
  set -euo pipefail
  NDK=$(ls -d /sdk/ndk/* | head -n 1)
  STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
  NM="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-nm"
  OBJDUMP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-objdump"

  python3 /w/tools/patch_vkd3d_android.py

  if [ ! -f /w/build/vkd3d-android-inst/lib/libvkd3d-proton-d3d12core.so ]; then
    meson setup /w/build/vkd3d-android /w/third_party/vkd3d-proton \
      --cross-file /w/tools/meson-android-arm64.txt \
      --prefix /w/build/vkd3d-android-inst \
      -Dbuildtype=release -Denable_tests=false -Denable_extras=false
  fi
  ninja -C /w/build/vkd3d-android install

  cd /w/jit
  CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang" \
  AR_aarch64_linux_android="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar" \
  cargo build --release --lib --target aarch64-linux-android

  rm -rf /w/android/app/src/main/assets/aot
  export KCD2_LAZY_JIT=1
  APK_LABEL="Lazy"
  if [ -n "${KCD2_BUILD_AOT:-}" ]; then
    echo "[build] Compiling local ARM64 AOT bundle from ${KCD2_BUILD_AOT} (caps=${KCD2_AOT_CAPS} tso=${KCD2_AOT_TSO})..."
    cargo build --release --bin kcd2-aot
    mkdir -p /w/android/app/src/main/assets/aot
    /w/jit/target/release/kcd2-aot "${KCD2_BUILD_AOT}" /w/android/app/src/main/assets/aot \
      --caps "${KCD2_AOT_CAPS}" --tso "${KCD2_AOT_TSO}"
    export KCD2_LAZY_JIT=0
    APK_LABEL="AOT"
  fi

  cmake -S /w/android/native -B "/w/build/android-native" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 \
    -DCMAKE_BUILD_TYPE=Release \
    -DW64_LAZY_JIT=ON
  cmake --build "/w/build/android-native" -j"$(nproc)"

  JNI=/w/android/app/src/main/jniLibs/arm64-v8a
  rm -rf "$JNI" && mkdir -p "$JNI"
  cp "/w/build/android-native/libmain.so" "$JNI/"
  cp "/w/build/android-native/sdl3/libSDL3.so" "$JNI/"
  cp /w/build/vkd3d-android-inst/lib/libvkd3d-proton-d3d12.so "$JNI/"
  cp /w/build/vkd3d-android-inst/lib/libvkd3d-proton-d3d12core.so "$JNI/"
  for h in libfile_redirect_hook.so libgsl_alloc_hook.so libhook_impl.so libmain_hook.so; do
    f=$(find "/w/build/android-native" -name "$h" | head -n 1)
    [ -n "$f" ] && cp "$f" "$JNI/"
  done
  for so in "$JNI"/*.so; do "$STRIP" --strip-unneeded "$so"; done

  # Clean-room & ARMv8.0-A baseline verification gate
  LIFTED=$("$NM" -D "$JNI/libmain.so" 2>/dev/null | grep -cE "sub_14|sub_18|fn_14|fn_18" || true)
  echo "[gate] lifted symbols in libmain.so: $LIFTED"
  if [ "$LIFTED" -ne 0 ]; then
    echo "ERROR: lifted symbols found in clean-room libmain.so!" >&2
    exit 1
  fi
  for check_so in "$JNI/libmain.so" "$JNI/libvkd3d-proton-d3d12.so" "$JNI/libvkd3d-proton-d3d12core.so"; do
    BAD=$("$OBJDUMP" -d "$check_so" | grep -cE "\b(ldapur|stlur)\b" || true)
    if [ "$BAD" -ne 0 ]; then
      echo "ERROR: ARMv8.2 LRCPC2 instructions found in $check_so ($BAD)" >&2
      exit 1
    fi
  done

  python3 /w/tools/make_icon.py

  mkdir -p /w/work /w/out
  KS="${KCD2_KEYSTORE:-/w/work/release.keystore}"
  KS_PASS="${KCD2_KEYSTORE_PASSWORD:-kcd2androidrelease}"
  KS_ALIAS="${KCD2_KEY_ALIAS:-kcd2android}"
  if [ ! -f "$KS" ]; then
    keytool -genkeypair -v -keystore "$KS" -alias "$KS_ALIAS" -keyalg RSA -keysize 2048 -validity 10000 \
      -storepass "$KS_PASS" -keypass "$KS_PASS" -dname "CN=KCD2Android, OU=Port, O=Plum, C=CH"
  fi
  export ANDROID_HOME=/sdk ANDROID_SDK_ROOT=/sdk
  export KCD2_KEYSTORE="$KS" KCD2_KEYSTORE_PASSWORD="$KS_PASS" KCD2_KEY_ALIAS="$KS_ALIAS" KCD2_KEY_PASSWORD="$KS_PASS"
  cd /w/android
  ./gradlew --no-daemon assembleRelease
  rm -rf /w/android/app/src/main/assets/aot

  RAW=/w/android/app/build/outputs/apk/release/app-release.apk
  ALN="/w/out/kcd2-${APK_LABEL}-aligned.apk"
  OUT="/w/out/KingdomComeDeliverance2-Android-${APK_LABEL}-${KCD2_VERSION}.apk"
  /sdk/build-tools/35.0.0/zipalign -f -P 16 4 "$RAW" "$ALN"
  /sdk/build-tools/35.0.0/apksigner sign \
    --ks "$KS" --ks-key-alias "$KS_ALIAS" --ks-pass "pass:$KS_PASS" --key-pass "pass:$KS_PASS" \
    --min-sdk-version 24 \
    --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled true --v4-signing-enabled false \
    --out "$OUT" "$ALN"
  rm -f "$ALN" "$OUT.idsig"
  /sdk/build-tools/35.0.0/apksigner verify --verbose "$OUT"
  /sdk/build-tools/35.0.0/zipalign -c -P 16 4 "$OUT"
  (cd /w/out && sha256sum "$(basename "$OUT")" > SHA256SUMS.txt)
  ls -lh "$OUT"
'
