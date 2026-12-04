CROSS_COMPILE ?=
CC = $(CROSS_COMPILE)gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror

TARGET = gps_monitor

SRCS = main.c uart.c nmea.c display.c
OBJS = $(SRCS:.c=.o)
DEPS = $(OBJS:.o=.d)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJS) $(DEPS)

-include $(DEPS)