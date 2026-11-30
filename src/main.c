/*
 * main.c - Dots and Boxes, CMPS 241 project.
 * Usage: dotsandboxes [--plain] [--rows N] [--cols N] [--port N]
 *                     [--server [--games N]] [--join HOST] [--help]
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
#include "online.h"
#include "server.h"

#define ADDRESS_MAX 64

static void print_usage(const char *prog) {
  printf("Usage: %s [--plain] [--rows N] [--cols N] [--port N]\n", prog);
  printf("       %s --server [--games N]   or   %s --join HOST\n", prog, prog);
  printf("  --plain    no colours or screen clearing\n");
  printf("  --rows N   box rows    (%d..%d, default %d)\n", MIN_SIZE, MAX_SIZE,
         DEFAULT_ROWS);
  printf("  --cols N   box columns (%d..%d, default %d)\n", MIN_SIZE, MAX_SIZE,
         DEFAULT_COLS);
  printf("  --server   run a game server for online players\n");
  printf("  --games N  with --server: stop after N games\n");
  printf("  --join H   play online on the server at address H\n");
  printf("  --port N   network port (default %d)\n", NET_DEFAULT_PORT);
}

/* Returns 1, 2 or 3, or 0 if the input was closed. */
static int choose_mode(void) {
  display_start_screen();
  for (;;) {
    display_menu();
    int choice;
    InputStatus in = input_read_number(&choice);
    if (in == INPUT_EOF) {
      return 0;
    }
    if (in == INPUT_OK && choice >= 1 && choice <= 3) {
      return choice;
    }
    display_bad_choice();
  }
}

static bool ask_address(char *address) {
  for (;;) {
    display_ask_address();
    InputStatus in = input_read_word(address, ADDRESS_MAX);
    if (in == INPUT_EOF) {
      return false;
    }
    if (in == INPUT_OK) {
      return true;
    }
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
  const char *join = NULL;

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
    } else if (strcmp(argv[i], "--join") == 0 && i + 1 < argc) {
      join = argv[++i];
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
  if (join != NULL) {
    return (online_play(join, port) == GAME_FINISHED) ? EXIT_SUCCESS
                                                      : EXIT_FAILURE;
  }

  /* Play games until the players say no. */
  for (;;) {
    int choice = choose_mode();
    if (choice == 0) {
      printf("\nThanks for playing!\n");
      return EXIT_SUCCESS;
    }
    display_set_size(rows, cols);
    GameResult result;
    if (choice == 3) {
      char address[ADDRESS_MAX];
      if (!ask_address(address)) {
        printf("\nThanks for playing!\n");
        return EXIT_SUCCESS;
      }
      result = online_play(address, port);
    } else {
      result = game_play(rows, cols, choice == 1 ? MODE_TWO_PLAYERS : MODE_VS_BOT);
    }
    if (result == GAME_ERROR) {
      return EXIT_FAILURE;
    }
    if (result == GAME_ABORTED && choice != 3) {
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
