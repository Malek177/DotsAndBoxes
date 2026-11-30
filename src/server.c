/*
 * server.c - Thread-per-client game server (Lectures 18, 24 and 25).
 *
 * Messages, one per line:
 *   server -> player:  WAIT | START <A|B> <rows> <cols> | TURN | BAD
 *                      MOVED <A|B> r1 c1 r2 c2 | END | LEFT
 *   player -> server:  MOVE r1 c1 r2 c2
 */
#define _POSIX_C_SOURCE 200809L

#include "server.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "board.h"
#include "input.h"
#include "net.h"

typedef struct {
  int fd;
  char ip[INET_ADDRSTRLEN];
} Client;

static int board_rows_setting = DEFAULT_ROWS;
static int board_cols_setting = DEFAULT_COLS;

/* Shared by all client threads, so only touched while holding lobby_lock. */
static pthread_mutex_t lobby_lock;
static Client *waiting = NULL;
static int games_started = 0;

/* All threads print to the same terminal, so printing is locked as well. */
static pthread_mutex_t log_lock;

static void server_log(const char *text) {
  pthread_mutex_lock(&log_lock);
  fputs(text, stdout);
  fflush(stdout);
  pthread_mutex_unlock(&log_lock);
}

static char letter(Player p) { return (p == PLAYER_A) ? 'A' : 'B'; }

static void drop_client(Client *c) {
  close(c->fd);
  free(c);
}

static void run_game(Client *a, Client *b, int game_no) {
  Board *board = board_create(board_rows_setting, board_cols_setting);
  if (board == NULL) {
    return;
  }
  Client *players[3] = {NULL, a, b};
  Conn conns[3];
  conn_init(&conns[PLAYER_A], a->fd);
  conn_init(&conns[PLAYER_B], b->fd);
  char msg[NET_LINE_MAX];
  snprintf(msg, sizeof(msg), "[game %d] started: %s (A) vs %s (B)\n", game_no, a->ip, b->ip);
  server_log(msg);

  Player quitter = PLAYER_NONE;
  snprintf(msg, sizeof(msg), "START A %d %d", board_rows_setting, board_cols_setting);
  if (!net_send(a->fd, msg)) {
    quitter = PLAYER_A;
  }
  snprintf(msg, sizeof(msg), "START B %d %d", board_rows_setting, board_cols_setting);
  if (quitter == PLAYER_NONE && !net_send(b->fd, msg)) {
    quitter = PLAYER_B;
  }

  /* The server keeps its own board, so every move is checked here. */
  Player turn = PLAYER_A;
  while (quitter == PLAYER_NONE && !board_is_full(board)) {
    Player other = (turn == PLAYER_A) ? PLAYER_B : PLAYER_A;
    char line[NET_LINE_MAX];
    int m[4];
    Line move;
    if (!net_send(players[turn]->fd, "TURN") ||
        !conn_read_line(&conns[turn], line, sizeof(line))) {
      quitter = turn;
      break;
    }
    if (strncmp(line, "MOVE ", 5) != 0 || !input_parse_move(line + 5, m) ||
        board_validate_move(board, m[0], m[1], m[2], m[3], &move) != MOVE_OK) {
      if (!net_send(players[turn]->fd, "BAD")) {
        quitter = turn;
      }
      continue;
    }
    int completed = board_draw_line(board, move, turn);
    snprintf(msg, sizeof(msg), "MOVED %c %d %d %d %d", letter(turn), m[0], m[1], m[2], m[3]);
    for (Player p = PLAYER_A; p <= PLAYER_B; p++) {
      if (!net_send(players[p]->fd, msg)) {
        quitter = p;
      }
    }
    if (completed == 0) {
      turn = other;
    }
  }

  if (quitter != PLAYER_NONE) {
    Player other = (quitter == PLAYER_A) ? PLAYER_B : PLAYER_A;
    net_send(players[other]->fd, "LEFT");
    snprintf(msg, sizeof(msg), "[game %d] player %c left\n", game_no, letter(quitter));
  } else {
    net_send(a->fd, "END");
    net_send(b->fd, "END");
    snprintf(msg, sizeof(msg), "[game %d] finished: A %d - %d B\n", game_no,
             board_score(board, PLAYER_A), board_score(board, PLAYER_B));
  }
  server_log(msg);
  board_destroy(board);
}

/* The first player waits in the lobby; the second one starts the game. */
static void *handle_client(void *arg) {
  Client *me = arg;
  Client *partner = NULL;
  int game_no = 0;

  /* Never print while holding lobby_lock: one lock at a time, no deadlock. */
  pthread_mutex_lock(&lobby_lock);
  if (waiting == NULL) {
    waiting = me;
  } else {
    partner = waiting;
    waiting = NULL;
    game_no = ++games_started;
  }
  pthread_mutex_unlock(&lobby_lock);

  if (partner == NULL) {
    char msg[NET_LINE_MAX];
    snprintf(msg, sizeof(msg), "player %s is waiting for an opponent\n", me->ip);
    server_log(msg);
    net_send(me->fd, "WAIT");
    return NULL;
  }
  run_game(partner, me, game_no);
  drop_client(partner);
  drop_client(me);
  return NULL;
}

int server_run(int port, int rows, int cols, int games) {
  board_rows_setting = rows;
  board_cols_setting = cols;
  pthread_mutex_init(&lobby_lock, NULL);
  pthread_mutex_init(&log_lock, NULL);
  /* Writing to a player who left would kill the whole server with SIGPIPE;
   * ignoring it makes write() return an error instead. */
  signal(SIGPIPE, SIG_IGN);

  int server_fd = net_listen(port);
  if (server_fd < 0) {
    return EXIT_FAILURE;
  }
  char msg[NET_LINE_MAX];
  snprintf(msg, sizeof(msg), "Server listening on port %d (board %dx%d). Waiting for players...\n",
           port, rows, cols);
  server_log(msg);

  /* With a game limit the threads are joined at the end; otherwise they
   * are detached and clean up by themselves. */
  int max_clients = 2 * games;
  pthread_t *threads = NULL;
  if (games > 0) {
    threads = malloc(sizeof(pthread_t) * (size_t)max_clients);
    if (threads == NULL) {
      close(server_fd);
      return EXIT_FAILURE;
    }
  }

  int accepted = 0;
  while (games == 0 || accepted < max_clients) {
    Client *client = malloc(sizeof(Client));
    if (client == NULL) {
      break;
    }
    client->fd = net_accept(server_fd, client->ip, sizeof(client->ip));
    if (client->fd < 0) {
      free(client);
      continue;
    }
    snprintf(msg, sizeof(msg), "player connected from %s\n", client->ip);
    server_log(msg);

    pthread_t tid;
    if (pthread_create(&tid, NULL, handle_client, client) != 0) {
      perror("pthread_create");
      drop_client(client);
      continue;
    }
    if (threads != NULL) {
      threads[accepted] = tid;
    } else {
      pthread_detach(tid);
    }
    accepted++;
  }

  for (int i = 0; i < accepted && threads != NULL; i++) {
    pthread_join(threads[i], NULL);
  }
  free(threads);
  close(server_fd);
  pthread_mutex_lock(&lobby_lock);
  if (waiting != NULL) {
    drop_client(waiting);
    waiting = NULL;
  }
  int played = games_started;
  pthread_mutex_unlock(&lobby_lock);
  snprintf(msg, sizeof(msg), "Server stopped after %d game%s.\n", played, played == 1 ? "" : "s");
  server_log(msg);
  pthread_mutex_destroy(&lobby_lock);
  pthread_mutex_destroy(&log_lock);
  return EXIT_SUCCESS;
}
