CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -pedantic -O2
PASSI   := $(patsubst passi/%.c,passi/%,$(wildcard passi/passo*.c))

.PHONY: all passi clean

all: rubrica

rubrica: rubrica.c
	$(CC) $(CFLAGS) -o $@ $<

# Il programma alla fine di ogni passo del tutorial / the program after each tutorial step
passi: $(PASSI)

passi/%: passi/%.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f rubrica $(PASSI)
