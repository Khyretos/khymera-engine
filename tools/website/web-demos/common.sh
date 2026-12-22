# Shared by the web demo scripts (docs/DEPLOY_WEB.md). Nothing here names a machine, an address or a key: those come
# from the environment.
set -eu
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SRC=${SRC:-$(cd "$HERE/../../.." && pwd)}          # the repository
WORK=${WORK:?set WORK to a folder for builds and results (outside the repository)}
mkdir -p "$WORK"
EMSDK_IMAGE=${EMSDK_IMAGE:-emscripten/emsdk:7.0.1}
NGINX_IMAGE=${NGINX_IMAGE:-nginx/nginx-unprivileged:1.30.9-alpine@sha256:b21a4fb0c5ab736b3f6f6f268d1b99880a1e5b3d45bab58791280ec317aaa25d}   # as docs/website/Dockerfile
PLAYWRIGHT_IMAGE=${PLAYWRIGHT_IMAGE:-mcr.microsoft.com/playwright:v1.65.0-noble}
CPUS=${CPUS:-4}
MEMORY=${MEMORY:-16g}

# The site id of a game's target: starter_game is the template page, khy_demo the showcase.
site_id() { case $1 in starter_game) echo template ;; khy_demo) echo showcase ;; *) echo "${1//_/-}" ;; esac; }

# Run a command in the Emscripten image, the repository mounted at /src/khymera.
in_emsdk() {
    docker run --rm --cpus "$CPUS" --memory "$MEMORY" --memory-swap "$MEMORY" --user "$(id -u):$(id -g)" \
        -e HOME=/tmp -e EM_CACHE=/work/emcache ${EMSDK_TOOLS:+-v "$EMSDK_TOOLS:/work/tools:ro" -e EXTRA_PATH=/work/tools} \
        -v "$SRC:/src/khymera" -v "$WORK:/work/out" -v "$WORK/emcache:/work/emcache" ${SOUNDS:+-v "$SOUNDS:/work/sounds:ro"} -w /src/khymera \
        --entrypoint bash "$EMSDK_IMAGE" -c "export PATH=\${EXTRA_PATH:+\$EXTRA_PATH:}\$PATH; $1"
}

# Serve a folder (the site's web root) the way the site does: hardened nginx with the repository's configuration.
# serve NAME FOLDER [docker run options]
serve() {
    local name=$1 root=$2; shift 2
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker run -d --name "$name" --read-only --tmpfs /tmp:size=32m,mode=1777 --cap-drop ALL --security-opt no-new-privileges:true \
        --memory 256m -v "$SRC/docs/website/nginx.conf:/etc/nginx/conf.d/default.conf:ro" -v "$SRC/docs/website/nginx:/etc/nginx/kk:ro" \
        -v "$root:/usr/share/nginx/html:ro" "$@" "$NGINX_IMAGE" >/dev/null
    sleep 2
}

# Run a Playwright script in a container. PLAYWRIGHT_MODULES: a node_modules folder with playwright-core of the
# image's version (npm install playwright-core@1.65.0).
browser() {
    : "${PLAYWRIGHT_MODULES:?set PLAYWRIGHT_MODULES to a node_modules folder with playwright-core}"
    local script=$1 net=$2; shift 2
    docker run --rm --init --cpus "$CPUS" --memory 8g --ipc=host ${net:+--network "$net"} -e PWCORE=/pw/playwright-core ${GREP:+-e GREP="$GREP"} ${PLAY_TAP:+-e PLAY_TAP="$PLAY_TAP"} ${BROWSER:+-e BROWSER="$BROWSER"} ${PAGES:+-e PAGES="$PAGES"} ${QUERY:+-e QUERY="$QUERY"} \
        -v "$PLAYWRIGHT_MODULES:/pw:ro" -v "$HERE/$script:/t/$script:ro" -v "$WORK/results:/out" \
        "$PLAYWRIGHT_IMAGE" xvfb-run -a node "/t/$script" "$@"
}
