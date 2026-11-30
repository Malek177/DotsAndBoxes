/*
 * server.h - Game server: pairs players into games and referees them.
 */
#ifndef SERVER_H_
#define SERVER_H_

/* games == 0: run until stopped with Ctrl+C. Otherwise stop after that many
 * games (used by the tests). Returns the program's exit code. */
int server_run(int port, int rows, int cols, int games);

#endif
