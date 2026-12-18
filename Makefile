CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -pthread -lrt

SRCS = main.c cli.c scanner.c comparator.c worker.c ipc.c report.c signal.c
OBJS = $(SRCS:.c=.o)
TARGET = dupfinder

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c dupfinder.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
