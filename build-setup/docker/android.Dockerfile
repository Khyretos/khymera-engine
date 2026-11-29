# Android (arm64-v8a) build environment for KHY: NDK r29, the SDK's
# command-line tools (build-tools 35, platform 35), a JDK, CMake.
# `docker compose -f build-setup/docker-compose.yml run --rm android` builds the engine and every game, then
# packs them into dist/android/khy-demos.apk (build-setup/android/build_apk.py,
# docs/ANDROID.md). FEMFX stays off on ARM until its SIMDe port.
FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        cmake ninja-build git ca-certificates curl unzip python3 python3-yaml openjdk-17-jdk-headless \
    && rm -rf /var/lib/apt/lists/*

# renovate: datasource=github-tags depName=android/ndk versioning=loose
ARG NDK_VERSION=r29
RUN curl -fsSL -o /tmp/ndk.zip https://dl.google.com/android/repository/android-ndk-${NDK_VERSION}-linux.zip \
    && unzip -q /tmp/ndk.zip -d /opt && rm /tmp/ndk.zip
ENV ANDROID_NDK_HOME=/opt/android-ndk-${NDK_VERSION}

ENV ANDROID_HOME=/opt/android-sdk
RUN curl -fsSL -o /tmp/clt.zip https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip \
    && mkdir -p $ANDROID_HOME/cmdline-tools && unzip -q /tmp/clt.zip -d $ANDROID_HOME/cmdline-tools \
    && mv $ANDROID_HOME/cmdline-tools/cmdline-tools $ANDROID_HOME/cmdline-tools/latest && rm /tmp/clt.zip \
    && yes | $ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager --licenses > /dev/null \
    && $ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager "platforms;android-35" "platforms;android-36" "build-tools;36.0.0" > /dev/null

# bundletool (Apache-2.0): Google Play bundles, build-setup/android/build_apk.py --store.
# renovate: datasource=github-releases depName=google/bundletool
ARG BUNDLETOOL_VERSION=1.18.3
RUN mkdir -p /opt/bundletool && curl -fsSL -o /opt/bundletool/bundletool-all-${BUNDLETOOL_VERSION}.jar \
        https://github.com/google/bundletool/releases/download/${BUNDLETOOL_VERSION}/bundletool-all-${BUNDLETOOL_VERSION}.jar \
    && echo "a099cfa1543f55593bc2ed16a70a7c67fe54b1747bb7301f37fdfd6d91028e29  /opt/bundletool/bundletool-all-${BUNDLETOOL_VERSION}.jar" | sha256sum -c -

WORKDIR /src
ENTRYPOINT ["/src/build-setup/docker/build.sh"]
CMD ["android"]
