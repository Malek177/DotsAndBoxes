# Network Play and Multithreading (Sprint 3)

Two players on two separate machines play against each other through a game
server. The server runs **one thread per player** and uses **mutex locks** to
protect the data those threads share.

## How to play over the network

On the machine that hosts the game (for us: Malek's VM):

```sh
dotsandboxes --server            # port 4444, 4x5 board
```

It prints `Server listening on port 4444 (board 4x5). Waiting for players...`.
To find the address the other players need, run `ip addr show eth0` on the server
machine and look at the `inet` line, for example `inet 192.168.1.23/24`.

Each player (on any machine, including the host itself) then either:

* chooses **3) Play online** in the menu and types the server's address, or
* runs `dotsandboxes --join 192.168.1.23`.

The first player to connect is Player A and waits; the second one is Player B
and the game starts. More players can keep joining: every two players get their
own game, and all the games run at the same time.

Options: `--port N` (both sides must use the same port), `--rows N --cols N` on the
server to choose the board size, `--games N` to stop the server after N games
(used by the tests).

## Connecting two VirtualBox VMs

By default VirtualBox gives a VM a private address (NAT, `10.0.2.15`), which other
machines cannot reach. Only the **server's** VM needs to be reachable:

1. Shut the server VM down. In VirtualBox: **Settings → Network → Adapter 1 →
   Attached to: Bridged Adapter**, and choose the Wi-Fi card. Start the VM.
2. The VM now gets an address on the same network as the laptop
   (`ip addr show eth0` shows it on the `inet` line).
3. Both laptops must be on the same network. University Wi-Fi often blocks
   devices from talking to each other, so we use a **phone hotspot** for the demo.
4. The other player's VM can stay on NAT: connecting out works without changes.

Quick checks if it does not connect: `ping <server address>` from the other VM, and
make sure both sides use the same port. If the server says `bind: Address already in
use`, the previous server on that port closed less than a minute ago: wait a moment or
use another port with `--port 4445` on both sides.

## The messages

Everything is plain text, one message per line, over TCP (`src/net.c`).

| Direction | Message | Meaning |
|---|---|---|
| server → player | `WAIT` | connected, waiting for an opponent |
| server → player | `START A 4 5` | game starts: you are A, board is 4×5 |
| server → player | `TURN` | your turn: send a move |
| player → server | `MOVE 0 0 0 1` | draw the line between dots (0,0) and (0,1) |
| server → both | `MOVED A 0 0 0 1` | a move was played (both boards update) |
| server → player | `BAD` | move refused, try again |
| server → both | `END` | game over (each side shows the winner) |
| server → player | `LEFT` | your opponent disconnected |

A game between player A and player B:

```
 A                      server                      B
 |-- connect ------------->|                         |
 |<----------------- WAIT -|                         |
 |                         |<---------------- connect-|
 |<---------- START A 4 5 -|- START B 4 5 ---------->|
 |<----------------- TURN -|                         |
 |-- MOVE 0 0 0 1 -------->|  checks it on its board |
 |<------ MOVED A 0 0 0 1 -|- MOVED A 0 0 0 1 ------>|
 |                         |- TURN ----------------->|
 |                         |<-------- MOVE 1 0 1 1 --|
 |              ...  until every box is taken  ...   |
 |<------------------ END -|- END ------------------>|
```

**The server is the referee.** It keeps its own `Board` (the same `board.c` as the
rest of the game) and checks every move with `board_validate_move`, so a player
cannot cheat by sending an illegal move. Each player also keeps a copy of the board
to draw it, and checks its own moves before sending them, so mistakes are caught
straight away with the usual messages.

**Reading lines from TCP:** `read()` can return half a message or two messages at
once. `conn_read_line` keeps the extra bytes in a buffer and returns exactly one
line at a time (tested in `tests/test_net.c`).

**Disconnects:** if a player closes the game, the server's `read()` returns 0 and the
other player gets `LEFT`. Writing to a player who already left would normally kill the
whole server with the `SIGPIPE` signal (a signal whose default action is to terminate,
Lecture 22). The server calls `signal(SIGPIPE, SIG_IGN)` once at the start, so `write()`
returns an error instead and only that one game ends.

## Threads and locks (`src/server.c`)

This is the thread-based concurrent server from Lecture 24:

```c
while (...) {
  client->fd = net_accept(server_fd, client->ip, sizeof(client->ip));
  pthread_create(&tid, NULL, handle_client, client);
  pthread_detach(tid);          /* cleans up by itself when the game ends */
}
```

The main thread only accepts connections. Each player gets their own thread, so
a slow player in one game never blocks the other games.

**What the threads share, and the locks that protect it (Lecture 25):**

| Shared data | Lock | Why |
|---|---|---|
| `waiting`: the player waiting for an opponent | `lobby_lock` | two players connecting at the same time must not both see "nobody is waiting" and both wait forever, or both take the same waiting player |
| `games_started`: the game counter | `lobby_lock` | `++` is a read and a write: two threads could read the same value |
| the terminal (`stdout`) | `log_lock` | log lines from different games must not mix |

```c
pthread_mutex_lock(&lobby_lock);
if (waiting == NULL) {
  waiting = me;                 /* first player: wait */
} else {
  partner = waiting;            /* second player: take the waiting one */
  waiting = NULL;
  game_no = ++games_started;
}
pthread_mutex_unlock(&lobby_lock);
```

Both locks are created with `pthread_mutex_init(&lock, NULL)` when the server
starts, as in Lecture 25, and destroyed when it stops.

The critical section is as short as possible: nothing slow (sending, printing)
happens while `lobby_lock` is held.

**No deadlock:** a thread never holds both locks at the same time (it unlocks the
lobby before printing), so the circular wait from the lecture cannot happen.

**Thread safety of library functions:** threads use `sscanf`, `snprintf` and our own
`input_parse_move`, which are thread-safe. We avoid `strtok`, which is not.

**When we use `pthread_join`:** with `--games N` (tests), the server keeps the thread
ids and joins them all at the end, so Valgrind can check that nothing leaks.

## Testing

* `tests/test_net.c` (17 checks): a message arriving in two pieces, two messages
  arriving together, Windows line endings, the other side closing, sending to a
  closed socket, an address that does not exist.
* `tests/run_network.sh`: a real server and four players on `127.0.0.1`, **two
  games at the same time**: one played to the end (4–0, checked on the server and both
  players), one where a player quits (the other is told `Your opponent left the game.`).
  Also: joining when no server is running.
* `make valgrind` runs all of that under Valgrind (no errors, no leaks), and
  `make helgrind` runs the server under **Helgrind**, Valgrind's data race detector
  (no data races). See [DEBUGGING.md](DEBUGGING.md) for what Helgrind found.

## Complexity

* Each move costs **O(1)** on the server (same rule check as Sprint 1) plus one
  message to each player: **O(1)** network work per move. A game sends **O(E)** messages
  (E = number of lines).
* A player's connection costs one thread and **O(R·C)** memory for its game's board.
  With P players connected there are P/2 games running in parallel.
* The lobby critical section is **O(1)**, so players almost never wait for the lock.
