/*
 * display.c - Drawing the board and messages on the terminal.
 */
#define _POSIX_C_SOURCE 200809L

#include "display.h"

#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define ANSI_RESET "\033[0m"
#define ANSI_BOLD "\033[1m"
#define ANSI_RED "\033[1;31m"
#define ANSI_CYAN "\033[1;36m"
#define ANSI_GREEN "\033[1;32m"
#define ANSI_YELLOW "\033[33m"
#define ANSI_CLEAR "\033[2J\033[H"
#define ANSI_BG_RED "\033[41m"
#define ANSI_BG_YELLOW "\033[43m"
#define ANSI_BG_CYAN "\033[46m"

/* Size of one box in fancy mode: 5 characters wide, 2 lines tall. */
#define FANCY_CELL_W 5
#define FANCY_CELL_H 2

#define TITLE "=== DOTS AND BOXES === By: Malek Sakr & Jasson Matta."
#define LABEL_W 2
#define FALLBACK_ROWS 24
#define FALLBACK_COLS 80
#define BOT_PAUSE_MS 700

static bool fancy_output = true;
static int cell_w = 1;
static int cell_h = 1;
static int grid_rows = DEFAULT_ROWS;
static int grid_cols = DEFAULT_COLS;
static int left_pad = 0;
static int term_width = FALLBACK_COLS;
static bool bot_game = false;
static Player online_me = PLAYER_NONE;

void display_init(bool fancy, int rows, int cols) {
  fancy_output = fancy;
  grid_rows = rows;
  grid_cols = cols;
  cell_w = fancy ? FANCY_CELL_W : 1;
  cell_h = fancy ? FANCY_CELL_H : 1;
}

void display_set_bot_game(bool vs_bot) {
  bot_game = vs_bot;
  online_me = PLAYER_NONE;
}

void display_set_online(Player me) {
  bot_game = false;
  online_me = me;
}

void display_set_size(int rows, int cols) {
  grid_rows = rows;
  grid_cols = cols;
}

/* Layout: how big the board is and how much space to leave around it. */
static int board_width(void) { return LABEL_W + 1 + grid_cols * (cell_w + 1); }

/* Lines used: title, column numbers, dot rows, box rows, scores, message, prompt. */
static int screen_height(void) {
  return 2
       + 1
       + (grid_rows + 1)
       + grid_rows * cell_h
       + 4
       + 1
       + 2;
}

static void terminal_size(int *rows, int *cols) {
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
    *rows = ws.ws_row;
    *cols = ws.ws_col;
  } else {
    *rows = FALLBACK_ROWS;
    *cols = FALLBACK_COLS;
  }
}

static void indent(void) {
  for (int i = 0; i < left_pad; i++) {
    putchar(' ');
  }
}

static void repeat(char ch, int n) {
  for (int i = 0; i < n; i++) {
    putchar(ch);
  }
}

static void put_colored(const char *color, const char *s) {
  if (fancy_output) {
    printf("%s%s%s", color, s, ANSI_RESET);
  } else {
    fputs(s, stdout);
  }
}

static const char *player_color(Player p) {
  return (p == PLAYER_A) ? ANSI_RED : ANSI_CYAN;
}

char display_player_char(Player p) {
  return (p == PLAYER_A) ? 'A' : 'B';
}

static bool is_you(Player p) {
  return (bot_game && p == PLAYER_A) || (online_me != PLAYER_NONE && p == online_me);
}

static void put_name(Player p) {
  if (bot_game) {
    put_colored(player_color(p), (p == PLAYER_A) ? "You" : "The bot");
  } else if (online_me != PLAYER_NONE) {
    put_colored(player_color(p), (p == online_me) ? "You" : "Your opponent");
  } else {
    char s[2] = {display_player_char(p), '\0'};
    printf("Player ");
    put_colored(player_color(p), s);
  }
}

static bool same_line(const Line *a, Line b) {
  return a != NULL && a->orient == b.orient && a->r == b.r && a->c == b.c;
}

/* Title and clearing the screen. */
void display_title(void) {
  if (fancy_output) {
    int pad = (term_width - (int)strlen(TITLE)) / 2;
    repeat(' ', pad > 0 ? pad : 0);
  }
  put_colored(ANSI_BOLD, TITLE);
  printf("\n\n");
}

/* Start screen: big block letters, 5 rows each. '#' becomes a coloured block. */
#define BIG_ROWS 5
#define BIG_WIDTH 75
#define MENU_WIDTH 30

static const char *big_letter(char c, int row) {
  static const char *const letters[][BIG_ROWS + 1] = {
      {"A", ".###.", "#...#", "#####", "#...#", "#...#"},
      {"B", "####.", "#...#", "####.", "#...#", "####."},
      {"D", "####.", "#...#", "#...#", "#...#", "####."},
      {"E", "#####", "#....", "####.", "#....", "#####"},
      {"N", "#...#", "##..#", "#.#.#", "#..##", "#...#"},
      {"O", ".###.", "#...#", "#...#", "#...#", ".###."},
      {"S", ".####", "#....", ".###.", "....#", "####."},
      {"T", "#####", "..#..", "..#..", "..#..", "..#.."},
      {"X", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"},
  };
  for (size_t i = 0; i < sizeof(letters) / sizeof(letters[0]); i++) {
    if (letters[i][0][0] == c) {
      return letters[i][row + 1];
    }
  }
  return ".....";
}

static void put_big_word(const char *word, const char *color, int row, int scale) {
  for (const char *c = word; *c != '\0'; c++) {
    if (c != word) {
      repeat(' ', scale);
    }
    const char *px = big_letter(*c, row);
    while (*px != '\0') {
      int n = 0;
      while (px[n] == px[0]) {
        n++;
      }
      if (px[0] == '#') {
        fputs(color, stdout);
        repeat(' ', n * scale);
        fputs(ANSI_RESET, stdout);
      } else {
        repeat(' ', n * scale);
      }
      px += n;
    }
  }
}

void display_start_screen(void) {
  if (!fancy_output) {
    return;
  }
  int term_rows, term_cols;
  terminal_size(&term_rows, &term_cols);
  term_width = term_cols;
  if (term_cols < BIG_WIDTH + 2) {
    display_clear();
    return;
  }
  /* Twice as big when the screen has room for it. */
  int scale = (term_cols >= 2 * BIG_WIDTH + 2 && term_rows >= 2 * BIG_ROWS + 12) ? 2 : 1;
  int height = BIG_ROWS * scale + 9;
  int pad_y = (term_rows - height) / 2;
  int pad_x = (term_cols - BIG_WIDTH * scale) / 2;

  fputs(ANSI_CLEAR, stdout);
  repeat('\n', pad_y > 0 ? pad_y : 0);
  for (int line = 0; line < BIG_ROWS * scale; line++) {
    int row = line / scale;
    repeat(' ', pad_x);
    put_big_word("DOTS", ANSI_BG_RED, row, scale);
    repeat(' ', 3 * scale);
    put_big_word("AND", ANSI_BG_YELLOW, row, scale);
    repeat(' ', 3 * scale);
    put_big_word("BOXES", ANSI_BG_CYAN, row, scale);
    putchar('\n');
  }
  const char *byline = "By Malek Sakr & Jason Matta";
  putchar('\n');
  repeat(' ', (term_cols - (int)strlen(byline)) / 2);
  put_colored(ANSI_BOLD, byline);
  printf("\n\n\n");
  left_pad = (term_cols - MENU_WIDTH) / 2;
}

void display_clear(void) {
  if (!fancy_output) {
    return;
  }
  int term_rows, term_cols;
  terminal_size(&term_rows, &term_cols);
  term_width = term_cols;
  int pad_x = (term_cols - board_width()) / 2;
  int pad_y = (term_rows - screen_height()) / 2;
  left_pad = pad_x > 0 ? pad_x : 0;

  fputs(ANSI_CLEAR, stdout);
  for (int i = 0; i < pad_y; i++) {
    putchar('\n');
  }
  display_title();
}

/* Drawing the board. */
static void put_segment(const Board *b, Line line, const Line *last,
                        char symbol, int len) {
  if (!board_has_line(b, line)) {
    repeat(' ', len);
    return;
  }
  if (fancy_output && same_line(last, line)) {
    fputs(ANSI_GREEN, stdout);
    repeat(symbol, len);
    fputs(ANSI_RESET, stdout);
  } else {
    repeat(symbol, len);
  }
}

static void put_box_inside(const Board *b, int r, int c, int row_in_box) {
  Player owner = board_box_owner(b, r, c);
  if (owner == PLAYER_NONE || row_in_box != (cell_h - 1) / 2) {
    repeat(' ', cell_w);
    return;
  }
  int before = cell_w / 2;
  repeat(' ', before);
  char s[2] = {display_player_char(owner), '\0'};
  put_colored(player_color(owner), s);
  repeat(' ', cell_w - before - 1);
}

void display_board(const Board *b, const Line *last) {
  int rows = board_rows(b);
  int cols = board_cols(b);

  indent();
  repeat(' ', LABEL_W);
  for (int c = 0; c <= cols; c++) {
    char s[2] = {(char)('0' + c), '\0'};
    put_colored(ANSI_YELLOW, s);
    if (c < cols) {
      repeat(' ', cell_w);
    }
  }
  printf("\n");

  for (int r = 0; r <= rows; r++) {
    indent();
    char label[3] = {(char)('0' + r), ' ', '\0'};
    put_colored(ANSI_YELLOW, label);
    for (int c = 0; c <= cols; c++) {
      putchar('.');
      if (c < cols) {
        Line h = {LINE_HORIZONTAL, r, c};
        put_segment(b, h, last, '-', cell_w);
      }
    }
    printf("\n");

    if (r == rows) {
      break;
    }

    for (int k = 0; k < cell_h; k++) {
      indent();
      repeat(' ', LABEL_W);
      for (int c = 0; c <= cols; c++) {
        Line v = {LINE_VERTICAL, r, c};
        put_segment(b, v, last, '|', 1);
        if (c < cols) {
          put_box_inside(b, r, c, k);
        }
      }
      printf("\n");
    }
  }
}

/* Scores, prompts and messages. */
static const char *score_note(Player p) {
  if (is_you(p)) {
    return " (you)";
  }
  if (bot_game) {
    return " (bot)";
  }
  return (online_me != PLAYER_NONE) ? " (opponent)" : "";
}

void display_scores(const Board *b) {
  indent();
  printf("Player ");
  put_colored(ANSI_RED, "A");
  printf(" score: %d%s\n", board_score(b, PLAYER_A), score_note(PLAYER_A));
  indent();
  printf("Player ");
  put_colored(ANSI_CYAN, "B");
  printf(" score: %d%s\n", board_score(b, PLAYER_B), score_note(PLAYER_B));
}

void display_separator(void) {
  indent();
  if (fancy_output) {
    repeat('*', board_width());
    printf("\n");
  } else {
    printf("**********************************************************\n");
  }
}

void display_prompt(Player p) {
  indent();
  if (is_you(p)) {
    put_colored(player_color(p), "Your");
    printf(" turn");
  } else {
    put_name(p);
    printf("'s turn");
  }
  if (fancy_output) {
    printf(". Enter two dots: row col row col\n");
    indent();
    printf("(e.g. 0 0 0 1) > ");
  } else {
    printf(". Enter the row and column of the first dot "
           "and the second dot (e.g. 0 0 0 1): ");
  }
  fflush(stdout);
}

void display_move_error(MoveStatus status) {
  const char *msg = "Invalid move.";
  switch (status) {
    case MOVE_OUT_OF_RANGE:
      msg = "Invalid move: that dot is outside the grid.";
      break;
    case MOVE_SAME_DOT:
      msg = "Invalid move: you entered the same dot twice.";
      break;
    case MOVE_NOT_ADJACENT:
      msg = "Invalid move: dots must be neighbours, no diagonals.";
      break;
    case MOVE_ALREADY_DRAWN:
      msg = "Invalid move: that line is already drawn.";
      break;
    case MOVE_OK:
      return;
  }
  indent();
  put_colored(ANSI_RED, msg);
  printf("\n");
}

void display_bad_format(void) {
  indent();
  put_colored(ANSI_RED, "Please enter exactly 4 numbers, e.g. 0 0 0 1.");
  printf("\n");
}

void display_bonus_turn(Player p, int boxes) {
  indent();
  put_name(p);
  printf(" completed %d box%s and %s again!\n", boxes, boxes == 1 ? "" : "es",
         is_you(p) ? "play" : "plays");
}

void display_play_again(void) {
  indent();
  printf("Play again? [Y/n]: ");
  fflush(stdout);
}

void display_winner(const Board *b) {
  int a = board_score(b, PLAYER_A);
  int bs = board_score(b, PLAYER_B);
  display_separator();
  indent();
  if (a != bs && online_me != PLAYER_NONE) {
    Player winner = (a > bs) ? PLAYER_A : PLAYER_B;
    put_colored(player_color(winner),
                is_you(winner) ? "You win!" : "Your opponent wins!");
  } else if (a > bs) {
    put_colored(ANSI_RED, bot_game ? "You win!" : "Player A wins!");
  } else if (bs > a) {
    put_colored(ANSI_CYAN, bot_game ? "The bot wins!" : "Player B wins!");
  } else {
    put_colored(ANSI_BOLD, "It's a tie!");
  }
  printf(" Final score: A %d - %d B\n", a, bs);
  display_separator();
}

/* Game mode menu and bot messages. */
void display_menu(void) {
  indent();
  printf("1) Two players\n");
  indent();
  printf("2) Play against the bot\n");
  indent();
  printf("3) Play online (join a server)\n");
  indent();
  printf("Choose 1, 2 or 3: ");
  fflush(stdout);
}

void display_bad_choice(void) {
  indent();
  put_colored(ANSI_RED, "Please type 1, 2 or 3.");
  printf("\n");
}

void display_bot_thinking(void) {
  indent();
  printf("The bot is thinking...\n");
  fflush(stdout);
  if (fancy_output) {
    struct timespec pause = {0, BOT_PAUSE_MS * 1000000L};
    nanosleep(&pause, NULL);
  }
}

static void put_move(const char *color, const char *who, Line line) {
  int r2 = (line.orient == LINE_VERTICAL) ? line.r + 1 : line.r;
  int c2 = (line.orient == LINE_HORIZONTAL) ? line.c + 1 : line.c;
  indent();
  put_colored(color, who);
  printf(" played %d %d %d %d\n", line.r, line.c, r2, c2);
}

void display_bot_move(Line line) { put_move(ANSI_CYAN, "The bot", line); }

/* Online game messages. */
void display_opponent_move(Player p, Line line) {
  put_move(player_color(p), "Your opponent", line);
}

void display_ask_address(void) {
  indent();
  printf("Server address (e.g. 192.168.1.20): ");
  fflush(stdout);
}

void display_message(const char *text) {
  indent();
  printf("%s\n", text);
  fflush(stdout);
}
