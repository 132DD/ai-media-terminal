CC ?= gcc
CFLAGS = -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -O2 -Isrc
LDFLAGS = -lm -lpthread

CORE_SRCS = src/lcd_gfx.c src/font_utf8.c src/input.c src/player.c \
            src/library.c src/user_data.c src/recommender.c src/ai_client.c \
            src/ui_pages.c
CORE_OBJS = $(CORE_SRCS:.c=.o)

TARGET = ai_media_terminal
TEST_BIN = test_suite

.PHONY: all clean test

all: $(TARGET) $(TEST_BIN)

$(TARGET): $(CORE_OBJS) src/main.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_BIN): $(CORE_OBJS) tests/test_suite.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f src/*.o tests/*.o $(TARGET) $(TEST_BIN)
