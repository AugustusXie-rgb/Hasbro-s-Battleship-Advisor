CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
MINGW ?= x86_64-w64-mingw32-gcc

.PHONY: all lib test win clean

all: lib test

lib: libbattleship.so

libbattleship.so: engine.c engine.h advisor.c advisor.h
	$(CC) $(CFLAGS) -fPIC -shared -o $@ engine.c advisor.c -lm

test: test_engine bs_cli
	./test_engine

bs_cli: cli.c engine.c engine.h
	$(CC) $(CFLAGS) -o $@ cli.c engine.c -lm

test_engine: test_engine.c engine.c engine.h advisor.c advisor.h
	$(CC) $(CFLAGS) -o $@ test_engine.c engine.c advisor.c -lm

win: ../dist/HasbroBattleshipAdvisor.exe

../dist/HasbroBattleshipAdvisor.exe: winmain.c engine.c engine.h advisor.c advisor.h
	mkdir -p ../dist
	$(MINGW) -O2 -Wall -std=c11 -municode -mwindows -o $@ winmain.c engine.c advisor.c -lm -lgdi32 -luser32 -lcomctl32

clean:
	rm -f libbattleship.so test_engine bs_cli ../dist/HasbroBattleshipAdvisor.exe
