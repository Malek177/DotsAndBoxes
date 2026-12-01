# Debugging Strategy (Sprint 1)

We follow the **scientific debugging** method from Lecture 7:
*failure → hypothesis → prediction → experiment → diagnosis → fix → confirm*.
Our time budget per bug: 0 min `-Wall -Werror` + Valgrind; 1–10 min informal;
10–60 min scientific; >60 min take a break / ask.

## Our routine on every change

| Step | Command | Why |
|---|---|---|
| 1. Compile with all warnings as errors | `make` (uses `-Wall -Wextra -Werror -pedantic -g -O0`) | A warning never gets ignored; `-g -O0` keeps line numbers exact for GDB/Valgrind. |
| 2. Unit tests | `./tests/test_units` | 177 checks on the rules and the input parser. |
| 3. Full scripted games | `sh tests/run_scripted.sh` | Plays 4 complete games + 1 aborted game from files and checks each final score. |
| 4. Valgrind on every game | `make valgrind` | Even when output looks right (see Case 1). |
| 4b. Helgrind on the server (Sprint 3) | `make helgrind` | Finds data races between threads, which normal runs almost never show (see Case 5). |
| 5. CI | GitHub Actions (`.github/workflows/ci.yml`) | Runs steps 1–4 on Ubuntu on every push. |

Current status: `make valgrind` → **0 errors, 21 allocs / 21 frees, no leaks possible**.

---

## Case 1 — Heap buffer overflow that does NOT show up in normal runs (Valgrind)

*Fault-injection demo: we wrote the bug on purpose to test our process.*

- **Failure:** none visible! The game printed the right result (`It's a tie! Final score: A 10 - 10 B`).
- **Experiment:** we run Valgrind on every build anyway:
  `valgrind --leak-check=full ./dotsandboxes --plain < tests/scripts/tie_game.in`
- **Observation:** `Invalid read of size 1 ... Address is 0 bytes after a block of size 20 alloc'd at board_create (board.c:47)`. 240 errors in total, including an `Invalid write of size 1`.
- **Hypothesis:** the vertical-lines array is too small. For R×C boxes there are R×(C+1) vertical lines = 4×6 = **24**, but the block is **20** = 4×5.
- **Diagnosis:** `calloc(rows * cols)` instead of `calloc(rows * (cols + 1))` — an off-by-one in the *size*, so the rightmost column of vertical lines wrote past the end of the block.
- **Fix + confirm:** corrected the size; Valgrind is clean again.
- **Lesson:** the program "worked" only because malloc happened to leave spare bytes after the block. This is exactly Lecture 7's point: *run Valgrind even if your program appears to be working.*

Log: [`logs/case1_valgrind_offbyone.txt`](logs/case1_valgrind_offbyone.txt)

## Case 2 — Memory leak on the "input closed" path (Valgrind)

*Fault-injection demo.*

- **Failure:** none visible; only shows up when the game is aborted (Ctrl+D) mid-game.
- **Experiment:** `valgrind --leak-check=full ./dotsandboxes --plain < tests/scripts/abort_midgame.in`
- **Observation:** `185 (56 direct, 129 indirect) bytes in 1 blocks are definitely lost ... by board_create`.
- **Reading the numbers:** 56 bytes = the `Board` struct itself (direct). 129 bytes = its 3 arrays (indirect): horizontal 5×5 = 25 + vertical 4×6 = 24 + owners 20×4 = 80.
- **Diagnosis:** the early `return` skipped `board_destroy()`.
- **Fix + confirm:** single exit point — `break` out of the loop, so `board_destroy()` always runs. Valgrind: no leaks.

Log: [`logs/case2_valgrind_leak.txt`](logs/case2_valgrind_leak.txt)

## Case 3 — Bonus turn not given after completing a box (GDB)

*Fault-injection demo. Valgrind cannot find this: it is a logic bug, not a memory bug.*

- **Failure:** scripted tests `a_wins` and `b_wins` fail — final scores differ from the reference.
- **Hypothesis:** the turn passes to the other player even when a box was completed.
- **Prediction:** if we stop right after a move that completed a box, `current` will change anyway.
- **Experiment (conditional breakpoint):**
  ```
  break game.c:92 if last_completed > 0
  run --plain --rows 1 --cols 2 < tests/scripts/case3_1x2.txt
  print last_completed      # 1  -> a box was just completed
  print current             # PLAYER_B (B completed it)
  next
  next
  print current             # PLAYER_A  <-- turn passed: hypothesis confirmed
  ```
- **Diagnosis:** the condition guarding `current = other_player(current)` was wrong.
- **Fix + confirm:** `if (last_completed == 0)`; all scripted games pass again.

Log: [`logs/case3_gdb_bonus_turn.txt`](logs/case3_gdb_bonus_turn.txt)

## GDB demo for the presentation

`gdb -q -x tests/gdb_demo.gdb ./dotsandboxes` plays a 1×2 game and shows:
breakpoints on `board_draw_line`, printing a struct (`print *b`), printing arrays
(`print/d b->h[0]@n`), `finish` to see a return value, `ignore` to skip hits, and a
**watchpoint** on `b->score[1]` that fires twice (0→1→2) when one line completes two
boxes, with `backtrace` showing `main → game_play → board_draw_line → try_claim`.

Log: [`logs/gdb_demo_session.txt`](logs/gdb_demo_session.txt)

## Case 4 — Bot test failing for no visible reason (Valgrind)

*Sprint 2, a real bug in our own test code.*

- **Failure:** `test_games_vs_random` in `tests/test_bot.c` reported `FAIL ... ok`
  for every game, even though the bot's moves looked correct.
- **Hypothesis:** the check "the bot did not change the board" compares two `Snapshot`
  structs, and some part of them is never filled in.
- **Prediction:** Valgrind will report a decision based on uninitialised memory inside
  `same_snapshot`.
- **Experiment:** `valgrind --track-origins=yes ./tests/test_bot`
  ```
  Conditional jump or move depends on uninitialised value(s)
     at same_snapshot (test_bot.c:168)
     by test_games_vs_random (test_bot.c:194)
   Uninitialised value was created by a stack allocation
     at test_games_vs_random (test_bot.c:177)
  ```
- **Diagnosis:** `Snapshot` has room for 200 lines and 81 boxes, but a small board only
  fills a few of them. The rest held leftover stack values, different in `before` and
  `after`, so the two snapshots never matched.
- **Fix + confirm:** clear the struct first (`memset(s, 0, sizeof(*s))` in `snapshot()`).
  All 110 bot checks pass and Valgrind reports 0 errors.

Log: [`logs/case4_valgrind_uninitialised.txt`](logs/case4_valgrind_uninitialised.txt)

## GDB demo: watching the bot think

`gdb -q -x tests/gdb_bot.gdb ./dotsandboxes` plays `0 0 0 1` on the 4×5 board and stops
inside `bot_choose_move`. A `dprintf` (a breakpoint that prints and keeps going) on the
line after each finished depth shows iterative deepening live:

```
depth  1 finished: best value 0, positions so far 48
depth  2 finished: best value 0, positions so far 190
depth  3 finished: best value 0, positions so far 2586
depth  4 finished: best value 0, positions so far 9304
depth  5 finished: best value 0, positions so far 114772
$4 = {me = PLAYER_B, nodes = 114772, budget = 250000, out_of_budget = false}
```

Depth 6 would cost at least twice depth 5 and would not fit in the 250,000 budget, so the
bot stops at depth 5 instead of starting a search it would have to throw away.

Log: [`logs/gdb_bot_session.txt`](logs/gdb_bot_session.txt)

## Case 5 — Threads writing to the same output buffer (Helgrind)

*Sprint 3, a real finding on the first version of the server.*

- **Failure:** none visible. The network tests passed and the server log looked fine,
  but we ran the server under Helgrind because it is our first program with threads.
- **Experiment:** `SERVER_RUN="valgrind --tool=helgrind" sh tests/run_network.sh ./dotsandboxes`
  ```
  Possible data race during write of size 1 at 0x4A87040 by thread #1
  Locks held: none
     at printf (printf.c:33)
     by server_run (server.c:186)
  This conflicts with a previous write of size 1 by thread #2
  Locks held: none
     at printf (printf.c:33)
     by handle_client (server.c:141)
   Address 0x4a87040 is 0 bytes inside a block of size 4,096 alloc'd
     by _IO_file_doallocate (filedoalloc.c:101)
  ```
- **Diagnosis:** the main thread ("player connected") and the player threads
  ("waiting for an opponent", "[game 1] started") all `printf` to `stdout`. The 4,096-byte
  block is the stdout buffer: one shared resource used by several threads with no lock
  of ours. The C library has an internal lock, but Helgrind cannot see it, and relying on
  it would still let `printf` and `fflush` from different threads interleave.
- **Fix:** treat the terminal as shared data, like Lecture 25 says (a variable, file or
  device). All server output goes through `server_log()`, which holds `log_lock` around
  `fputs` + `fflush`.
- **Confirm:** `make helgrind` → *Helgrind: no data races.* (run 4 times).

Log: [`logs/case5_helgrind_stdout.txt`](logs/case5_helgrind_stdout.txt)

## Case 6 — Why the lobby needs its lock (Helgrind experiment)

*Experiment, not a bug in our code: we removed the locks on purpose, in a copy.*

- **Question:** is `lobby_lock` really needed, given the tests pass?
- **Experiment 1:** remove only `lobby_lock`, run Helgrind → **0 errors**. Surprising.
  Hypothesis: `log_lock` creates an order. Thread 2 unlocks `log_lock` after logging
  "waiting", and the main thread locks it to log the next connection before creating
  thread 3, so Helgrind sees thread 2's write to `waiting` as *happening before* thread
  3's read. With players connecting one by one, the missing lock is hidden.
- **Experiment 2:** remove both locks → Helgrind reports the race straight away:
  ```
  Possible data race during read of size 8 at 0x114078 by thread #3
     at handle_client (server.c:125)        if (waiting != NULL ...
  This conflicts with a previous write of size 8 by thread #2
  Possible data race during write of size 4 at 0x114080 by thread #5
     at handle_client (server.c:135)        game_no = ++games_started;
  ERROR SUMMARY: 292 errors from 12 contexts
  ```
  `0x114078` is `waiting` (a pointer, 8 bytes) and `0x114080` is `games_started` (an
  `int`, 4 bytes). (Line numbers are from the copy without locks.)
- **What goes wrong without the lock:** two players connect at the same moment. Both
  threads read `waiting == NULL` before either writes it, both set `waiting = me`, and
  one player is lost forever. Or two threads both take the same waiting player and start
  two games with one socket. Like the `sum += i` example in Lecture 25, it only happens
  when the timing is unlucky, so tests alone cannot prove it is safe.
- **Conclusion:** keep `lobby_lock` even though another lock happens to hide the race
  today. Code should be correct because of its own locks, not because of timing.

Log: [`logs/case6_helgrind_without_locks.txt`](logs/case6_helgrind_without_locks.txt)

## GDB demo: the server's threads

`gdb -q -x tests/gdb_server.gdb ./dotsandboxes` starts the server inside GDB on a 1×1
board; two players join on their own after 2 and 3 seconds. GDB stops when the game
starts (`break run_game`):

```
[Thread ... exited]                      <- thread 2: first player, put itself in the lobby
Thread 3 "dotsandboxes" hit Breakpoint 1, run_game (... game_no=1) at src/server.c:56
  Id   Target Id                    Frame
  1    Thread ... "dotsandboxes"    __futex_abstimed_wait_common64 ...   <- main: pthread_join
* 3    Thread ... "dotsandboxes"    run_game (...) at src/server.c:56   <- the game thread
$1 = (Client *) 0x0                     <- waiting: the lobby is empty again
$2 = 1                                  <- games_started
#0  run_game (...)
#1  handle_client (arg=...) at src/server.c:148
#2  start_thread (...)                  <- created by pthread_create
```

`info threads` lists every thread and `thread N` switches to one; `bt` shows that the
game runs inside the second player's thread, started by `pthread_create`.

Log: [`logs/gdb_server_session.txt`](logs/gdb_server_session.txt)

---

## Real bugs we hit during development

> Add every real bug here in the same format (failure, hypothesis, experiment, diagnosis, fix). Graders value a genuine log much more than demos.

1. **GDB `continue 6` did nothing.** While writing the GDB demo we used `continue 6` to skip to the 7th move, but GDB stopped at the next call. Hypothesis: `continue N` only sets an ignore count when stopped *at a breakpoint*; after `finish` we were not. Fix: use the explicit `ignore 1 5` command. Confirmed: stops at the 7th move.
2. **Possible `-Werror` failure on 32-bit Linux.** `value < INT_MIN` on a `long` is "always false" where `long` is 32-bit, and GCC can warn about that; with `-Werror` the build would fail (= zero grade). Fix: guard the check with `#if LONG_MAX > INT_MAX`.
3. **The first bot was too slow (Sprint 2).** It took up to 1.9 s per move. Hypothesis:
   iterative deepening kept starting a new depth that could never finish in the budget,
   and that work was thrown away. Experiment: printed depth and positions per move.
   Fix: stop when the next depth (at least about twice the last one) cannot fit, and find
   free boxes by scanning the boxes directly instead of listing every move. Confirmed with
   `make arena`: about 0.15 s per move on average, 0.6 s at most.
4. **Big boards were slower (Sprint 2).** A 9×9 move took 1.7 s because each position
   costs about one step per line. Fix: the budget is divided by the number of lines, so
   every board size takes about the same time per move.
5. **Menu error message disappeared (Sprint 2).** In fancy mode, typing `x` at the menu
   showed "Please type 1 or 2." and the screen was cleared straight away. Fix: clear the
   screen once before the menu, not every time it is shown again.
6. **The same buffer as input and output of `sscanf` (Sprint 3).** The first version of
   `input_read_word` called `sscanf(buf, "%127s", buf)`. It worked in our runs, but
   reading from and writing to the same array in one call is undefined behaviour in C.
   Found while reviewing the code before committing. Fix: read into a separate array.
7. **Network test hung (Sprint 3).** To test a player who leaves the lobby, we started a
   player with empty input. It never left: a player only reads the keyboard on its turn,
   so it waited in the lobby, got paired, and the third player waited forever. Fix to
   the test: kill the first player with `timeout` while it waits. That player's game
   then ends at its first turn (`read()` returns 0) and the other player is told
   `Your opponent left the game.`
