/*
 * game.h - The game loop, for two players or one player against the bot.
 */
#ifndef GAME_H_
#define GAME_H_

#include <stdbool.h>

#include "board.h"

typedef enum { GAME_FINISHED, GAME_ABORTED, GAME_ERROR } GameResult;

typedef enum { MODE_TWO_PLAYERS, MODE_VS_BOT } GameMode;

/* Against the bot, the human is Player A and moves first. */
GameResult game_play(int rows, int cols, GameMode mode);

/* Keeps asking until the player types a legal move. False if input closed. */
bool game_ask_move(const Board *b, Player current, Line *out);

#endif
