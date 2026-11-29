#!/usr/bin/env bash
# Voice chat end to end on one PC (docs/NETWORKING.md "Voice", PF2d): two
# copies of a game over localhost. The host sends a tone instead of the
# microphone (KHY_VOICE_TONE, 1 s on, 1 s off), the client joins and must
# play what arrives. Both print their counts when they quit
# ("Voice chat: sent S frames, played P, ...; cleaned C").
#
#   tools/benchmarks/voice_loopback.sh [BIN_DIR] [GAME] [SECONDS]
#       BIN_DIR: the folder with the games (default build-release/bin/games in the repository)
#       GAME: an executable in BIN_DIR with voice chat (default khy_demo;
#             a bare KHY_NET tennis run has no walker of its own sending a
#             position, so its proximity voice reaches nobody, before PF2d too)
#       SECONDS: how long the client listens (default 20)
#   Extra environment (KHY_VOICE_THREAD=0, KHY_VOICE_GATE=0, ...) goes to both.
#
# Passes when the client played at least a third of what the host sent
# (the tone is on half the time; a slow software GPU still keeps up) and
# the host sent anything at all.
set -uo pipefail
case "${1:-}" in -h|--help) sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'; exit 0;; esac
BIN=$(cd "${1:-$(dirname "$0")/../../build-release/bin/games}" 2>/dev/null && pwd) || { echo "no such folder: ${1:-build-release/bin/games} (pass BIN_DIR)"; exit 2; }
GAME=${2:-khy_demo}
SECS=${3:-20}
PORT=${VOICE_LOOPBACK_PORT:-27991}
OUT=$(mktemp -d)
cd "$BIN" || exit 1
common=(KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_WINDOW=320x180)

env "${common[@]}" KHY_NET="host:$PORT" KHY_VOICE_TONE=440 timeout $((SECS + 15)) "./$GAME" > "$OUT/host.log" 2>&1 &
host=$!
sleep 5 # the host is listening before the client knocks
env "${common[@]}" KHY_NET="join:127.0.0.1:$PORT" timeout "$SECS" "./$GAME" > "$OUT/client.log" 2>&1
# timeout ends the client with SIGTERM; games quit cleanly on it and log their counts.
kill -TERM "$host" 2>/dev/null
wait "$host" 2>/dev/null

sent=$(grep -o 'sent [0-9]* frames' "$OUT/host.log" | tail -1 | grep -o '[0-9]*')
played=$(grep -o 'played [0-9]*' "$OUT/client.log" | tail -1 | grep -o '[0-9]*')
grep -h "Voice" "$OUT/host.log" | sed 's/^/host:   /' | tail -4
grep -h "Voice" "$OUT/client.log" | sed 's/^/client: /' | tail -4
echo "logs: $OUT"
if [ -n "${sent:-}" ] && [ -n "${played:-}" ] && [ "$sent" -gt 0 ] && [ $((played * 3)) -ge "$sent" ]; then
    echo "PASS: host sent $sent frames, client played $played"
    exit 0
fi
echo "FAIL: host sent ${sent:-?} frames, client played ${played:-?}"
exit 1
