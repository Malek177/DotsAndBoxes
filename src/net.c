/*
 * net.c - TCP sockets for network games (Lectures 17 and 18).
 */
#define _POSIX_C_SOURCE 200809L

#include "net.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define BACKLOG 10

int net_listen(int port) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    perror("socket");
    return -1;
  }
  struct sockaddr_in address;
  memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons((unsigned short)port);
  if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
    perror("bind");
    close(fd);
    return -1;
  }
  if (listen(fd, BACKLOG) < 0) {
    perror("listen");
    close(fd);
    return -1;
  }
  return fd;
}

int net_accept(int server_fd, char *ip, size_t ip_size) {
  struct sockaddr_in address;
  socklen_t addrlen = sizeof(address);
  int fd = accept(server_fd, (struct sockaddr *)&address, &addrlen);
  if (fd < 0) {
    perror("accept");
    return -1;
  }
  if (inet_ntop(AF_INET, &address.sin_addr, ip, (socklen_t)ip_size) == NULL) {
    snprintf(ip, ip_size, "unknown");
  }
  return fd;
}

int net_connect(const char *host, int port) {
  char port_text[16];
  snprintf(port_text, sizeof(port_text), "%d", port);

  struct addrinfo hints, *res;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  int status = getaddrinfo(host, port_text, &hints, &res);
  if (status != 0) {
    fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(status));
    return -1;
  }

  int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (fd < 0) {
    perror("socket");
    freeaddrinfo(res);
    return -1;
  }
  if (connect(fd, res->ai_addr, res->ai_addrlen) < 0) {
    perror("connect");
    close(fd);
    freeaddrinfo(res);
    return -1;
  }
  freeaddrinfo(res);
  return fd;
}

void conn_init(Conn *c, int fd) {
  c->fd = fd;
  c->len = 0;
}

/* read() can return part of a line or several lines, so keep a buffer. */
bool conn_read_line(Conn *c, char *line, size_t size) {
  for (;;) {
    char *newline = memchr(c->buf, '\n', c->len);
    if (newline != NULL) {
      size_t n = (size_t)(newline - c->buf);
      size_t copy = (n < size - 1) ? n : size - 1;
      memcpy(line, c->buf, copy);
      line[copy] = '\0';
      if (copy > 0 && line[copy - 1] == '\r') {
        line[copy - 1] = '\0';
      }
      c->len -= n + 1;
      memmove(c->buf, newline + 1, c->len);
      return true;
    }
    if (c->len == sizeof(c->buf)) {
      return false;
    }
    ssize_t got = read(c->fd, c->buf + c->len, sizeof(c->buf) - c->len);
    if (got <= 0) {
      return false;
    }
    c->len += (size_t)got;
  }
}

bool net_send(int fd, const char *line) {
  char text[NET_LINE_MAX];
  int n = snprintf(text, sizeof(text), "%s\n", line);
  if (n < 0 || n >= (int)sizeof(text)) {
    return false;
  }
  /* write() may send only part of the bytes, so keep going. */
  int sent = 0;
  while (sent < n) {
    ssize_t w = write(fd, text + sent, (size_t)(n - sent));
    if (w <= 0) {
      return false;
    }
    sent += (int)w;
  }
  return true;
}
