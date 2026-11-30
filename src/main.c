/*
 * main.c - Dots and Boxes, CMPS 241 project.
 * Usage: dotsandboxes [--plain] [--rows N] [--cols N] [--port N]
 *                     [--server [--games N]] [--help]
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "display.h"
#include "game.h"
#include "input.h"
#include "net.h"
#include "server.h"

static void print_usage(const char *prog) {
  printf("Usage: %s [--plain] [--rows N] [--cols N] [--port N]\n", prog);
  printf("       %s --server [--games N]\n", prog);
  printf("  --plain    no colours or screen clearing\n");
  printf("  --rows N   box rows    (%d..%d, default %d)\n", MIN_SIZE, MAX_SIZE,
         DEFAULT_ROWS);
  printf("  --cols N   box columns (%d..%d, default %d)\n", MIN_SIZE, MAX_SIZE,
         DEFAULT_COLS);
  printf("  --server   run a game server for online players\n");
  printf("  --games N  with --server: stop after N games\n");
  printf("  --port N   network port (default %d)\n", NET_DEFAULT_PORT);
}

static bool choose_mode(GameMode *mode) {
  display_start_screen();
  for (;;) {
    display_menu();
    int choice;
    InputStatus in = input_read_number(&choice);
    if (in == INPUT_EOF) {
      return false;
    }
    if (in == INPUT_OK && (choice == 1 || choice == 2)) {
      *mode = (choice == 1) ? MODE_TWO_PLAYERS : MODE_VS_BOT;
      return true;
    }
    display_bad_choice();
  }
}

static int parse_number(const char *text, int min, int max) {
  char *end;
  long value = strtol(text, &end, 10);
  if (end == text || *end != '\0' || value < min || value > max) {
    return -1;
  }
  return (int)value;
}

int main(int argc, char *argv[]) {
  bool fancy = true;
  int rows = DEFAULT_ROWS;
  int cols = DEFAULT_COLS;
  int port = NET_DEFAULT_PORT;
  bool server = false;
  int games = 0;

  /* Read the command-line options. */
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--plain") == 0) {
      fancy = false;
    } else if ((strcmp(argv[i], "--rows") == 0 || strcmp(argv[i], "--cols") == 0) &&
               i + 1 < argc) {
      int value = parse_number(argv[i + 1], MIN_SIZE, MAX_SIZE);
      if (value < 0) {
        fprintf(stderr, "Invalid size '%s' (must be %d..%d).\n", argv[i + 1],
                MIN_SIZE, MAX_SIZE);
        return EXIT_FAILURE;
      }
      if (argv[i][2] == 'r') {
        rows = value;
      } else {
        cols = value;
      }
      i++;
    } else if ((strcmp(argv[i], "--port") == 0 || strcmp(argv[i], "--games") == 0) &&
               i + 1 < argc) {
      int value = parse_number(argv[i + 1], 1, 65535);
      if (value < 0) {
        fprintf(stderr, "Invalid number '%s'.\n", argv[i + 1]);
        return EXIT_FAILURE;
      }
      if (argv[i][2] == 'p') {
        port = value;
      } else {
        games = value;
      }
      i++;
    } else if (strcmp(argv[i], "--server") == 0) {
      server = true;
    } else if (strcmp(argv[i], "--help") == 0) {
      print_usage(argv[0]);
      return EXIT_SUCCESS;
    } else {
      fprintf(stderr, "Unknown option '%s'.\n", argv[i]);
      print_usage(argv[0]);
      return EXIT_FAILURE;
    }
  }

  if (server) {
    return server_run(port, rows, cols, games);
  }
  display_init(fancy, rows, cols);

  /* Play games until the players say no. */
  for (;;) {
    GameMode mode;
    if (!choose_mode(&mode)) {
      printf("\nThanks for playing!\n");
      return EXIT_SUCCESS;
    }
    GameResult result = game_play(rows, cols, mode);
    if (result == GAME_ERROR) {
      return EXIT_FAILURE;
    }
    if (result == GAME_ABORTED) {
      return EXIT_SUCCESS;
    }
    display_play_again();
    bool again;
    if (input_read_yes_no(&again) == INPUT_EOF || !again) {
      printf("\nThanks for playing!\n");
      return EXIT_SUCCESS;
    }
  }
}
