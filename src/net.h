/*
 * net.h - TCP sockets for network games: one text line per message.
 */
#ifndef NET_H_
#define NET_H_

#include <stdbool.h>
#include <stddef.h>

#define NET_DEFAULT_PORT 4444
#define NET_LINE_MAX 128

/* A connected socket and the bytes read from it that are not used yet. */
typedef struct {
  int fd;
  char buf[NET_LINE_MAX * 2];
  size_t len;
} Conn;

/* Server side: socket, bind to every address, listen. -1 on error. */
int net_listen(int port);
/* Waits for a client; writes its IP address into ip. -1 on error. */
int net_accept(int server_fd, char *ip, size_t ip_size);

/* Client side: DNS lookup, socket, connect. -1 on error. */
int net_connect(const char *host, int port);

void conn_init(Conn *c, int fd);
/* Reads one line without its '\n'. False when the other side is gone. */
bool conn_read_line(Conn *c, char *line, size_t size);
/* Sends one line; adds the '\n'. False when the other side is gone. */
bool net_send(int fd, const char *line);

#endif
