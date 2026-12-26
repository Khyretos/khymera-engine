#!/usr/bin/env bash
# test_publish.sh: publish.sh against a real reverse proxy on this machine: a good site goes live, a broken one and one
# that stops are taken back, and the proxy's own name for the site (which no compose file has) survives each time.
# Needs docker and NGINX_IMAGE, any unprivileged nginx. Everything it makes is named publish-test and is removed again.
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); T=publish-test
NGINX_IMAGE=${NGINX_IMAGE:-$(sed -nE 's/^FROM (nginx\/nginx-unprivileged[^ ]*).*/\1/p' "$HERE/../../docs/website/Dockerfile")}
DIR=$(mktemp -d)
clean() {
    docker rm -f "$T" "$T-proxy" >/dev/null 2>&1 || true
    docker network rm "$T" >/dev/null 2>&1 || true
    docker images -q "$T" | sort -u | xargs -r docker rmi -f >/dev/null 2>&1 || true
    rm -rf "$DIR"
}
trap clean EXIT
clean; mkdir -p "$DIR"
image() { printf 'FROM %s\n%s\n' "$NGINX_IMAGE" "$2" | docker build -q -t "$T:$1" - >/dev/null; }
page() { echo "RUN mkdir -p /usr/share/nginx/html/demos && echo $1 | tee /usr/share/nginx/html/demos/index.html > /usr/share/nginx/html/index.html"; }
image one "USER root
$(page one)
USER 101"
image two "USER root
$(page two)
USER 101"
image broken "USER root
RUN rm -r /usr/share/nginx/html/*
USER 101"
image stops 'CMD ["false"]'
docker tag "$T:one" "$T:latest"
cat > "$DIR/compose.yml" <<Y
services:
  website:
    image: $T
    container_name: $T
    networks: [proxy]
networks:
  proxy: { external: true, name: $T }
Y
cat > "$DIR/proxy.conf" <<Y
server { listen 8080; resolver 127.0.0.11 valid=1s; location / { set \$site old-name; proxy_pass http://\$site:8080; } }
Y
chmod 755 "$DIR"; chmod 644 "$DIR/proxy.conf"
docker network create "$T" >/dev/null
(cd "$DIR" && docker compose up -d --no-build 2>/dev/null)
docker network disconnect "$T" "$T"; docker network connect --alias website --alias old-name "$T" "$T"
docker run -d --name "$T-proxy" --network "$T" -p 127.0.0.1::8080 -v "$DIR/proxy.conf:/etc/nginx/conf.d/default.conf:ro" "$NGINX_IMAGE" >/dev/null
SITE_ADDRESS=http://$(docker port "$T-proxy" 8080 | head -1)
export SITE_ADDRESS COMPOSE_DIR=$DIR CONTAINER=$T SITE_IMAGE=$T CHECK_PATHS='/ /demos/' CHECK_SECONDS=8
failed=0
# expect WHAT EXIT PAGE IMAGE NAME: publishing IMAGE exits with EXIT and leaves PAGE on the public address.
expect() {
    local code=0 page
    "$HERE/publish.sh" "$4" "$5" > "$DIR/log" 2>&1 || code=$?
    page=$(curl -s "$SITE_ADDRESS/demos/")
    if [ "$code" = "$2" ] && [ "$page" = "$3" ]; then echo "ok: $1"; else echo "FAILED: $1 (exit $code, page '$page')"; cat "$DIR/log"; failed=1; fi
}
expect 'a good site goes live' 0 two "$T:two" good
expect 'a site without its pages is taken back' 1 two "$T:broken" bad
expect 'a site that stops is taken back' 1 two "$T:stops" dead
expect 'an image that does not exist changes nothing' 1 two "$T:none" none
docker network disconnect "$T" "$T"
expect 'a site that was down before is left alone' 1 "$(curl -s "$SITE_ADDRESS/demos/")" "$T:one" down
[ "$(docker inspect --format '{{.Config.Image}}' "$T")" = "$T" ] && [ "$(docker inspect --format '{{.Image}}' "$T")" = "$(docker image inspect --format '{{.Id}}' "$T:two")" ] || { echo 'FAILED: another site runs'; failed=1; }
exit $failed
