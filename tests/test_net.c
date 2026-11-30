/*
 * test_net.c - Tests for reading and sending network lines.
 * Uses a pair of connected sockets, so no server is needed.
 * Run with: make test
 */
#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "net.h"

static int checks_run = 0;
static int checks_failed = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    checks_run++;                                                      \
    if (!(cond)) {                                                     \
      checks_failed++;                                                 \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
    }                                                                  \
  } while (0)

static void raw_write(int fd, const char *text) {
  ssize_t n = write(fd, text, strlen(text));
  CHECK(n == (ssize_t)strlen(text));
}

static void test_split_and_joined_lines(void) {
  printf("test_split_and_joined_lines\n");
  int fds[2];
  CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
  Conn c;
  conn_init(&c, fds[0]);
  char line[NET_LINE_MAX];

  /* One message sent in two pieces. */
  raw_write(fds[1], "STA");
  raw_write(fds[1], "RT A 4 5\n");
  CHECK(conn_read_line(&c, line, sizeof(line)));
  CHECK(strcmp(line, "START A 4 5") == 0);

  /* Two messages arriving together, one with a Windows line ending. */
  raw_write(fds[1], "TURN\r\nMOVED B 0 0 0 1\n");
  CHECK(conn_read_line(&c, line, sizeof(line)));
  CHECK(strcmp(line, "TURN") == 0);
  CHECK(conn_read_line(&c, line, sizeof(line)));
  CHECK(strcmp(line, "MOVED B 0 0 0 1") == 0);

  /* The other side closes: no more lines. */
  close(fds[1]);
  CHECK(!conn_read_line(&c, line, sizeof(line)));
  close(fds[0]);
}

static void test_send(void) {
  printf("test_send\n");
  int fds[2];
  CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
  CHECK(net_send(fds[0], "MOVE 1 2 1 3"));
  char buf[32] = {0};
  CHECK(read(fds[1], buf, sizeof(buf) - 1) == 13);
  CHECK(strcmp(buf, "MOVE 1 2 1 3\n") == 0);

  /* Sending to a closed socket must fail, not crash the program (the
   * server ignores SIGPIPE the same way). */
  signal(SIGPIPE, SIG_IGN);
  close(fds[1]);
  CHECK(!net_send(fds[0], "TURN"));
  close(fds[0]);
}

static void test_bad_address(void) {
  printf("test_bad_address\n");
  CHECK(net_connect("no.such.host.invalid", NET_DEFAULT_PORT) == -1);
}

int main(void) {
  test_split_and_joined_lines();
  test_send();
  test_bad_address();
  printf("%d checks, %d failed\n", checks_run, checks_failed);
  return checks_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
