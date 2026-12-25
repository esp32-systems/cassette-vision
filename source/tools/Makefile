# *******************************************************************************************
#
#       The PC tools : cvasm (assembler), cvdis (disassembler), cvrun (headless runner). make, make test, make clean
#
# *******************************************************************************************

CC      = gcc
CFLAGS  = -O2 -Wall -Wextra -Wno-unused-parameter -I../library/upd777/include -I../library/cassvision/include \
          -I../library/cvvideo/include -I../library/cvsound/include
LIB     = ../library/upd777/src/upd777_table.c ../library/upd777/src/upd777_disasm.c \
          ../library/upd777/src/upd777_cpu.c ../library/cassvision/src/cvcart.c
MACHINE = ../library/cassvision/src/machine.c ../library/cvvideo/src/cvvideo.c \
          ../library/cvvideo/src/cvvideo_palette.c ../library/cvsound/src/cvsound.c
HEADERS = ../library/upd777/include/upd777_module.h ../library/cassvision/include/cvcart.h \
          ../library/cassvision/include/cassvision_module.h ../library/cvvideo/include/cvvideo_module.h \
          ../library/cvsound/include/cvsound_module.h
BIN     = ../../bin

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
