# Makefile - Dots and Boxes (CMPS 241 project)
#
#   make            build the game  -> ./dotsandboxes
#   make test       build + run unit tests, bot tests and scripted games
#   make valgrind   run full scripted games under Valgrind (must be clean)
#   make helgrind   run the network games with the server under Helgrind
#   make arena      measure the bot: wins, time and depth per move
#   make gdb        start the game inside GDB
#   make install    copy the game to /usr/local/bin (used on the VM)
#   make clean      remove everything that was built

CC = gcc
# -g -O0: debug info for GDB/Valgrind, no optimisation (Lecture 7).
# -Werror: any warning stops the build, so warnings are never ignored.
CFLAGS = -Wall -Wextra -Werror -pedantic -std=c17 -g -O0
# The server runs one thread per player (Lecture 24).
LDLIBS = -lpthread
OUTPUT = dotsandboxes
PREFIX = /usr/local

OBJECTS = src/main.o src/game.o src/board.o src/bot.o src/display.o src/input.o \
          src/net.o src/server.o src/online.o
TEST_OBJECTS = tests/test_units.o src/board.o src/input.o
BOT_TEST_OBJECTS = tests/test_bot.o src/board.o src/bot.o
ARENA_OBJECTS = tests/bot_arena.o src/board.o src/bot.o
NET_TEST_OBJECTS = tests/test_net.o src/net.o

$(OUTPUT): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

# Each object depends on its .c file and every header it includes, so
# editing a header rebuilds exactly the files that use it.
src/main.o: src/main.c src/board.h src/display.h src/game.h src/input.h \
            src/net.h src/online.h src/server.h
	$(CC) $(CFLAGS) -c $< -o $@

src/game.o: src/game.c src/game.h src/board.h src/bot.h src/display.h src/input.h
	$(CC) $(CFLAGS) -c $< -o $@

src/board.o: src/board.c src/board.h
	$(CC) $(CFLAGS) -c $< -o $@

src/bot.o: src/bot.c src/bot.h src/board.h
	$(CC) $(CFLAGS) -c $< -o $@

src/display.o: src/display.c src/display.h src/board.h
	$(CC) $(CFLAGS) -c $< -o $@

src/input.o: src/input.c src/input.h
	$(CC) $(CFLAGS) -c $< -o $@

src/net.o: src/net.c src/net.h
	$(CC) $(CFLAGS) -c $< -o $@

src/server.o: src/server.c src/server.h src/board.h src/input.h src/net.h
	$(CC) $(CFLAGS) -c $< -o $@

src/online.o: src/online.c src/online.h src/board.h src/display.h src/game.h \
              src/input.h src/net.h
	$(CC) $(CFLAGS) -c $< -o $@

tests/test_units.o: tests/test_units.c src/board.h src/input.h
	$(CC) $(CFLAGS) -Isrc -c $< -o $@

tests/test_units: $(TEST_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

tests/test_bot.o: tests/test_bot.c src/board.h src/bot.h
	$(CC) $(CFLAGS) -Isrc -c $< -o $@

tests/test_bot: $(BOT_TEST_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

tests/bot_arena.o: tests/bot_arena.c src/board.h src/bot.h
	$(CC) $(CFLAGS) -Isrc -c $< -o $@

tests/bot_arena: $(ARENA_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

tests/test_net.o: tests/test_net.c src/net.h
	$(CC) $(CFLAGS) -Isrc -c $< -o $@

tests/test_net: $(NET_TEST_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

.PHONY: all test valgrind helgrind arena gdb install clean

all: $(OUTPUT)

test: $(OUTPUT) tests/test_units tests/test_bot tests/test_net
	./tests/test_units
	./tests/test_bot
	./tests/test_net
	sh tests/run_scripted.sh ./$(OUTPUT)
	sh tests/run_network.sh ./$(OUTPUT)

valgrind: $(OUTPUT) tests/test_units tests/test_bot tests/test_net
	valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
		./tests/test_units
	valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
		./tests/test_bot
	valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
		./tests/test_net
	for f in tests/scripts/*.in; do \
		echo "== valgrind: $$f"; \
		args=$$(cat $${f%.in}.args 2>/dev/null); \
		valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
			-q ./$(OUTPUT) --plain $$args < $$f > /dev/null || exit 1; \
	done
	RUN="valgrind -q --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all" \
		sh tests/run_network.sh ./$(OUTPUT)
	@echo "Valgrind: no errors, no leaks."

helgrind: $(OUTPUT)
	SERVER_RUN="valgrind -q --tool=helgrind" sh tests/run_network.sh ./$(OUTPUT)
	@echo "Helgrind: no data races."

arena: tests/bot_arena
	./tests/bot_arena

gdb: $(OUTPUT)
	gdb ./$(OUTPUT)

install: $(OUTPUT)
	install -m 755 $(OUTPUT) $(PREFIX)/bin/$(OUTPUT)

clean:
	@rm -f src/*.o tests/*.o tests/test_units tests/test_bot tests/test_net tests/bot_arena $(OUTPUT)
