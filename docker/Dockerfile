FROM rust:bookworm

ENV DEBIAN_FRONTEND=noninteractive
ENV ANDROID_HOME=/sdk
ENV ANDROID_SDK=/sdk
ENV PATH=/opt/cargo/bin:/sdk/cmdline-tools/latest/bin:/sdk/platform-tools:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential clang cmake ninja-build pkg-config git curl unzip xz-utils \
    python3 python3-pip openjdk-17-jdk-headless mingw-w64-tools zstd glslang-tools \
    libx11-dev libxext-dev libvulkan-dev \
    && ln -sf /usr/bin/x86_64-w64-mingw32-widl /usr/local/bin/widl \
    && pip3 install --break-system-packages --no-cache-dir "meson>=1.7" \
    && rm -rf /var/lib/apt/lists/*

RUN rustup target add aarch64-linux-android

RUN mkdir -p /sdk/cmdline-tools && \
    curl -fsSL https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip -o /tmp/cmd.zip && \
    unzip -q /tmp/cmd.zip -d /sdk/cmdline-tools && \
    mv /sdk/cmdline-tools/cmdline-tools /sdk/cmdline-tools/latest && \
    rm /tmp/cmd.zip && \
    yes | sdkmanager --licenses >/dev/null 2>&1 || true && \
    sdkmanager "platforms;android-35" "build-tools;35.0.0" "ndk;27.3.13750724"

WORKDIR /w
