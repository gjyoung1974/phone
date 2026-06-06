CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -pthread -g
LDFLAGS = -pthread -lreadline
TARGET  = phone
SRCS    = src/main.c src/serial.c src/at.c src/call.c src/sms.c src/gps.c src/modem.c
OBJS    = $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)
