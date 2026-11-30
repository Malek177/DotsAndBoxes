/*
 * online.h - Playing on another machine's game server.
 */
#ifndef ONLINE_H_
#define ONLINE_H_

#include "game.h"

/* Connects to the server, waits for an opponent and plays one game. */
GameResult online_play(const char *host, int port);

#endif
