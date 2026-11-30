/*
 * online.c - The player's side of a network game (Lecture 17).
 * The server decides whose turn it is; we keep our own copy of the board
 * to draw it and to check our moves before sending them.
 */
#define _POSIX_C_SOURCE 200809L

#include "online.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "board.h"
#include "display.h"
#include "input.h"
#include "net.h"

typedef struct {
  Board *board;
  Player me;
  Player turn;
  Line last;
  bool has_last;
  Player last_player;
  int last_completed;
} OnlineGame;

static void redraw(const OnlineGame *g) {
  display_clear();
  display_board(g->board, g->has_last ? &g->last : NULL);
  display_separator();
  display_scores(g->board);
  display_separator();
  if (g->has_last && g->last_player != g->me) {
    display_opponent_move(g->last_player, g->last);
  }
  if (g->last_completed > 0) {
    display_bonus_turn(g->last_player, g->last_completed);
  }
  if (g->turn != g->me && !board_is_full(g->board)) {
    display_message("Waiting for your opponent's move...");
  }
}

static bool start_game(OnlineGame *g, const char *line) {
  char who;
  int rows, cols;
  if (sscanf(line, "START %c %d %d", &who, &rows, &cols) != 3 ||
      (who != 'A' && who != 'B') || rows < MIN_SIZE || rows > MAX_SIZE ||
      cols < MIN_SIZE || cols > MAX_SIZE) {
    return false;
  }
  g->board = board_create(rows, cols);
  if (g->board == NULL) {
    return false;
  }
  g->me = (who == 'A') ? PLAYER_A : PLAYER_B;
  g->turn = PLAYER_A;
  display_set_size(rows, cols);
  display_set_online(g->me);
  redraw(g);
  return true;
}

/* Applies a move announced by the server, ours or the opponent's. */
static bool apply_move(OnlineGame *g, const char *line) {
  char who;
  int r1, c1, r2, c2;
  Line move;
  if (g->board == NULL ||
      sscanf(line, "MOVED %c %d %d %d %d", &who, &r1, &c1, &r2, &c2) != 5 ||
      (who != 'A' && who != 'B') ||
      board_validate_move(g->board, r1, c1, r2, c2, &move) != MOVE_OK) {
    return false;
  }
  Player p = (who == 'A') ? PLAYER_A : PLAYER_B;
  g->last_completed = board_draw_line(g->board, move, p);
  g->last = move;
  g->has_last = true;
  g->last_player = p;
  if (g->last_completed == 0) {
    g->turn = (p == PLAYER_A) ? PLAYER_B : PLAYER_A;
  }
  redraw(g);
  return true;
}

static bool send_my_move(OnlineGame *g, int fd) {
  Line move;
  if (!game_ask_move(g->board, g->me, &move)) {
    return false;
  }
  int r2 = (move.orient == LINE_VERTICAL) ? move.r + 1 : move.r;
  int c2 = (move.orient == LINE_HORIZONTAL) ? move.c + 1 : move.c;
  char line[NET_LINE_MAX];
  snprintf(line, sizeof(line), "MOVE %d %d %d %d", move.r, move.c, r2, c2);
  return net_send(fd, line);
}

GameResult online_play(const char *host, int port) {
  display_message("Connecting to the server...");
  int fd = net_connect(host, port);
  if (fd < 0) {
    display_message("Could not reach the server. Is it running, and is the "
                    "address right?");
    return GAME_ABORTED;
  }

  Conn conn;
  conn_init(&conn, fd);
  OnlineGame g = {NULL, PLAYER_NONE, PLAYER_A, {LINE_HORIZONTAL, 0, 0}, false,
                  PLAYER_NONE, 0};
  GameResult result = GAME_ABORTED;
  char line[NET_LINE_MAX];

  /* React to each message from the server until the game ends. */
  for (;;) {
    if (!conn_read_line(&conn, line, sizeof(line))) {
      display_message("Lost the connection to the server.");
      break;
    }
    bool ok = true;
    if (strcmp(line, "WAIT") == 0) {
      display_message("Connected. Waiting for an opponent to join...");
    } else if (strncmp(line, "START ", 6) == 0) {
      ok = start_game(&g, line);
    } else if (strcmp(line, "TURN") == 0) {
      if (g.board == NULL || !send_my_move(&g, fd)) {
        printf("\nInput closed - leaving the game.\n");
        break;
      }
    } else if (strncmp(line, "MOVED ", 6) == 0) {
      ok = apply_move(&g, line);
    } else if (strcmp(line, "BAD") == 0) {
      display_message("The server refused that move. Try another one.");
    } else if (strcmp(line, "END") == 0 && g.board != NULL) {
      display_clear();
      display_board(g.board, g.has_last ? &g.last : NULL);
      display_winner(g.board);
      result = GAME_FINISHED;
      break;
    } else if (strcmp(line, "LEFT") == 0) {
      display_message("Your opponent left the game.");
      break;
    }
    if (!ok) {
      display_message("The server sent something we do not understand.");
      break;
    }
  }

  close(fd);
  if (g.board != NULL) {
    board_destroy(g.board);
  }
  display_set_online(PLAYER_NONE);
  return result;
}
