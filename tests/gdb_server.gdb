# gdb_server.gdb - See the server's threads while a game starts.
# Run with: gdb -q -x tests/gdb_server.gdb ./dotsandboxes
# Two players join on their own after 2 and 3 seconds (port 4545, 1x1 board).

set pagination off
break run_game
shell sh -c 'sleep 2; ./dotsandboxes --plain --join 127.0.0.1 --port 4545 < tests/scripts/net_1x1.txt' > /dev/null 2>&1 &
shell sh -c 'sleep 3; ./dotsandboxes --plain --join 127.0.0.1 --port 4545 < tests/scripts/net_1x1.txt' > /dev/null 2>&1 &
run --server --port 4545 --games 1 --rows 1 --cols 1

info threads
print waiting
print games_started
print a->ip
bt
continue
