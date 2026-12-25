# Unit tests for the µPD777 core, on the PC : make (builds and runs them)
CC = gcc
CFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter -I../include
SOURCES = testcpu.c ../src/upd777_cpu.c ../src/upd777_table.c ../src/upd777_disasm.c

run: build/testcpu
	build/testcpu

build/testcpu: $(SOURCES) ../include/upd777_module.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SOURCES)

clean:
	rm -rf build

.PHONY: run clean
