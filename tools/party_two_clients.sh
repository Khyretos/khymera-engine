#!/usr/bin/env bash
# Two Party clients on one machine, headless (the b37 2-client film failed: the guest's track was empty). A host and a guest play
# Obstacle Dash with the autopilot; the guest's log must say it draws the other beans ("party: net: ... N remote drawn").
# Usage: tools/party_two_clients.sh [build dir (default build)] [seconds to run (default 100; frames are not counted: the host waits for the guest at the start)]
# Needs xvfb-run; on a machine without a GPU: VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json.
set -u
BUILD=${1:-build}
SECONDS_TO_RUN=${2:-100}
BIN=$BUILD/bin/games/party
[ -x "$BIN" ] || BIN=$BUILD/bin/party
LOG=${TMPDIR:-/tmp}/party2c.$$
mkdir -p "$LOG"
common="${PARTY_ENV:-} KHY_FIXED_DT=0.0166667 KHY_PARTY_AUTOPILOT=1 KHY_PARTY_GAME=obstacle KHY_PARTY_LOBBY=0"
env $common KHY_NET=host KHY_NET_NAME=Host timeout $SECONDS_TO_RUN xvfb-run -a "$BIN" > "$LOG/host.log" 2>&1 &
HOST=$!
sleep 4
env $common ${GUEST_SHOTS:+KHY_SHOTS=$GUEST_SHOTS} KHY_NET=join:127.0.0.1 KHY_NET_NAME=Guest timeout $((SECONDS_TO_RUN - 4)) xvfb-run -a "$BIN" > "$LOG/guest.log" 2>&1 &
GUEST=$!
wait $HOST $GUEST
for who in host guest; do
    n=$(grep -c "remote drawn" "$LOG/$who.log")
    best=$(grep -o "[0-9]* remote drawn" "$LOG/$who.log" | awk '{ if ($1 > m) m = $1 } END { print m + 0 }')
    echo "$who: $n report lines, most remote beans drawn at once: $best   (log: $LOG/$who.log)"
done
best=$(grep -o "[0-9]* remote drawn" "$LOG/guest.log" | awk '{ if ($1 > m) m = $1 } END { print m + 0 }')
if [ "$best" -ge 2 ]; then echo "PASS: the guest draws the other beans"; exit 0; fi
echo "FAIL: the guest draws no other beans"; exit 1
