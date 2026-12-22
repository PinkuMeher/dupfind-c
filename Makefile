CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2

dupfind: main.c
	$(CC) $(CFLAGS) -o dupfind main.c

test: dupfind
	sh tests/run_tests.sh

clean:
	rm -f dupfind

.PHONY: test clean
