CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2
LDLIBS  = -lm
SRC     = queue.c stats.c sim.c
OBJ     = $(SRC:.c=.o)

all: traffic

traffic: main.o $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

tests: tests.o $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c traffic.h
	$(CC) $(CFLAGS) -c $< -o $@

test: tests
	./tests

results: traffic
	mkdir -p results
	./traffic -o results

clean:
	rm -f *.o traffic tests
