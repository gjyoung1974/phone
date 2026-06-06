#define _DEFAULT_SOURCE
#include "serial.h"
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <poll.h>
#include <errno.h>
#include <time.h>

int serial_open(const char *dev, speed_t baud) {
    int fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;

    struct termios tty;
    if (tcgetattr(fd, &tty) < 0) { close(fd); return -1; }

    cfmakeraw(&tty);
    cfsetispeed(&tty, baud);
    cfsetospeed(&tty, baud);
    tty.c_cflag |= CLOCAL | CREAD;
    tty.c_cflag &= ~CRTSCTS;
    tty.c_cc[VMIN]  = 0;
    tty.c_cc[VTIME] = 0;

    if (tcsetattr(fd, TCSANOW, &tty) < 0) { close(fd); return -1; }
    tcflush(fd, TCIOFLUSH);
    return fd;
}

void serial_close(int fd) { close(fd); }

int serial_write(int fd, const char *buf) {
    size_t len = strlen(buf);
    return write(fd, buf, len) == (ssize_t)len ? 0 : -1;
}

int serial_readline(int fd, char *buf, size_t len, int timeout_ms) {
    struct timespec deadline;
    clock_gettime(CLOCK_MONOTONIC, &deadline);
    deadline.tv_sec  += timeout_ms / 1000;
    deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }

    size_t pos = 0;
    while (pos < len - 1) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long rem = (deadline.tv_sec - now.tv_sec) * 1000
                 + (deadline.tv_nsec - now.tv_nsec) / 1000000;
        if (rem <= 0) return -2;

        struct pollfd pfd = { .fd = fd, .events = POLLIN };
        int r = poll(&pfd, 1, (int)rem);
        if (r < 0) return -1;
        if (r == 0) return -2;

        char c;
        if (read(fd, &c, 1) != 1) return -1;
        if (c == '\n') {
            if (pos > 0 && buf[pos - 1] == '\r') pos--;
            buf[pos] = '\0';
            return (int)pos;
        }
        buf[pos++] = c;
    }
    buf[pos] = '\0';
    return (int)pos;
}
