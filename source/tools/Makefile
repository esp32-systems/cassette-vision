# *******************************************************************************************
#
#       The PC tools : cvasm (assembler), cvdis (disassembler), cvrun (headless runner). make, make test, make clean
#
# *******************************************************************************************

CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -Wno-unused-parameter -I../components/upd777/include -I../components/cassvision/include \
          -I../components/cvvideo/include -I../components/cvsound/include
LIB     = ../components/upd777/src/upd777_table.c ../components/upd777/src/upd777_disasm.c \
          ../components/upd777/src/upd777_cpu.c ../components/cassvision/src/cvcart.c
MACHINE = ../components/cassvision/src/machine.c ../components/cvvideo/src/cvvideo.c \
          ../components/cvvideo/src/cvvideo_palette.c ../components/cvsound/src/cvsound.c
HEADERS = ../components/upd777/include/upd777_module.h ../components/cassvision/include/cvcart.h \
          ../components/cassvision/include/cassvision_module.h ../components/cvvideo/include/cvvideo_module.h \
          ../components/cvsound/include/cvsound_module.h
BIN     = ../../build/tools

all: $(BIN)/cvasm $(BIN)/cvdis $(BIN)/cvrun

$(BIN)/cvasm: cvasm/cvasm.c $(LIB) $(HEADERS)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ cvasm/cvasm.c $(LIB)

$(BIN)/cvdis: cvdis/cvdis.c $(LIB) $(HEADERS)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ cvdis/cvdis.c $(LIB)

$(BIN)/cvrun: cvrun/cvrun.c $(LIB) $(MACHINE) $(HEADERS)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ cvrun/cvrun.c $(LIB) $(MACHINE) -lm

# Every cartridge : disassembled, reassembled, and compared.
test: all
	sh roundtrip.sh

clean:
	rm -f $(BIN)/cvasm $(BIN)/cvdis $(BIN)/cvrun

.PHONY: all test clean
