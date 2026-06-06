#pragma once
#include <stddef.h>
#include <termios.h>

int  serial_open(const char *dev, speed_t baud);
void serial_close(int fd);
int  serial_write(int fd, const char *buf);
/* Returns chars written to buf (without \r\n), -1 on I/O error, -2 on timeout. */
int  serial_readline(int fd, char *buf, size_t len, int timeout_ms);
