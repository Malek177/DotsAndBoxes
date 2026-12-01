#!/bin/sh
# run_network.sh - Plays real network games on this machine (127.0.0.1).
# One server, two games at the same time:
#   game 1: played to the end           (full_a.in vs full_b.in)
#   game 2: player A quits after 2 moves (quit_a.in vs quit_b.in)
# Usage: sh tests/run_network.sh ./dotsandboxes
# RUN="valgrind ..." runs every program under Valgrind, SERVER_RUN only the
# server (e.g. Helgrind). KEEP=dir keeps the outputs.

GAME=${1:-./dotsandboxes}
DIR=$(dirname "$0")/net
OUT=$(mktemp -d)
PORT=$((20000 + $$ % 20000))
failed=0

check() {
  if grep -qF "$2" "$OUT/$1"; then
    echo "  PASS $1: $2"
  else
    echo "  FAIL $1: expected \"$2\""
    failed=$((failed + 1))
  fi
}

# Waits until the server log shows n players connected.
wait_players() {
  i=0
  while [ "$(grep -c 'player connected' "$OUT/server.log")" -lt "$1" ] && [ $i -lt 100 ]; do
    sleep 0.1
    i=$((i + 1))
  done
}

${SERVER_RUN:-$RUN} "$GAME" --server --port $PORT --games 2 --rows 2 --cols 2 > "$OUT/server.log" 2>&1 &
server=$!
i=0
while ! grep -q "listening" "$OUT/server.log" 2>/dev/null && [ $i -lt 100 ]; do
  sleep 0.1
  i=$((i + 1))
done

join() {
  $RUN "$GAME" --plain --join 127.0.0.1 --port $PORT < "$DIR/$1.in" > "$OUT/$1.out" 2>&1
}

join full_a & a1=$!
wait_players 1
join full_b & b1=$!
wait_players 2
join quit_a & a2=$!
wait_players 3
join quit_b & b2=$!
wait $a1; wait $b1; wait $a2; wait $b2; wait $server

check full_a.out "You win! Final score: A 4 - 0 B"
check full_b.out "Your opponent wins! Final score: A 4 - 0 B"
check full_b.out "Invalid move: that dot is outside the grid."
check quit_a.out "Input closed - leaving the game."
check quit_b.out "Your opponent left the game."
check server.log "[game 1] finished: A 4 - 0 B"
check server.log "player A left"
check server.log "Server stopped after 2 games."

# Valgrind and Helgrind print their reports as lines starting with ==pid==.
if grep -l '^==[0-9]*==' "$OUT"/*.out "$OUT/server.log" > /dev/null 2>&1; then
  echo "  FAIL Valgrind reported a problem:"
  grep -h '^==[0-9]*==' "$OUT"/*.out "$OUT/server.log" | head -20
  failed=$((failed + 1))
fi

# With no server running, the player gets a clear message.
$RUN "$GAME" --plain --join 127.0.0.1 --port $PORT < /dev/null > "$OUT/no_server.out" 2>&1
check no_server.out "Could not reach the server."

[ -n "$KEEP" ] && cp -r "$OUT" "$KEEP"
rm -rf "$OUT"
echo "network tests: $failed failed"
[ $failed -eq 0 ]
