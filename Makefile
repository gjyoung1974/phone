CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -pthread -g
LDFLAGS = -pthread -lreadline
TARGET  = phone
SRCS    = src/main.c src/serial.c src/at.c src/call.c src/sms.c src/gps.c src/modem.c
OBJS    = $(SRCS:.c=.o)

CROSS_CC      = arm-linux-gnueabihf-gcc
CROSS_CFLAGS  = -Wall -Wextra -std=c11 -pthread \
                -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -DNO_READLINE
CROSS_LDFLAGS = -pthread -static
CROSS_OBJS    = $(SRCS:.c=.arm.o)

.PHONY: all cross clean

all: $(TARGET)

cross: $(TARGET).arm

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(TARGET).arm: $(CROSS_OBJS)
	$(CROSS_CC) $(CROSS_CFLAGS) -o $@ $^ $(CROSS_LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

src/%.arm.o: src/%.c
	$(CROSS_CC) $(CROSS_CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(CROSS_OBJS) $(TARGET) $(TARGET).arm
