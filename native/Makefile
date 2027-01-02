CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
MINGW ?= x86_64-w64-mingw32-gcc
WINDRES ?= x86_64-w64-mingw32-windres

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

win: ../dist/HasbroBattleshipAdvisor-Setup.exe

../dist/hba_algorithm.dll: engine.c engine.h advisor.c advisor.h algorithm.def
	mkdir -p ../dist
	$(MINGW) -O2 -Wall -std=c11 -DHBA_BUILD -shared -o $@ engine.c advisor.c algorithm.def -lm

../dist/HasbroBattleshipAdvisor.exe: winmain.c algorithm_loader.c engine.h advisor.h ../dist/hba_algorithm.dll
	mkdir -p ../dist
	$(MINGW) -O2 -Wall -std=c11 -DHBA_STATIC -municode -mwindows -o $@ winmain.c algorithm_loader.c -lgdi32 -luser32 -lcomctl32 -lm

../dist/HasbroBattleshipAdvisor-Setup.exe: setup.c setup.rc ../dist/HasbroBattleshipAdvisor.exe ../dist/hba_algorithm.dll
	mkdir -p payload ../dist
	cp ../dist/HasbroBattleshipAdvisor.exe payload/HasbroBattleshipAdvisor.exe
	cp ../dist/hba_algorithm.dll payload/hba_algorithm.dll
	$(WINDRES) setup.rc -O coff -o setup_res.o
	$(MINGW) -O2 -Wall -std=c11 -municode -mwindows -o $@ setup.c setup_res.o -lgdi32 -luser32 -lshell32 -lole32 -luuid

clean:
	rm -f libbattleship.so test_engine bs_cli setup_res.o
	rm -rf payload
	rm -f ../dist/HasbroBattleshipAdvisor.exe ../dist/hba_algorithm.dll ../dist/HasbroBattleshipAdvisor-Setup.exe
