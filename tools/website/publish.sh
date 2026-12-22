#!/usr/bin/env bash
# publish.sh IMAGE NAME: on the server, put IMAGE live as the website, and put the old one back by itself when the site's
# public address doesn't answer afterwards (docs/DEPLOY_WEB.md "Publish").
#   SITE_ADDRESS   the public address, such as https://example.org; asked before and after, through the reverse proxy
#   COMPOSE_DIR    the folder with the site's compose file (docs/website/docker-compose.server.example.yml)
#   CONTAINER      the site's container (khy-website); COMPOSE_SERVICE its service (website)
#   SITE_IMAGE     the image the compose file names (khy-website); the old one stays as SITE_IMAGE:before-NAME
#   CHECK_PATHS    what must answer 200 ("/ /demos/ /docs/ /download/"); CHECK_SECONDS how long it may take (40)
# Exits 0 when the new site answers, 1 when nothing was changed or the old site is back, 2 when that one doesn't answer
# either. Each network name the old container had is given to the new one, also one that only docker knew about.
set -euo pipefail
IMAGE=${1:?publish.sh IMAGE NAME}; NAME=${2:?publish.sh IMAGE NAME}
: "${SITE_ADDRESS:?set SITE_ADDRESS}" "${COMPOSE_DIR:?set COMPOSE_DIR}"
CONTAINER=${CONTAINER:-khy-website}; SERVICE=${COMPOSE_SERVICE:-website}; SITE_IMAGE=${SITE_IMAGE:-khy-website}
CHECK_PATHS=${CHECK_PATHS:-/ /demos/ /docs/ /download/}; CHECK_SECONDS=${CHECK_SECONDS:-40}

# One line for each network of the container: its name, then the container's names on it (never its id).
names() {
    docker inspect --format '{{range $n, $v := .NetworkSettings.Networks}}{{$n}}{{range $v.Aliases}} {{.}}{{end}}{{"\n"}}{{end}}' "$CONTAINER" \
        | sed -E 's/ [0-9a-f]{12}( |$)/\1/g; /^$/d'
}

# Does every path answer 200 at the public address, within CHECK_SECONDS? Names the ones that don't.
answers() {
    local end=$((SECONDS + CHECK_SECONDS)) path code bad
    while :; do
        bad=
        for path in $CHECK_PATHS; do
            code=$(curl -sS -o /dev/null -m 10 -w '%{http_code}' "$SITE_ADDRESS$path" 2>/dev/null) || true
            [ "$code" = 200 ] || bad="$bad $path=$code"
        done
        [ -n "$bad" ] || return 0
        [ "$SECONDS" -lt "$end" ] || { echo "no answer:$bad"; return 1; }
        sleep 2
    done
}

# Make the container anew from the image $1, with the network names of the old one.
serve_image() {
    local net wanted have name all args
    docker tag "$1" "$SITE_IMAGE:latest" || return 1
    (cd "$COMPOSE_DIR" && docker compose up -d --no-build --no-deps --force-recreate "$SERVICE") || return 1
    while read -r net wanted; do
        have=" $(names | sed -n "s/^$net //p") "
        for name in $wanted; do
            case $have in *" $name "*) continue ;; esac
            echo "the compose file lacks the name $name on $net: given by hand"
            args=(); for all in $wanted; do args+=(--alias "$all"); done
            docker network disconnect "$net" "$CONTAINER" 2>/dev/null || true
            docker network connect "${args[@]}" "$net" "$CONTAINER" || return 1
            break
        done
    done <<< "$NAMES"
}

new=$(docker image inspect --format '{{.Id}}' "$IMAGE")
old=$(docker inspect --format '{{.Image}}' "$CONTAINER")
NAMES=$(names)
answers || { echo "the site doesn't answer now, before anything changed: nothing done"; exit 1; }
docker tag "$old" "$SITE_IMAGE:before-$NAME"
docker tag "$new" "$SITE_IMAGE:$NAME"
if serve_image "$new" && answers; then
    echo "live: $SITE_IMAGE:$NAME (the old one: $SITE_IMAGE:before-$NAME)"
    exit 0
fi
echo "the new site doesn't answer at $SITE_ADDRESS: putting the old one back"
if serve_image "$old" && answers; then
    echo "the old site is back"
    exit 1
fi
echo "THE OLD SITE DOESN'T ANSWER EITHER: look at the container and the reverse proxy"
exit 2
