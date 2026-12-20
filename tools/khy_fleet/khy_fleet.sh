#!/usr/bin/env bash
# khy_fleet: roll official servers out to a list of machines (row 83, docs/SERVER_HOSTING.md "Server kit").
#
#   tools/khy_fleet/khy_fleet.sh build            make the khy-server image here (docker build)
#   tools/khy_fleet/khy_fleet.sh push [name...]   copy the image to each machine (docker save | ssh docker load)
#   tools/khy_fleet/khy_fleet.sh up [name...]     write its compose file and .env there, start it (or restart on the new image)
#   tools/khy_fleet/khy_fleet.sh down [name...]   stop it cleanly (players are told, files saved)
#   tools/khy_fleet/khy_fleet.sh status [name...] what runs there
#   tools/khy_fleet/khy_fleet.sh roll [name...]   push then up, one machine at a time (the rest keep serving)
#   tools/khy_fleet/khy_fleet.sh plan [name...]   print what up would do, without touching anything
#
# The fleet file: tools/khy_fleet/fleet.txt (KHY_FLEET_FILE overrides), see fleet.example.txt. No registry and no
# cloud account needed: the image travels over ssh. Nothing here holds an address or a secret; your fleet file does,
# and git ignores it.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
fleet="${KHY_FLEET_FILE:-$here/fleet.txt}"
image="${KHY_KIT_IMAGE:-khy-server}"
remote_dir="${KHY_FLEET_DIR:-khy-fleet}" # under the login's home on each machine
compose_dir="$repo/build-setup/docker/server"

die() { echo "khy_fleet: $*" >&2; exit 1; }

[[ $# -ge 1 ]] || { sed -n '2,14p' "${BASH_SOURCE[0]}"; exit 2; }
cmd="$1"; shift

settings=()
machines=()
read_fleet() {
    [[ -f "$fleet" ]] || die "no fleet file at $fleet (copy $here/fleet.example.txt to it)"
    local line
    while IFS= read -r line || [[ -n "$line" ]]; do
        line="${line%%#*}"
        line="$(echo "$line" | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//')"
        [[ -z "$line" ]] && continue
        if [[ "$line" =~ ^[A-Z_][A-Z0-9_]*= ]]; then
            settings+=("$line")
            continue
        fi
        read -r name target kind host extra <<<"$line"
        [[ -n "${host:-}" && -z "${extra:-}" ]] || die "fleet line '$line': expected <name> <ssh target> <kit|server|directory|relay> <public name>"
        case "$kind" in kit|server|directory|relay) ;; *) die "fleet line '$line': '$kind' is not kit, server, directory or relay" ;; esac
        [[ "$name" =~ ^[A-Za-z0-9_-]+$ ]] || die "fleet line '$line': name '$name' may only have letters, digits, - and _"
        machines+=("$name $target $kind $host")
    done <"$fleet"
    [[ ${#machines[@]} -gt 0 ]] || die "the fleet file lists no machines"
}

chosen() { # the machines named on the command line (all when none)
    local m want found
    if [[ $# -eq 0 ]]; then printf '%s\n' "${machines[@]}"; return; fi
    for want in "$@"; do
        found=0
        for m in "${machines[@]}"; do [[ "${m%% *}" == "$want" ]] && { echo "$m"; found=1; }; done
        [[ $found -eq 1 ]] || die "no machine '$want' in $fleet"
    done
}

# The compose file a machine runs: the kit as it is, or one service of it pointed at the fleet's directory and relay.
compose_for() {
    local kind="$1"
    case "$kind" in
    kit) cat "$compose_dir/docker-compose.kit.yml" ;;
    server) cat <<YML
services:
  folders: # ./data owned by the image's user (Docker would make it as root, and nothing could save)
    image: \${KHY_KIT_IMAGE:-khy-server}
    user: root
    entrypoint: [ "sh", "-c", "chown khy:khy /d" ]
    volumes: [ "./data:/d" ]
    restart: "no"
  server:
    image: \${KHY_KIT_IMAGE:-khy-server}
    container_name: khy-fleet-server
    depends_on: { folders: { condition: service_completed_successfully } }
    ports: [ "27960:27960/udp", "27960:27960/tcp" ]
    volumes: [ "./data:/data" ]
    environment:
      KHY_SERVER_NAME: \${KHY_KIT_NAME:-Khymera server}
      KHY_SERVER_GAME: \${KHY_KIT_GAME:-khy}
      KHY_SERVER_PASSWORD: \${KHY_KIT_PASSWORD:-}
      KHY_SERVER_MAX_PLAYERS: \${KHY_KIT_MAX_PLAYERS:-16}
      KHY_SERVER_ROLES: \${KHY_KIT_ROLES:-players,leaderboard}
      KHY_SERVER_PUBLIC: "true"
      KHY_SERVER_DIRECTORIES: \${KHY_FLEET_DIRECTORY:-}
      KHY_SERVER_RELAY: \${KHY_FLEET_RELAY:-}
    stdin_open: true
    tty: true
    restart: unless-stopped
    stop_grace_period: 15s
YML
    ;;
    directory) cat <<YML
services:
  folders: # ./data owned by the image's user (Docker would make it as root, and nothing could save)
    image: \${KHY_KIT_IMAGE:-khy-server}
    user: root
    entrypoint: [ "sh", "-c", "chown khy:khy /d" ]
    volumes: [ "./data:/d" ]
    restart: "no"
  directory:
    image: \${KHY_KIT_IMAGE:-khy-server}
    container_name: khy-fleet-directory
    depends_on: { folders: { condition: service_completed_successfully } }
    ports: [ "27950:27950/udp", "27950:27950/tcp" ]
    volumes: [ "./data:/data" ]
    environment:
      KHY_SERVER_NAME: \${KHY_KIT_LIST_NAME:-Server list}
      KHY_SERVER_ROLES: "directory"
      KHY_SERVER_DIRECTORY_HOST: \${KHY_KIT_HOST}
    restart: unless-stopped
YML
    ;;
    relay) cat <<YML
services:
  folders: # ./data owned by the image's user (Docker would make it as root, and nothing could save)
    image: \${KHY_KIT_IMAGE:-khy-server}
    user: root
    entrypoint: [ "sh", "-c", "chown khy:khy /d" ]
    volumes: [ "./data:/d" ]
    restart: "no"
  relay:
    image: \${KHY_KIT_IMAGE:-khy-server}
    container_name: khy-fleet-relay
    depends_on: { folders: { condition: service_completed_successfully } }
    ports: [ "27970-28034:27970-28034/udp", "27970:27970/tcp" ]
    volumes: [ "./data:/data" ]
    environment:
      KHY_SERVER_NAME: \${KHY_KIT_RELAY_NAME:-Relay}
      KHY_SERVER_ROLES: "relay"
    restart: unless-stopped
YML
    ;;
    esac
}

env_for() { # the .env a machine gets: the fleet's settings, then its own public name and the image
    local host="$1" s
    for s in "${settings[@]}"; do echo "$s"; done
    echo "KHY_KIT_HOST=$host"
    echo "KHY_KIT_IMAGE=$image"
}

on() { ssh -o BatchMode=yes "$1" "${@:2}"; }

up_one() {
    local name="$1" target="$2" kind="$3" host="$4"
    echo "== $name ($kind on $target)"
    on "$target" "mkdir -p '$remote_dir/$name'"
    compose_for "$kind" | on "$target" "cat > '$remote_dir/$name/compose.yml'"
    env_for "$host" | on "$target" "umask 077; cat > '$remote_dir/$name/.env'"
    on "$target" "cd '$remote_dir/$name' && docker compose -f compose.yml up -d --no-build && docker compose -f compose.yml ps"
}

push_one() {
    local name="$1" target="$2"
    echo "== $name: image $image -> $target"
    docker image inspect "$image" >/dev/null 2>&1 || die "no image '$image' here: run '$0 build' first"
    docker save "$image" | gzip -1 | on "$target" "gunzip | docker load"
}

read_fleet
case "$cmd" in
build) docker build -f "$compose_dir/Dockerfile" -t "$image" "$repo" ;;
push | up | down | status | roll | plan)
    while read -r name target kind host <&3; do
        case "$cmd" in
        push) push_one "$name" "$target" ;;
        up) up_one "$name" "$target" "$kind" "$host" ;;
        roll) push_one "$name" "$target"; up_one "$name" "$target" "$kind" "$host" ;;
        down) echo "== $name"; on "$target" "cd '$remote_dir/$name' && docker compose -f compose.yml down" ;;
        status) echo "== $name"; on "$target" "cd '$remote_dir/$name' 2>/dev/null && docker compose -f compose.yml ps || echo 'not set up'" ;;
        plan)
            echo "== $name: $kind on $target as $host -> ~/$remote_dir/$name"
            echo "-- compose.yml"; compose_for "$kind"
            echo "-- .env"; env_for "$host" | sed -e 's/^\(KHY_KIT_PASSWORD=\).\+/\1(set)/'
            ;;
        esac
    done 3< <(chosen "$@") # ssh reads stdin: the list comes on its own descriptor
    ;;
*) die "unknown command '$cmd' (build, push, up, down, status, roll, plan)" ;;
esac
