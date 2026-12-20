# khy_server in a small image (docs/SERVER_HOSTING.md "Docker"): no GPU,
# no X, just the server and the few libraries it links.
#
#   docker compose -f build-setup/docker/server/docker-compose.yml up -d
#   docker build -f build-setup/docker/server/Dockerfile -t khy-server .     (from the repo root)
#
# Settings: /data/server.json, or KHY_SERVER_* variables. Saves, the access
# list and leaderboards live in /data/save. For the physics role, mount the
# scenes and the asset packs (KHY_ASSETS_DIR); they are never in the image.

FROM ubuntu:24.04 AS build
ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates pkg-config \
        libvulkan-dev glslang-tools \
        libdrm-dev libxkbcommon-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
        libxi-dev libxinerama-dev libxss-dev libxtst-dev libwayland-dev wayland-protocols libegl-dev \
        libfreetype-dev libudev-dev libdbus-1-dev libpq-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -S . -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DKHY_ENABLE_NET=ON -DKHY_ENABLE_JOLT=ON -DKHY_ENABLE_FEMFX=OFF \
        -DKHY_ENABLE_TESTS=OFF -DKHY_ENABLE_BENCHMARKS=OFF -DENGINE_HEADLESS_TEST=OFF \
        -DKHY_ENABLE_VALIDATION=OFF -DKHY_ENABLE_POSTGRES=ON -DKHY_ENABLE_VALKEY=ON \
    && cmake --build /build --target khy_server \
    && mkdir -p /out/lib \
    && cp /build/bin/tools/khy_server /src/LICENSE /out/ \
    && tools/packaging/third_party_licenses.sh --platform linux --deps /build/_deps > /out/THIRD_PARTY_LICENSES.txt \
    && ldd /build/bin/tools/khy_server | awk '$3 ~ /^\/build\// { print $3 }' | xargs -r -I{} cp -L {} /out/lib/ \
    && { test -n "$(ls /out/lib)" || { echo "no shared libraries found for khy_server (bin/lib, RUNPATH \$ORIGIN/../lib)"; exit 1; }; }

FROM ubuntu:24.04
ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends libfreetype6 libpq5 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --create-home --home-dir /data khy
COPY --from=build /out/khy_server /opt/khy/khy_server
COPY --from=build /out/lib/ /opt/khy/lib/
# The licences of everything above (docs/DEPENDENCIES.md); libpq and
# FreeType bring theirs in /usr/share/doc.
COPY --from=build /out/LICENSE /out/THIRD_PARTY_LICENSES.txt /opt/khy/
ENV LD_LIBRARY_PATH=/opt/khy/lib
USER khy
WORKDIR /data
VOLUME ["/data"]
# The game (players join here); the directory and relay roles, when a server has them.
EXPOSE 27960/udp 27950/udp 27970-28034/udp
ENTRYPOINT ["/opt/khy/khy_server"]
