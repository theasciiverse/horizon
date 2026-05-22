CC     = gcc
CFLAGS = -O3 -Wall
LDLIBS = -lm

horizon: horizon.c
	$(CC) $(CFLAGS) horizon.c -o horizon $(LDLIBS)

run: horizon
	./horizon

clean:
	rm -f horizon

.PHONY: run clean
